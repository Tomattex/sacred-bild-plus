#include "game/map_cache.h"
#include "game/d3d_stats.h"
#include "game/static_placeholders.h"
#include "config/render.h"
#include "log.h"
#include "patch.h"
#include "sacred/world.h"
#include "spin_lock.h"

#include <gtl/phmap.hpp>

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <mutex>
#include <shared_mutex>
#include <utility>
#include <vector>

namespace
{
    using namespace Sacred;

    using CacheFn = decltype(Addr::recordCache)::Ptr;

    constexpr uintptr_t kNodeRecord = 0x14;

    // The ids one owner's map holds, valid while the map still has the head and size it had when the index last
    // saw it: the cache functions are the only code that inserts or evicts, and clearing resets the size.
    struct Index
    {
        cMapData* owner = nullptr;
        uint8_t* head = nullptr;
        uint32_t size = 0;
        gtl::flat_hash_map<uint32_t, uint8_t*> nodes;
    };

    // The game evicts one node per insert once the layer cache holds `limit` nodes, by walking the whole tree for the
    // oldest stamp: 32768 nodes after SacredBild raises the limit, ~250 us on every miss of a full cache. Here the
    // oldest eighth goes in one walk, before the game would evict.
    struct Eviction
    {
        const uint32_t* limit = nullptr;    // the immediate of `cmp ecx, limit` in layerRecordCache (patched for the resolution)
        std::vector<std::pair<uint32_t, uint8_t*>> stamps;
    };
    Eviction g_eviction;

    struct Cache
    {
        CacheFn original;
        RecordMap cMapData::* map;
        uintptr_t stampOffset;  // last use, in the node
        bool batchEvict = false;    // evict the oldest eighth in one walk when the cache is full (the layer cache)
        SharedSpinLock mutex;       // the game calls some of these from its logic thread as well
        Index indexes[4];
        uint32_t next = 0;
    };

    Cache g_layers{nullptr, &cMapData::layerRecords, 0x14 + sizeof(LayerRecord)};
    Cache g_records{nullptr, &cMapData::records, 0x14 + 0x40};

    void stamp(const Cache& c, uint8_t* node)
    {
        *reinterpret_cast<uint32_t*>(node + c.stampOffset) = *Addr::g_recordStamp;
    }

    Index* findIndex(Cache& c, cMapData* owner)
    {
        for (Index& ix : c.indexes)
        {
            if (ix.owner == owner)
            {
                return &ix;
            }
        }
        return nullptr;
    }

    // The exe's std::map (STLport) node links: parent +4, left +8, right +0xC; the head's left is the first node.
    uint8_t* link(const uint8_t* node, uintptr_t offset)
    {
        return *reinterpret_cast<uint8_t* const*>(node + offset);
    }

    // In-order successor; the head is the end.
    uint8_t* nextNode(uint8_t* node)
    {
        if (uint8_t* right = link(node, 0xC))
        {
            node = right;
            while (uint8_t* left = link(node, 8))
            {
                node = left;
            }
            return node;
        }
        uint8_t* parent = link(node, 4);
        while (node == link(parent, 0xC))
        {
            node = parent;
            parent = link(node, 4);
        }
        return link(node, 0xC) != parent ? parent : node;
    }

    // The oldest eighth of the cache goes (the game compares the stamps unsigned), so the next ~limit/8 misses insert
    // without the game's own walk. The nodes go through the game's erase, as its own eviction does.
    void evictOldest(const Cache& c, RecordMap& map)
    {
        const size_t count = std::max<size_t>(*g_eviction.limit / 8, 1);
        auto& stamps = g_eviction.stamps;
        stamps.clear();
        for (uint8_t* n = link(map.head, 8); n != map.head; n = nextNode(n))
        {
            stamps.emplace_back(*reinterpret_cast<const uint32_t*>(n + c.stampOffset), n);
        }
        if (count < stamps.size())
        {
            std::nth_element(stamps.begin(), stamps.begin() + count, stamps.end(),
                [](const auto& a, const auto& b) { return a.first < b.first; });
            stamps.resize(count);
        }
        for (const auto& s : stamps)
        {
            Addr::recordMapErase(&map, s.second);
        }
    }

    uint8_t* lookup(Cache& c, cMapData* owner, void* edx, uint32_t id, bool* read = nullptr)
    {
        if (id == 0)
        {
            return c.original(owner, edx, id);
        }
        RecordMap& map = owner->*c.map;
        {
            std::shared_lock lock(c.mutex);
            const Index* ix = findIndex(c, owner);
            if (ix && ix->head == map.head && ix->size == map.size)
            {
                const auto it = ix->nodes.find(id);
                if (it != ix->nodes.end())
                {
                    stamp(c, it->second);
                    return it->second + kNodeRecord;
                }
            }
        }

        std::unique_lock lock(c.mutex);
        Index* ix = findIndex(c, owner);
        if (!ix)
        {
            ix = &c.indexes[c.next++ % std::size(c.indexes)];
            ix->owner = owner;
            ix->nodes.clear();
            ix->head = nullptr;
        }
        if (ix->head != map.head || ix->size != map.size)
        {
            ix->nodes.clear();
            ix->head = map.head;
            ix->size = map.size;
        }
        uint8_t* node = Addr::recordMapFind(&map, &id);
        if (node != map.head)
        {
            stamp(c, node);     // what the game does on a hit
        }
        else
        {
            D3DStats::count(D3DStats::CRecordRead);
            if (c.batchEvict && map.size + 1 >= *g_eviction.limit)
            {
                evictOldest(c, map);
                ix->nodes.clear();
                ix->head = map.head;
                ix->size = map.size;
            }
            uint8_t* record = c.original(owner, edx, id);
            if (read)
            {
                *read = record != nullptr;
            }
            if (map.size != ix->size + 1)
            {
                ix->nodes.clear();  // a node was evicted: it may be one the index knows
            }
            ix->head = map.head;
            ix->size = map.size;
            // The new node, unless the eviction took it right away (then the game returns a dangling record).
            node = record ? Addr::recordMapFind(&map, &id) : nullptr;
            if (!node || node == map.head || node + kNodeRecord != record)
            {
                return record;
            }
        }
        ix->nodes.emplace(id, node);
        return node + kNodeRecord;
    }

    uint8_t* __fastcall hookLayers(cMapData* owner, void* edx, uint32_t id) { return lookup(g_layers, owner, edx, id); }
    uint8_t* __fastcall hookRecords(cMapData* owner, void* edx, uint32_t id)
    {
        bool read = false;
        uint8_t* record = lookup(g_records, owner, edx, id, &read);
        if (read)
        {
            // Outside the cache's lock: the placeholder check looks up another record.
            StaticPlaceholders::recordLoaded(owner, id, record, reinterpret_cast<StaticPlaceholders::Lookup>(&hookRecords));
        }
        return record;
    }

    // The code of layerRecordCache must be what this was written from: the stamp read of its walk, the compare against
    // the limit (an immediate, found here, read at every use as the resolution patch changes it) and the call of the
    // erase. Anything else (another build): the game evicts as before.
    bool findEviction()
    {
        if (!Addr::layerRecordCache || !Addr::recordMapErase)
        {
            return false;
        }
        const auto* code = reinterpret_cast<const uint8_t*>(Addr::layerRecordCache.address);
        constexpr size_t kSpan = 0x200;
        constexpr uint8_t kStamps[] = {0x8B, 0x48, 0x24, 0x8B, 0x56, 0x24};    // mov ecx, [eax+24h]; mov edx, [esi+24h]
        const uint32_t* limit = nullptr;
        bool stamps = false, erase = false;
        for (size_t i = 0; i + 8 < kSpan; ++i)
        {
            if (!limit && code[i] == 0x81 && code[i + 1] == 0xF9 && (code[i + 6] == 0x72 || (code[i + 6] == 0x0F && code[i + 7] == 0x82)))
            {
                limit = reinterpret_cast<const uint32_t*>(code + i + 2);
            }
            stamps = stamps || std::memcmp(code + i, kStamps, sizeof kStamps) == 0;
            if (code[i] == 0xE8)
            {
                int32_t rel;
                std::memcpy(&rel, code + i + 1, 4);
                erase = erase || reinterpret_cast<uintptr_t>(code + i + 5 + rel) == Addr::recordMapErase.address;
            }
        }
        if (!limit || !stamps || !erase || *limit < 0x100)
        {
            return false;
        }
        g_eviction.limit = limit;
        return true;
    }
}

void MapCache::install()
{
    if (!Config::render.recordIndex)
    {
        return;
    }
    g_layers.batchEvict = findEviction();
    Patch::hook(g_layers.original, Addr::layerRecordCache, &hookLayers, "layerRecordCache");
    Patch::hook(g_records.original, Addr::recordCache, &hookRecords, "recordCache");
    StaticPlaceholders::setMapCacheHook(true);
    LOG("Record caches: hash index in front of the tree lookups{}", g_layers.batchEvict ? ", the layer cache evicts an eighth at a time" : "");
}

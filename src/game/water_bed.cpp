#include "game/water_bed.h"

#include "game/quad_batch.h"
#include "game/rain_snow.h"
#include "log.h"
#include "patch.h"
#include "sacred/address.h"
#include "sacred/render.h"
#include "sacred/world.h"
#include "sig.h"

#include <windows.h>
#include <intrin.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

namespace
{
    using namespace Sacred;

    // Whether an object in the water is drawn under its surface (ENG 0062CB0E asks 00434070, thiscall on the types (type)): the water's
    // animals (category 20h at +2Eh of a type's 80h bytes), and every type with a record of an item.
    uintptr_t g_underCall = 0;
    uint8_t __fastcall underWater(const uint8_t* types, void* /*edx*/, int32_t type)
    {
        constexpr int32_t kTypes = 0x7E60, kTypeSize = 0x80, kCategory = 0x2E;
        constexpr uint8_t kWaterAnimal = 0x20;
        return type >= 0 && type < kTypes && types[type * kTypeSize + kCategory] == kWaterAnimal ? 1 : 0;
    }

    // The view keeps the pictures' handles (ENG 00624D9E).
    constexpr size_t kPictures = 0x81840;
    constexpr uint32_t kPictureCount = 32;
    QuadBatch g_batch;

    template <class T>
    T at(const void* object, size_t offset)
    {
        T value;
        std::memcpy(&value, static_cast<const uint8_t*>(object) + offset, sizeof(value));
        return value;
    }
    const Sig::Entry kSigs[] = {
        {"itemUnderWater", "E8 ?? ?? ?? ?? 84 C0 0F 84 ?? ?? ?? ?? F7 43 14 00 00 10 00", 0, Sig::Take::Match, &g_underCall},
    };
    bool g_ready = false;

    // --- The surface's pictures. ---
    // Water has 50 of them for two seconds and lava 20, one after the other (ENG 0062E14B). Each tile is drawn with the one of the
    // moment (its sprite batcher: 00628F90 the texture, 00628D50 four corners, 00629050 at the end); the next one goes over it now, by as
    // much as the time to it has passed.
    struct Corner
    {
        float x, y, z, rhw;
        uint32_t color, specular;
        float u, v;
    };
    struct NextPicture
    {
        uint32_t texture;
        Corner corners[4];
    };
    std::vector<NextPicture> g_nextPictures;
    Thiscall<void(void* batcher, IDirect3DDevice7* device, uint32_t texture)> g_setTexture{};
    Thiscall<void(void* batcher, IDirect3DDevice7* device, const Corner* corners)> g_append{};
    Thiscall<void(void* batcher, IDirect3DDevice7* device)> g_flush{};
    Cdecl<const uint8_t*()> g_clock{};
    uintptr_t g_appendCall = 0, g_flushCall = 0;
    constexpr const char* kTile = "50 51 8B CE E8 ?? ?? ?? ?? 8B 54 24 68 53 52 8B CE E8 ?? ?? ?? ?? 8B 87 98 70 09 00";
    constexpr const char* kEnd = "8B 44 24 68 8D 8F C0 18 08 00 50 E8 ?? ?? ?? ?? 5B 5F 5E 5D 83 C4 54 C2 04 00 8B 4F 18";
    const Sig::Entry kPictureSigs[] = {
        {"waterTexture", kTile, 5, Sig::Take::Rel32, &g_setTexture},
        {"waterAppendCall", kTile, 17, Sig::Take::Match, &g_appendCall},
        {"waterAppend", kTile, 18, Sig::Take::Rel32, &g_append},
        {"waterFlushCall", kEnd, 11, Sig::Take::Match, &g_flushCall},
        {"waterFlush", kEnd, 12, Sig::Take::Rel32, &g_flush},
        {"waterClock", "8B 4C 24 18 8B 99 C8 00 00 00 E8 ?? ?? ?? ?? 8B F0 6A 00 68 E8 03 00 00", 11, Sig::Take::Rel32, &g_clock},
    };

    // How much of the time from this picture to the next has passed, 0 where it stands still (the lowest detail).
    float passed(int32_t picture, int32_t pictures)
    {
        constexpr size_t kNow = 0x10, kPerSecond = 0x20;
        constexpr double kRound = 2.048;            // seconds
        const uint8_t* clock = Addr::g_gameSettings.address && (*Addr::g_gameSettings)[0] == 0 ? nullptr : g_clock();
        const int64_t perSecond = clock ? at<int64_t>(clock, kPerSecond) : 0;
        if (perSecond <= 0)
        {
            return 0.0f;
        }
        const double place = std::fmod(static_cast<double>(at<int64_t>(clock, kNow)) / static_cast<double>(perSecond), kRound) / kRound * pictures - picture;
        return place > 0.0 && place < 1.0 ? static_cast<float>(place) : 0.0f;
    }

    void __fastcall append(void* batcher, void* /*edx*/, IDirect3DDevice7* device, Corner* corners)
    {
        // The caller's: the liquid (its pictures' handles, their count at +C8h) and the picture's number.
        const uint8_t* caller = static_cast<const uint8_t*>(_AddressOfReturnAddress()) + 3 * sizeof(uint32_t);
        const auto* liquid = at<const uint8_t*>(caller, 0x18);
        const auto picture = at<int32_t>(caller, 0x1C), pictures = at<int32_t>(liquid, 0xC8);
        constexpr int32_t kMost = 50;
        const float part = pictures > 1 && pictures <= kMost && picture >= 0 && picture < pictures ? passed(picture, pictures) : 0.0f;
        const uint32_t next = part > 0.0f ? at<uint32_t>(liquid, sizeof(uint32_t) * static_cast<size_t>((picture + 1) % pictures)) : 0;
        if (next)
        {
            NextPicture over{next, {}};
            std::memcpy(over.corners, corners, sizeof(over.corners));
            for (size_t i = 0; i < 4; ++i)
            {
                // Both together cover what one did: 1 - (1 - below) * (1 - above) = all.
                const float all = static_cast<float>(corners[i].color >> 24) / 255.0f, above = all * part;
                const float below = above < 1.0f ? (all - above) / (1.0f - above) : 0.0f;
                const auto with = [&](float alpha) { return static_cast<uint32_t>(std::lround(alpha * 255.0f)) << 24 | (corners[i].color & 0xFFFFFF); };
                over.corners[i].color = with(above);
                corners[i].color = with(below);
            }
            g_nextPictures.push_back(over);
        }
        g_append(batcher, device, corners);
    }

    void __fastcall flush(void* batcher, void* /*edx*/, IDirect3DDevice7* device)
    {
        g_flush(batcher, device);
        if (g_nextPictures.empty())
        {
            return;
        }
        std::stable_sort(g_nextPictures.begin(), g_nextPictures.end(), [](const NextPicture& a, const NextPicture& b) { return a.texture < b.texture; });
        for (const NextPicture& over : g_nextPictures)
        {
            g_setTexture(batcher, device, over.texture);
            g_append(batcher, device, over.corners);
        }
        g_flush(batcher, device);
        g_nextPictures.clear();
    }
}

void WaterBed::after(const cWorldView* view, IDirect3DDevice7* device, const void* list, uint32_t count)
{
    if (!g_ready || !device || !count)
    {
        return;
    }
    constexpr DWORD kEach = 70;         // ms
    cTextureManager* textures = cTextureManager::instance();
    const uint32_t handle = at<uint32_t>(view, kPictures + 4 * (GetTickCount() / kEach % kPictureCount));
    cTexture* texture = textures && handle ? textures->get(handle) : nullptr;
    if (!texture || !texture->surface)
    {
        return;
    }
    const auto* tiles = static_cast<const WaterTile*>(list);
    for (uint32_t i = 0; i < count; ++i)
    {
        // The corners on the screen: left, top, bottom, right; how deep the ground lies there (a tile's heights go left, top, right, bottom).
        constexpr size_t kCorners = 0x18, kCorner = 0x20, kHeights = 0x10, kType = 0x1F;
        constexpr size_t kHeightOf[4] = {0, 1, 3, 2};
        const WaterTile& tile = tiles[i];
        if (!tile.record || (tile.record[kType] & 0xF0) != 0x90)
        {
            continue;                   // not on lava
        }
        // Two by two tiles for a picture.
        const float u = 0.5f * static_cast<float>(tile.column & 1), v = 0.5f * static_cast<float>(tile.row & 1);
        const float across[4] = {u, u, u + 0.5f, u + 0.5f}, along[4] = {v + 0.5f, v, v + 0.5f, v};
        const uint32_t light = RainSnow::lightAt(static_cast<int>(at<float>(&tile, kCorners)), static_cast<int>(at<float>(&tile, kCorners + 4)));
        QuadBatch::Vertex corners[4];
        for (size_t c = 0; c < 4; ++c)
        {
            constexpr float kStrong = 0.34f, kDeep = 8.0f;
            const float share = kStrong * std::clamp(-kDeep * static_cast<float>(static_cast<int8_t>(tile.record[kHeights + kHeightOf[c]])), 0.0f, 255.0f) / 255.0f;
            const auto part = [&](int shift) { return static_cast<uint32_t>(static_cast<float>(light >> shift & 0xFF) * share) << shift; };
            corners[c] = {at<float>(&tile, kCorners + c * kCorner), at<float>(&tile, kCorners + c * kCorner + 4), 0, 1, 0xFF000000 | part(16) | part(8) | part(0),
                across[c], along[c]};
        }
        g_batch.add(corners[0], corners[1], corners[2], corners[3]);
    }
    g_batch.draw(device, texture->surface, true);
}

void WaterBed::install()
{
    if (Sig::resolve(kSigs) != 0)
    {
        LOG("Water bed: its code is not there, left as it is");
        return;
    }
    const bool items = Patch::verify(g_underCall, {0xE8}) && Patch::redirectCall(g_underCall, reinterpret_cast<const void*>(&underWater));
    g_ready = true;
    const bool smooth = Sig::resolve(kPictureSigs) == 0 && Patch::verify(g_appendCall, {0xE8}) && Patch::verify(g_flushCall, {0xE8}) &&
        Patch::redirectCall(g_flushCall, reinterpret_cast<const void*>(&flush)) && Patch::redirectCall(g_appendCall, reinterpret_cast<const void*>(&append));
    LOG("Water bed: items show {}, its light moves on, the surface without steps {}", items ? "on" : "off", smooth ? "on" : "off");
}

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

#include <algorithm>
#include <cstdint>
#include <cstring>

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
    LOG("Water bed: items show {}, its light moves on", items ? "on" : "off");
}

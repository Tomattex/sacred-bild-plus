#include "game/rain_snow.h"

#include "game/night_light.h"
#include "game/resolution.h"
#include "dice.h"
#include "log.h"
#include "patch.h"
#include "sacred/address.h"
#include "sacred/engine.h"
#include "sacred/object.h"
#include "sacred/render.h"
#include "sacred/world.h"
#include "sig.h"

#include <windows.h>
#include <ddraw.h>
#include <d3d.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <iterator>
#include <vector>

namespace
{
    using namespace Sacred;

    // The weather (the renderer, ENG 00417E70). Its counts move toward the wanted ones; a wanted 0 ends in the flag's end.
    constexpr size_t kFlags = 0x10, kDrops = 0x1C, kDropsWanted = 0x20, kWindSide = 0x68, kWindForce = 0x74, kFogWanted = 0x178,
        kStormTimer = 0x428, kFlashFrames = 0x430, kFlakes = 0x9154, kFlakesWanted = 0x9158, kInDungeon = 0x9E0C;
    constexpr uint32_t kRain = 1, kFog = 2, kStorm = 4, kSnow = 0x10, kLit = 0x20, kFlash = 0x100;

    // Its update (ENG 0041A4F0, thiscall (seconds)), not while the game is paused.
    Thiscall<void(uint8_t* weather, float seconds)> g_update{};
    decltype(g_update)::Ptr g_origUpdate = nullptr;
    // The light at a point of the screen (ENG 0041B510, thiscall (x, y, 0)) -> RGB.
    Thiscall<uint32_t(uint8_t* weather, int x, int y, const uint32_t* color)> g_light{};
    // The static at a tile that all of its building hangs on (ENG 006354D0, thiscall on the map (the tile, 0)), 0 for none.
    struct TilePlace
    {
        uint32_t sector;
        int32_t x, y;
        uint32_t floor;
    };
    Thiscall<uint32_t(cMapData* map, TilePlace* tile, uint32_t state)> g_building{};
    // As the view comes to another sector (ENG 006252F1), an event ends all weather: edi is the sector's record there. Its byte +4 says
    // which of the four entries from +5 on (28 bytes each, a word for the kind: 0 rain, 1 fog, 2 snow) count.
    uintptr_t g_endCall = 0, g_event = 0;
    constexpr const char* kEnd = "E8 ?? ?? ?? ?? C7 84 24 58 02 00 00 FF FF FF FF 33 ED 8D 77 18 89 6C 24 20";
    const Sig::Entry kSigs[] = {
        // By its call (rain_sound.cpp hooks its start).
        {"rainSnowUpdate", "55 E8 ?? ?? ?? ?? 55 E8 ?? ?? ?? ?? 8B C8 E8 ?? ?? ?? ?? 53 8B CE E8", 15, Sig::Take::Rel32, &g_update},
        {"lightAtPoint", "83 EC 10 53 55 8B E9 56 57 8A 85 0C 9E 00 00 84 C0 0F 84 ?? ?? ?? ?? A0 ?? ?? ?? ?? B3 01 84 C3 75 21", 0, Sig::Take::Match,
            &g_light},
        {"buildingOfTile", "83 EC 10 53 55 56 8B 74 24 20 57 8B C6 8B F9 8B 08 89 4C 24 10 8B 50 04 89 54 24 14 8B 48 08 89 4C 24 18 8B 50 0C 66 8B 06 66 85 C0 "
                            "89 54 24 1C 75 10 8B 46 04 85 C0 7D 1B 8B 46 08", 0, Sig::Take::Match, &g_building},
        {"weatherEndCall", kEnd, 0, Sig::Take::Match, &g_endCall},
        {"weatherEvent", kEnd, 1, Sig::Take::Rel32, &g_event},
    };
    bool g_ready = false;

    template <class T>
    T at(const uint8_t* object, size_t offset)
    {
        T value;
        std::memcpy(&value, object + offset, sizeof(value));
        return value;
    }
    template <class T>
    void put(uint8_t* object, size_t offset, T value)
    {
        std::memcpy(object + offset, &value, sizeof(value));
    }

    float chance() { return static_cast<float>(Dice::roll(10000)) / 10000.0f; }
    float between(float least, float most) { return least + (most - least) * chance(); }
    // What is left of `value` in 0 up to `size`.
    float wrapped(float value, float size) { return value - size * std::floor(value / size); }

    // --- The time and the storms. ---

    float g_seconds = 0.0f;             // since the last drawing
    float g_flash = -1.0f;              // since the lightning, -1: none
    uint32_t g_wantedBefore = 0, g_ours = 0;
    constexpr float kFlashSeconds = 0.7f;

    void __fastcall update(uint8_t* weather, void*, float seconds)
    {
        g_origUpdate(weather, nullptr, seconds);
        g_seconds += seconds;
        const uint32_t wanted = at<uint32_t>(weather, kDropsWanted), flags = at<uint32_t>(weather, kFlags);
        // A rain begins: 30 drops for each of its entry's 20 to 40. The storm's first lightning after 4 to 14 seconds, then as the game has it.
        constexpr uint32_t kLeast = 600;
        constexpr float kShare = 0.4f;
        if (g_wantedBefore == 0 && wanted >= kLeast && !(flags & kStorm) && chance() < kShare)
        {
            put(weather, kFlags, flags | kStorm);
            put(weather, kStormTimer, between(4.0f, 14.0f));
        }
        else if (wanted == 0 && (flags & kStorm))
        {
            put(weather, kFlags, flags & ~kStorm);
        }
        g_wantedBefore = wanted;
    }

    // --- The next sector's weather. ---

    void __fastcall ended(uint8_t* weather, const uint8_t* record, void* event)
    {
        constexpr size_t kCounts = 4, kEntries = 5, kEntrySize = 28, kMost = 4;
        const uint32_t drops = at<uint32_t>(weather, kDropsWanted), fog = at<uint32_t>(weather, kFogWanted), flakes = at<uint32_t>(weather, kFlakesWanted);
        reinterpret_cast<void(__fastcall*)(uint8_t*, void*, void*)>(g_event)(weather, nullptr, event);
        for (size_t i = 0; record && i < kMost; ++i)
        {
            if (!(record[kCounts] & (1u << i)))
            {
                continue;
            }
            switch (at<uint16_t>(record, kEntries + i * kEntrySize))
            {
            case 0: put(weather, kDropsWanted, drops); break;
            case 1: put(weather, kFogWanted, fog); break;
            case 2: put(weather, kFlakesWanted, flakes); break;
            default: break;
            }
        }
    }

    __declspec(naked) void endedStub()
    {
        __asm
        {
            mov edx, edi
            jmp ended
        }
    }

    // --- Where it stays dry: the house that the hero is in. ---

    struct Dry
    {
        static constexpr int kReach = 40;           // tiles around the hero
        static constexpr int kSide = 2 * kReach + 1;
        static constexpr float kTileSize = 53.66563f;
        std::array<bool, kSide * kSide> tiles{};
        uint32_t building = 0;
        int left = 0, top = 0;                      // of the tiles
        // From the screen to tiles: here = origin + x * alongX + y * alongY.
        float originX = 0, originY = 0, xAlongX = 0, yAlongX = 0, xAlongY = 0, yAlongY = 0;
        float wall = 0;                             // how far a room's walls reach up, in pixels

        void refresh(float zoom)
        {
            cEngine* engine = cEngine::instance();
            cWorldView* view = engine ? engine->worldView() : nullptr;
            cObjectManager* objects = cObjectManager::instance();
            const cCreature* hero = objects ? objects->hero() : nullptr;
            constexpr size_t kFloor = 0x24;
            const bool inside = view && view->mapData && hero && reinterpret_cast<const uint8_t*>(hero)[kFloor] != 0;
            uint32_t now = 0;
            int x = 0, y = 0;
            if (inside)
            {
                x = static_cast<int>(hero->x / kTileSize);
                y = static_cast<int>(hero->y / kTileSize);
                TilePlace tile{0, x, y, 0};
                now = g_building(view->mapData, &tile, 0);
            }
            if (now != building)
            {
                building = now;
                left = x - kReach;
                top = y - kReach;
                tiles.fill(false);
                for (int i = 0; now && i < kSide * kSide; ++i)
                {
                    TilePlace tile{0, left + i % kSide, top + i / kSide, 0};
                    tiles[i] = g_building(view->mapData, &tile, 0) == now;
                }
            }
            if (!building)
            {
                return;
            }
            constexpr int kFar = 1000;
            WorldPoint origin{}, right{}, below{};
            view->screenToWorld(0, 0, origin);
            view->screenToWorld(kFar, 0, right);
            view->screenToWorld(0, kFar, below);
            const auto per = [](int32_t a, int32_t b) { return static_cast<float>(a - b) / (kFar * kTileSize); };
            originX = origin.x / kTileSize;
            originY = origin.y / kTileSize;
            xAlongX = per(right.x, origin.x);
            yAlongX = per(right.y, origin.y);
            xAlongY = per(below.x, origin.x);
            yAlongY = per(below.y, origin.y);
            constexpr float kWall = 150.0f;
            wall = kWall / std::max(zoom, 0.1f);
        }
        bool tileAt(float x, float y) const
        {
            const int column = static_cast<int>(std::floor(originX + x * xAlongX + y * xAlongY)) - left, row = static_cast<int>(std::floor(originY + x * yAlongX + y * yAlongY)) - top;
            return column >= 0 && column < kSide && row >= 0 && row < kSide && tiles[static_cast<size_t>(row) * kSide + column];
        }
        // On the screen: its floor, or a wall that stands on it.
        bool covers(float x, float y) const
        {
            return building && (tileAt(x, y) || tileAt(x, y + wall / 2) || tileAt(x, y + wall));
        }
    } g_dry;

    // --- The light, asked for every few pixels. ---

    struct Light
    {
        static constexpr int kStep = 48;
        std::vector<uint32_t> colors;
        int columns = 0, rows = 0;

        void refresh(uint8_t* weather, int width, int height)
        {
            columns = width / kStep + 2;
            rows = height / kStep + 2;
            // By day it is white everywhere.
            const bool lit = at<uint32_t>(weather, kFlags) & kLit;
            colors.assign(static_cast<size_t>(columns) * rows, 0xFFFFFF);
            for (int i = 0; lit && i < columns * rows; ++i)
            {
                colors[i] = g_light(weather, i % columns * kStep, i / columns * kStep, nullptr) & 0xFFFFFF;
            }
        }
        uint32_t operator()(float x, float y) const
        {
            const int column = std::clamp(static_cast<int>(x / kStep + 0.5f), 0, columns - 1), row = std::clamp(static_cast<int>(y / kStep + 0.5f), 0, rows - 1);
            return colors[static_cast<size_t>(row) * columns + column];
        }
    } g_lightAt;

    // --- Drawing. ---

    struct Vertex
    {
        float x, y, z, rhw;
        uint32_t color;
        float u, v;
    };
    struct Batch
    {
        std::vector<Vertex> vertices;

        void quad(float ax, float ay, float bx, float by, float half, uint32_t above, uint32_t below)
        {
            const Vertex a{ax - half, ay, 0, 1, above, 0, 0}, b{ax + half, ay, 0, 1, above, 0, 0}, c{bx - half, by, 0, 1, below, 0, 0}, d{bx + half, by, 0, 1, below, 0, 0};
            vertices.insert(vertices.end(), {a, b, c, b, d, c});
        }
        // A picture around a point; `turned`: a quarter turn.
        void picture(float x, float y, float wide, float high, uint32_t color, bool turned)
        {
            const Vertex a{x - wide, y - high, 0, 1, color, 0, 0}, b{x + wide, y - high, 0, 1, color, turned ? 0.0f : 1.0f, turned ? 1.0f : 0.0f},
                c{x - wide, y + high, 0, 1, color, turned ? 1.0f : 0.0f, turned ? 0.0f : 1.0f}, d{x + wide, y + high, 0, 1, color, 1, 1};
            vertices.insert(vertices.end(), {a, b, c, b, d, c});
        }
        // `glow`: added to what is there, as the game's flakes are.
        void draw(IDirect3DDevice7* device, IDirectDrawSurface7* surface, bool glow)
        {
            if (vertices.empty())
            {
                return;
            }
            const D3DRENDERSTATETYPE states[] = {D3DRENDERSTATE_ALPHABLENDENABLE, D3DRENDERSTATE_SRCBLEND, D3DRENDERSTATE_DESTBLEND, D3DRENDERSTATE_ALPHATESTENABLE,
                D3DRENDERSTATE_ZENABLE, D3DRENDERSTATE_CULLMODE, D3DRENDERSTATE_SHADEMODE, D3DRENDERSTATE_FOGENABLE, D3DRENDERSTATE_SPECULARENABLE};
            const DWORD values[] = {TRUE, static_cast<DWORD>(glow ? D3DBLEND_ONE : D3DBLEND_SRCALPHA), static_cast<DWORD>(glow ? D3DBLEND_ONE : D3DBLEND_INVSRCALPHA), FALSE, FALSE, D3DCULL_NONE, D3DSHADE_GOURAUD,
                FALSE, FALSE};
            const D3DTEXTURESTAGESTATETYPE stages[] = {D3DTSS_COLOROP, D3DTSS_COLORARG1, D3DTSS_COLORARG2, D3DTSS_ALPHAOP, D3DTSS_ALPHAARG1, D3DTSS_ALPHAARG2, D3DTSS_MINFILTER,
                D3DTSS_MAGFILTER};
            const DWORD op = surface ? D3DTOP_MODULATE : D3DTOP_SELECTARG2;
            const DWORD stageValues[] = {op, D3DTA_TEXTURE, D3DTA_DIFFUSE, op, D3DTA_TEXTURE, D3DTA_DIFFUSE, D3DTFN_LINEAR, D3DTFG_LINEAR};
            DWORD saved[std::size(states)], stageSaved[std::size(stages)], second = 0;
            IDirectDrawSurface7* texture = nullptr;
            device->GetTexture(0, &texture);
            for (size_t i = 0; i < std::size(states); ++i)
            {
                device->GetRenderState(states[i], &saved[i]);
                device->SetRenderState(states[i], values[i]);
            }
            for (size_t i = 0; i < std::size(stages); ++i)
            {
                device->GetTextureStageState(0, stages[i], &stageSaved[i]);
                device->SetTextureStageState(0, stages[i], stageValues[i]);
            }
            device->GetTextureStageState(1, D3DTSS_COLOROP, &second);
            device->SetTextureStageState(1, D3DTSS_COLOROP, D3DTOP_DISABLE);
            device->SetTexture(0, surface);
            constexpr size_t kAtOnce = 6000;
            for (size_t i = 0; i < vertices.size(); i += kAtOnce)
            {
                device->DrawPrimitive(D3DPT_TRIANGLELIST, D3DFVF_XYZRHW | D3DFVF_DIFFUSE | D3DFVF_TEX1, &vertices[i], static_cast<DWORD>(std::min(kAtOnce, vertices.size() - i)), 0);
            }
            device->SetTexture(0, texture);
            if (texture)
            {
                texture->Release();
            }
            device->SetTextureStageState(1, D3DTSS_COLOROP, second);
            for (size_t i = 0; i < std::size(stages); ++i)
            {
                device->SetTextureStageState(0, stages[i], stageSaved[i]);
            }
            for (size_t i = 0; i < std::size(states); ++i)
            {
                device->SetRenderState(states[i], saved[i]);
            }
            vertices.clear();
        }
    } g_batch;

    IDirectDrawSurface7* surfaceOf(const char* name)
    {
        const uint32_t handle = Addr::g_pTextureNames && *Addr::g_pTextureNames && Addr::cTextureNames_find ? Addr::cTextureNames_find(*Addr::g_pTextureNames, name) : 0;
        cTextureManager* textures = handle ? cTextureManager::instance() : nullptr;
        cTexture* texture = textures ? textures->get(handle) : nullptr;
        return texture ? texture->surface : nullptr;
    }

    // What the drawing of this frame needs: the screen, the view's place in pixels, the size of things (1 on 768 lines).
    struct Frame
    {
        float width, height, left, top, zoom, scale, seconds, slant;
        // As many as the game has on its 1024x768 screen, on this one and in this size.
        size_t many(uint32_t count) const { return static_cast<size_t>(static_cast<float>(count) * width * height / (1024.0f * 768.0f) / scale); }
    };

    // --- The rain. ---

    struct Drop
    {
        float x, y, land, length;       // where it is and where it lands, in pixels of the world as the view shows it
    };
    struct Splash
    {
        float x, y, age;
    };
    std::vector<Drop> g_drops;
    std::vector<Splash> g_splashes;
    constexpr float kHighest = 420.0f, kSplashSeconds = 0.16f;

    Drop newDrop(const Frame& f, bool underway)
    {
        Drop drop{};
        const float fall = between(140.0f, kHighest) * f.scale;
        drop.length = between(9.0f, 21.0f) * f.scale;
        drop.x = f.left + between(0.0f, f.width);
        drop.land = f.top + between(0.0f, f.height + kHighest * f.scale);
        drop.y = drop.land - (underway ? fall * chance() : fall);
        return drop;
    }

    void rain(const Frame& f, uint32_t count)
    {
        // As many over and under the screen's edges as fall there.
        const size_t wanted = std::min<size_t>(static_cast<size_t>(static_cast<float>(f.many(count)) * (f.height + kHighest * f.scale) / f.height), 20000);
        while (g_drops.size() < wanted)
        {
            g_drops.push_back(newDrop(f, true));
        }
        g_drops.resize(wanted);
        const float half = std::max(0.5f, 0.55f * f.scale);
        for (Drop& drop : g_drops)
        {
            const float step = (520.0f * f.scale + 32.0f * drop.length) * f.seconds;
            drop.y += step;
            drop.x += step * f.slant;
            const float y = drop.y - f.top;
            if (drop.y >= drop.land)
            {
                const float ground = drop.land - f.top;
                if (ground > 0.0f && ground < f.height)
                {
                    g_splashes.push_back({drop.x, drop.land, 0.0f});
                }
                drop = newDrop(f, false);
                continue;
            }
            // The view has moved on: it falls elsewhere.
            const float reach = kHighest * f.scale;
            if (y > f.height + drop.length || y < -2.0f * reach)
            {
                drop = newDrop(f, y < 0.0f || y > f.height + reach);
                continue;
            }
            const float x = wrapped(drop.x - f.left, f.width);
            if (y < 0.0f || g_dry.covers(x, y) || g_dry.covers(x, drop.land - f.top))
            {
                continue;
            }
            const uint32_t light = g_lightAt(x, y);
            g_batch.quad(x - drop.length * f.slant, y - drop.length, x, y, half, 0x18000000 | light, 0xB0000000 | light);
        }
        for (size_t i = 0; i < g_splashes.size();)
        {
            Splash& splash = g_splashes[i];
            splash.age += f.seconds;
            if (splash.age >= kSplashSeconds)
            {
                splash = g_splashes.back();
                g_splashes.pop_back();
                continue;
            }
            const float part = splash.age / kSplashSeconds, x = wrapped(splash.x - f.left, f.width), y = splash.y - f.top;
            const float aside = (1.0f + 3.0f * part) * f.scale, up = 4.0f * part * (1.0f - part) * 3.0f * f.scale;
            if (y > 0.0f && y < f.height && !g_dry.covers(x, y))
            {
                const uint32_t color = static_cast<uint32_t>(150.0f * (1.0f - part)) << 24 | g_lightAt(x, y);
                g_batch.quad(x - aside, y - up - f.scale, x - aside, y - up, half, color, color);
                g_batch.quad(x + aside, y - up - f.scale, x + aside, y - up, half, color, color);
            }
            ++i;
        }
    }

    // --- Rings on the water. ---

    struct Ring
    {
        float x, y, age, size;
    };
    std::vector<Ring> g_rings;
    float g_ringsDue = 0.0f;
    constexpr float kRingSeconds = 0.45f;
    constexpr size_t kRingPictures = 5;

    // The water that shows now (its tiles' corners on the screen), its light and what fell since the last frame.
    void ringsOn(const Frame& f, const WaterTile* tiles, uint32_t count, uint32_t drops)
    {
        for (size_t i = 0; i < g_rings.size();)
        {
            g_rings[i].age += f.seconds;
            if (g_rings[i].age < kRingSeconds)
            {
                ++i;
                continue;
            }
            g_rings[i] = g_rings.back();
            g_rings.pop_back();
        }
        constexpr float kEach = 1.0f / 280.0f;      // rings a second on a tile for each of the game's drops
        constexpr size_t kMost = 1200;
        g_ringsDue += static_cast<float>(count) * static_cast<float>(drops) * kEach * f.seconds;
        for (; g_ringsDue >= 1.0f; g_ringsDue -= 1.0f)
        {
            const auto* tile = reinterpret_cast<const uint8_t*>(&tiles[Dice::roll(static_cast<int>(count))]);
            constexpr size_t kType = 0x1F, kCorners = 0x18, kCorner = 0x20;
            const uint8_t* record = at<const uint8_t*>(tile, 0);
            // Not on lava.
            if (g_rings.size() >= kMost || !record || (record[kType] & 0xF0) != 0x90)
            {
                continue;
            }
            float x = 0.0f, y = 0.0f, shares = 0.0f;
            for (size_t i = 0; i < 4; ++i)
            {
                const float share = 0.1f + chance();
                x += share * at<float>(tile, kCorners + i * kCorner);
                y += share * at<float>(tile, kCorners + i * kCorner + 4);
                shares += share;
            }
            g_rings.push_back({f.left + x / shares, f.top + y / shares, 0.0f, between(0.75f, 1.25f)});
        }
        g_ringsDue = std::min(g_ringsDue, 1.0f);
    }

    void drawRings(const Frame& f, uint8_t* weather, IDirect3DDevice7* device)
    {
        constexpr const char* kPictures[kRingPictures] = {"FOOTSTEPWATERB_01.TGA", "FOOTSTEPWATERB_02.TGA", "FOOTSTEPWATERB_03.TGA", "FOOTSTEPWATERB_04.TGA",
            "FOOTSTEPWATERB_05.TGA"};
        const bool lit = at<uint32_t>(weather, kFlags) & kLit;
        for (size_t picture = 0; picture < kRingPictures; ++picture)
        {
            for (const Ring& ring : g_rings)
            {
                const float part = ring.age / kRingSeconds, x = ring.x - f.left, y = ring.y - f.top;
                if (std::min(static_cast<size_t>(part * kRingPictures), kRingPictures - 1) != picture || x < 0.0f || y < 0.0f || x > f.width || y > f.height)
                {
                    continue;
                }
                // The pictures are rings seen from above, taller than wide.
                constexpr float kWide = 25.0f, kFlat = 0.62f, kStrong = 255.0f;
                const float half = kWide * ring.size * f.scale / f.zoom;
                const uint32_t light = lit ? g_light(weather, static_cast<int>(x), static_cast<int>(y), nullptr) & 0xFFFFFF : 0xFFFFFF;
                g_batch.picture(x, y, half, half * kFlat, static_cast<uint32_t>(kStrong * std::min(1.0f, 1.6f * (1.0f - part))) << 24 | light, true);
            }
            g_batch.draw(device, surfaceOf(kPictures[picture]), false);
        }
    }

    // --- The snow. ---

    struct Flake
    {
        float x, y, size;
    };
    std::vector<Flake> g_flakes;

    void snow(const Frame& f, IDirect3DDevice7* device, uint32_t count)
    {
        const size_t wanted = std::min<size_t>(f.many(count), 20000);
        while (g_flakes.size() < wanted)
        {
            g_flakes.push_back({between(0.0f, f.width), between(0.0f, f.height), between(2.0f, 10.0f)});
        }
        g_flakes.resize(wanted);
        // As the game moves them: down by ten times their size a second, swaying by half of it, and with the wind.
        const float wind = f.slant * 60.0f * f.scale * f.seconds;
        for (Flake& flake : g_flakes)
        {
            flake.y += flake.size * 10.0f * f.scale * f.seconds;
            flake.x += std::cos(flake.y * 0.1f / f.scale) * flake.size * 5.0f * f.scale * f.seconds + wind;
            const float x = wrapped(flake.x - f.left, f.width), y = wrapped(flake.y - f.top, f.height);
            // Its place in the world stays small as the view goes far.
            flake.x = f.left + x;
            flake.y = f.top + y;
            if (g_dry.covers(x, y))
            {
                continue;
            }
            const float half = flake.size * f.scale / f.zoom;
            g_batch.picture(x, y, half, half, 0xFF000000 | g_lightAt(x, y), false);
        }
        g_batch.draw(device, surfaceOf("PARTICLE_SPARK03.TGA"), true);
    }

    // --- The lightning: twice, the second time weaker. ---

    void flash(const Frame& f, IDirect3DDevice7* device)
    {
        g_flash += f.seconds;
        if (g_flash >= kFlashSeconds)
        {
            g_flash = -1.0f;
            return;
        }
        const auto pulse = [](float since, float seconds) { return since < 0.0f ? 0.0f : std::max(0.0f, 1.0f - since / seconds); };
        const float light = std::max(0.42f * pulse(g_flash, 0.22f), 0.28f * pulse(g_flash - 0.24f, kFlashSeconds - 0.24f));
        const uint32_t color = static_cast<uint32_t>(255.0f * light) << 24 | 0xDCE6FF;
        g_batch.quad(f.width / 2, 0.0f, f.width / 2, f.height, f.width / 2, color, color);
        g_batch.draw(device, nullptr, false);
    }
}

namespace
{
    // This frame's: the view's place (its own units), its zoom. What the view has moved, not its place over the zoom: that one runs away as
    // the zoom changes.
    Frame frameOf(const uint8_t* weather, int x, int y, float zoom, float seconds)
    {
        Frame f{};
        f.width = static_cast<float>(Resolution::width());
        f.height = static_cast<float>(Resolution::height());
        f.zoom = std::max(zoom, 0.1f);
        static int s_x = x, s_y = y;
        static float s_left = 0.0f, s_top = 0.0f;
        if (constexpr int kJump = 4000; std::abs(x - s_x) < kJump && std::abs(y - s_y) < kJump)
        {
            s_left += static_cast<float>(x - s_x) / f.zoom;
            s_top += static_cast<float>(y - s_y) / f.zoom;
        }
        s_x = x;
        s_y = y;
        f.left = s_left;
        f.top = s_top;
        f.scale = std::max(1.0f, f.height / 768.0f);
        f.seconds = seconds;
        constexpr float kMostSlant = 0.6f;
        f.slant = std::clamp(at<float>(weather, kWindSide) * at<float>(weather, kWindForce), -kMostSlant, kMostSlant);
        return f;
    }

    float sinceLast() { return std::min(g_seconds, 0.1f); }
    bool lowestDetail() { return Addr::g_gameSettings.address && (*Addr::g_gameSettings)[0] == 0; }
}

void RainSnow::water(cWorldView* view, IDirect3DDevice7* device, const void* tiles, uint32_t count)
{
    NightLight::objects();
    auto* weather = reinterpret_cast<uint8_t*>(WorldState::instance());
    if (!g_ready || !weather || !device || lowestDetail())
    {
        return;
    }
    const bool raining = !weather[kInDungeon] && (at<uint32_t>(weather, kFlags) & kRain) && count;
    if (!raining && g_rings.empty())
    {
        return;
    }
    constexpr size_t kPlace = 0x14;
    const auto* bytes = reinterpret_cast<const uint8_t*>(view);
    const Frame f = frameOf(weather, at<int32_t>(bytes, kPlace), at<int32_t>(bytes, kPlace + 4), view->zoom, sinceLast());
    ringsOn(f, static_cast<const WaterTile*>(tiles), count, raining ? at<uint32_t>(weather, kDrops) : 0);
    drawRings(f, weather, device);
}

void RainSnow::before(uint8_t* weather, IDirect3DDevice7*)
{
    if (!g_ready)
    {
        return;
    }
    const uint32_t flags = at<uint32_t>(weather, kFlags);
    if (flags & kFlash)
    {
        // The game would show it for 3 to 8 frames.
        g_flash = 0.0f;
        put(weather, kFlashFrames, 0);
    }
    // Its fog and its shaking stay the game's.
    g_ours = flags & (kRain | kSnow);
    put(weather, kFlags, flags & ~(kRain | kSnow | kFlash));
}

void RainSnow::after(uint8_t* weather, IDirect3DDevice7* device, int x, int y, float zoom)
{
    if (!g_ready)
    {
        return;
    }
    put(weather, kFlags, at<uint32_t>(weather, kFlags) | g_ours);
    const Frame f = frameOf(weather, x, y, zoom, sinceLast());
    g_seconds = 0.0f;
    // As the game's drawing: nothing in a dungeon, nothing at the detail level 0.
    if (weather[kInDungeon] || lowestDetail())
    {
        g_flash = -1.0f;
        return;
    }
    if (const uint32_t drops = at<uint32_t>(weather, kDrops), flakes = at<uint32_t>(weather, kFlakes); g_ours && (drops || flakes))
    {
        g_dry.refresh(f.zoom);
        g_lightAt.refresh(weather, Resolution::width(), Resolution::height());
        if (g_ours & kRain)
        {
            rain(f, drops);
            g_batch.draw(device, nullptr, false);
        }
        if (g_ours & kSnow)
        {
            snow(f, device, flakes);
        }
    }
    if (g_flash >= 0.0f)
    {
        flash(f, device);
    }
}

void RainSnow::install()
{
    if (Sig::resolve(kSigs) != 0 || !Addr::weatherRender || !Patch::verify(g_endCall, {0xE8}))
    {
        LOG("Rain and snow: the weather's code is not there, the game draws its own");
        return;
    }
    Patch::begin();
    Patch::hook(g_origUpdate, g_update, &update, "weather update (rain and snow)");
    g_ready = Patch::commit();
    const bool goesOn = Patch::redirectCall(g_endCall, reinterpret_cast<const void*>(&endedStub));
    LOG("Rain and snow: SacredBild's {}, the weather goes on in the next sector {}", g_ready ? "on" : "off", goesOn ? "on" : "off");
}

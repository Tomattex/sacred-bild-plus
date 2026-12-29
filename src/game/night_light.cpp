#include "game/night_light.h"

#include "log.h"
#include "patch.h"
#include "sacred/address.h"
#include "sacred/world.h"
#include "sig.h"

#include <windows.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace
{
    using namespace Sacred;

    // The weather's object (ENG 00417E70) keeps how far the night has come (0 day, 255 night; between them at dusk and at dawn) and,
    // for each strength of the lamps' light at a point (32 none, 255 the most), the night's red, green and blue and a dungeon's. A point
    // gets the night's plus 255 less the night, the same for the three colors (ENG 0041B510).
    constexpr size_t kFlags = 0x10, kInDungeon = 0x9E0C, kNight = 0x12E54, kLevels = 256;
    constexpr uint32_t kLit = 0x20;
    struct Table
    {
        size_t offset;
        int shift;
        bool dungeon;
    };
    constexpr Table kTables[] = {{0xFE18, 16, false}, {0x10218, 8, false}, {0x10618, 0, false}, {0x10A18, 16, true}, {0x10E18, 8, true}, {0x11218, 0, true}};
    // The game's hour (ENG 00417560: +20h).
    constexpr size_t kHour = 0x20;
    Cdecl<const uint8_t*()> g_clock{};

    // A light of the scenery (ENG 0041B170, thiscall (its place in the view's units, its radius)).
    Thiscall<void(uint8_t* weather, int x, int y, int radius)> g_addLight{};
    decltype(g_addLight)::Ptr g_origAddLight = nullptr;
    // The color of the scenery's shadows (ENG 0041B9E0), asked by their drawing (ENG 00631F3B); the characters' (ENG 004070F5:
    // `mov dword [esp+20h], 0FF000000h` between a test and its jump).
    uintptr_t g_shadowCall = 0, g_shadowColorOf = 0, g_characterShadow = 0, g_characterShadowNext = 0;
    uint32_t g_shadowColor = 0xFF000000;
    constexpr const char* kShadow = "E8 ?? ?? ?? ?? 8B C8 E8 ?? ?? ?? ?? 89 86 60 70 09 00 89 86 40 70 09 00";
    const Sig::Entry kSigs[] = {
        {"hourOfTheGame", "E8 ?? ?? ?? ?? 66 8B 48 22 83 C0 20 81 E1 FF FF 00 00 66 8B 00 25 FF FF 00 00 8D 04 40 8D 14 80 8D 04 91 8B CE", 1, Sig::Take::Rel32, &g_clock},
        {"addSceneryLight", "8B 54 24 0C 83 FA 0A 7E 77 F6 41 10 20 75 0A 8A 81 0C 9E 00 00 84 C0 74 67 8B 81 14 FE 00 00", 0, Sig::Take::Match, &g_addLight},
        {"sceneryShadowCall", kShadow, 7, Sig::Take::Match, &g_shadowCall},
        {"sceneryShadowColor", kShadow, 8, Sig::Take::Rel32, &g_shadowColorOf},
        {"characterShadowColor", "84 C0 C7 44 24 20 00 00 00 FF 74 47", 2, Sig::Take::Match, &g_characterShadow},
    };
    bool g_ready = false;

    template <class T>
    T at(const uint8_t* object, size_t offset)
    {
        T value;
        std::memcpy(&value, object + offset, sizeof(value));
        return value;
    }

    uint8_t* weather() { return reinterpret_cast<uint8_t*>(WorldState::instance()); }

    // --- The tables. ---

    std::array<std::array<uint32_t, kLevels>, std::size(kTables)> g_own{};      // the game's
    const uint8_t* g_of = nullptr;
    uint32_t g_done = ~0u;

    void tables(uint8_t* w, uint32_t night, bool dusk)
    {
        // At the middle of dusk or dawn the most: how much less of the day's green and blue there is.
        const float part = static_cast<float>(night) / 255.0f, most = 4.0f * part * (1.0f - part), day = 255.0f - static_cast<float>(night);
        const float less[3] = {0.0f, 0.16f * most * day, (dusk ? 0.42f : 0.10f) * most * day};
        constexpr float kWarm[3] = {0.12f, 0.0f, -0.20f};       // of red, green and blue in the strongest light
        constexpr float kNone = 32.0f;
        for (size_t t = 0; t < std::size(kTables); ++t)
        {
            const Table& table = kTables[t];
            const size_t color = t % 3;
            std::array<uint32_t, kLevels> made;
            for (size_t i = 0; i < kLevels; ++i)
            {
                const float light = std::clamp((static_cast<float>(i) - kNone) / (255.0f - kNone), 0.0f, 1.0f);
                float value = static_cast<float>(g_own[t][i] >> table.shift) * (1.0f + kWarm[color] * light);
                if (!table.dungeon)
                {
                    value -= less[color];
                }
                made[i] = static_cast<uint32_t>(std::clamp(value, 0.0f, 255.0f)) << table.shift;
            }
            std::memcpy(w + table.offset, made.data(), sizeof(made));
        }
    }

    // --- The flicker. ---

    void __fastcall addLight(uint8_t* w, void*, int x, int y, int radius)
    {
        static const float s_perCount = [] {
            LARGE_INTEGER f;
            QueryPerformanceFrequency(&f);
            return 1.0f / static_cast<float>(f.QuadPart);
        }();
        static LARGE_INTEGER s_start = [] {
            LARGE_INTEGER now;
            QueryPerformanceCounter(&now);
            return now;
        }();
        LARGE_INTEGER now;
        QueryPerformanceCounter(&now);
        const float t = static_cast<float>(now.QuadPart - s_start.QuadPart) * s_perCount;
        const float own = static_cast<float>((x * 13 + y * 29) & 1023) * 0.0245f;
        const float wave = 0.5f * std::sin(t * 6.1f + own) + 0.3f * std::sin(t * 10.7f + 2.3f * own) + 0.2f * std::sin(t * 17.3f + 3.1f * own);
        constexpr float kStrong = 0.05f;
        g_origAddLight(w, nullptr, x, y, static_cast<int>(std::lround(static_cast<float>(radius) * (1.0f + kStrong * wave))));
    }

    // --- The shadows. ---

    uint32_t __fastcall sceneryShadow(uint8_t* w)
    {
        constexpr uint32_t kDungeon = 0x96FFFFFF;
        return w[kInDungeon] ? kDungeon : reinterpret_cast<uint32_t(__fastcall*)(uint8_t*)>(g_shadowColorOf)(w);
    }

    __declspec(naked) void characterShadowStub()
    {
        // The flags of the test before stay.
        __asm
        {
            push eax
            mov eax, [g_shadowColor]
            mov [esp + 24h], eax
            pop eax
            jmp dword ptr [g_characterShadowNext]
        }
    }
}

void NightLight::frame()
{
    uint8_t* w = g_ready ? weather() : nullptr;
    if (!w)
    {
        return;
    }
    if (g_of != w)
    {
        g_of = w;
        g_done = ~0u;
        for (size_t t = 0; t < std::size(kTables); ++t)
        {
            std::memcpy(g_own[t].data(), w + kTables[t].offset, sizeof(g_own[t]));
        }
    }
    const uint8_t* clock = g_clock();
    const uint32_t night = std::min<uint32_t>(at<uint32_t>(w, kNight), 255);
    constexpr uint16_t kNoon = 12;
    const bool dusk = clock && at<uint16_t>(clock, kHour) >= kNoon;
    if (const uint32_t now = night | (dusk ? 0x100 : 0); now != g_done)
    {
        g_done = now;
        tables(w, night, dusk);
    }
}

void NightLight::objects()
{
    const uint8_t* w = g_ready ? weather() : nullptr;
    if (!w)
    {
        return;
    }
    const float night = at<uint32_t>(w, kFlags) & kLit ? static_cast<float>(std::min<uint32_t>(at<uint32_t>(w, kNight), 255)) / 255.0f : 0.0f;
    constexpr float kAtNight = 0.4f, kInside = 0.7f;
    const float strong = w[kInDungeon] ? kInside : 1.0f - (1.0f - kAtNight) * night;
    g_shadowColor = static_cast<uint32_t>(255.0f * strong) << 24;
}

void NightLight::install()
{
    if (Sig::resolve(kSigs) != 0 || !Patch::verify(g_shadowCall, {0xE8}))
    {
        LOG("Night light: the light's code is not there, left as it is");
        return;
    }
    Patch::begin();
    Patch::hook(g_origAddLight, g_addLight, &addLight, "light of the scenery");
    const bool flicker = Patch::commit();
    const bool scenery = Patch::redirectCall(g_shadowCall, reinterpret_cast<const void*>(&sceneryShadow));
    constexpr size_t kMove = 8;
    g_characterShadowNext = g_characterShadow + kMove;
    uint8_t jump[kMove] = {0xE9, 0, 0, 0, 0, 0x90, 0x90, 0x90};
    const int32_t way = static_cast<int32_t>(reinterpret_cast<uintptr_t>(&characterShadowStub) - (g_characterShadow + 5));
    std::memcpy(jump + 1, &way, sizeof(way));
    const bool characters = Patch::write(g_characterShadow, jump, sizeof(jump));
    g_ready = true;
    LOG("Night light: colors of dusk, dawn and lamps on, flicker {}, shadows in dungeons {}, characters' at night {}", flicker ? "on" : "off", scenery ? "on" : "off",
        characters ? "on" : "off");
}

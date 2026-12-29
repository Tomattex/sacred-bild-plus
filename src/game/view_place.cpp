#include "game/view_place.h"

#include "config/ui.h"
#include "game/resolution.h"
#include "log.h"
#include "patch.h"
#include "sig.h"

#include <algorithm>
#include <cstdint>
#include <cstring>

namespace
{
    // The hero's window (ENG 006B6690) moves the view as it opens, by (100, 40), and as it closes, by (0, -30); each is taken twice.
    uintptr_t g_open = 0, g_close = 0;
    // The view's way up and down at the rim (ENG 0062A5C0): half its width is at [esp+14h], half its height at [esp+18h].
    uintptr_t g_up = 0, g_upBack = 0, g_down = 0, g_downBack = 0;
    const Sig::Entry kSigs[] = {
        {"viewBackpackOpens", "89 5C 24 34 C7 44 24 38 64 00 00 00 C7 44 24 3C 28 00 00 00", 0, Sig::Take::Match, &g_open},
        {"viewBackpackCloses", "89 5C 24 38 C7 44 24 3C E2 FF FF FF", 8, Sig::Take::Match, &g_close},
        {"viewRimUp", "8B 6C 24 14 8B D1 81 E2 80 00 00 00 8D 7C 2F 19 74 15 F6 C1 10", 0, Sig::Take::Match, &g_up},
        {"viewRimDown", "8B 6C 24 14 8B FA 2B CD 83 E9 19 83 E7 40 74 15", 0, Sig::Take::Match, &g_down},
    };
    constexpr size_t kUpSize = 16, kDownSize = 14;

    __declspec(naked) void upStub()
    {
        __asm
        {
            mov ebp, [esp + 18h]
            lea edi, [edi + ebp + 19h]
            mov ebp, [esp + 14h]
            mov edx, ecx
            and edx, 80h
            jmp dword ptr [g_upBack]
        }
    }

    __declspec(naked) void downStub()
    {
        __asm
        {
            sub ecx, [esp + 18h]
            sub ecx, 19h
            mov ebp, [esp + 14h]
            mov edi, edx
            and edi, 40h
            jmp dword ptr [g_downBack]
        }
    }

    bool jumpTo(uintptr_t at, size_t size, const void* stub)
    {
        uint8_t code[kUpSize];
        std::memset(code, 0x90, sizeof(code));
        code[0] = 0xE9;
        const int32_t way = static_cast<int32_t>(reinterpret_cast<uintptr_t>(stub) - (at + 5));
        std::memcpy(code + 1, &way, sizeof(way));
        return Patch::write(at, code, size);
    }
}

void ViewPlace::install()
{
    if (Sig::resolve(kSigs) != 0)
    {
        LOG("View's place: its code is not there, left as it is");
        return;
    }
    const bool closes = Patch::value<int32_t>(g_close, 0);
    // The backpack and the hero's window take about 1024 units together; the hero needs some more between them.
    constexpr float kFree = 1500.0f;
    bool opens = false;
    if (Config::ui.anchor && Resolution::active())
    {
        const float scale = Config::ui.scale > 0.0f ? Config::ui.scale : static_cast<float>(Resolution::height()) / 768.0f;
        if (static_cast<float>(Resolution::width()) / std::max(scale, 0.1f) >= kFree)
        {
            constexpr size_t kAlong = 8, kDown = 16;
            opens = Patch::value<int32_t>(g_open + kAlong, 0) && Patch::value<int32_t>(g_open + kDown, 0);
        }
    }
    g_upBack = g_up + kUpSize;
    g_downBack = g_down + kDownSize;
    const bool rim = jumpTo(g_up, kUpSize, reinterpret_cast<const void*>(&upStub)) && jumpTo(g_down, kDownSize, reinterpret_cast<const void*>(&downStub));
    LOG("View's place: back in the middle {}, stays as the backpack opens {}, the world's rim {}", closes ? "on" : "off", opens ? "on" : "not here", rim ? "on" : "off");
}

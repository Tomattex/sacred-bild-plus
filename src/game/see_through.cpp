#include "game/see_through.h"

#include "log.h"
#include "patch.h"
#include "sacred/address.h"
#include "sig.h"

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace
{
    // A point that opens the trees about it (the view's +96B3Ch, 12 bytes: its place and how strongly) begins with 0 at +8 (ENG 00631654
    // and, for those in the water, 0062F9F7: `mov dword [esi+ecx*4+96B44h], 0`) and gets 0.8 only once a tree has been drawn.
    // A piece of code between the two (ENG 00630802).
    uintptr_t g_after = 0;
    // `mov al, [detail]; test al, al; jz` past the moving layer, in the world and in the interface.
    uintptr_t g_layer = 0, g_layerUi = 0;
    // A streak's steps in this frame (ENG 00787BA3): `fld seconds; fmul 200; call __ftol`, nothing done for 0.
    uintptr_t g_steps = 0, g_ftol = 0;
    const Sig::Entry kSigs[] = {
        {"treeCorners", "8B 5C 24 78 8B 54 24 10 8B 02 F6 C4 02 74 ?? A1", 4, Sig::Take::Match, &g_after},
        {"movingLayer", "8B 4E 10 51 8B 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? 84 C0 74 ?? A0 ?? ?? ?? ?? 84 C0 74 2E 8B 46 5C", 26, Sig::Take::Match, &g_layer},
        {"movingLayerUi", "A0 ?? ?? ?? ?? C7 44 24 0C 00 00 00 00 84 C0 74 72 8B BC 24 84 03 00 00", 15, Sig::Take::Match, &g_layerUi},
        {"streakSteps", "D9 84 24 A0 00 00 00 D8 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? 85 C0 89 44 24 28", 13, Sig::Take::Match, &g_steps},
        {"streakStepsFtol", "D9 84 24 A0 00 00 00 D8 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? 85 C0 89 44 24 28", 14, Sig::Take::Rel32, &g_ftol},
    };

    // The frame's steps, with what earlier frames left of one; all streaks see each frame's time, so one rest for each length of it.
    int32_t __cdecl steps(double wanted, const void* streak)
    {
        struct Rest
        {
            const void* streak;
            float left;
        };
        static Rest s_rests[64] = {};
        const size_t first = (reinterpret_cast<uintptr_t>(streak) >> 4) % std::size(s_rests);
        Rest& rest = s_rests[first];
        if (rest.streak != streak)
        {
            rest = {streak, 0.0f};
        }
        const double all = std::clamp(wanted, 0.0, 1000.0) + rest.left;
        const double whole = std::floor(all);
        rest.left = static_cast<float>(all - whole);
        return static_cast<int32_t>(whole);
    }

    __declspec(naked) void stepsStub()
    {
        // In __ftol's place: st(0) taken, the answer in eax; ebx is the streak.
        __asm
        {
            push ecx
            push edx
            push ebx
            sub esp, 8
            fstp qword ptr [esp]
            call steps
            add esp, 12
            pop edx
            pop ecx
            ret
        }
    }
}

void SeeThrough::install()
{
    Sig::resolve(kSigs);
    constexpr uint32_t kStrong = 0x3F4CCCCD;            // 0.8
    int points = 0;
    // Twice the same code, both near that one.
    constexpr uint8_t kPoint[] = {0xC7, 0x84, 0x8E, 0x44, 0x6B, 0x09, 0x00, 0x00, 0x00, 0x00, 0x00, 0x8B, 0x86, 0xEC, 0x6F, 0x09, 0x00, 0x83, 0xF8, 0x63};
    constexpr uintptr_t kNear = 0x3000, kValue = 7;
    for (uintptr_t at = g_after ? g_after - kNear : 1, end = g_after ? g_after + kNear : 0; at < end; ++at)
    {
        if (std::memcmp(reinterpret_cast<const void*>(at), kPoint, sizeof(kPoint)) == 0)
        {
            points += Patch::value<uint32_t>(at + kValue, kStrong) ? 1 : 0;
            at += sizeof(kPoint);
        }
    }
    constexpr uint8_t kStay[2] = {0x90, 0x90};
    const bool layer = g_layer && Patch::verify(g_layer, {0x74}) && Patch::write(g_layer, kStay, sizeof(kStay));
    const bool layerUi = g_layerUi && Patch::verify(g_layerUi, {0x74}) && Patch::write(g_layerUi, kStay, sizeof(kStay));
    const bool streaks = g_steps && g_ftol && Patch::verify(g_steps, {0xE8}) && Patch::redirectCall(g_steps, reinterpret_cast<const void*>(&stepsStub));
    LOG("See-through: trees at once {} of 2, moving layers at low detail {}{}, streaks at any frame rate {}", points, layer ? "on" : "off",
        layerUi ? "" : " (not in windows)", streaks ? "on" : "off");
}

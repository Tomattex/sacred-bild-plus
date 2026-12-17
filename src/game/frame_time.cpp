#include "game/frame_time.h"

#include "log.h"
#include "patch.h"
#include "sacred/address.h"
#include "sacred/engine.h"
#include "sig.h"

#include <array>
#include <cmath>
#include <cstdint>

namespace
{
    using Sacred::cFloatingText;

    // The look's reach (ENG 0053916A): `call pauseState; fld [eax+8] (the smoothed frame rate); fadd 45.0;
    // fmul 1500.0; fmul 1/60; call ftol; push eax; mov ecx, ebp; call look` (a network game pushes 1500 instead).
    constexpr float kReachAt60 = (60.0f + 45.0f) * 1500.0f / 60.0f;
    float g_reachCap = kReachAt60;
    uintptr_t g_reachFtol = 0;      // the call
    uintptr_t g_ftol = 0;

    // The statistics' frame update (ENG 00424A60): thiscall (seconds, in the fight stance), ret 8. It adds
    // trunc(counter + seconds * 1000) to the time counter (+0x5700) and, in the stance, to the survival time (+0x570C).
    Sacred::Thiscall<void(void* statistics, float seconds, uint32_t inFight)> g_statistics{};
    decltype(g_statistics)::Ptr g_origStatistics = nullptr;
    double g_msCarry = 0;

    // cFloatingText's frame update (ENG 0041E520): thiscall (seconds), ret 4: age += seconds; alpha (the color's top
    // byte) = trunc(alpha - seconds * fade); freed once that is negative. Replaced.
    Sacred::Thiscall<void(cFloatingText* text, float seconds)> g_floatingUpdate{};
    decltype(g_floatingUpdate)::Ptr g_origFloatingUpdate = nullptr;
    // The alpha's fraction per text (the engine's 32).
    struct Fade
    {
        const cFloatingText* text;
        float carry;
    };
    std::array<Fade, Sacred::cEngine::floatingTextCount> g_fades{};

    constexpr const char* kReach =
        "E8 ?? ?? ?? ?? D9 40 08 D8 05 ?? ?? ?? ?? D8 0D ?? ?? ?? ?? D8 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? 50 8B CD E8";
    const Sig::Entry kSigs[] = {
        {"lookReachFtolCall", kReach, 26, Sig::Take::Match, &g_reachFtol},
        {"ftol", kReach, 27, Sig::Take::Rel32, &g_ftol},
        {"statisticsFrame", "83 EC 08 D9 44 24 0C D8 0D ?? ?? ?? ?? 53 56 8B F1 33 DB 89 5C 24 0C 57 8B 86 00 57 00 00", 0,
            Sig::Take::Match, &g_statistics},
        {"cFloatingText_update", "83 EC 08 53 56 8B F1 66 8B 5E 08 F6 C3 01 74 52 D9 44 24 14 D8 46 2C 57 8B 7E 28", 0,
            Sig::Take::Match, &g_floatingUpdate},
    };

    // In place of the ftol: the reach (st0) held at the one at 60 frames a second.
    __declspec(naked) void lookReach()
    {
        __asm
        {
            fld dword ptr [g_reachCap]
            fcomi st(0), st(1)
            jb cap
            fstp st(0)
            jmp dword ptr [g_ftol]
        cap:
            fstp st(1)
            jmp dword ptr [g_ftol]
        }
    }

    // The whole milliseconds of this frame and the fraction left from the last, as seconds whose milliseconds the
    // game's truncation keeps whole.
    void __fastcall statisticsFrame(void* statistics, void* edx, float seconds, uint32_t inFight)
    {
        const double ms = static_cast<double>(seconds) * 1000.0 + g_msCarry;
        const double whole = std::floor(ms);
        g_msCarry = ms - whole;
        g_origStatistics(statistics, edx, static_cast<float>((whole + 0.5) / 1000.0), inFight);
    }

    float& carryOf(const cFloatingText* text)
    {
        for (Fade& fade : g_fades)
        {
            if (fade.text == text)
            {
                return fade.carry;
            }
        }
        for (Fade& fade : g_fades)
        {
            if (!fade.text)
            {
                fade = {text, 0};
                return fade.carry;
            }
        }
        // The texts of an engine made before (a new game): start over.
        g_fades = {};
        g_fades[0] = {text, 0};
        return g_fades[0].carry;
    }

    void __fastcall floatingUpdate(cFloatingText* text, void*, float seconds)
    {
        if (!(text->flags & cFloatingText::inUse))
        {
            return;
        }
        text->age += seconds;
        float& carry = carryOf(text);
        const float step = seconds * text->fade + carry;
        const int whole = step > 0 ? static_cast<int>(step) : 0;
        carry = step - static_cast<float>(whole);
        const int alpha = static_cast<int>(text->color >> 24) - whole;
        if (alpha < 0)
        {
            text->flags &= ~cFloatingText::inUse;
            carry = 0;
        }
        text->color = (static_cast<uint32_t>(alpha) << 24) | (text->color & 0xFFFFFF);
    }
}

void FrameTime::install()
{
    if (Sig::resolve(kSigs) != 0)
    {
        LOG("Frame time: not all of the game's code is there, some counts still go by the frame rate");
        return;
    }
    Patch::begin();
    Patch::hook(g_origStatistics, g_statistics, &statisticsFrame, "statistics frame (survival counter)");
    Patch::hook(g_origFloatingUpdate, g_floatingUpdate, &floatingUpdate, "cFloatingText::update");
    const bool hooks = Patch::commit();
    const bool reach = Patch::redirectCall(g_reachFtol, reinterpret_cast<const void*>(&lookReach));
    LOG("Frame time: survival counter and floating texts {}, the hero's look at most {} {}", hooks ? "on" : "off",
        kReachAt60, reach ? "on" : "off");
}

#include "game/loaded_corpses.h"

#include "game/jump_landing.h"
#include "log.h"
#include "patch.h"
#include "sacred/address.h"
#include "sig.h"

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace
{
    // cCreature's record (virtual +0x1C, ENG 0054B3D0; thiscall (stream, save, version), ret 0xC) reads the model's
    // part first (ENG 0044FC50), which plays the slot in play (+0x64) anew through the creature's play (ENG 005930B0)
    // on a new animation control (+0x48, three dwords). The play keeps a dead creature (AI state +0xFC 9) or a dying
    // one (action +0x150 6) to its dying slots, but those states are read later in the record: the slot's clip starts
    // from its beginning. Its start is moved back so that it ends a moment after the load: Granny's animation
    // parameter 0 is the clip's start on Granny's clock and 1 its end (the start plus its loops' length at its
    // speed, which follows the start). A clip that has ended before Granny first advances it is never posed at all,
    // so one moved far back stood in its model's rest pose until the body vanished; a moment before its end, Granny
    // poses its last frame, as a body lies once its clip has played.
    struct Control
    {
        uint32_t a, b, c;
    };
    constexpr uintptr_t kControl = 0x48, kSlot = 0x64, kAiState = 0xFC, kAiStep = 0xFE, kAction = 0x150;
    constexpr uint16_t kDead = 9, kDying = 6;
    constexpr int kStart = 0, kEnd = 1;
    constexpr double kLastMoment = 0.05;    // seconds of Granny's clock left of the clip

    // The AI's dying state (ENG 0053E7C0) stamps the death into +0x104 (a float, the AI's target in other states) at
    // its first step, from the computer's clock (seconds since it started, the double ENG 00CD7A58), and the dying
    // action (ENG 0053ECA0, its creature's update calls it at every tick) measures the time lain from it: the body
    // vanishes once that passes 20 s at DETAILLEVEL 2 (ENG 0053FB29) and is destroyed at 25 s (ENG 00542941), and
    // so where it lies below -1 s. The record writes the stamp as it is. A save now writes the time lain instead, as
    // kLain less it (a stamp of the clock is never below -19, the 18 s a soulcatcher takes off; the original's load
    // takes such a value for a body that lay long ago), and the body's next dying tick stamps it again from the
    // clock then, which has run on through the load.
    constexpr uintptr_t kDeathTime = 0x104;
    constexpr float kLain = -65536.0f;

    using GetParameterFn = void(__stdcall*)(Control control, int parameter, double* value);
    using SetParameterFn = void(__stdcall*)(Control control, int parameter, double value);

    Sacred::Thiscall<uint32_t(void* creature, void* stream, uint32_t save, uint32_t version)> g_record{};
    decltype(g_record)::Ptr g_origRecord = nullptr;
    Sacred::Thiscall<uint32_t(void* creature)> g_dying{};
    decltype(g_dying)::Ptr g_origDying = nullptr;
    Sacred::Global<const double> g_clock{};
    GetParameterFn g_getParameter = nullptr;
    SetParameterFn g_setParameter = nullptr;

    const Sig::Entry kSigs[] = {
        // `sub esp, 1E8h; push ebx; push ebp; mov ebp, [esp+1F4h]; mov ebx, ecx`
        {"cCreature_record", "81 EC E8 01 00 00 53 55 8B AC 24 F4 01 00 00 8B D9", 0, Sig::Take::Match, &g_record},
        // its frame (`push -1; push handler; ...`), `sub esp, 788h; test al, 1` on a byte of the hero's
        {"cCreature_dyingAction",
            "64 A1 00 00 00 00 6A FF 68 ?? ?? ?? ?? 50 A0 ?? ?? ?? ?? 64 89 25 00 00 00 00 81 EC 88 07 00 00 A8 01", 0,
            Sig::Take::Match, &g_dying},
        // The lying test: `fld qword [clock]; fsub dword [esi+104h]; mov edx, [esi+0B0h]`.
        {"realClock", "DD 05 ?? ?? ?? ?? D8 A6 04 01 00 00 8B 96 B0 00 00 00", 2, Sig::Take::Abs32, &g_clock},
    };

    template <class T>
    T& field(void* object, uintptr_t offset)
    {
        return *reinterpret_cast<T*>(static_cast<uint8_t*>(object) + offset);
    }

    // Past the dying state's first step, +0x104 is the death's stamp.
    bool stamped(void* creature)
    {
        return field<uint16_t>(creature, kAiState) == kDead && field<uint16_t>(creature, kAiStep) != 0;
    }

    void lieDown(void* creature)
    {
        const Control control = field<Control>(creature, kControl);
        if (!control.a && !control.b && !control.c)
        {
            return;
        }
        double start = 0.0, end = 0.0;
        g_getParameter(control, kStart, &start);
        g_getParameter(control, kEnd, &end);
        if (end > start + kLastMoment)      // not a clip that loops for good
        {
            g_setParameter(control, kStart, start - (end - start) + kLastMoment);
        }
    }

    uint32_t __fastcall record(void* creature, void* edx, void* stream, uint32_t save, uint32_t version)
    {
        if (save & 0xFF)
        {
            float& stamp = field<float>(creature, kDeathTime);
            const float kept = stamp;
            if (stamped(creature) && std::isfinite(kept) && kept > kLain)
            {
                stamp = kLain - static_cast<float>(std::max(*g_clock - kept, 0.0));
            }
            const uint32_t result = g_origRecord(creature, edx, stream, save, version);
            stamp = kept;
            return result;
        }
        const uint32_t result = g_origRecord(creature, edx, stream, save, version);
        if (field<uint32_t>(creature, kSlot) &&
            (field<uint16_t>(creature, kAiState) == kDead || field<uint16_t>(creature, kAction) == kDying))
        {
            lieDown(creature);
        }
        JumpLanding::creatureLoaded(creature);
        return result;
    }

    uint32_t __fastcall dying(void* creature, void* edx)
    {
        float& stamp = field<float>(creature, kDeathTime);
        if (stamped(creature) && stamp <= kLain)
        {
            stamp = static_cast<float>(*g_clock - (kLain - stamp));
        }
        return g_origDying(creature, edx);
    }
}

void LoadedCorpses::install()
{
    const HMODULE granny = GetModuleHandleW(L"granny.dll");
    g_getParameter = reinterpret_cast<GetParameterFn>(
        granny ? GetProcAddress(granny, "_GrannyGetAnimationParameter@20") : nullptr);
    g_setParameter = reinterpret_cast<SetParameterFn>(
        granny ? GetProcAddress(granny, "_GrannySetAnimationParameter@24") : nullptr);
    if (Sig::resolve(kSigs) != 0 || !g_getParameter || !g_setParameter)
    {
        LOG("Loaded corpses: the creatures' code is not there, corpses may stand up again or vanish at once at a load, and a "
            "hero saved in an endless jump stays in it");
        return;
    }
    Patch::begin();
    Patch::hook(g_origRecord, g_record, &record, "cCreature record");
    Patch::hook(g_origDying, g_dying, &dying, "cCreature dying action");
    if (Patch::commit())
    {
        LOG("Loaded corpses: corpses stay down at a load and lie out their time");
    }
}

#include "game/footsteps.h"

#include "log.h"
#include "patch.h"
#include "sig.h"

#include <cstdint>
#include <cstring>

namespace
{
    // A hero's step (ENG 0068ECD3), the type in esi: types 6, 7, 1 and 9 go on at +0x19 (the women's sounds, 0x67), the
    // others with 0x66 in eax to the target of the last jump. 5 is the Wood Elf.
    uintptr_t g_women = 0;
    constexpr uint8_t kWomen[] = {
        0x83, 0xFE, 0x01,               // cmp esi, 1
        0x74, 0x14,                     // je women
        0x83, 0xFE, 0x09,               // cmp esi, 9
        0x74, 0x0F,                     // je women
        0x8D, 0x46, 0xFB,               // lea eax, [esi-5]
        0x83, 0xF8, 0x02,               // cmp eax, 2
        0xB8, 0x66, 0x00, 0x00, 0x00,   // mov eax, 66h
        0x77, 0x7D,                     // ja men
        0x90, 0x90,
    };
    static_assert(sizeof kWomen == 0x19);

    // The step on a liquid cell (ENG 00639080): where something to walk on lies over the liquid it only sets the ground to
    // stone (0x70) and goes on. For a drained basin it does that and also empties the list of the ripples.
    uintptr_t g_bridge = 0, g_noRipples = 0;

    // Where a walking creature is in the loop of its steps (ENG 005983D7): Granny's whole clock times the loops over the clip's
    // span, `fld loops ([esp+40h]); fmul clock ([esp+68h]); fld end ([esp+84h]); fsub start ([esp+0A0h]); fdivp`. The clip starts
    // on that clock at `start`, so its feet are elsewhere.
    uintptr_t g_phase = 0;

    __declspec(naked) void phaseStub()
    {
        __asm
        {
            fld qword ptr [esp + 4 + 0x68]
            fsub qword ptr [esp + 4 + 0xA0]
            fmul qword ptr [esp + 4 + 0x40]
            ret
        }
    }

    // The step of a creature that is not the hero (ENG 0068EE88), its type in esi: `mov eax, [ebp+0BCF8h]`, then the names of
    // the types. The horses' sounds are at ENG 0068EE24; the hero's own steps look for type 261 there, the black riders' horse,
    // but no horse is the hero.
    uintptr_t g_others = 0, g_hooves = 0;

    __declspec(naked) void othersStub()
    {
        __asm
        {
            cmp esi, 261
            je hooves
            mov eax, [ebp + 0xBCF8]
            ret
        hooves:
            add esp, 4
            jmp dword ptr [g_hooves]
        }
    }

    bool callAt(uintptr_t site, size_t size, const void* target)
    {
        uint8_t code[8];
        std::memset(code, 0x90, sizeof code);
        code[0] = 0xE8;
        const auto distance = static_cast<int32_t>(reinterpret_cast<uintptr_t>(target) - (site + 5));
        std::memcpy(code + 1, &distance, sizeof distance);
        return Patch::write(site, code, size);
    }

    const Sig::Entry kSigs[] = {
        {"stepPhase (ENG 005983D7)",
            "DD 44 24 40 DC 4C 24 68 DD 84 24 84 00 00 00 DC A4 24 A0 00 00 00 DE F9 DD 5C 24 2C 8B 54 24 30 8B 44 24 2C 52 50", 0,
            Sig::Take::Match, &g_phase},
        {"othersSteps (ENG 0068EE88)", "8B 85 F8 BC 00 00 8B 8D F4 BC 00 00 6A 00 8D 54 24 28 68", 0, Sig::Take::Match, &g_others},
        {"horseSteps (ENG 0068EE24)", "8B 44 24 44 66 3D 90 00 74 46 66 3D A0 00 74 40 66 3D 50 00 74 3A", 0, Sig::Take::Match, &g_hooves},
        {"heroStepSounds (ENG 0068ECD3)",
            "83 FE 06 B8 66 00 00 00 74 0F 83 FE 07 74 0A 83 FE 01 74 05 83 FE 09 75 7B 83 FE 09 B8 67 00 00 00", 0,
            Sig::Take::Match, &g_women},
        {"stepOnBridge (ENG 00639687)", "8A 46 1B 84 C0 0F 8E ?? ?? ?? ?? BB 70 00 00 00 8B 87 7C 01 00 00", 11,
            Sig::Take::Match, &g_bridge},
        {"stepWithoutRipples (ENG 006397A3)", "8B 44 24 1C BB 70 00 00 00 50 8B 44 24 24 50 50 C7 44 24 24 00 00 00 00 E8", 0,
            Sig::Take::Match, &g_noRipples},
    };
}

void Footsteps::install()
{
    Sig::resolve(kSigs);
    const bool women = g_women && Patch::write(g_women, kWomen, sizeof kWomen);
    bool bridge = false;
    if (g_bridge && g_noRipples)
    {
        uint8_t jump[5] = {0xE9};
        const auto distance = static_cast<int32_t>(g_noRipples - (g_bridge + sizeof jump));
        std::memcpy(jump + 1, &distance, sizeof distance);
        bridge = Patch::write(g_bridge, jump, sizeof jump);
    }
    const bool phase = g_phase && callAt(g_phase, 8, reinterpret_cast<const void*>(&phaseStub));
    const bool horse = g_others && g_hooves && callAt(g_others, 6, reinterpret_cast<const void*>(&othersStub));
    LOG("Footsteps: the Wood Elf's {}, on bridges {}, {} the feet, the black riders' horses {}", women ? "are a woman's" : "stay the men's",
        bridge ? "without ripples" : "with ripples", phase ? "with" : "beside", horse ? "sound" : "stay silent");
}

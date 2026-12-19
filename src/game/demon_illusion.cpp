#include "game/demon_illusion.h"

#include "log.h"
#include "patch.h"
#include "sacred/address.h"
#include "sig.h"

#include <cstdint>

namespace
{
    // cParticleSystem_big_demon_illusion's start (vtable ENG 00898928, ENG 007A8A40), ret 4: its clock 0, a world light
    // of 200. The systems' manager asks +0x20A8 whether a system lives (ENG 007C7A40); the run clears it at the end.
    Sacred::Thiscall<void(void* system, uint32_t a)> g_start{};
    decltype(g_start)::Ptr g_origStart = nullptr;
    constexpr uintptr_t kAlive = 0x20A8;

    const Sig::Entry kSigs[] = {
        {"bigDemonIllusion_start", "33 C0 C7 81 9C 00 00 00 C8 00 00 00 89 81 A0 20 00 00 89 41 7C C2 04 00", 0,
            Sig::Take::Match, &g_start},
    };

    void __fastcall start(void* system, void* edx, uint32_t a)
    {
        g_origStart(system, edx, a);
        *(static_cast<uint8_t*>(system) + kAlive) = 1;
    }
}

void DemonIllusion::install()
{
    if (Sig::resolve(kSigs) != 0)
    {
        LOG("Demon illusion: its effect's code is not there, the vision of quest 402 may still not show");
        return;
    }
    Patch::begin();
    Patch::hook(g_origStart, g_start, &start, "big demon illusion start");
    if (Patch::commit())
    {
        LOG("Demon illusion: the vision of quest 402 always shows");
    }
}

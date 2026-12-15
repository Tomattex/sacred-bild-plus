#include "net/session_waits.h"
#include "log.h"
#include "patch.h"
#include "sig.h"

namespace
{
    // `push 64h; call Sleep; call netInstance; cmp ...; jz; call netInstance; cmp [eax+381Dh], bl; jnz; inc reg;
    // cmp reg, 384h; jl`. Found here, not among the required addresses: a build without them keeps its waits.
    uintptr_t g_enter = 0, g_leave = 0;
    const Sig::Entry kSigs[] = {
        {"netEnterWait", "6A 64 FF D6 E8 ?? ?? ?? ?? 39 A8 F8 37 00 00 74 16 E8 ?? ?? ?? ?? 38 98 1D 38 00 00 75 09 47 81 FF 84 03 00 00 7C",
            0, Sig::Take::Match, &g_enter},     // ENG 008135DB
        {"netLeaveWait", "6A 64 FF 15 ?? ?? ?? ?? E8 ?? ?? ?? ?? 38 58 28 75 16 E8 ?? ?? ?? ?? 38 98 1D 38 00 00 75 09 46 81 FE 84 03 00 00 7C",
            0, Sig::Take::Match, &g_leave},     // ENG 00813876
    };

    // The immediates of the push and of the compare.
    bool shorten(uintptr_t loop, uintptr_t limitOffset)
    {
        return loop && Patch::imm32(loop + limitOffset, 900, 9000) && Patch::value<uint8_t>(loop + 1, 10);
    }
}

void SessionWaits::install()
{
    Sig::resolve(kSigs);
    const bool enter = shorten(g_enter, 33);
    const bool leave = shorten(g_leave, 34);
    LOG("Session waits: entering a network game {}, leaving it {}", enter ? "checks every 10 ms" : "unchanged",
        leave ? "checks every 10 ms" : "unchanged");
}

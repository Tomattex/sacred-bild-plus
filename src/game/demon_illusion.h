#pragma once

// The vision of the demon in "Whispers in the Wind" (side quest 402): picking up the goldberries makes the effect 917
// (FX_BIG_DEMON_ILLUSION), the demon casting for 18 s. A particle system lives while a byte of it says so (+0x20A8),
// which every other system's start sets; this one's never did, so it lived only where the heap left that byte
// non-zero, and was ended unseen at its first draw where it was 0 (also in the original game; more often on newer
// Windows, whose heap hands out zeroed memory). Its start sets it now.
namespace DemonIllusion
{
    // Its own Detours transaction.
    void install();
}

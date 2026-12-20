#pragma once

// Sounds the game has but never played, because the code or the scripts name them otherwise than the sound table does
// (also in the original game): the hero's lines at the places of the map, named without their number's leading zero
// ("SFX_Loc1_SCdelf" for SFX_LOC01_SCDELF, 62 of them) and the Wood Elf's all as "SCelf" for SCHELF (50), 13 quest
// voice-overs named cut short, two music cues of the main quest without their underscores (the giant spider's fight,
// Khorad Nur), Wilbur's first click line, and the companions' lines at 23 places ("SFX_Loc8_SH" for Wilbur's
// SFX_LOC08_SHWILBUR). The game looks such a name up as the sound it means now. A companion's line at a place is
// followed at once by the hero's, which would cut it off as it starts (one line by name plays at a time): the hero's
// line waits until the companion's has ended.
namespace SoundNames
{
    // Its own Detours transaction.
    void install();
}

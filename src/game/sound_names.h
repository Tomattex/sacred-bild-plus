#pragma once

// Sounds the game has but never played, because the code or the scripts name them otherwise than the sound table does
// (also in the original game): the hero's lines at the places of the map, named without their number's leading zero
// ("SFX_Loc1_SCdelf" for SFX_LOC01_SCDELF, 62 of them) and the Wood Elf's all as "SCelf" for SCHELF (50), 13 quest
// voice-overs named cut short, two music cues of the main quest without their underscores (the giant spider's fight,
// Khorad Nur), Wilbur's first click line, and the companions' lines at 23 places ("SFX_Loc8_SH" for Wilbur's
// SFX_LOC08_SHWILBUR). The game looks such a name up as the sound it means now. A companion's line at a place is
// followed at once by the hero's, which would cut it off as it starts (one line by name plays at a time): the hero's
// line waits until the companion's has ended.
// A remark whose number the class has no sample of plays another of its family, the sixth line at a quest's place is
// rolled too, and a hero's remark or cry no longer cuts off the words of a quest.
#include <cstdint>

namespace SoundNames
{
    // Its own Detours transaction.
    void install();

    // The game's number of a sound (SOUND_FX_ before its name or not), by the names it means too; 0 if it has none.
    uint32_t id(const char* name);
    bool known(const char* name);
    // Whether a line by name plays now (`sound` is the sound system).
    bool lineSounds(void* sound);
    // Plays a line by name as the game does; false if it did not take it.
    bool play(void* sound, const char* name, uint32_t a, uint32_t speaker);
    // Called after each frame of the sound system, one callback.
    void onUpdate(void (*callback)(void* sound));
}

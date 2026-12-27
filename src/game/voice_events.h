#pragma once

#include <cstdint>

// Recorded lines that the game never plays, spoken where they were meant to be (also silent in the original game):
//   - The hero is glad about a side quest done, one time in two, and about a main one if nobody speaks.
//   - The Dwarf and the Daemon answer to a quest refused, comment a foe's flight and name deserters, in any language.
//   - Six classes have words of their own for the bosses; the game took every boss for a champion.
//   - The hero says that the weapon does little to the undead.
//   - Hired companions without lines of their own answer a click and a weapon given to them, a man's or a woman's voice.
//   - The hero, and a companion after, say something on entering a tavern.
//   - The combat master says that an item does not belong where it is put.
namespace VoiceEvents
{
    // After SoundNames.
    void install();

    // A line of the combat master's or the smith's ("CM_WRONGITEM"), at most one every few seconds.
    void craftsman(const char* line);
}

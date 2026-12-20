#pragma once

// Clips in play when a savegame was made play on at their own speed after it is loaded (also in the original game).
// A model's record keeps its clip's speed as it played, the game's speed and the clip's own factor already in it, and
// the load plays the clip anew with that speed as the rate, which the play multiplies by both again: every clip in
// play at a save went too fast after the load (1.25 times for most) until its creature asked for the next (the
// corpses' dying clips, a strike under way). After the load's play the clip takes the speed it had.
namespace LoadedClips
{
    void install();
}

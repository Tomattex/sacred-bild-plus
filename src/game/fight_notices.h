#pragma once

// Lines in the middle of the screen, as the game's own ("Quest completed"), for what a fight changes without a word:
//   - A companion died. The game takes it off the hero's list and says nothing.
//   - The hero's horse reached a level. It earns the experience of what is slain from the saddle.
//   - The gold that a death cost the hero, and where he wakes up.
namespace FightNotices
{
    void install();
}

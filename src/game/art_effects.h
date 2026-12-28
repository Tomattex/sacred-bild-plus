#pragma once

#include <cstdint>
#include <string>
#include <vector>

// The descriptions of the combat arts and spells tell what these do (the game's errors here are in the original game too):
//   - What four spells left out: Flameskin raises the defense, Cataract of Agility and Quick as a Flash the attack and Shield Wall the
//     physical resistance, by up to 80 percent at level 10. Likewise what cures poison, the Daemon's forms' better damage,
//     Blood Kiss's curses, how long Awaken Dead lasts, and that the vampire's form lasts twice as long at night and burns by day.
//   - What was wrong: Call of Death's bonus (it showed its duration), Phase Shift's reach (in steps), Confusion's and a bow's Hard
//     Hit's regeneration.
//   - The damage with the weapon in hand, up to what level of enemy an art works, how long it holds one of the hero's level, and
//     whether a number has come to its limit.
//   - How many of an art's levels come from items, and in the arts' page other levels by the mouse wheel.
namespace ArtEffects
{
    void install();

    // The lines of an art at the level that the hero has and at the next; `next` is empty for one that he does not know.
    struct Blocks
    {
        std::vector<std::wstring> now, next;
    };
    Blocks blocks(void* stats, uint32_t art);

    // The mouse wheel turned: whether an art of the page lies under the cursor, which it goes to.
    bool wheel(int delta);
}

#pragma once
#include <windows.h>

#include <cstdint>

namespace Sacred
{
    struct cObject;
}

// The potions of the backpack (all of it is so in the original game too):
//   - A held Q, W, E or R drinks one potion, as Space does. Each repeat of the key drank another one.
//   - Space takes the smallest healing potion that heals the whole wound, the largest if none does. The game weighed the medium one as
//     the large one and the other way round, and took the first it found where none was enough.
//   - A potion given to a companion is chosen by the companion's wound, not by the hero's.
namespace Potions
{
    enum class Kind : uint32_t
    {
        none = 0,
        healing = 1,
        undeadDeath = 2,
        mentor = 3,
        antidote = 4,
        concentration = 5,
    };

    void install();
    // From the main window's procedure, before the game's: true for the repeats of a held potion key.
    bool message(UINT message, WPARAM wParam, LPARAM lParam);

    Kind kind(const Sacred::cObject* item);
    // How long a potion of the Mentor or of Undead Death works at this difficulty, 0 for the others.
    int seconds(const Sacred::cObject* item);
    // What the Mentor's adds to the experience, in a hundred.
    int mentorBonus();
}

#pragma once

// The ways between the caves and the world. A cave lies in a part of the world's grid of its own, far from its mouth, so the
// straight line from a hero in a cave to a quest outside leads nowhere. The game looked for the way out but gave it for one
// frame only, and always that of the same cave (also in the original game): the compass pointed through the rock. It points
// at the cave's nearest exit now, and so do the overview map's arrows.
namespace CaveWays
{
    // An exit: its cell in the cave and the cell outside that it leads to.
    struct Way
    {
        int x, y;
        int outX, outY;
    };

    // The sector of a cell (64 x 64 cells; +30h its flags: 400h seen, 20000h entered), nullptr where the world has none.
    const unsigned char* sectorAt(int cellX, int cellY);

    // Whether the hero has uncovered the cell on the maps.
    bool explored(int cellX, int cellY);

    // Whether the cell lies in a cave (not Underworld's hell and the dryads' caves, which the world map shows).
    bool inCave(int cellX, int cellY);
    // The nearest exit of a cell in a cave; false if it is in none, or none is near (some quests' caves have no way out but a
    // portal). The render thread's.
    bool nearestExit(int cellX, int cellY, Way& way);

    void install();
}

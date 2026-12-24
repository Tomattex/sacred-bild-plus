#pragma once

// Doors and chests stand where they belong after a savegame is loaded (also in the original game). The game places them
// at an exact position, up to two tiles off the middle of their tile. A save takes that position from the 3D model, and
// one that has none, because it hasn't been near the hero since the last load, got whatever lay on the stack: after the
// next load the door stood in the middle of its tile, beside its doorway (a barn's gate two tiles off), or where another
// object stands. A save now writes the exact position such an object still holds, and a load takes the doors' and chests'
// from the one their script gave them, which every savegame keeps: savegames already hit are right again too.
namespace LoadedDoors
{
    // Its own Detours transaction.
    void install();
}

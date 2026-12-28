#pragma once

// The cursor over an enemy:
//   - It is the casting hand while the spell of the right button is ready and would take that enemy. The game has that cursor,
//     looks it up and then drops it for the sword's, the bow's or the pistol's.
//   - The bow or the pistol is dark while something is in the way of the shot, and the sword is dark while no way leads the hero to the
//     enemy (across a river, on a wall, in a house whose door is locked).
namespace FoeCursor
{
    void install();
}

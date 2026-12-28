#pragma once

// [UI] AimMarks: marks on the ground under the cursor while a combat art or spell that goes there is ready on the right mouse button:
//   - a ring as wide as what it strikes, for the spells and arts that are made at a point;
//   - where the hero ends, for those that take him along a line: they stop at their reach, or before what is in the way.
// Red where the game would refuse it. The game shows neither.
namespace ArtAim
{
    void install();
}

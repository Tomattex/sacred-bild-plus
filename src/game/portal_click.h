#pragma once

// A click on a portal takes the hero into it, and the cursor over it is the open hand, as over a door.
//   - The game puts the portal's rectangle where it belongs only at the zoom 1: at any other it lies far outside the screen,
//     so the click went through the portal to the ground behind it.
//   - Where the rectangle was right, the hero went to the ground under the cursor, which is not the portal's place for most of its
//     picture (on a horse the game does it right).
//   - A portal came before all that stands in front of it, as a living foe does. Now foes and people come first.
namespace PortalClick
{
    void install();
}

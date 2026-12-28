#pragma once
#include <cstdint>

// The cells of the game's item grids:
//   - Their color tells the item's quality: gray, blue for magic, yellow for rare, gold for unique, green for a set's. In the original
//     game every item has the same blue ([UI] QualityCells=0).
//   - What the hero has just picked up stands out until it is moved or the backpack is closed.
namespace BagMarks
{
    void install();
    // The item is on the cursor: no longer new.
    void seen(uint32_t item);
    // The backpack is closed: nothing is new any more.
    void closed();
}

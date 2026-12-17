#pragma once

// The combat master's window lost the item on the cursor (also in the original game): a press on a rune slot of the
// exchange page with an item that is no rune on the cursor put the slot's rune on the cursor in its place, and a
// press on the combo page's symbol frame holding a combo put that combo there; the item was let go, in neither the
// backpack nor the world. Such a press now does nothing and the item stays on the cursor.
namespace CombatMaster
{
    void install();
}

#pragma once
#include "game/ui_windows.h"

// Sounds of items that the original game forgets:
//   - The backpack sounds of opening as it opens and of closing as it closes. It played the one of closing as it opened.
//   - An item sounds as it is taken from a window, and as it is put into the stash, the smith's table, the masters' and a trade, as the
//     backpack sounds already: each kind of item has its own.
//   - A unique item and a part of a set chime as a foe drops them, as a rune does; the unique one higher, the set's lower.
namespace ItemSounds
{
    void install();
    // Once per frame of the interface: whether the backpack was closed.
    void frame();
    // Around a window's handling of an event: the item on the cursor before it.
    uint32_t held();
    void handled(const UiWindows::Owner& owner, uint32_t heldBefore);
}

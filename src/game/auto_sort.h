#pragma once

// In a network game the inventory's Sort Items button (cUI_Inventory3::receiveEvent) calls Sleep(5000) for every
// second click that comes within 2 s of the last sort, a brake against flooding the server with item moves: the whole
// game stops for 5 s, and the clicks made meanwhile are handled afterwards and sleep again. With a full backpack the
// sort finds no room ("autoSortItems() out of space: undo!"), nothing moves, and players click again. Such a click is
// now ignored instead: the brake stays, the freeze goes.
namespace AutoSort
{
    void install();
}

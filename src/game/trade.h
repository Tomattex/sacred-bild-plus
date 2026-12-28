#pragma once
#include <windows.h>

#include <string>

namespace Sacred
{
    struct cCreature;
}

// Merchants (all of it is so in the original game too):
//   - The window that asks whether to buy or to sell tells which item, and how much gold the hero has afterwards or lacks. Enter and Esc
//     answer it; it took the mouse only.
//   - The Trading skill's description tells what it does in numbers, and the most that a merchant pays.
namespace Trade
{
    void install();
    // From the main window's procedure, before the game's: true for an Enter or Esc that answers the window.
    bool message(UINT message, WPARAM wParam);
    // Before the UI manager draws, in its UI scope: gives the answer.
    void frame();
    // The most that a merchant pays the hero for one thing, 0 if it can't be told.
    int most(const Sacred::cCreature* hero);
}

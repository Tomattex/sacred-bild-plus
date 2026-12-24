#pragma once
#include <windows.h>

// Clicks in a melee that the game let go (also in the original game).
// - A click on an enemy in the middle of a strike left its order (the hero's AI state) for after the strike, whose end
//   cleared it: the hero stood still. The end of a shot or a combat art keeps it, and so does the strike's now.
// - Windows makes the second of two quick clicks a double click, for which the game doesn't note the button as held: a
//   quick second click held down struck once and stopped. It counts as held now.
namespace AttackClicks
{
    void install();
    // From the main window's procedure, before the game's.
    void message(UINT message);
}

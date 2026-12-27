#pragma once

// Short lines in the middle of the screen, as the game's own ("Quest completed"), where something happens that it says
// nothing about:
//   - A click on somebody to talk to does nothing while an enemy is next to the hero.
namespace Notices
{
    void install();

    // Shows a line for some seconds, in the game's own look. Game thread.
    void show(const wchar_t* text);
}

#pragma once

namespace Sacred
{
    struct cUI_Manager;
}

// Short lines in the middle of the screen, as the game's own ("Quest completed"), where something happens that it says
// nothing about:
//   - A click on somebody to talk to does nothing while an enemy is next to the hero.
namespace Notices
{
    void install();

    // Shows a line for some seconds, in the game's own look. Game thread.
    void show(const wchar_t* text);
    // Why a click in a window did nothing: beside the cursor while a window is open, which would hide the line; else as show.
    void answer(const wchar_t* text);
    // Once per frame of the interface, right before its tooltips are drawn.
    void beforeTooltips(Sacred::cUI_Manager* manager);
}

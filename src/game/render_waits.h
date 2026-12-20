#pragma once

// The game's render threads (the engine's in game, the UI manager's in the menus) stop drawing while bit 0x20000 of
// the engine flags (ENG 0182EE38) is set: while a movie plays, and while the window is in the background. They waited
// for it to clear in loops of Sleep(100) (ENG 0060EFE6, 00757288), so the picture came back up to 100 ms after a movie
// ended or the window came to the front (also in the original game); the loops look every 10 ms now.
namespace RenderWaits
{
    void install();
}

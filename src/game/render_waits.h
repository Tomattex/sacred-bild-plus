#pragma once

// The game's render threads (the engine's in game, the UI manager's in the menus) stop drawing while bit 0x20000 of
// the engine flags (ENG 0182EE38) is set: while a movie plays, and while the window is in the background. They waited
// for it to clear in loops of Sleep(100) (ENG 0060EFE6, 00757288), so the picture came back up to 100 ms after a movie
// ended or the window came to the front (also in the original game); the loops look every 10 ms now.
// A movie (playMovie, ENG 006A16E0: the logos at every start, also when they are left out, the intro of a new game,
// the act and end movies) set the bit and then slept 500 ms, so that a render thread in the middle of a frame would be
// done before the movie took the screen. It now waits until each render thread that runs has come round to its pause
// loop, at most those 500 ms: at the start none runs (the game starts half a second sooner), at a new game's intro the
// engine's takes a few ms, and the act movies, which the engine's thread plays itself, wait for nothing.
// The answer of the UI manager's thread that it has stopped can no longer be overwritten by the one who waits for it, which hung
// the game (also in the original game, rarely).
namespace RenderWaits
{
    // Its own Detours transaction. After FrameHooks (whose render-thread hook tells which thread draws the game).
    void install();
}

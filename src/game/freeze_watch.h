#pragma once

// A game that hangs leaves nothing to look into: no crash, no dump. If no frame came for half a minute, or the window
// answered no message for a minute (in game its thread is another one than the frames'), a small dump of the process as it
// hangs goes next to the crash dumps (SacredBild-freeze-...dmp), once per run, and a line into the log. It only looks; the
// game goes on if it can. Off with [Debug] CrashDump=0.
namespace FreezeWatch
{
    void install();
    // Once per presented frame, in the menus and in game.
    void onFrame();

    // While one of these lives, no frames are due: a movie plays.
    struct Movie
    {
        Movie();
        ~Movie();
        Movie(const Movie&) = delete;
        Movie& operator=(const Movie&) = delete;
    };
}

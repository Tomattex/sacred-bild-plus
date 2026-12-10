#pragma once

// [Debug] NetTrace: a timeline of connecting to the lobby or a gameserver in the log ("NetTrace:" lines), to see what
// the time goes to: round trips, transfers or waits. TinCat's sockets (sacred.exe has none of its own for TCP): connect
// and when it completes, each send and recv with its size and TinCat's message header, close. For a minute after each
// connect: every message the game's pump dispatches (type, size), and the flags the pump starts a joined game on,
// whenever they change. The game's wait loops: runs of Sleep calls from one place in sacred.exe (a loop that waits for
// a reply) of 100 ms or more. With [Debug] D3DStats every hitch is logged, with where the thread was when the profiler
// runs too.
namespace NetTrace
{
    // After the other hooks on tincat2.dll's imports (Connection, TincatShim), which then sit behind the trace.
    void install();
}

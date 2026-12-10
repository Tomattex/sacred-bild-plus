#pragma once

#include <cstdint>

namespace Sacred
{
    struct cEvent;
}

// [Debug] NetTrace: a timeline of connecting to the lobby or a gameserver in the log ("NetTrace:" lines), to see what
// the time goes to: round trips, transfers or waits. TinCat's sockets (sacred.exe has none of its own for TCP): connect
// and when it completes, each send and recv with its size and TinCat's message header, close. For a minute after each
// connect: every message the game's pump dispatches (type, size), and the flags the pump starts a joined game on,
// whenever they change. The game's wait loops: runs of Sleep calls from one place in sacred.exe (a loop that waits for
// a reply) of 100 ms or more. With [Debug] D3DStats every hitch is logged, with where the thread was when the profiler
// runs too. Clicks and Escape/Enter for a minute after a connect, to time what the player did (Cancel) against it,
// and the message box: when one opens (its kind, where its Cancel is) and what it does with a mouse button. In game:
// the floating texts over the world other than damage numbers (gold, experience, an item picked up), with whether a
// slot took them.
namespace NetTrace
{
    // After the other hooks on tincat2.dll's imports (Connection, TincatShim), which then sit behind the trace.
    void install();

    // From the game window's procedure.
    void message(unsigned message, uintptr_t wParam, intptr_t lParam);

    // From the message box's receiveEvent (UiWindows): `mode` its kind before the event, `result` what it returned.
    void messageBoxEvent(uint32_t mode, Sacred::cEvent* event, uint32_t result);
}

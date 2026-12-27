#pragma once
#include <windows.h>

// [Game] CastKey: one key (or a mouse button) that uses the selected combat art or spell at the cursor, as the right
// mouse button does: once for each press.
namespace CastKey
{
    void install();
    // From the main window's procedure, before the game's. True: swallow the message.
    bool message(UINT message, WPARAM wParam);
}

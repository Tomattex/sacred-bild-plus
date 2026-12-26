#pragma once
#include <windows.h>

// The message lines over the world (chat and game messages, the UI manager's cUI_TextLines) as history: the game shows
// CHAT_LINES of them at the top left, each for CHAT_DELAY seconds. SacredBild keeps the last 200 and, while a network
// game's chat line or the console is open, the lines show those in their place (as the game draws its own), the last
// ones first, each with the time it came; the mouse wheel and Page Up / Page Down go back through them.
namespace ChatHistory
{
    // Inside a Patch transaction.
    void install();
    // The game window's messages: true if one scrolled the history (it is not handed on).
    bool message(UINT message, WPARAM wParam);
}

#pragma once
#include <windows.h>

// Keyboard layouts other than the Latin ones. The game takes the letters of its keys from the characters the layout
// types (WM_CHAR, upper-cased): the windows' C, F, I, L, M, N, O, S, T, the potions' Q, W, E, R, B, the collect's A,
// the pause's P. On a Cyrillic layout (Russian, Ukrainian; Greek and the like alike) those keys type other letters
// and did nothing; the mouse and the digits went on working (also in the original game). While nobody types, a
// letter key's character that is no Latin letter becomes the key's Latin letter, as on a US keyboard; what is typed
// into the game's text fields, the console and the chat line stays as the layout types it. So do the digits of the
// weapon and combat art slots, which layouts like the French one type only with Shift.
//
// The input method (the East Asian IME that Chinese, Japanese and Korean Windows have on by default) took the keys
// for its composition: the game's keys did nothing until the input language was switched to English, and players
// lost the mouse after typing a key. The game handles the IME itself only in its Japanese and Chinese languages
// (window procedure ENG 00812BF0 / 00811A20, the IME's object 0080C140); in the others it never draws what is
// composed, and its fonts have no such characters. There the game's window gets no input method.
namespace KeyLayout
{
    // From Focus::windowCreated, on the window's thread.
    void windowCreated(HWND window);
    // From the main window's procedure, before the game's: a WM_CHAR's character may change.
    void message(UINT message, WPARAM& wParam, LPARAM lParam);
}

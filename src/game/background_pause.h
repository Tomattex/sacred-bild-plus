#pragma once

struct IDirect3DDevice7;

// [Game] PauseInBackground: a single player game waits while another window has the focus, with "Pause" on the screen. It waits as well
// when the controller in use goes away, until it is back or a key or the mouse is used.
// The original game stood still then because it stopped drawing (WM_ACTIVATEAPP); SacredBild draws on in the background
// (Focus), and the world went on with it. The pause is the one of the key P. A game that already waits (the escape
// menu, P, the options) is left alone, and network games go on.
namespace BackgroundPause
{
    void install();
    // Once per presented frame.
    void onFrame();
    // After the UI manager drew, in its UI scope.
    void draw(IDirect3DDevice7* device);
}

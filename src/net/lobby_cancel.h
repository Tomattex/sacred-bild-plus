#pragma once

namespace Sacred
{
    struct cEvent;
    struct cUI_BusyDlg;
}

// Cancel while connecting to the lobby (logging on, or back to it after leaving a game) cancels. The game only
// dropped its own side of the connection and showed "connection aborted": TinCat's stayed up, the login went on and
// the lobby opened anyway, to be left with its Back. Now TinCat's socket is shut down too, the "connection lost" it
// then reports is dropped (its handler's shutdown could hang the game, see lobby_cancel.cpp) and the game's
// "connection aborted" after the player's own Cancel isn't shown: the Closed / Open Internet screen stays.
namespace LobbyCancel
{
    // After Connection and TincatShim (their hooks on tincat2.dll's imports sit behind this one), before NetTrace.
    void install();

    // Around the message box's receiveEvent (UiWindows).
    struct BoxEvent
    {
        bool drop = false;          // don't hand it to the box (a notice after a Cancel)
        bool connecting = false;    // the player's input on the "connecting" box for the lobby
    };
    BoxEvent before(Sacred::cUI_BusyDlg* box, Sacred::cEvent* event);
    void after(Sacred::cUI_BusyDlg* box, Sacred::cEvent* event, const BoxEvent& before);
}

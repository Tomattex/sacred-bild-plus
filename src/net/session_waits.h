#pragma once

// Entering and leaving a network game, the game's main thread waits for the network object in loops of Sleep(100)
// (ENG 008135DB: until +0x37F8 is 1; 00813876: until +0x28 is set; both also end on +0x381D, at most 900 rounds),
// so each ends up to 100 ms after what it waits for (in a session: 603 ms entering, 704 ms leaving). Both now sleep
// 10 ms in ten times the rounds: the same 90 s at most.
namespace SessionWaits
{
    void install();
}

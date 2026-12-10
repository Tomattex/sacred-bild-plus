#pragma once

// The texts floating up over the world (damage numbers, gold, experience, an item picked up) share the engine's 32
// slots (cEngine::floatingTexts), each held for about 4 s, and the game drops a new one when all are in use: hitting
// a group with many hits a second filled them within seconds, and the gold, the item's name and the damage numbers
// after them did not show (also in the original game). A new text now takes the slot of the oldest, which has
// mostly faded by then.
namespace FloatingTexts
{
    // Its own Detours transaction (after the main one: UiCanvas may detour the same function there).
    void install();
}

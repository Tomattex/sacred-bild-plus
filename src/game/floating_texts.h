#pragma once
#include <cstddef>
#include <cstdint>

// The texts floating up over the world (damage numbers, gold, experience, an item picked up) share the engine's 32
// slots (cEngine::floatingTexts), each held for about 4 s, and the game drops a new one when all are in use: hitting
// a group with many hits a second filled them within seconds, and the gold, the item's name and the damage numbers
// after them did not show (also in the original game). A new text now takes the slot of the oldest, which has
// mostly faded by then.
//   - Each text keeps its place beside the others as it rises. The game looked for one anew in each frame, so that they jumped to and
//     fro where several came together, more so the more there were.
//   - Which of them show and how large their letters are is up to the player ([UI] Floating...).
//   - "Miss" and the life the hero wins back float up too, and a blow's number can be in parts of several colors
//     (damage_numbers.cpp).
namespace FloatingTexts
{
    // Its own Detours transaction (after the main one: UiCanvas may detour the same function there).
    void install();

    // A damage number in parts, "120+38": their weights and colors. The color to give the game for that number, which stands for them.
    struct Part
    {
        uint32_t weight, color;
    };
    uint32_t inParts(const Part* parts, size_t count);

    // A text of our own at a place in the world. Game thread.
    void miss(int x, int y);
    void healing(int x, int y, uint32_t life);
}

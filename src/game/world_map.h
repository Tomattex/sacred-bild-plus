#pragma once
#include <cstdint>

// The world map (M):
//   - Portals the hero can't travel to yet are gray. The cursor over a portal, a merchant, a smith, a combo master or a horse
//     dealer tells what and where it is.
//   - The caves whose mouth the hero has found show there too ([UI] MapCaves), and the parts of the world where nobody has
//     been are darker, as the map's own help text says ([UI] MapUnexplored).
//   - In a cave, the hero's cross stands at the cave's exit. It stood far away, where the cave lies in the world's grid. So do
//     the books of quests in caves.
//   - It scrolls at one speed at any frame rate (4 pixels a frame before), with the arrow keys too; Home goes back to the hero.
//   - The pin stays where it was put when a savegame is loaded (region_kills.cpp keeps it), and no pin shows where nobody put one.
//   - A merchant made by a quest stands where he is, not at a cell made of his x twice.
namespace WorldMap
{
    void install();

    // The player's pin on the map in world units; false if there is none.
    bool pin(int32_t& x, int32_t& y);
    void setPin(int32_t x, int32_t y);
}

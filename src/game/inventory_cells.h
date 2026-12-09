#pragma once

// The colored cells of item grids (inventory, chest, merchant, ...: blue for an item, red for one the hero cannot use,
// yellow for one they cannot afford) are untextured quads with alpha 0x40, exactly the game's alpha test reference
// (ALPHAREF 0x40, GREATER). cInventoryEntry_render turns off Z for them but leaves the alpha test as the previous draw
// left it, and some draws end with it on (the model shadow draw 0x406FF0, which the world view also runs for its
// extra models after the objects): then every cell is discarded while the grid's textures and items are still drawn.
// The grid's pass turns it off as well.
namespace InventoryCells
{
    // Queues the call redirect in the caller's Patch transaction.
    void install();
}

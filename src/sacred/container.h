#pragma once
#include <cstddef>
#include <cstdint>

// The game's grids of items (its cInventoryEntry): the heroes' backpacks, the stash, the merchant's goods, the smith's table, ...
namespace Sacred
{
    struct cContainer
    {
        struct Cell
        {
            // In flags: something lies here; a quest needs it; the mark of what a script has given (the grid draws it light yellow).
            static constexpr uint8_t taken = 0x01, quest = 0x20, marked = 0x40;

            uint32_t item;              // its object's id, in its first cell (top left) only
            uint8_t flags;
            uint8_t column, row;        // the item's first cell
            uint8_t _07;
            uint16_t type;
            uint8_t _0a[2];
        };
        static constexpr uint16_t stash = 0x11, smith = 0x12;

        uint8_t _00[0x0C];
        uint32_t* booksBegin;           // a hero's: the types of the books that he has read
        uint32_t* booksEnd;
        uint32_t* booksRoom;
        Cell cells[0x100];
        uint8_t _c18[0x115C - 0xC18];   // a hero's: his taskbar's slots, ...
        uint16_t columns, rows;
        uint16_t index;                 // a hero's is his id
        uint16_t flags;
        uint16_t left, top;             // on the screen, a cell is 32 wide

        uint32_t count() const { return static_cast<uint32_t>(columns) * rows; }
    };
    static_assert(sizeof(cContainer::Cell) == 0x0C && offsetof(cContainer, cells) == 0x18);
    static_assert(offsetof(cContainer, columns) == 0x115C && offsetof(cContainer, index) == 0x1160 && offsetof(cContainer, left) == 0x1164);
}

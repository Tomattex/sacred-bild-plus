#pragma once
#include <span>

// The world's settlements: their names' keys in the game's texts and where they really are. (The world map's own list of names
// holds the middles of their curved letters, which can lie hundreds of cells away.) The places are the middles of the
// settlements' merchants (bin\merc.bin) and of the triggers at which the heroes comment on them.
namespace Towns
{
    struct Town
    {
        const char* key;    // of its name ("CITY_SCHOENBLICK_1")
        int x, y;           // its cell
        bool city;          // a city or a castle, not a village
    };
    std::span<const Town> all();
    // The settlement at the cell, nullptr if none is within about 170 cells.
    const Town* at(int cellX, int cellY);
}

#pragma once
#include "sacred/container.h"

#include <cstdint>
#include <string>

namespace Sacred
{
    struct cObject;
}

// The game's grids of items by their index (sacred/container.h).
namespace Containers
{
    void install();
    // nullptr before a game runs. A hero's backpack has his id.
    Sacred::cContainer* get(uint32_t index);
    // The local hero's backpack.
    Sacred::cContainer* backpack();
    // Which kind of item a type is (the game's categories: 9 a potion, 10h a book, 1Ch a rune, ...), 0 before the types are there.
    uint32_t category(uint32_t type);
    // The name of a type of items, empty if the game has none.
    std::wstring typeName(uint32_t type);
    // The smith's 36 upgrades have names in the texts (under their numbers), but the game leaves them out of their types;
    // the Dwarf's unique cannon has none at all and gets one.
    void nameUpgrades();
}

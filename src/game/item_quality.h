#pragma once
#include <cstdint>

namespace Sacred
{
    struct cObject;
}

// How good an item is, as the game's colors of the names tell it (ENG 005C13C0).
namespace ItemQuality
{
    enum class Kind
    {
        none,       // no item
        common,
        magic,      // blue
        rare,       // yellow
        unique,     // gold
        set,        // green
    };
    void install();
    Kind of(const Sacred::cObject* item);
}

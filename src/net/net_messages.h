#pragma once
#include <cstdint>

// The messages cNet's pump dispatches (lobby, game client, the local ones TinCat's wrappers post), seen at its type
// switch (ENG 007DCF75). NetTrace logs them, LobbyCancel drops one.
namespace NetMessages
{
    // A message's type, its sender (the header word's top 5 bits; 17 the local ones) and its payload size. False
    // drops it: its type becomes 0, which the switch skips as unknown.
    using Filter = bool (*)(uint16_t type, uint32_t sender, uint32_t bytes);

    // Patches the dispatch on the first call (false if it is not found); call while installing, before the pump runs.
    bool add(Filter filter);
}

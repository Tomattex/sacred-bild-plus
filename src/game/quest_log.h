#pragma once
#include <cstdint>
#include <string>

// The game's quest log, in the script manager (ScriptState::manager, resolved first).
namespace QuestLog
{
    struct Entry
    {
        uint32_t kind;          // 3 a quest of the main story
        uint32_t state;         // 100 and 101 when it has ended
        uint32_t quest;
        uint8_t _0c[0x24 - 0x0C];
        uint32_t title;         // a text's hash with the top bit set, or a number that names it; 0 for none
        uint8_t _28[0x174 - 0x28];
    };
    static_assert(sizeof(Entry) == 0x174);

    // The entry at this place of the log, nullptr past its end.
    const Entry* entry(int32_t place);
    std::wstring title(int32_t place);

    // The places of the main quest and of the side quest the compass follows for the local player (ENG 0049DA80, 0049DA50).
    int32_t followed(bool side);
}

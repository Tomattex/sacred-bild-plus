#pragma once
#include <cstdint>

// The state of the game's compiled quest scripts: their variables and the quests.
namespace ScriptState
{
    // Finds them; false (logged) if they are not there. Cheap to call again.
    bool resolve();

    // The script variable's value, nullptr if no script has set it. A function that runs may move it.
    int32_t* var(const char* name);

    // A quest's state: 0 if it does not exist.
    constexpr uint32_t kQuestSetUp = 1, kQuestEnded = 2, kQuestTaken = 4;
    uint32_t quest(uint32_t id);

    // A network game runs (as its host or as a guest).
    bool networkGame();

    // The script manager (ENG 00AACF80, a static object: the quest log, the map's places, the compass's targets).
    uint8_t* manager();
}

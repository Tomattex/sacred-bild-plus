#include "game/script_state.h"

#include "sacred/address.h"
#include "sig.h"

#include <cstring>

namespace
{
    // The script variables (a vector at ENG 00AB44D0, the interpreter's +0x7550): 0x24 bytes each, the name in lower
    // case and the value.
    struct ScriptVar
    {
        char name[0x20];
        int32_t value;
    };
    static_assert(sizeof(ScriptVar) == 0x24);

    // The quests (a vector at ENG 00AABF18): 0x124 bytes each, the id first, the state at +0x120.
    struct Quest
    {
        uint32_t id;
        uint8_t _04[0x120 - 4];
        uint32_t state;
    };
    static_assert(sizeof(Quest) == 0x124);

    template <class T>
    struct Vector
    {
        T* begin;
        T* end;
    };

    Sacred::Global<Vector<ScriptVar>> g_vars{};
    Sacred::Global<Vector<Quest>> g_quests{};
    Sacred::Global<uint8_t> g_network{};
    uintptr_t g_manager = 0;

    const Sig::Entry kSigs[] = {
        {"scriptVars", "8B 0D ?? ?? ?? ?? 8D 3C F6 C1 E7 02 8D 44 24 1C", 2, Sig::Take::Abs32, &g_vars},
        {"scriptQuests", "A1 ?? ?? ?? ?? 8B 8C 24 44 02 00 00 3B 08 74 10", 1, Sig::Take::Abs32, &g_quests},
        {"scriptManager", "8D 94 24 94 00 00 00 51 52 B9 ?? ?? ?? ?? E8", 10, Sig::Take::Abs32, &g_manager},
        {"scriptNetworkGame", "38 1D ?? ?? ?? ?? 74 0A E8 ?? ?? ?? ?? 38 58 01 74 63 8B 4E 38", 2, Sig::Take::Abs32,
            &g_network},
    };
}

bool ScriptState::resolve()
{
    static const bool s_found = Sig::resolve(kSigs) == 0;
    return s_found;
}

int32_t* ScriptState::var(const char* name)
{
    for (ScriptVar* v = g_vars->begin; v && v < g_vars->end; ++v)
    {
        if (_strnicmp(v->name, name, sizeof(v->name)) == 0)
        {
            return &v->value;
        }
    }
    return nullptr;
}

uint32_t ScriptState::quest(uint32_t id)
{
    for (const Quest* q = g_quests->begin; q && q < g_quests->end; ++q)
    {
        if (q->id == id)
        {
            return q->state;
        }
    }
    return 0;
}

bool ScriptState::networkGame()
{
    return *g_network != 0;
}

uint8_t* ScriptState::manager()
{
    return reinterpret_cast<uint8_t*>(g_manager);
}

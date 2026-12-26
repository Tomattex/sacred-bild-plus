#include "game/quest_spawns.h"

#include "log.h"
#include "patch.h"
#include "sacred/object.h"
#include "sig.h"

#include <cstdint>

namespace
{
    // CreateNPC's search (ENG 004830DF: `lea ecx, [esp+70h]; push ecx; push eax; mov ecx, ebp; call find; test al, al`): find
    // (ENG 00464BD0, thiscall on the interpreter (name, id*), ret 8) looks the name up in the scripts' map, then asks each
    // object for its name (ENG 0044A1C0), which is the type's own where the object has none (+3Ch 0).
    using FindFn = bool(__fastcall*)(void* scripts, void* edx, int32_t name, uint32_t* id);
    FindFn g_find = nullptr;
    uintptr_t g_call = 0;

    const Sig::Entry kSigs[] = {
        {"createNpcFindsName", "8D 4C 24 70 51 50 8B CD E8 ?? ?? ?? ?? 84 C0 0F 84 EC 00 00 00 38 5D 13", 8,
            Sig::Take::Match, &g_call},
    };

    bool __fastcall find(void* scripts, void* edx, int32_t name, uint32_t* id)
    {
        if (!g_find(scripts, edx, name, id))
        {
            return false;
        }
        Sacred::cObjectManager* objects = Sacred::cObjectManager::instance();
        const Sacred::cObject* found = objects ? objects->object(*id) : nullptr;
        if (found && static_cast<const Sacred::cCreature*>(found)->nameText == 0)
        {
            LOG("Quest spawns: the scripts' creature {} is made although object {} goes by that name", name, *id);
            *id = 0;
            return false;
        }
        return true;
    }
}

void QuestSpawns::install()
{
    if (Sig::resolve(kSigs) != 0)
    {
        LOG("Quest spawns: the scripts' creature maker is not the expected one, a quest's monster may still not appear");
        return;
    }
    g_find = reinterpret_cast<FindFn>(g_call + 5 + *reinterpret_cast<const int32_t*>(g_call + 1));
    if (Patch::redirectCall(g_call, reinterpret_cast<const void*>(&find)))
    {
        LOG("Quest spawns: a quest's monster is made even where a common creature shares its name");
    }
}

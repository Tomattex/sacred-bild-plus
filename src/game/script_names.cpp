#include "game/script_names.h"

#include "log.h"
#include "patch.h"
#include "sacred/address.h"
#include "sacred/object.h"
#include "sig.h"

#include <cstdint>
#include <string>

// The script interpreter's name lookup (ENG 00464BD0, thiscall (key, out id), ret 8; 64 callers: SetObjState, DelNPC,
// the IF tests, Teleport ...): a key up to 16 is a player's id itself; else the map at +0x7668 (key -> object id),
// which answers its id unchecked, and where it has none (or 0) every object in turn whose script key (ENG 0044A1C0,
// sdk_REFKEY: +0x3C, else the type's name key) is the key. Objects that a sector's Enter makes (+0x14 bit 0x80000000)
// keep their name in the map when they are destroyed (ENG 00463AE4). SetObjState (ENG 0048AE90) keeps the state of a
// name nobody answers for the object that CreateObj makes next under it (ENG 00486BB1), which applies it to its
// trigger (ENG 00488015); for a stale id it did nothing.
namespace
{
    Sacred::Thiscall<uint8_t(void* scripts, uint32_t key, uint32_t* id)> g_lookup{};
    decltype(g_lookup)::Ptr g_origLookup = nullptr;
    Sacred::Thiscall<uint32_t(Sacred::cObject* object)> g_keyOf{};
    constexpr uint32_t kPlayers = 0x10;
    constexpr int kLogged = 16;
    int g_logged = 0;

    const Sig::Entry kSigs[] = {
        {"scriptNameLookup", "83 EC 0C 53 8B 5C 24 14 56 83 FB 10 57 77 11 8B 44 24 20 89 18 B0 01", 0, Sig::Take::Match,
            &g_lookup},
        {"objectScriptKey", "56 8B F1 8B 46 3C 85 C0 75 24 8B 46 10 8B 0D ?? ?? ?? ?? 50 E8", 0, Sig::Take::Match,
            &g_keyOf},
    };

    // The object manager's objects: a vector of pointers by id (+4 start, +8 end), id 0 unused.
    struct Objects
    {
        void* vtable;
        Sacred::cObject** begin;
        Sacred::cObject** end;
    };

    bool named(Sacred::cObjectManager* objects, uint32_t id, uint32_t key)
    {
        Sacred::cObject* object = objects->object(id);
        return object && g_keyOf(object) == key;
    }

    uint8_t __fastcall lookup(void* scripts, void* edx, uint32_t key, uint32_t* id)
    {
        if (!(g_origLookup(scripts, edx, key, id) & 0xFF))
        {
            return 0;
        }
        Sacred::cObjectManager* objects = Sacred::cObjectManager::instance();
        if (key <= kPlayers || !objects || named(objects, *id, key))
        {
            return 1;
        }
        const uint32_t stale = *id;
        const auto* list = reinterpret_cast<const Objects*>(objects);
        const uint32_t count = static_cast<uint32_t>(list->end - list->begin);
        uint32_t found = 0;
        for (uint32_t i = 1; i < count && !found; ++i)
        {
            if (list->begin[i] && named(objects, i, key))
            {
                found = i;
            }
        }
        if (g_logged < kLogged)
        {
            ++g_logged;
            LOG("Script names: the name {:08x} was kept for object {}, which is gone; {}", key, stale,
                found ? "object " + std::to_string(found) + " has it" : std::string("no object has it"));
        }
        *id = found;
        return found != 0;
    }
}

void ScriptNames::install()
{
    if (Sig::resolve(kSigs) != 0)
    {
        LOG("Script names: the scripts' name lookup is not there, a state set on a gone door is still lost");
        return;
    }
    Patch::begin();
    Patch::hook(g_origLookup, g_lookup, &lookup, "script name lookup");
    if (Patch::commit())
    {
        LOG("Script names: a name whose object is gone is looked up again, a door unlocked meanwhile stays unlocked");
    }
}

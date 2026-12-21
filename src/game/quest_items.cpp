#include "game/quest_items.h"

#include "log.h"
#include "patch.h"
#include "sacred/address.h"
#include "sacred/object.h"
#include "sig.h"

#include <cstdint>
#include <cstring>

// The list is a vector of (item, key) at the start of a cInventoryEntry, one per player (the 32 entries of the
// inventory manager *0x00AD4448, 0x1180 bytes each). Its search (ENG 005D8490, thiscall (item, key), ret 8) is true
// when an entry has the item or the key: `cmp [ecx], edi; je yes; cmp [ecx+4], esi; je yes`. Most callers ask with the
// key 0, and so does addMainQuestItem (ENG 005D8280), whose inline copy of the search compares the keys with a
// register holding 0 before it adds an item (else it logs "Already has mainQuestItem"). Items are added with the key
// 0 when they have none (the script command's argument, an object's key of 0 or -1).
namespace
{
    struct QuestItem
    {
        uint32_t item;
        uint32_t key;
    };

    struct QuestItemList
    {
        QuestItem* begin;
        QuestItem* end;
    };

    using HasFn = bool(__fastcall*)(QuestItemList* list, void* edx, uint32_t item, uint32_t key);
    HasFn g_origHas = nullptr;
    uintptr_t g_has = 0;
    // addMainQuestItem's search: the key compare `cmp [edx+4], ebx; je had`, after the item compare.
    uintptr_t g_addKeyCompare = 0;

    // A savegame made while an item without a key was in the list lacks the quest items picked up after it: the
    // pickup (ENG 00558267, 0055923C, 004AAEFB) destroys the object whether the add took it or not, and the scripts'
    // own gift (CreateObj's tag 0x61, ENG 004868F6) makes none. What is left is the quest's script variable, which
    // the item's function set as it was taken. The quests below test the item by its name (the IF tag 0x3A) as it is
    // handed in; their functions are the same in every script set (bin\TYPE_NPC_*, NetScriptCamp). The keys are those
    // the game itself gives these items (savegames of finished quests hold them).
    struct Repair
    {
        uint32_t quest;
        const char* var;        // the quest's script variable
        uint32_t taken;         // its bits once the item is taken
        uint32_t handedIn;      // its bit once it is handed in, 0 where the quest ends with that
        uint32_t item;          // the item's type
        uint32_t key;           // the key of its name, res:<key>
    };
    constexpr Repair kRepairs[] = {
        // Where is the Blacksmith?: drop154 lays res:17630, take154 sets bit 4, exit154 bit 5.
        {154, "154", 1u << 4, 1u << 5, 1749, 17630},
        // The Book of Wisdom: drop204 lays res:17640, take204 sets bit 2; exit204 ends the quest and gives the
        // class's reward only for the item.
        {204, "204", 1u << 2, 0, 4257, 17640},
        // Whispers in the Wind: take402 gives res:6029 and sets bit 2, the giver sets bit 3 as it takes the item.
        {402, "402", 1u << 2, 1u << 3, 6029, 6029},
        // The Painting: takeit601 gives res:6033 and sets bit 2 (bit 1: the quest taken), the giver sets bit 3.
        {601, "601", (1u << 1) | (1u << 2), 1u << 3, 6033, 6033},
    };

    // The script variables (a vector at ENG 00AB44D0, the interpreter's +0x7550): 0x24 bytes each, the name in lower
    // case and the value.
    struct ScriptVar
    {
        char name[0x20];
        int32_t value;
    };
    static_assert(sizeof(ScriptVar) == 0x24);
    struct ScriptVarList
    {
        ScriptVar* begin;
        ScriptVar* end;
    };

    // The quests (a vector at ENG 00AABF18): 0x124 bytes each, the id first, the state at +0x120 (1 set up, 4 taken,
    // 2 ended: won or lost).
    struct Quest
    {
        uint32_t id;
        uint8_t _04[0x120 - 4];
        uint32_t state;
    };
    static_assert(sizeof(Quest) == 0x124);
    struct QuestList
    {
        Quest* begin;
        Quest* end;
    };
    constexpr uint32_t kQuestTaken = 4, kQuestEnded = 2;

    constexpr uintptr_t kPlayerSize = 0x1180;
    constexpr uint32_t kPlayers = 32;

    Sacred::Thiscall<void(QuestItemList* list, uint32_t item, uint32_t key, uint32_t announce)> g_add{};
    Sacred::Global<uint8_t*> g_players{};
    Sacred::Global<ScriptVarList> g_vars{};
    Sacred::Global<QuestList> g_quests{};
    Sacred::Global<uint8_t> g_network{};
    // The savegame's loader (ENG 0061B6F0, thiscall (engine, "./SAVE/GAME%.2d.PAK", a) -> loaded, ret 8).
    Sacred::Thiscall<uint8_t(void* engine, const char* path, uint32_t a)> g_load{};
    decltype(g_load)::Ptr g_origLoad = nullptr;

    const Sig::Entry kSigs[] = {
        {"cInventoryEntry_hasMainQuestItem",
            "8B C1 33 D2 56 8B 08 8B 40 04 2B C1 57 C1 F8 03 74 19 8B 74 24 10 8B 7C 24 0C 39 39 74 14 39 71 04 74",
            0, Sig::Take::Match, &g_has},
        {"addMainQuestItemKeyCompare", "33 FF 2B C2 C1 F8 03 74 11 39 2A 74 52 39 5A 04 74 4D 47 83 C2 08 3B F8 72 EF",
            13, Sig::Take::Match, &g_addKeyCompare},
    };
    const Sig::Entry kRepairSigs[] = {
        {"cInventoryEntry_addMainQuestItem",
            "64 A1 00 00 00 00 6A FF 68 ?? ?? ?? ?? 50 64 89 25 00 00 00 00 83 EC 78 53 55 8B AC 24 90 00 00 00 56 8B F1 "
            "33 DB 57 66 83 BE 60 11 00 00 11",
            0, Sig::Take::Match, &g_add},
        {"questItemPlayers", "A1 ?? ?? ?? ?? 85 C0 75 ?? 56 68 08 30 02 00 E8", 1, Sig::Take::Abs32, &g_players},
        {"scriptVars", "8B 0D ?? ?? ?? ?? 8D 3C F6 C1 E7 02 8D 44 24 1C", 2, Sig::Take::Abs32, &g_vars},
        {"scriptQuests", "A1 ?? ?? ?? ?? 8B 8C 24 44 02 00 00 3B 08 74 10", 1, Sig::Take::Abs32, &g_quests},
        {"questItemNetworkGame", "38 1D ?? ?? ?? ?? 74 0A E8 ?? ?? ?? ?? 38 58 01 74 63 8B 4E 38", 2, Sig::Take::Abs32,
            &g_network},
        // Through the render thread's call to it (`lea eax, [esp+4]; push 0; push eax; mov ecx, esi; call load`): region
        // kills and spell zones hook the loader too, and a hooked function's first bytes no longer match.
        {"questItemSavegameLoad", "8D 44 24 04 6A 00 50 8B CE E8 ?? ?? ?? ?? 8B 4E 54 80 E5 FD", 10, Sig::Take::Rel32,
            &g_load},
    };

    bool __fastcall has(QuestItemList* list, void*, uint32_t item, uint32_t key)
    {
        for (const QuestItem* entry = list->begin; entry != list->end; ++entry)
        {
            if (entry->item == item || (key != 0 && entry->key == key))
            {
                return true;
            }
        }
        return false;
    }

    // The quest is taken and has not ended.
    bool questRunning(uint32_t id)
    {
        const QuestList& quests = *g_quests;
        for (const Quest* quest = quests.begin; quest && quest < quests.end; ++quest)
        {
            if (quest->id == id)
            {
                return (quest->state & (kQuestTaken | kQuestEnded)) == kQuestTaken;
            }
        }
        return false;
    }

    bool scriptVar(const char* name, int32_t& value)
    {
        const ScriptVarList& vars = *g_vars;
        for (const ScriptVar* var = vars.begin; var && var < vars.end; ++var)
        {
            if (_strnicmp(var->name, name, sizeof(var->name)) == 0)
            {
                value = var->value;
                return true;
            }
        }
        return false;
    }

    void repair()
    {
        Sacred::cObjectManager* objects = Sacred::cObjectManager::instance();
        Sacred::cCreature* hero = objects ? objects->hero() : nullptr;
        uint8_t* players = *g_players;
        if (!hero || !players || hero->id >= kPlayers)
        {
            return;
        }
        auto* list = reinterpret_cast<QuestItemList*>(players + hero->id * kPlayerSize);
        bool keyless = false;
        for (const QuestItem* entry = list->begin; entry && entry != list->end; ++entry)
        {
            keyless = keyless || entry->key == 0;
        }
        if (!keyless)
        {
            return;     // the save never had an item that blocked the others
        }
        for (const Repair& r : kRepairs)
        {
            int32_t bits = 0;
            if (!questRunning(r.quest) || !scriptVar(r.var, bits) || (bits & r.taken) != r.taken ||
                (bits & r.handedIn) != 0 || has(list, nullptr, r.item, r.key))
            {
                continue;
            }
            g_add(list, r.item, r.key, 0);
            LOG("Quest items: quest {}'s item {} was missing from the log book, it is back", r.quest, r.item);
        }
    }

    uint8_t __fastcall load(void* engine, void* edx, const char* path, uint32_t a)
    {
        const uint8_t loaded = g_origLoad(engine, edx, path, a);
        if ((loaded & 0xFF) && !*g_network)
        {
            repair();
        }
        return loaded;
    }
}

void QuestItems::install()
{
    if (Sig::resolve(kSigs) != 0 || !Patch::verify(g_addKeyCompare, {0x39, 0x5A, 0x04, 0x74, 0x4D}))
    {
        LOG("Quest items: the log book's quest item search is not there, a quest item without a key still blocks the "
            "ones after it");
        return;
    }
    Patch::begin();
    Patch::hook(g_origHas, g_has, &has, "cInventoryEntry::hasMainQuestItem");
    if (!Patch::commit())
    {
        return;
    }
    // Only the item is compared there: the key it asks with is always 0.
    const uint8_t nops[] = {0x90, 0x90, 0x90, 0x90, 0x90};
    if (!Patch::write(g_addKeyCompare, nops, sizeof(nops)))
    {
        return;
    }
    LOG("Quest items: a quest item without a key no longer blocks the ones after it");

    if (Sig::resolve(kRepairSigs) != 0)
    {
        LOG("Quest items: the savegame's or the scripts' code is not there, a savegame keeps the quest items it lost");
        return;
    }
    Patch::begin();
    Patch::hook(g_origLoad, g_load, &load, "savegame load");
    if (Patch::commit())
    {
        LOG("Quest items: a savegame gets back the quest items such an item kept out of the log book");
    }
}

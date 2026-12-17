#include "game/quest_items.h"

#include "log.h"
#include "patch.h"
#include "sig.h"

#include <cstdint>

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

    const Sig::Entry kSigs[] = {
        {"cInventoryEntry_hasMainQuestItem",
            "8B C1 33 D2 56 8B 08 8B 40 04 2B C1 57 C1 F8 03 74 19 8B 74 24 10 8B 7C 24 0C 39 39 74 14 39 71 04 74",
            0, Sig::Take::Match, &g_has},
        {"addMainQuestItemKeyCompare", "33 FF 2B C2 C1 F8 03 74 11 39 2A 74 52 39 5A 04 74 4D 47 83 C2 08 3B F8 72 EF",
            13, Sig::Take::Match, &g_addKeyCompare},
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
    if (Patch::write(g_addKeyCompare, nops, sizeof(nops)))
    {
        LOG("Quest items: a quest item without a key no longer blocks the ones after it");
    }
}

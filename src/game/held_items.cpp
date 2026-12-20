#include "game/held_items.h"

#include "log.h"
#include "patch.h"
#include "sig.h"

#include <cstdint>

// The IF tag 0x3A (ENG 004987B0, the case at 0049881F): the local hero's quest items (cInventoryEntry) hold the named
// key (ENG 00498860, hasMainQuestItem (0, key)); else the name's object (the name lookup, ENG 0049887B) has a type that
// the quest items hold (ENG 004988B4, hasMainQuestItem (type, 0)), wherever the object is; else the creature's slots
// and backpack hold an object of the key. The second answer is skipped: `test al, al; je` after the lookup becomes a
// `jmp` to the third.
namespace
{
    uintptr_t g_lookupTest = 0;

    const Sig::Entry kSigs[] = {
        {"heldTypeBranch", "8B 96 84 A8 00 00 8D 4C 24 1C 51 52 8B CE E8 ?? ?? ?? ?? 84 C0 74 3D 8B 44 24 1C", 21,
            Sig::Take::Match, &g_lookupTest},
    };
}

void HeldItems::install()
{
    if (Sig::resolve(kSigs) != 0 || !Patch::verify(g_lookupTest, {0x74, 0x3D}))
    {
        LOG("Held items: the scripts' item test is not there, an item lying in the world may still count as held");
        return;
    }
    if (Patch::value<uint8_t>(g_lookupTest, 0xEB))
    {
        LOG("Held items: an item counts as the hero's only where the hero holds it");
    }
}

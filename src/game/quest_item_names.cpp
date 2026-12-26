#include "game/quest_item_names.h"

#include "log.h"
#include "patch.h"
#include "sacred/address.h"
#include "sig.h"

#include <cstdint>

namespace
{
    // The name of an item type (ENG 00428830, thiscall on the type table (type), ret 4): the text's number from its
    // record's +20h. Both types' is their own number, a text no global.res has.
    Sacred::Thiscall<uint32_t(void* types, int32_t type)> g_name{};
    decltype(g_name)::Ptr g_origName = nullptr;
    constexpr int32_t kSkulls = 1330, kCarapaces = 1331;
    constexpr uint32_t kSkullText = 5095, kShellText = 5106;

    const Sig::Entry kSigs[] = {
        {"itemTypeName", "8B 44 24 04 85 C0 7E 11 3D 60 7E 00 00 7D 0A C1 E0 07 8B 44 08 20 C2 04 00 33 C0 C2 04 00", 0,
            Sig::Take::Match, &g_name},
    };

    uint32_t __fastcall name(void* types, void* edx, int32_t type)
    {
        const uint32_t text = g_origName(types, edx, type);
        if (type == kSkulls && text == static_cast<uint32_t>(kSkulls))
        {
            return kSkullText;
        }
        if (type == kCarapaces && text == static_cast<uint32_t>(kCarapaces))
        {
            return kShellText;
        }
        return text;
    }
}

void QuestItemNames::install()
{
    if (Sig::resolve(kSigs) != 0)
    {
        LOG("Quest item names: the item types' names are not there, two quests' items stay nameless");
        return;
    }
    Patch::begin();
    Patch::hook(g_origName, g_name, &name, "item type name");
    if (Patch::commit())
    {
        LOG("Quest item names: the skulls of New Potions and the carapaces of Special Flavor have names");
    }
}

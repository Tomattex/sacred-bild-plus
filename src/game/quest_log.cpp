#include "game/quest_log.h"

#include "game/language.h"
#include "game/script_state.h"
#include "sacred/address.h"
#include "sacred/object.h"

const QuestLog::Entry* QuestLog::entry(int32_t place)
{
    const auto* range = reinterpret_cast<const Entry* const*>(ScriptState::manager() + 0x424);
    return range[0] && place >= 0 && place < range[1] - range[0] ? range[0] + place : nullptr;
}

std::wstring QuestLog::title(int32_t place)
{
    const Entry* found = entry(place);
    if (!found)
    {
        return {};
    }
    return found->title & 0x80000000 ? Language::text(found->title & 0x7FFFFFFF) : Language::text(std::to_string(found->title).c_str());
}

int32_t QuestLog::followed(bool side)
{
    // Two numbers a player from +39Ch, by the id of the player's hero (1 to 16).
    auto* objects = Sacred::cObjectManager::instance();
    const Sacred::cCreature* hero = objects ? objects->hero() : nullptr;
    const uint32_t player = hero && hero->id >= 1 && hero->id <= 16 ? hero->id : 1;
    return *reinterpret_cast<const int32_t*>(ScriptState::manager() + 0x39C + player * 8 + (side ? 4 : 0));
}

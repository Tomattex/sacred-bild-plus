#include "game/companion_items.h"

#include "game/containers.h"
#include "game/ground_items.h"
#include "game/language.h"
#include "game/notices.h"
#include "game/own_text.h"
#include "game/sound_events.h"
#include "game/ui_draw.h"
#include "game/ui_state.h"
#include "log.h"
#include "patch.h"
#include "sacred/address.h"
#include "sacred/mouse.h"
#include "sacred/object.h"
#include "sacred/text.h"
#include "sacred/ui.h"
#include "sig.h"

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <cwchar>
#include <iterator>
#include <string>

namespace
{
    using namespace Sacred;

    // The tooltip of a portrait, "Health: 506/ 684" (ENG 006D80D7: thiscall on the interface's manager (x, y, text, object, flags, show)),
    // the stats of whose portrait it is in esi.
    struct String
    {
        const wchar_t *begin, *end, *room;
    };
    using TooltipFn = uint32_t(__fastcall*)(cUI_Manager* manager, void* edx, int x, int y, const String* text, uint32_t object, uint32_t flags, uint32_t show);
    uintptr_t g_tooltipCall = 0, g_tooltip = 0;
    // What a creature has in one of its nineteen places (00556F50, thiscall (place)).
    Thiscall<uint32_t(const cCreature* creature, uint32_t place)> g_worn{};
    // Whether a creature may use an item (0054ABE0, thiscall (item, kindOnly)); asked as an item is given to a portrait (006D67DD).
    using MayUseFn = uint32_t(__fastcall*)(cCreature* creature, void* edx, uint32_t item, uint32_t kindOnly);
    uintptr_t g_mayUseCall = 0, g_mayUse = 0;
    // Before it (006D6FCA, thiscall on the portraits' window (which)): whether a companion can hold what is on the cursor at all.
    using MayHoldFn = uint32_t(__fastcall*)(const uint8_t* window, void* edx, uint32_t which);
    uintptr_t g_mayHoldCall = 0, g_mayHold = 0;
    // The text of a creature's name, as fight_notices.cpp's.
    Thiscall<uint32_t(const cCreature* creature)> g_nameOf{};

    constexpr const char* kTooltip = "8D 54 24 24 6A 01 68 09 02 00 00 53 52 50 51 E8 ?? ?? ?? ?? 8B C8 E8";
    constexpr const char* kMayUse = "8B 50 04 55 52 8B CE E8 ?? ?? ?? ?? 84 C0 0F 84";
    constexpr const char* kMayHold = "56 8B CB E8 ?? ?? ?? ?? 84 C0 74 0C 56 8B CB E8";
    const Sig::Entry kSigs[] = {
        {"portraitTooltipCall", kTooltip, 22, Sig::Take::Match, &g_tooltipCall},
        {"portraitTooltip", kTooltip, 23, Sig::Take::Rel32, &g_tooltip},
        {"creatureWorn", "57 6A 0C 8B CE E8 ?? ?? ?? ?? 8B 0D ?? ?? ?? ?? 50 89 44 24 14 E8", 6, Sig::Take::Rel32, &g_worn},
        {"companionMayUseCall", kMayUse, 7, Sig::Take::Match, &g_mayUseCall},
        {"companionMayUse", kMayUse, 8, Sig::Take::Rel32, &g_mayUse},
        {"companionMayHoldCall", kMayHold, 3, Sig::Take::Match, &g_mayHoldCall},
        {"companionMayHold", kMayHold, 4, Sig::Take::Rel32, &g_mayHold},
        {"companionNameText", "56 8B F1 8B 46 3C 85 C0 75 24 8B 46 10 8B 0D ?? ?? ?? ?? 50 E8 ?? ?? ?? ?? 85 C0 74 11 8B 4E 10 51 8B 0D ?? ?? ?? ?? E8 "
                              "?? ?? ?? ?? 5E C3 8B 46 3C 5E C3", 0, Sig::Take::Match, &g_nameOf},
    };
    template <class T>
    T at(const void* base, size_t offset)
    {
        T value;
        std::memcpy(&value, static_cast<const uint8_t*>(base) + offset, sizeof(value));
        return value;
    }

    template <class... Args>
    void refuse(OwnText::Id id, const cCreature* companion, Args... args)
    {
        cTextResources* texts = cTextResources::instance();
        const wchar_t* const* name = texts ? texts->text(g_nameOf(companion)) : nullptr;
        if (!name || !*name)
        {
            return;
        }
        wchar_t text[256];
        std::swprintf(text, std::size(text), OwnText::get(id), *name, args...);
        SoundEvents::refused();
        Notices::answer(text);
    }

    // What an item asks (its record at +118h: a byte each) and the companion's own numbers (the stats at +3A8h).
    void refuseFor(const cCreature* companion, const cObject* item)
    {
        struct Need
        {
            size_t asked, own;
            const char* name;
        };
        constexpr Need kNeeds[] = {{0x14, 0x3FE, "1070"}, {0x15, 0x3B8, "1090"}, {0x18, 0x3BA, "1091"}, {0x16, 0x3BC, "1092"}, {0x17, 0x3C2, "1095"}};
        constexpr size_t kRecord = 0x118, kSkill = 0x1A, kSkillLevel = 0x1B, kSkills = 0x3A8 + 0x24, kPoints = 0x3A8 + 0x2C, kItems = 0x3A8 + 0x34;
        for (const Need& need : kNeeds)
        {
            const int asked = at<uint8_t>(item, kRecord + need.asked), own = at<uint16_t>(companion, need.own);
            if (asked > own)
            {
                refuse(OwnText::Id::companionNeeds, companion, Language::text(need.name).c_str(), asked, own);
                return;
            }
        }
        const uint8_t skill = at<uint8_t>(item, kRecord + kSkill), level = at<uint8_t>(item, kRecord + kSkillLevel);
        int own = 0;
        for (size_t i = 0; i < 8; ++i)
        {
            if (at<uint8_t>(companion, kSkills + i) == skill)
            {
                own = at<uint8_t>(companion, kPoints + i) + at<uint8_t>(companion, kItems + i);
            }
        }
        const std::wstring name = Language::text(std::to_string(9399 + skill).c_str());
        if (skill && level > own && !name.empty())
        {
            refuse(OwnText::Id::companionNeeds, companion, name.c_str(), static_cast<int>(level), own);
        }
        else
        {
            refuse(OwnText::Id::companionKind, companion);
        }
    }

    uint32_t __fastcall mayUse(cCreature* companion, void*, uint32_t id, uint32_t kindOnly)
    {
        const auto ask = reinterpret_cast<MayUseFn>(g_mayUse);
        const uint32_t answer = ask(companion, nullptr, id, kindOnly);
        cObjectManager* objects = (answer & 0xFF) ? nullptr : cObjectManager::instance();
        if (const cObject* item = objects ? objects->object(id) : nullptr)
        {
            if (ask(companion, nullptr, id, 1) & 0xFF)
            {
                refuseFor(companion, item);
            }
            else
            {
                refuse(OwnText::Id::companionKind, companion);
            }
        }
        return answer;
    }

    uint32_t __fastcall mayHold(const uint8_t* window, void*, uint32_t which)
    {
        const uint32_t answer = reinterpret_cast<MayHoldFn>(g_mayHold)(window, nullptr, which);
        const cMouse* mouse = (answer & 0xFF) ? nullptr : cMouse::instance();
        cObjectManager* objects = mouse && mouse->heldItem ? cObjectManager::instance() : nullptr;
        // The cursor's: the kind of what it holds (1: an item), the item's category, its id.
        constexpr uint16_t kItem = 1, kWeapon = 5;
        constexpr size_t kEntry = 0x194, kId = 0x154;
        if (objects && at<uint16_t>(mouse->heldItem, 0) == kItem)
        {
            if (const auto* companion = static_cast<const cCreature*>(objects->object(at<uint32_t>(window, kId + kEntry * (which & 0xFFFF)))))
            {
                refuse(at<uint16_t>(mouse->heldItem, 2) == kWeapon ? OwnText::Id::companionKind : OwnText::Id::companionOnly, companion);
            }
        }
        return answer;
    }

    // Whether the hero hired a creature: his followers are nine bytes each, the id first and at +8 whether he did.
    bool hired(const cCreature* hero, const cCreature* whose)
    {
        constexpr size_t kList = 0x39C, kFollower = 9, kHired = 8, kMost = 100;
        const auto begin = hero ? at<uintptr_t>(hero, kList) : 0, end = hero ? at<uintptr_t>(hero, kList + 4) : 0;
        for (size_t i = 0; begin && begin + (i + 1) * kFollower <= end && i < kMost; ++i)
        {
            const void* follower = reinterpret_cast<const void*>(begin + i * kFollower);
            if (at<uint32_t>(follower, 0) == whose->id)
            {
                return at<uint8_t>(follower, kHired) != 0;
            }
        }
        return false;
    }

    uint32_t __stdcall tooltip(const uint8_t* stats, cUI_Manager* manager, int x, int y, const String* text, uint32_t object, uint32_t flags, uint32_t show)
    {
        constexpr size_t kStats = 0x3A8;
        const auto* whose = reinterpret_cast<const cCreature*>(stats - kStats);
        cObjectManager* objects = cObjectManager::instance();
        const cMouse* mouse = cMouse::instance();
        cObject* items[2];
        size_t count = 0;
        std::wstring all(text->begin, text->end);
        const auto hint = [&](OwnText::Id id) { all += std::wstring(L"\n\\cFFA0A0A0") + OwnText::get(id); };
        if (!objects || !mouse)
        {
            return reinterpret_cast<TooltipFn>(g_tooltip)(manager, nullptr, x, y, text, object, flags, show);
        }
        if (whose == objects->hero())
        {
            hint(OwnText::Id::portraitSelf);
        }
        else
        {
            // Name and level over the health.
            cTextResources* texts = cTextResources::instance();
            const wchar_t* const* name = texts ? texts->text(g_nameOf(whose)) : nullptr;
            all.insert(0, (name && *name ? std::wstring(*name) + L", " : std::wstring()) + Language::text("1070") + L" " + std::to_wstring(whose->level) + L"\n");
            constexpr uint32_t kHands[] = {12, 13};
            for (const uint32_t place : kHands)
            {
                if (cObject* item = objects->object(g_worn(whose, place)))
                {
                    items[count++] = item;
                }
            }
            if (hired(objects->hero(), whose))
            {
                if (objects->object(g_worn(whose, kHands[0])))
                {
                    hint(OwnText::Id::portraitTake);
                }
                hint(OwnText::Id::portraitGive);
            }
        }
        if (!count)
        {
            // Its right edge beside the portrait, 40h right of the game's place for its one line; the place is the middle.
            constexpr int kPortrait = 0x40, kEdges = 24;
            constexpr uint16_t kFont = 1;
            int width = 0;
            for (size_t at = 0; at < all.size();)
            {
                const size_t end = std::min(all.find(L'\n', at), all.size());
                std::wstring line = all.substr(at, end - at);
                constexpr size_t kColor = 10;           // \cAARRGGBB
                for (size_t c; (c = line.find(L"\\c")) != std::wstring::npos;)
                {
                    line.erase(c, kColor);
                }
                width = std::max(width, UiDraw::textWidth(kFont, line.c_str()));
                at = end + 1;
            }
            const String shown{all.data(), all.data() + all.size(), all.data() + all.size() + 1};
            return reinterpret_cast<TooltipFn>(g_tooltip)(manager, nullptr, x + kPortrait - (width + kEdges) / 2, y, &shown, object, flags, show);
        }
        // Left of the portraits, and of the companion's values where they show.
        constexpr int kWidth = 410, kValues = 276;
        const int left = mouse->x - kWidth - (UiState::shown(cUI_Manager::Window::stats) ? kValues : 0);
        GroundItems::show(manager, items, count, left > 0 ? left : 0, mouse->y, std::move(all));
        return 0;
    }

    __declspec(naked) void tooltipStub()
    {
        __asm
        {
            pop eax
            push ecx
            push esi
            push eax
            jmp tooltip
        }
    }
}

void CompanionItems::install()
{
    const bool ok = Sig::resolve(kSigs) == 0;
    const bool shown = ok && Patch::redirectCall(g_tooltipCall, reinterpret_cast<const void*>(&tooltipStub));
    const bool asked = ok && Patch::redirectCall(g_mayUseCall, reinterpret_cast<const void*>(&mayUse)) &&
        Patch::redirectCall(g_mayHoldCall, reinterpret_cast<const void*>(&mayHold));
    LOG("Companions' items: shown {}, why one is refused {}", shown ? "on" : "off", asked ? "on" : "off");
}

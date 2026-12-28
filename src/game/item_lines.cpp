#include "game/item_lines.h"

#include "game/containers.h"
#include "game/hero_step.h"
#include "game/language.h"
#include "game/own_text.h"
#include "log.h"
#include "patch.h"
#include "sacred/address.h"
#include "sacred/object.h"
#include "sig.h"

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <cwchar>
#include <iterator>
#include <string>

namespace
{
    using namespace Sacred;

    template <class T>
    T at(const void* base, size_t offset)
    {
        T value;
        std::memcpy(&value, static_cast<const uint8_t*>(base) + offset, sizeof(value));
        return value;
    }

    // An item's record (its own at +118h, one of 82h bytes for each socket) has eight bonuses: whom it is for (a kind of enemy, flags),
    // which one, the hero's attribute that it grows with (1 to 6), and its value.
    constexpr size_t kBonuses = 8, kAgainst = 0x3A, kFlags = 0x3B, kEffect = 0x4A, kAttribute = 0x4C, kValue = 0x6A;
    constexpr size_t kRecord = 0x118, kSockets = 0x100, kSocket = 0x82, kSocketKinds = 0x124, kStats = 0x3A8;
    constexpr uint8_t kResistance = 0x80;
    struct Bonus
    {
        uint16_t effect;
        uint8_t against, flags, attribute;
        int16_t value;
    };
    Bonus bonusOf(const uint8_t* record, size_t i)
    {
        return {at<uint16_t>(record, kEffect + 4 * i), record[kAgainst + 2 * i], record[kFlags + 2 * i], record[kAttribute + 4 * i],
            at<int16_t>(record, kValue + 2 * i)};
    }

    // The writer of a bonus's line (ENG 005C4450, thiscall (where to write, the record, which bonus, the texts)); the description
    // (005C5360, thiscall (its text, a socket's record, 0, what to write)) calls it from nine places. Sacred Gear hooks the writer itself.
    Thiscall<uint32_t(cObject* item, wchar_t** to, const uint8_t* record, uint32_t bonus, void* texts)> g_line{};
    struct String
    {
        wchar_t *begin, *end, *room;
    };
    using DescribeFn = uint32_t(__fastcall*)(cObject* item, void* edx, String* text, const void* socket, uint32_t a, uint32_t what);
    uintptr_t g_describe = 0;
    DescribeFn g_origDescribe = nullptr;
    // The string's own appending (00592F80, thiscall (begin, end, its allocator)).
    Thiscall<uint32_t(String* text, const wchar_t* begin, const wchar_t* end, const void* allocator)> g_append{};
    // A bonus's value for a hero (00568C40, thiscall on his stats).
    Thiscall<float(const void* stats, const uint8_t* record, uint32_t bonus)> g_valueFor{};
    Global<uint32_t> g_difficulty{};
    // The two prices (005C582D: swprintf(to, "%s: %d (%d)\n", "Price", what a merchant pays or takes, the worth)).
    uintptr_t g_pricesCall = 0;
    // Whether the item is the hero's (ENG 0059FE80, thiscall (item)): what a merchant pays for it, else what he takes. So is one that lies on
    // the ground while its description is asked for.
    uintptr_t g_ownsCall = 0;
    Thiscall<uint8_t(cCreature* who, const cObject* item)> g_owns{};
    const cObject* g_found = nullptr;
    uint8_t __fastcall owns(cCreature* who, void*, const cObject* item) { return item == g_found ? 1 : g_owns(who, item); }

    constexpr size_t kDescribeSize = 0x1B00;
    constexpr const char* kPrices = "8B 54 24 10 51 55 50 68 ?? ?? ?? ?? 52 E8 ?? ?? ?? ?? 83 C4 14 EB 1B E8";
    const Sig::Entry kSigs[] = {
        {"itemDescription", "6A FF 64 A1 00 00 00 00 68 ?? ?? ?? ?? 50 B8 F4 20 00 00 64 89 25 00 00 00 00 E8 ?? ?? ?? ?? 53 55 56 8B B4 24 14 21 00 00", 0,
            Sig::Take::Match, &g_describe},
        {"itemBonusLine", "EB 36 53 8D 44 24 58 52 8D 4C 24 18 50 51 8B CD E8", 17, Sig::Take::Rel32, &g_line},
        {"itemPrices", kPrices, 13, Sig::Take::Match, &g_pricesCall},
        {"itemOwnsCall", "57 8B CE E8 ?? ?? ?? ?? 8B 0D ?? ?? ?? ?? 84 C0", 3, Sig::Take::Match, &g_ownsCall},
        {"itemOwns", "57 8B CE E8 ?? ?? ?? ?? 8B 0D ?? ?? ?? ?? 84 C0", 4, Sig::Take::Rel32, &g_owns},
        {"stringAppend", "8D 4C 24 27 88 44 24 27 8B 84 24 D8 00 00 00 51 52 50 8B CE E8", 21, Sig::Take::Rel32, &g_append},
        {"itemBonusFor", "8B 54 24 04 56 D9 05 ?? ?? ?? ?? 85 D2 8B F1 0F 84 ?? ?? ?? ?? 8B 44 24 0C", 0, Sig::Take::Match, &g_valueFor},
        {"itemLinesDifficulty", "8B 0D ?? ?? ?? ?? 33 C0 8D 51 FF 83 FA 03 77 21 FF 24 95", 2, Sig::Take::Abs32, &g_difficulty},
    };

    cCreature* hero()
    {
        cObjectManager* objects = cObjectManager::instance();
        return objects ? objects->hero() : nullptr;
    }

    struct Rare
    {
        uint16_t effect;
        OwnText::Id what;
    };
    constexpr Rare kRare[] = {{842, OwnText::Id::rareOwnLife}, {846, OwnText::Id::rareSplit}, {850, OwnText::Id::rareNight}, {851, OwnText::Id::rareDay},
        {852, OwnText::Id::rareTerror}, {853, OwnText::Id::rareSight}, {855, OwnText::Id::rareFlyers}, {858, OwnText::Id::rareSpells},
        {861, OwnText::Id::rareNoStun}, {862, OwnText::Id::rareStun}, {863, OwnText::Id::rareUndead}, {866, OwnText::Id::rareGoldShield},
        {867, OwnText::Id::rareWounds}, {868, OwnText::Id::rarePotions}};
    const Rare* rare(uint16_t effect)
    {
        const Rare* found = std::ranges::find(kRare, effect, &Rare::effect);
        return found != std::end(kRare) ? found : nullptr;
    }
    // As the game asks for Alt, whatever stands before Windows there.
    bool altHeld()
    {
        using KeyFn = SHORT(WINAPI*)(int key);
        static const auto s_key = reinterpret_cast<KeyFn>(Patch::importTarget("USER32.dll", "GetAsyncKeyState"));
        return s_key && (s_key(VK_MENU) & 0x8000) != 0;
    }

    // Against a kind of enemy only these count: the hits read 801 to 810 and the rare ones for their opponent, the hero's own values
    // leave such bonuses out (ENG 0057A55A).
    bool deadAgainst(uint16_t effect) { return effect >= 811 && effect < 840; }

    // Puts a text in before the line's end.
    void addToLine(wchar_t*& end, const wchar_t* text)
    {
        const bool newline = end[-1] == L'\n';
        wchar_t* to = newline ? end - 1 : end;
        const size_t length = std::wcslen(text);
        std::wmemcpy(to, text, length);
        end = to + length;
        if (newline)
        {
            *end++ = L'\n';
        }
        *end = 0;
    }

    // In lines no wider than the others.
    std::wstring explanation(const std::wstring& text)
    {
        constexpr size_t kWide = 46;
        std::wstring lines;
        for (size_t at = 0; at < text.size();)
        {
            size_t end = text.size() - at <= kWide ? text.size() : text.rfind(L' ', at + kWide);
            end = end == std::wstring::npos || end <= at ? text.size() : end;
            lines += L"\\cffafafaf   " + text.substr(at, end - at) + L"\n";
            at = end + 1;
        }
        return lines;
    }

    void finish(wchar_t* begin, wchar_t*& end, const Bonus& bonus, const uint8_t* record, uint32_t index)
    {
        wchar_t text[64];
        if (bonus.against && deadAgainst(bonus.effect))
        {
            end = begin;
            *end = 0;
            return;
        }
        if (bonus.effect >= 801 && bonus.effect <= 804 && (bonus.flags & kResistance) && !bonus.attribute)
        {
            for (wchar_t* c = end; c > begin; --c)
            {
                if (c[-1] == L'%')
                {
                    std::wmemmove(c - 1, c, static_cast<size_t>(end - c) + 1);
                    --end;
                    break;
                }
            }
        }
        const cCreature* who = hero();
        if (bonus.effect >= 801 && bonus.effect <= 810 && bonus.attribute >= 1 && bonus.attribute <= 6 && who)
        {
            const float value = g_valueFor(reinterpret_cast<const uint8_t*>(who) + kStats, record, index);
            std::swprintf(text, std::size(text), L" (%+ld)", std::lround(value));
            addToLine(end, text);
        }
        constexpr uint16_t kLeech = 841;
        if (const uint32_t difficulty = *g_difficulty; bonus.effect == kLeech && difficulty >= 1 && difficulty <= 4)
        {
            constexpr int kShare[] = {100, 80, 70, 60, 50};
            wchar_t here[48];
            std::swprintf(here, std::size(here), OwnText::get(OwnText::Id::leechHere), static_cast<int>(std::lround(bonus.value * kShare[difficulty] / 100.0f)));
            std::swprintf(text, std::size(text), L" (%s)", here);
            addToLine(end, text);
        }
        if (const Rare* what = rare(bonus.effect); what && altHeld())
        {
            const std::wstring line = explanation(OwnText::get(what->what));
            std::wmemcpy(end, line.c_str(), line.size() + 1);
            end += line.size();
        }
    }

    uint32_t __fastcall line(cObject* item, void*, wchar_t** to, const uint8_t* record, uint32_t bonus, void* texts)
    {
        wchar_t* const begin = *to;
        const uint32_t result = g_line(item, to, record, bonus, texts);
        if (*to > begin && record && bonus < kBonuses)
        {
            finish(begin, *to, bonusOf(record, bonus), record, bonus);
        }
        return result;
    }

    // Better than its worth is only what a merchant takes: he pays less for all he buys.
    int __cdecl prices(wchar_t* to, const wchar_t*, const wchar_t*, int price, int worth)
    {
        wchar_t text[128];
        std::swprintf(text, std::size(text), OwnText::get(price < worth ? OwnText::Id::priceSell : OwnText::Id::priceBuy), price, worth);
        const std::wstring line = std::wstring(text) + L"\n";
        std::wmemcpy(to, line.c_str(), line.size() + 1);
        return static_cast<int>(line.size());
    }

    // The names of what the sockets hold, and whether something here can be explained.
    std::wstring more(const cObject* item)
    {
        std::wstring text;
        bool explained = false;
        const auto note = [&](const uint8_t* record)
        {
            for (size_t i = 0; i < kBonuses; ++i)
            {
                explained = explained || rare(at<uint16_t>(record, kEffect + 4 * i)) != nullptr;
            }
        };
        const auto* bytes = reinterpret_cast<const uint8_t*>(item);
        note(bytes + kRecord);
        const auto begin = at<uintptr_t>(item, kSockets), end = at<uintptr_t>(item, kSockets + 4);
        const size_t count = begin && end > begin ? std::min((end - begin) / kSocket, kBonuses) : 0;
        for (size_t i = 0; i < count; ++i)
        {
            const auto* record = reinterpret_cast<const uint8_t*>(begin + i * kSocket);
            const uint32_t type = at<uint32_t>(record, 0);
            if (!type)
            {
                continue;
            }
            note(record);
            const std::wstring name = Containers::typeName(type);
            if (!name.empty())
            {
                constexpr uint32_t kColors[] = {0xFFD8D8D8, 0xFFD08A50, 0xFFD0D8E0, 0xFFFFC840};    // none, bronze, silver, gold
                const uint8_t kind = bytes[kSocketKinds + i];
                wchar_t line[200];
                std::swprintf(line, std::size(line), OwnText::get(OwnText::Id::socketHolds), name.c_str());
                wchar_t color[16];
                std::swprintf(color, std::size(color), L"\\c%08x", kColors[kind < std::size(kColors) ? kind : 0]);
                text += color + std::wstring(line) + L"\n";
            }
        }
        if (explained && !altHeld())
        {
            text += L"\\cff808080" + std::wstring(OwnText::get(OwnText::Id::rareHint)) + L"\n";
        }
        return text;
    }

    uint32_t __fastcall describe(cObject* item, void* edx, String* text, const void* socket, uint32_t a, uint32_t what)
    {
        const uint32_t result = g_origDescribe(item, edx, text, socket, a, what);
        // Armor and weapons hand on their own record.
        constexpr uint32_t kOneSocket = 0x20;
        if ((!socket || socket == reinterpret_cast<const uint8_t*>(item) + kRecord) && !(what & kOneSocket) && text)
        {
            if (std::wstring lines = more(item); !lines.empty())
            {
                // The description ends without a line's end if a hint is its last.
                if (text->end > text->begin && text->end[-1] != L'\n')
                {
                    lines.insert(0, L"\n");
                }
                const uint8_t allocator = 0;
                g_append(text, lines.c_str(), lines.c_str() + lines.size(), &allocator);
            }
        }
        return result;
    }

    bool redirectLines()
    {
        size_t found = 0;
        for (uintptr_t site = g_describe; site < g_describe + kDescribeSize; ++site)
        {
            if (*reinterpret_cast<const uint8_t*>(site) == 0xE8 && site + 5 + *reinterpret_cast<const int32_t*>(site + 1) == g_line.address)
            {
                found += Patch::redirectCall(site, reinterpret_cast<const void*>(&line)) ? 1 : 0;
            }
        }
        return found == 9;
    }

    // --- Three errors beside the lines. ---

    // The recomputation of the hero's stats goes by a table of the effects from 801 on (ENG 0057A5AC): 868, Find Additional Potions, goes to
    // what does nothing (30), the others that are looked up as they are needed to 20, which marks that there is one.
    uintptr_t g_effectCases = 0;
    // What an item takes from the hero's pace (005C8B00, thiscall (walking, striking)): for the cannon nothing does.
    uintptr_t g_slows = 0;
    using SlowsFn = uint32_t(__fastcall*)(cObject* item, void* edx, float* walking, float* striking);
    SlowsFn g_origSlows = nullptr;
    const Sig::Entry kErrorSigs[] = {
        {"itemEffectCases", "8A 88 ?? ?? ?? ?? FF 24 8D ?? ?? ?? ?? F6 44 5E 3B 80 D9 44 24 14", 2, Sig::Take::Abs32, &g_effectCases},
        {"itemSlows", "56 8B F1 8B 0D ?? ?? ?? ?? 57 E8 ?? ?? ?? ?? 8B F8 85 FF 0F 84 ?? ?? ?? ?? 8B 46 10 8B 0D ?? ?? ?? ?? 50 E8 ?? ?? ?? ?? 84 C0 74 30", 0,
            Sig::Take::Match, &g_slows},
    };

    uint32_t __fastcall slows(cObject* item, void* edx, float* walking, float* striking)
    {
        const uint32_t result = g_origSlows(item, edx, walking, striking);
        constexpr uint32_t kCannon = 33;
        if (walking && Containers::category(item->type) == kCannon)
        {
            *walking = 0.0f;
        }
        return result;
    }

    bool errors()
    {
        if (Sig::resolve(kErrorSigs) != 0)
        {
            return false;
        }
        constexpr size_t kPotions = 868 - 801;
        const bool potions = Patch::verify(g_effectCases + kPotions, {30}) && Patch::verify(g_effectCases + kPotions - 1, {20}) &&
            Patch::value<uint8_t>(g_effectCases + kPotions, 20);
        Patch::begin();
        const bool hooked = Patch::hook(g_origSlows, g_slows, &slows, "item slows");
        return Patch::commit() && hooked && potions;
    }

    void nameUpgrades(cCreature*) { Containers::nameUpgrades(); }
}

void ItemLines::found(const cObject* item) { g_found = item; }

void ItemLines::install()
{
    const bool found = Sig::resolve(kSigs) == 0;
    bool lines = found && redirectLines() && Patch::redirectCall(g_ownsCall, reinterpret_cast<const void*>(&owns)) && Patch::redirectCall(g_pricesCall, reinterpret_cast<const void*>(&prices));
    if (lines)
    {
        Patch::begin();
        const bool hooked = Patch::hook(g_origDescribe, g_describe, &describe, "item description");
        lines = Patch::commit() && hooked;
    }
    HeroStep::before(&nameUpgrades);
    LOG("Item lines: the descriptions' {}, the potions' bonus and the cannon's pace {}", lines ? "completed" : "as they are", errors() ? "corrected" : "as they are");
}

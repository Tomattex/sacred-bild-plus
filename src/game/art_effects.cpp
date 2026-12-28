#include "game/art_effects.h"

#include "fmt.h"
#include "game/language.h"
#include "game/own_text.h"
#include "log.h"
#include "patch.h"
#include "sacred/address.h"
#include "sacred/object.h"
#include "sig.h"

#include <windows.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <cwchar>
#include <iterator>
#include <string>
#include <string_view>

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

    // The game's string (STLport: begin, end, end of storage).
    struct String
    {
        const wchar_t* begin;
        const wchar_t* end;
        const wchar_t* storage;
    };
    uintptr_t g_format = 0;     // cdecl (String*, const wchar_t* format, ...)
    Cdecl<wchar_t*(uint32_t bytes)> g_allocate{};

    std::wstring textOf(const String& s) { return s.begin && s.end > s.begin ? std::wstring(s.begin, s.end) : std::wstring(); }
    void assign(String* s, const std::wstring& text)
    {
        // It formats into a buffer of its own first, some 8000 letters long.
        reinterpret_cast<void(__cdecl*)(String*, const wchar_t*, ...)>(g_format)(s, L"%s", text.c_str());
    }

    // The description (ENG 005893B0, thiscall on the hero's stats: the art, the string, 1 for the next level too), asked by the arts'
    // page (006C2AE3) and by the taskbar (006E4BC1). It writes a head and then an art's lines at a level, one pass for the level that the
    // hero has and one for the next, by a switch over the arts whose cases all end at ENG 0058FF3C: `mov al, [esp+7Fh]; test al, al`.
    // There the lines are at esp+44h, the stats at esp+3Ch, the level at esp+10h and the art's id at ebp+8 (with a bow Multi-Hit's and
    // Hard Hit's are 1061 and 1062). The next pass begins with `inc [esp+10h]; jmp` at 0059001C.
    uintptr_t g_pageCall = 0, g_barCall = 0, g_end = 0, g_resume = 0, g_more = 0, g_again = 0;
    Thiscall<uint32_t(void* stats, uint32_t art, String* out, uint32_t flags)> g_describe{};

    // Records of the spells (ENG 004D2310) and the weapon arts (ENG 004D1AF0); a spell's value at a level (004D26B0: which, the level),
    // held at its cap; an art's level in play (00580A10: the art, where it goes, 0); a time at a level with a bonus (00582A20).
    Cdecl<const uint8_t*(uint32_t art)> g_spell{}, g_weaponArt{};
    Thiscall<uint32_t(const void* record, uint32_t which, uint32_t level)> g_spellValue{};
    Thiscall<uint32_t(void* stats, uint32_t art, uint32_t* level, uint32_t a)> g_artOf{};
    Thiscall<float(void* stats, uint32_t art, uint32_t level, uint32_t bonus)> g_time{};
    // Whether it is day (ENG 0041BA60, thiscall on the renderer, 00417E70).
    Cdecl<void*()> g_renderer{};
    Thiscall<uint8_t(void* renderer)> g_isDay{};
    Global<uint32_t> g_difficulty{};

    // The statistics window's damage of the art on the right button (ENG 006A6550, stdcall-like: four pairs, the least, the most), which asks
    // the action bar for the art (006A65EE) and the hero for its level (006A65FF).
    Thiscall<void(void* unused, float* kinds, float* least, float* most)> g_artDamage{};
    uintptr_t g_askArtCall = 0, g_askLevelCall = 0, g_askFormCall = 0;
    Thiscall<uint32_t(void* bar, uint32_t slot)> g_slotArt{};
    struct Asked
    {
        bool on = false;
        uint32_t art = 0, level = 0;
    } g_asked;

    // And the art's form by day or night (006A6611, ENG 00552370, thiscall on the hero: the art, 0).
    Thiscall<uint32_t(const cCreature* hero, uint32_t art, uint32_t a)> g_formOf{};
    uint32_t __fastcall askedForm(const cCreature* hero, void*, uint32_t art, uint32_t a) { return g_asked.on ? g_asked.art : g_formOf(hero, art, a); }

    // The survival bonus that the window adds (006A8369): half of 100 (1 - 1 / (1 + (m - 1) / 120)) per cent, m the minutes survived.
    Cdecl<void*(uint32_t player)> g_playerOf{};
    Thiscall<uint32_t(void* player)> g_survived{};
    Cdecl<float(float least, float at, float half, float middle)> g_curve{};
    Global<float> g_survivalShare{};

    float survival(const cCreature* hero)
    {
        constexpr size_t kSetCounts = 0x4F8, kSets = 0x4F4;
        constexpr uint32_t kSet = 28;           // six pieces of it add 10 per cent, more by the difficulty
        void* player = g_playerOf(hero->id);
        float bonus = player ? g_curve(0.0f, static_cast<float>(g_survived(player) / 60), 120.0f, 50.0f) : 0.0f;
        const auto counts = at<const uint8_t*>(hero, kSetCounts);
        if (at<uint32_t>(hero, kSets) > kSet && counts && counts[kSet] >= 6)
        {
            constexpr float kFactors[] = {1.0f, 1.34f, 1.67f, 2.0f, 2.34f};
            bonus += 10.0f * (*g_difficulty < std::size(kFactors) ? kFactors[*g_difficulty] : 1.0f);
        }
        return bonus * *g_survivalShare * 0.01f;
    }

    uint32_t __fastcall askedArt(void* bar, void*, uint32_t slot) { return g_asked.on ? g_asked.art : g_slotArt(bar, slot); }
    uint32_t __fastcall askedLevel(void* stats, void*, uint32_t art, uint32_t* level, uint32_t a)
    {
        if (g_asked.on)
        {
            *level = g_asked.level;
            return 1;
        }
        return g_artOf(stats, art, level, a);
    }

    constexpr const char* kPassEnd = "8A 44 24 7F 84 C0 0F 84 ?? ?? ?? ?? 8A 44 24 53 84 C0";
    constexpr const char* kPage = "81 C1 A8 03 00 00 66 8B 02 6A 01 68 ?? ?? ?? ?? 50 E8";
    constexpr const char* kSpellFind = "55 E8 ?? ?? ?? ?? 55 8B F8 E8 ?? ?? ?? ?? 83 C4 08 3B FB 89 44 24 1C 74";
    constexpr const char* kValue = "50 6A 00 89 94 24 DC 00 00 00 E8 ?? ?? ?? ?? 8B 74 24 50 8D 4C 24 20";
    constexpr const char* kNight = "D9 5C 24 1C E8 ?? ?? ?? ?? 8B C8 E8 ?? ?? ?? ?? 84 C0 75 0A D9 44 24 1C DC C0 D9 5C 24 1C F7 85 F0 04 00 00 00 00 40 "
                                   "00 74 1C A1 ?? ?? ?? ??";
    constexpr const char* kAsk = "6A 01 8B CE E8 ?? ?? ?? ?? 50 8B CE E8 ?? ?? ?? ?? 8D 54 24 10 8B F0 6A 00 52 56 8B CB E8";
    constexpr const char* kForm = "6A 00 56 8B CD E8 ?? ?? ?? ?? 8B F8 8B CD 89 7C 24 14 E8";
    constexpr const char* kSurvival = "E8 ?? ?? ?? ?? 8B 40 14 50 E8 ?? ?? ?? ?? 83 C4 04 8B C8 E8 ?? ?? ?? ?? 8B C8 B8 89 88 88 88 F7 E1 C1 EA 05 89 54 24 20 89 "
                                      "6C 24 24 DF 6C 24 20 68 00 00 48 42 68 00 00 F0 42 51 D9 1C 24 55 E8 ?? ?? ?? ?? 8B 0D ?? ?? ?? ?? 83 C4 10 D8 0D";
    constexpr const char* kEmpty = "6A 10 C7 44 24 78 06 00 00 00 E8 ?? ?? ?? ?? 8D 48 10";
    const Sig::Entry kSigs[] = {
        {"artLinesEnd (ENG 0058FF3C)", kPassEnd, 0, Sig::Take::Match, &g_end},
        {"artLinesResume (ENG 0058FF42)", kPassEnd, 6, Sig::Take::Match, &g_resume},
        {"artLinesAgain", "8D 4C 24 44 E8 ?? ?? ?? ?? FF 44 24 10 E9", 9, Sig::Take::Match, &g_more},
        {"artLinesPass", "8D 4C 24 44 E8 ?? ?? ?? ?? FF 44 24 10 E9", 14, Sig::Take::Rel32, &g_again},
        {"artPageDescribes", kPage, 17, Sig::Take::Match, &g_pageCall},
        {"describeArt", kPage, 18, Sig::Take::Rel32, &g_describe},
        {"taskbarDescribes", "57 8B CE E8 ?? ?? ?? ?? 50 8D 8E A8 03 00 00 E8 ?? ?? ?? ?? 8B 44 24 34 8B 54", 15, Sig::Take::Match, &g_barCall},
        {"weaponArtRecordOf", kSpellFind, 2, Sig::Take::Rel32, &g_weaponArt},
        {"spellRecord", kSpellFind, 10, Sig::Take::Rel32, &g_spell},
        {"spellValueAt", kValue, 11, Sig::Take::Rel32, &g_spellValue},
        {"artTime", "83 EC 08 53 56 8B 74 24 14 57 56 C7 44 24 10 00 00 80 3F", 0, Sig::Take::Match, &g_time},
        {"formatString", "B8 08 40 00 00 E8 ?? ?? ?? ?? 8B 8C 24 10 40 00 00 8D 84 24 14 40 00 00", 0, Sig::Take::Match, &g_format},
        {"allocateString", kEmpty, 11, Sig::Take::Rel32, &g_allocate},
        {"rendererOf", kNight, 5, Sig::Take::Rel32, &g_renderer},
        {"isDay", kNight, 12, Sig::Take::Rel32, &g_isDay},
        {"difficultyLevel", kNight, 43, Sig::Take::Abs32, &g_difficulty},
        {"artDamage", "64 A1 00 00 00 00 6A FF 68 ?? ?? ?? ?? 50 8B 0D ?? ?? ?? ?? 64 89 25 00 00 00 00 83 EC 3C 53 55 56 57 E8 ?? ?? ?? ?? 8B E8 E8", 0,
            Sig::Take::Match, &g_artDamage},
        {"artDamageAsksArt", kAsk, 12, Sig::Take::Match, &g_askArtCall},
        {"artOfSlot", kAsk, 13, Sig::Take::Rel32, &g_slotArt},
        {"artDamageAsksLevel", kAsk, 29, Sig::Take::Match, &g_askLevelCall},
        {"levelOfTheArt", kAsk, 30, Sig::Take::Rel32, &g_artOf},
        {"artDamageAsksForm", kForm, 5, Sig::Take::Match, &g_askFormCall},
        {"formOfArt", kForm, 6, Sig::Take::Rel32, &g_formOf},
        {"playerStatistics", kSurvival, 10, Sig::Take::Rel32, &g_playerOf},
        {"survivedSeconds", kSurvival, 20, Sig::Take::Rel32, &g_survived},
        {"survivalCurve", kSurvival, 64, Sig::Take::Rel32, &g_curve},
        {"survivalShare", kSurvival, 79, Sig::Take::Abs32, &g_survivalShare},
    };

    // --- The hero's art ---

    // The arts that he knows, 22 bytes each: the id at +4, the level, the items' bonus, at +0Ah the time to regenerate, the hero's
    // skills' part included; over the speed for spells or weapon arts.
    constexpr size_t kArts = 0x102, kArtSize = 0x16, kSpellSpeed = 0xEE, kArtSpeed = 0xF2, kLevelInPlay = 0x56;
    struct Known
    {
        bool held = false;
        uint32_t level = 0, bonus = 0;
        float time = 0.0f;
    };
    Known knownOf(const void* stats, uint32_t art)
    {
        const auto begin = at<uintptr_t>(stats, kArts), end = at<uintptr_t>(stats, kArts + 4);
        for (uintptr_t a = begin; begin && a + kArtSize <= end; a += kArtSize)
        {
            const void* entry = reinterpret_cast<const void*>(a);
            if (at<uint16_t>(entry, 4) == art)
            {
                return {true, at<uint8_t>(entry, 6), at<uint8_t>(entry, 7), at<float>(entry, 0x0A)};
            }
        }
        return {};
    }

    // The time of an art's own record, as the hero's entry has it (ENG 00571080): where a weapon art makes a spell, ENG 00582A20 takes the
    // spell's.
    float timeAt(void* stats, uint32_t art, uint32_t level, uint32_t bonus)
    {
        const uint8_t* record = art >= 1000 ? g_weaponArt(art) : nullptr;
        if (!record)
        {
            return g_time(stats, art, level, bonus);
        }
        const auto of = [&](uint32_t l) { return at<float>(record, 0x40) + at<float>(record, 0x44) * static_cast<float>(l); };
        const float now = of(level), raised = of(level + bonus);
        return raised > now ? now + (raised - now) / 2.0f : now;
    }

    // --- A pass ---

    struct Pass
    {
        void* stats;
        const cCreature* creature;
        uint32_t art;           // as asked; `shown` as the game takes it, with a bow
        uint32_t shown, level;
        bool ahead;             // not the level that he has
        Known known;
        const uint8_t* spell;
        const uint8_t* weapon;

        float number(size_t base) const { return at<float>(weapon, base) + at<float>(weapon, base + 4) * static_cast<float>(level); }
        int whole(size_t base) const { return at<int32_t>(weapon, base) + at<int32_t>(weapon, base + 4) * static_cast<int>(level); }
        int effect(int k) const
        {
            return static_cast<int16_t>(at<uint16_t>(spell, 0x42 + 4 * k) + at<uint16_t>(spell, 0x44 + 4 * k) * level);
        }
        int value(int j) const { return static_cast<int>(g_spellValue(spell, j, level) & 0xFFFF); }
        int cap(int j) const { return at<uint16_t>(spell, 0x82 + 2 * j); }
        int uncapped(int j) const { return static_cast<int16_t>(at<uint16_t>(spell, 0x76 + 4 * j) + at<uint16_t>(spell, 0x78 + 4 * j) * level); }
    };

    using Lines = std::vector<std::wstring>;

    Lines split(const std::wstring& text)
    {
        Lines lines;
        size_t from = 0;
        for (size_t to; (to = text.find(L'\n', from)) != std::wstring::npos; from = to + 1)
        {
            lines.push_back(text.substr(from, to - from));
        }
        lines.push_back(text.substr(from));
        return lines;
    }
    std::wstring join(const Lines& lines)
    {
        std::wstring text;
        for (const std::wstring& line : lines)
        {
            text += (text.empty() ? L"" : L"\n") + line;
        }
        return text;
    }

    std::wstring T(const char* key) { return Language::text(key); }
    constexpr const char* kLevelText = "1070";
    constexpr const char* kReachText = "1083";
    constexpr const char* kDamageText = "1085";
    constexpr const char* kDurationText = "1097";
    constexpr const char* kPercentDamageText = "1116";
    constexpr const char* kTimeText = "1107";

    std::wstring* lineOf(Lines& lines, const std::wstring& label)
    {
        const auto found = std::find_if(lines.begin(), lines.end(), [&](const std::wstring& l) { return !label.empty() && l.starts_with(label); });
        return found == lines.end() ? nullptr : &*found;
    }

    // The arts that a strong foe withstands: its level against 0.4 of the hero's and 5 of the art's (ENG 0051D96A),
    // or the zones' 5 L + 3, which leave bosses alone (0059FCFD).
    void upToLevel(const Pass& p, Lines& lines)
    {
        switch (p.art)
        {
        case 19: case 25: case 36: case 40: case 1031:
        {
            const int most = static_cast<int>(at<uint16_t>(p.creature, 0x3FE) * 0.4f) + 5 * static_cast<int>(p.level);
            lines.push_back(Fmt::format(L"{}: {}", OwnText::get(OwnText::Id::artUpToLevel), most));
            break;
        }
        case 16: case 1053:
            lines.push_back(Fmt::format(L"{}: {}", OwnText::get(OwnText::Id::artUpToLevelNoBoss), 5 * p.level + 3));
            break;
        default:
            break;
        }
    }

    // The first line, where the game takes another art's time: a weapon art that makes a spell, Hard Hit with a bow, and the levels that
    // the wheel shows.
    void regeneration(const Pass& p, Lines& lines, bool wheel)
    {
        const bool casts = p.art >= 1000 && p.spell, bow = p.shown != p.art && p.shown == 1062;
        if (lines.empty() || !(bow || ((casts || wheel) && p.ahead)))
        {
            return;
        }
        const float speed = at<float>(p.stats, p.art < 999 || p.art == 1019 ? kSpellSpeed : kArtSpeed);
        const std::wstring label = T(kTimeText);
        if (!(speed > 0.01f) || label.empty() || !lines[0].starts_with(label))
        {
            return;
        }
        float time = timeAt(p.stats, p.art, p.level, 0);
        if (p.known.held)
        {
            const float now = timeAt(p.stats, p.art, p.known.level, p.known.bonus);
            const uint32_t in = p.level > p.known.bonus ? p.level - p.known.bonus : p.level;
            time = now > 1e-6f ? p.known.time * timeAt(p.stats, p.art, in, p.known.bonus) / now : p.known.time;
        }
        lines[0] = Fmt::format(L"{}: {:.1f}s", label, time / speed);
    }

    // The arts whose damage is a share of the weapon's: the least and the most with the one in hand, after the per cent.
    void weaponDamage(const Pass& p, Lines& lines)
    {
        const uint32_t a = p.art;
        const bool strikes = (a >= 1000 && a <= 1004) || (a >= 1008 && a <= 1010) || a == 1012 || a == 1017 || a == 1020 || (a >= 1038 && a <= 1041) ||
            (a >= 1057 && a <= 1080) || a == 1083 || a == 1084 || (a >= 1090 && a <= 1093);
        std::wstring* line = strikes ? lineOf(lines, T(kPercentDamageText) + L": ") : nullptr;
        cObjectManager* objects = cObjectManager::instance();
        if (!line || line->back() != L'%' || !objects || objects->hero() != p.creature)
        {
            return;
        }
        float kinds[16] = {}, least = 0.0f, most = 0.0f;
        g_asked = {true, a, p.level};
        g_artDamage(nullptr, kinds, &least, &most);
        g_asked.on = false;
        const float raised = 1.0f + survival(p.creature);
        least = std::floor(least * raised + 0.5f);
        most = std::floor(most * raised + 0.5f);
        if (most >= 1.0f && most < 1e7f)
        {
            *line += Fmt::format(L" ({} - {})", static_cast<int>(least), static_cast<int>(most));
        }
    }

    // Values that have come to their cap.
    void atCap(const Pass& p, Lines& lines)
    {
        constexpr wchar_t kMark[] = L" (max.)";
        const auto mark = [&](int number)
        {
            const std::wstring digits = std::to_wstring(number);
            for (size_t i = lines.size(); i-- > 1;)
            {
                std::wstring& line = lines[i];
                const size_t colon = line.rfind(L": ");
                if (colon == std::wstring::npos)
                {
                    continue;
                }
                size_t from = colon + 2;
                from += from < line.size() && line[from] == L'+';
                const size_t to = from + digits.size();
                if (line.compare(from, digits.size(), digits) == 0 && (to == line.size() || line[to] == L's' || line[to] == L'%'))
                {
                    line += kMark;
                    return;
                }
            }
        };
        if (p.art >= 1094 && p.art <= 1100)
        {
            if (p.weapon && p.number(0x50) >= 180.0f)
            {
                mark(180);
            }
            return;
        }
        for (int j = 0; p.spell && j < 3; ++j)
        {
            if (const int cap = p.cap(j); cap > 0 && p.uncapped(j) >= cap)
            {
                mark(cap);
            }
        }
    }

    // How long an art that holds one foe does so for one of the hero's level: less where that is above five times the art's (ENG 005B5C72).
    void againstLevel(const Pass& p, Lines& lines)
    {
        if (p.art != 18 && p.art != 19 && p.art != 1024 && p.art != 1025)
        {
            return;
        }
        const int foe = at<uint16_t>(p.creature, 0x3FE), five = 5 * static_cast<int>(p.level);
        std::wstring* line = lineOf(lines, T(kDurationText) + L": ");
        const std::wstring against = T("UI_STAT_AGAINST_LEVEL");
        if (!line || five >= foe || foe <= 0 || against.empty())
        {
            return;
        }
        const int seconds = std::wcstol(line->c_str() + T(kDurationText).size() + 2, nullptr, 10);
        *line += Fmt::format(L" ({} {}: {}s)", against, foe, seconds * five / foe);
    }

    // The night's form of the Vampiress (ENG 005128B3): twice as long when it is not day, and with a set's bonus by the difficulty. By
    // day in the open the sun takes a part of her health each four seconds, less the higher her skill Vampirism is (00560A60).
    void vampire(const Pass& p, Lines& lines)
    {
        void* renderer = g_renderer();
        const bool day = !renderer || (g_isDay(renderer) & 0xFF);
        float seconds = p.number(0x50) * (day ? 1.0f : 2.0f);
        if (at<uint32_t>(p.stats, 0x148) & 0x400000)
        {
            constexpr float kFactors[] = {1.0f, 1.34f, 1.67f, 2.0f, 2.34f};
            const uint32_t difficulty = *g_difficulty;
            seconds *= 1.4f * (difficulty < std::size(kFactors) ? kFactors[difficulty] : 1.0f);
        }
        if (std::wstring* line = lineOf(lines, T(kDurationText) + L": "))
        {
            *line = Fmt::format(L"{}: {}s", T(kDurationText), static_cast<int>(seconds));
        }
        constexpr uint8_t kVampirism = 20;
        uint32_t skill = 0;
        for (size_t i = 0; i < 8; ++i)
        {
            if (at<uint8_t>(p.stats, 0x24 + i) == kVampirism)
            {
                skill = std::min(255u, 0u + at<uint8_t>(p.stats, 0x2C + i) + at<uint8_t>(p.stats, 0x34 + i));
            }
        }
        const float share = static_cast<float>(p.level) / static_cast<float>(std::max(1u, p.level + skill));
        if (day && share > 0.03f)
        {
            const int fifth = p.creature->health / 5;
            lines.push_back(Fmt::format(L"{}: -{}", OwnText::get(OwnText::Id::artSunBurns), std::max(1, static_cast<int>(fifth * share * share))));
        }
    }

    // Each number of a line doubled, its colors (\cAARRGGBB) left alone.
    void twice(std::wstring& line)
    {
        std::wstring result;
        for (size_t i = 0; i < line.size();)
        {
            size_t to = i;
            if (line.compare(i, 2, L"\\c") == 0)
            {
                to = std::min(i + 10, line.size());
                result += line.substr(i, to - i);
            }
            else if (iswdigit(line[i]))
            {
                while (to < line.size() && iswdigit(line[to]))
                {
                    ++to;
                }
                result += std::to_wstring(2 * std::wcstol(line.substr(i, to - i).c_str(), nullptr, 10));
            }
            else
            {
                result += line[to++];
            }
            i = to;
        }
        line = result;
    }

    void correct(const Pass& p, Lines& lines)
    {
        const auto add = [&](const std::wstring& label, int value, const wchar_t* unit)
        {
            if (value && !label.empty())
            {
                lines.push_back(Fmt::format(L"{}: {}{}{}", label, value > 0 ? L"+" : L"", value, unit));
            }
        };
        const std::wstring duration = T(kDurationText);
        switch (p.art)
        {
        case 1:                             // Phase Shift: its first value is the steps of ten units that it tries
            if (std::wstring* line = p.spell ? lineOf(lines, T(kReachText) + L": ") : nullptr)
            {
                *line = Fmt::format(L"{}: {:.2f}m", T(kReachText), std::max(p.value(0) - 1, 0) * 10 * 0.02f);
                if (p.cap(0) > 0 && p.uncapped(0) >= p.cap(0))
                {
                    *line += L" (max.)";
                }
            }
            break;
        case 24: add(T("1167"), p.effect(5), L"%"); break;                      // Flameskin: the defense
        case 27: add(T("1166"), p.effect(4), L"%"); break;                      // Cataract of Agility: the attack
        case 37: add(T("1166"), 2 * p.effect(4), L"%"); break;                  // Quick as a Flash: it gives it twice (ENG 00526653, 00526716)
        case 30: add(T("INVENTAR_RES_PHYSICAL"), p.effect(6), L""); break;      // Shield Wall
        case 63:                            // Infernal Power: all of it twice too (005283E4, 005284AD), but its time
            for (size_t i = 1; i < lines.size(); ++i)
            {
                if (!lines[i].starts_with(duration + L": "))
                {
                    twice(lines[i]);
                }
            }
            break;
        case 62:                            // Call of Death: its second value, in thousandths; the game shows a tenth of the first, the seconds
            if (std::wstring* line = p.spell ? lineOf(lines, T("UI_MAX_DMGBONUS") + L": ") : nullptr)
            {
                *line = Fmt::format(L"{}: +{}%", T("UI_MAX_DMGBONUS"), (p.value(1) + 5) / 10);
            }
            break;
        case 7: case 42: case 1030: case 1044:
            lines.push_back(OwnText::get(OwnText::Id::artCuresPoison));
            break;
        case 1033:                          // Blood Kiss (ENG 005AF225): for five seconds a bleeding, the attack and the defense 1/w less
            if (p.weapon && lines.size() > 1)
            {
                const float w = std::max(p.number(0x50), 1.0f);
                const int left = static_cast<int>(100.0f - 100.0f / w + 0.5f);
                lines.resize(1);
                lines.push_back(Fmt::format(L"{}: {}/s", T(kDamageText), static_cast<int>(10.0f * w + 0.5f)));
                lines.push_back(Fmt::format(L"{}: {}%", T("UI_REDUCED_ATTACK"), left));
                lines.push_back(Fmt::format(L"{}: {}%", T("UI_REDUCED_DEFENSE"), left));
                lines.push_back(Fmt::format(L"{}: 5s", duration));
            }
            break;
        case 1034:                          // Awaken Dead (0051133D)
            if (p.weapon)
            {
                lines.push_back(Fmt::format(L"{}: {}s", duration, static_cast<int>(2.0f * p.number(0x50))));
                lines.push_back(OwnText::get(OwnText::Id::artEndsWithForm));
            }
            break;
        case 1022:
            if (p.weapon)
            {
                vampire(p, lines);
            }
            break;
        case 1023:                          // back to her day's form: it lasts for good ("Duration: 0s")
            lines.resize(1);
            break;
        case 1098: add(T("UT_FIREDMG_BONUS"), 2 * static_cast<int>(p.level), L"%"); break;      // the Daemon's forms (0057B57F)
        case 1099: add(T("UI_POI_DMG"), 2 * static_cast<int>(p.level), L"%"); break;
        case 1100: add(OwnText::get(OwnText::Id::artMagicDamage), 2 * static_cast<int>(p.level), L"%"); break;
        default: break;
        }
        // Ground Poison's and the Battle Daemon's have no unit.
        if (std::wstring* line = lineOf(lines, duration + L": "); line && iswdigit(line->back()))
        {
            *line += L"s";
        }
        // Labels without their colon ("Physical damage +20%"), and one that is a sentence ("Foe will be pushed back.: 15").
        for (size_t i = 1; i < lines.size(); ++i)
        {
            if (const size_t sign = lines[i].rfind(L" +"); p.art >= 1097 && p.art <= 1100 && sign != std::wstring::npos && sign && lines[i][sign - 1] != L':')
            {
                lines[i].insert(sign, L":");
            }
            if (const size_t dot = lines[i].find(L".: "); dot != std::wstring::npos)
            {
                lines[i].erase(dot, 1);
            }
        }
    }

    // --- The passes of a call ---

    struct Call
    {
        uint32_t art = 0;
        uint32_t passes = 0;
        uint32_t ahead = 1;         // how many levels on the second pass is
        ArtEffects::Blocks* blocks = nullptr;
    } g_call;
    uint32_t g_ahead = 1;           // for the stub

    void __cdecl passEnd(String* text, uint32_t shown, uint32_t level, void* stats)
    {
        const uint32_t pass = g_call.passes++;
        Lines lines = split(textOf(*text));
        if (lines.empty() || lines[0].empty() || !stats)
        {
            return;                 // no such art: the game says nothing of it
        }
        Pass p{};
        p.stats = stats;
        p.creature = at<const cCreature*>(stats, 4);
        p.shown = shown & 0xFFFF;
        p.art = g_call.art ? g_call.art : p.shown;
        p.level = level & 0xFFFF;
        p.known = knownOf(stats, p.art);
        p.ahead = pass > 0 || !p.known.held;
        p.spell = g_spell(p.art);
        p.weapon = g_weaponArt(p.art);
        if (!p.spell && p.weapon)
        {
            // The spell that it makes, whose values its lines tell.
            constexpr struct { uint16_t art, spell; } kMakes[] = {{1018, 8}, {1019, 51}, {1044, 47}, {1049, 45}, {1050, 6}, {1051, 48}, {1052, 12}, {1053, 46}};
            for (const auto& m : kMakes)
            {
                p.spell = m.art == p.art ? g_spell(m.spell) : p.spell;
            }
        }
        if (!p.creature)
        {
            return;
        }
        regeneration(p, lines, g_call.ahead > 1);
        correct(p, lines);
        if (p.art != 1)
        {
            atCap(p, lines);
        }
        againstLevel(p, lines);
        weaponDamage(p, lines);
        upToLevel(p, lines);
        if (g_call.blocks)
        {
            (pass ? g_call.blocks->next : g_call.blocks->now) = lines;
        }
        assign(text, join(lines));
    }

    __declspec(naked) void linesEnd()
    {
        __asm
        {
            push dword ptr [esp + 3Ch]
            movzx eax, word ptr [esp + 4 + 10h]
            push eax
            push dword ptr [ebp + 8]
            lea eax, [esp + 12 + 44h]
            push eax
            call passEnd
            add esp, 10h
            mov al, byte ptr [esp + 7Fh]
            test al, al
            jmp dword ptr [g_resume]
        }
    }

    __declspec(naked) void morePasses()
    {
        __asm
        {
            mov eax, [g_ahead]
            add [esp + 10h], eax
            jmp dword ptr [g_again]
        }
    }

    // --- The whole text ---

    // "Current Level: 12" with what of it items give, and the second block's head.
    void heads(std::wstring& text, const Known& known, uint32_t ahead)
    {
        constexpr std::wstring_view kLevelColor = L"\\cFFFFFF80";
        if (const size_t color = text.find(kLevelColor); known.held && known.bonus && color != std::wstring::npos)
        {
            const std::wstring digits = L": " + std::to_wstring(known.level + known.bonus);
            const size_t end = std::min(text.find(L'\n', color), text.size());
            if (end >= digits.size() && text.compare(end - digits.size(), digits.size(), digits) == 0)
            {
                text.insert(end, Fmt::format(L" ({} + {})", known.level, known.bonus));
            }
        }
        const std::wstring next = T("UI_TT_NEXTLEARNEDLEVEL");
        if (const size_t head = next.empty() ? std::wstring::npos : text.rfind(next + L":"); head != std::wstring::npos)
        {
            const size_t last = next.find_last_not_of(L" :");
            std::wstring name = next.substr(0, last == std::wstring::npos ? next.size() : last + 1);
            if (ahead > 1)
            {
                name = Fmt::format(L"{} {}", T(kLevelText), known.level + known.bonus + ahead);
            }
            text.replace(head, next.size() + 1, name + L":");
        }
    }

    void describe(void* stats, uint32_t art, String* out, uint32_t flags, uint32_t ahead, ArtEffects::Blocks* blocks, const wchar_t* hint)
    {
        const Call before = g_call;
        const uint32_t aheadBefore = g_ahead;
        art &= 0xFFFF;
        g_call = {art, 0, ahead, blocks};
        g_ahead = ahead;
        g_describe(stats, art, out, flags);
        g_call = before;
        g_ahead = aheadBefore;
        const bool combo = art >= 0x200 && art <= 0x204;
        if (combo || !out->begin || out->end <= out->begin)
        {
            return;
        }
        std::wstring text = textOf(*out);
        const Known known = knownOf(stats, art);
        heads(text, known, ahead);
        if (hint && known.held)
        {
            text += std::wstring(L"\n\n\\cFFAFAFAF") + hint;
        }
        assign(out, text);
    }

    // The art under the cursor in the page, and how many levels on the wheel has gone; the window's thread turns it.
    std::atomic<uint32_t> g_pageArt{0};
    std::atomic<ULONGLONG> g_pageAt{0};
    std::atomic<int> g_pageAhead{1};
    constexpr int kFarthest = 50;

    uint32_t __fastcall describeInPage(void* stats, void*, uint32_t art, String* out, uint32_t flags)
    {
        const ULONGLONG now = GetTickCount64();
        if (g_pageArt.exchange(art & 0xFFFF) != (art & 0xFFFF) || now - g_pageAt.load() > 300)
        {
            g_pageAhead = 1;
        }
        g_pageAt = now;
        const Known known = knownOf(stats, art & 0xFFFF);
        const int room = 255 - static_cast<int>(known.level + known.bonus);
        const int ahead = std::clamp(g_pageAhead.load(), 1, std::clamp(room, 1, kFarthest));
        describe(stats, art, out, flags, static_cast<uint32_t>(ahead), nullptr, OwnText::get(OwnText::Id::artWheel));
        return 0;
    }

    uint32_t __fastcall describeInBar(void* stats, void*, uint32_t art, String* out, uint32_t flags)
    {
        describe(stats, art, out, flags, 1, nullptr, nullptr);
        return 0;
    }

    bool detour(uintptr_t site, size_t size, const void* target)
    {
        uint8_t code[16];
        std::memset(code, 0x90, sizeof(code));
        code[0] = 0xE9;
        const auto rel = static_cast<int32_t>(reinterpret_cast<uintptr_t>(target) - (site + 5));
        std::memcpy(code + 1, &rel, sizeof(rel));
        return size <= sizeof(code) && Patch::write(site, code, size);
    }
}

ArtEffects::Blocks ArtEffects::blocks(void* stats, uint32_t art)
{
    static String s_text{};
    Blocks result;
    if (!g_describe || !g_allocate || (!g_spell(art) && !g_weaponArt(art)))
    {
        return result;              // the game takes for granted that there is one
    }
    if (!s_text.begin)
    {
        // As the page makes its own (ENG 006C2A7A).
        wchar_t* storage = g_allocate(0x10);
        storage[0] = L'\0';
        s_text = {storage, storage, storage + 8};
    }
    assign(&s_text, L"");
    describe(stats, art, &s_text, 1, 1, &result, nullptr);
    return result;
}

bool ArtEffects::wheel(int delta)
{
    if (!delta || GetTickCount64() - g_pageAt.load() > 200)
    {
        return false;
    }
    g_pageAhead = std::clamp(g_pageAhead.load() + (delta > 0 ? 1 : -1), 1, kFarthest);
    return true;
}

void ArtEffects::install()
{
    if (Sig::resolve(kSigs) != 0)
    {
        g_describe.address = 0;
        LOG("Art effects: the arts' descriptions are not as expected, they stay as the game has them");
        return;
    }
    const auto address = [](auto* function) { return reinterpret_cast<const void*>(function); };
    const bool lines = detour(g_end, 6, address(&linesEnd)) && detour(g_more, 9, address(&morePasses));
    const bool texts = lines && Patch::redirectCall(g_pageCall, address(&describeInPage)) && Patch::redirectCall(g_barCall, address(&describeInBar));
    const bool damage = Patch::redirectCall(g_askArtCall, address(&askedArt)) && Patch::redirectCall(g_askLevelCall, address(&askedLevel)) &&
        Patch::redirectCall(g_askFormCall, address(&askedForm));
    LOG("Art effects: the arts' lines {}, their heads and the wheel {}, the damage with the weapon {}", lines ? "on" : "off", texts ? "on" : "off",
        damage ? "on" : "off");
}

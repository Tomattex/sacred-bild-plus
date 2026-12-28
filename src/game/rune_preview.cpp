#include "game/rune_preview.h"

#include "fmt.h"
#include "game/art_effects.h"
#include "game/language.h"
#include "log.h"
#include "patch.h"
#include "sacred/address.h"
#include "sacred/object.h"
#include "sig.h"

#include <windows.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <iterator>
#include <string>

namespace
{
    using namespace Sacred;

    // The item tooltip's hint line (ENG 005C6D25), the item in ebx, its flags at [esp+58h]: `cmp eax, 1Ch (a rune);
    // jnz; test byte ptr [esp+58h], 40h (a shop's or the Combat Master's); jnz end; push 1010; ...`. Every hint ends with
    // `push text; push color; push format` and the shared `mov ecx, [esp+1Ch]; push ecx; call swprintf; ...`, end follows.
    uintptr_t g_hint = 0, g_write = 0, g_end = 0;
    constexpr const char* kHintText = "1010";       // "Right-click to add to your Combat Arts abilities"
    constexpr const char* kLevel = "1070";
    constexpr const char* kRegeneration = "1107";
    constexpr uint8_t kNoHint = 0x40;
    constexpr wchar_t kFormat[] = L"\\c%x%s";       // the game's

    constexpr uintptr_t kItemType = 0x10;
    uintptr_t g_types = 0;                          // the address of the item types' pointer
    Thiscall<uint16_t(void* types, uint32_t type)> g_runeArt{};     // the art a rune teaches, 0 for none

    // The two tables of art records: the weapon arts (ids from 1000) and the spells; whether a hero type has one.
    Cdecl<void*(uint32_t art)> g_weaponArt{}, g_spell{};
    Thiscall<uint32_t(void* record, uint32_t heroType, uint32_t strict)> g_weaponArtOf{}, g_spellOf{};

    // The creature's stats: the arts it knows, 22 bytes each.
    constexpr uintptr_t kStats = 0x3A8, kArts = 0x102, kSpellSpeed = 0xEE, kArtSpeed = 0xF2;
#pragma pack(push, 1)
    struct Art
    {
        uint32_t table;
        uint16_t id;
        uint8_t level, bonus;
        uint16_t flags;
        float regeneration;     // seconds, before the hero's speed
        uint8_t _0e[0x16 - 0x0E];
    };
#pragma pack(pop)
    static_assert(sizeof(Art) == 0x16 && offsetof(Art, regeneration) == 0xA);
    // The index of the hero's own art for an id (the generic ones have one per class), the arts' count if there is none.
    Thiscall<uint32_t(void* stats, uint32_t art)> g_artIndex{};
    // The record's regeneration time at a level with a bonus.
    Thiscall<float(void* stats, uint32_t art, uint32_t level, uint32_t bonus)> g_regeneration{};

    // A skill shortens the times of a list of arts as the stats are made (ENG 00565DC0, for a hero once per skill): each by
    // 1 + v / 100, v the skill's curve at its level, to a second at least. It only touches arts the hero has, so the lists
    // are kept for those it does not have yet. With `text` it only writes the skill's description.
    using ShortenFn = void(__fastcall*)(void* stats, void* edx, const uint32_t* arts, float base, uint32_t level, float half,
        float middle, uint32_t flag, void* text, uint32_t name);
    uintptr_t g_shorten = 0;
    ShortenFn g_origShorten = nullptr;
    struct Skill
    {
        uint32_t name = 0;
        float divisor = 1.0f;
        uint32_t arts[24] = {};     // up to a 0
    };
    constexpr size_t kSkills = 16;
    Skill g_skills[kSkills];
    const void* g_skillsOf = nullptr;       // the stats they are of
    SRWLOCK g_lock = SRWLOCK_INIT;

    // Both finders by the call sites of the hero's reading of a rune (ENG 005CD1DD).
    constexpr const char* kRead = "55 E8 ?? ?? ?? ?? 55 8B F8 E8 ?? ?? ?? ?? 83 C4 08 3B FB 89 44 24 1C 74";
    const Sig::Entry kSigs[] = {
        {"runeHint (ENG 005C6D2A)", "83 F8 1C 75 22 F6 44 24 58 40 75 79 68 F2 03 00 00 8B CE", 5, Sig::Take::Match, &g_hint},
        {"itemHintWrite (ENG 005C6D92)",
            "8B 4C 24 1C 51 E8 ?? ?? ?? ?? 8B 54 24 20 83 C4 10 8D 04 42 89 44 24 10 33 C9 66 39 AC 24", 0, Sig::Take::Match,
            &g_write},
        {"itemHintEnd (ENG 005C6DAA)",
            "8B 4C 24 1C 51 E8 ?? ?? ?? ?? 8B 54 24 20 83 C4 10 8D 04 42 89 44 24 10 33 C9 66 39 AC 24", 24, Sig::Take::Match,
            &g_end},
        {"itemTypes", "8B 0D ?? ?? ?? ?? 50 8B 43 10 50 E8", 2, Sig::Take::Abs32, &g_types},
        {"runeArt", "8B 44 24 04 85 C0 7E 12 3D 60 7E 00 00 7D 0B C1 E0 07 66 8B 44 08 6A C2 04 00", 0, Sig::Take::Match,
            &g_runeArt},
        {"weaponArtRecord", kRead, 2, Sig::Take::Rel32, &g_weaponArt},
        {"spellRecord", kRead, 10, Sig::Take::Rel32, &g_spell},
        {"weaponArtOfClass", "8A 44 24 08 84 C0 0F 84 ?? ?? ?? ?? 8B 44 24 04 83 F8 01 75 09 8B 41 70 83 E0 01 C2 08 00", 0,
            Sig::Take::Match, &g_weaponArtOf},
        {"spellOfClass", "8A 44 24 08 84 C0 0F 84 ?? ?? ?? ?? 8B 44 24 04 83 F8 01 75 0C 8B 81 8C 00 00 00 83 E0 01 C2 08 00", 0,
            Sig::Take::Match, &g_spellOf},
        {"artIndex",
            "8B 91 06 01 00 00 53 56 8B B1 02 01 00 00 2B D6 B8 E9 A2 8B 2E F7 EA C1 FA 02 8B C2 33 DB C1 E8 1F 03 D0 57 0F 84 "
            "?? ?? ?? ?? 66 8B 7C 24 10 33 F6 66 81 FF E8 03",
            0, Sig::Take::Match, &g_artIndex},
        {"artRegeneration", "83 EC 08 53 56 8B 74 24 14 57 56 C7 44 24 10 00 00 80 3F", 0, Sig::Take::Match, &g_regeneration},
    };

    const Sig::Entry kShortenSigs[] = {
        {"skillShortensArts (ENG 00565DC0)", "DB 44 24 0C 81 EC 10 08 00 00 D9 C0 D8 15 ?? ?? ?? ?? 53 55 56 57 8B E9", 0,
            Sig::Take::Match, &g_shorten},
    };

    cCreature* localHero()
    {
        cObjectManager* objects = cObjectManager::instance();
        return objects ? objects->hero() : nullptr;
    }

    void __fastcall hookShorten(void* stats, void* edx, const uint32_t* arts, float base, uint32_t level, float half,
        float middle, uint32_t flag, void* text, uint32_t name)
    {
        g_origShorten(stats, edx, arts, base, level, half, middle, flag, text, name);
        const cCreature* hero = text || !arts ? nullptr : localHero();
        if (!hero || stats != reinterpret_cast<const uint8_t*>(hero) + kStats)
        {
            return;
        }
        const float curve = level == 0 ? 0.0f
            : base + 2.0f * (middle - base) * (1.0f - 1.0f / (1.0f + (static_cast<float>(level) - 1.0f) / half));
        AcquireSRWLockExclusive(&g_lock);
        if (g_skillsOf != stats)
        {
            g_skillsOf = stats;
            std::fill(std::begin(g_skills), std::end(g_skills), Skill{});
        }
        Skill* skill = std::find_if(std::begin(g_skills), std::end(g_skills),
            [&](const Skill& s) { return s.name == name || s.name == 0; });
        if (skill != std::end(g_skills))
        {
            *skill = Skill{name, 1.0f + curve / 100.0f, {}};
            for (size_t i = 0; i + 1 < std::size(skill->arts) && arts[i]; ++i)
            {
                skill->arts[i] = arts[i];
            }
        }
        ReleaseSRWLockExclusive(&g_lock);
    }

    // An art's time as the hero's skills will shorten it.
    float shortened(const void* stats, uint32_t art, float seconds)
    {
        AcquireSRWLockShared(&g_lock);
        for (const Skill& s : g_skills)
        {
            if (g_skillsOf == stats && s.name && s.divisor > 0.0f &&
                std::find(std::begin(s.arts), std::end(s.arts), art) != std::end(s.arts))
            {
                seconds = std::max(seconds / s.divisor, 1.0f);
            }
        }
        ReleaseSRWLockShared(&g_lock);
        return seconds;
    }

    template <class T>
    T read(const void* object, uintptr_t offset)
    {
        T value;
        std::memcpy(&value, static_cast<const uint8_t*>(object) + offset, sizeof value);
        return value;
    }

    // A line of an art's description without its colors and without the parts of a sum ("Damage: 120 = 40+80").
    std::wstring plain(const std::wstring& line)
    {
        std::wstring text;
        for (size_t i = 0; i < line.size(); ++i)
        {
            if (line.compare(i, 2, L"\\c") == 0)
            {
                i += 9;             // \cAARRGGBB
                continue;
            }
            text += line[i];
        }
        return text.substr(0, text.find(L" = "));
    }

    // What else of an art changes with the next level, "Attack: +42% > +54%" each; all that it does for one that is new.
    std::wstring changes(uint8_t* stats, uint32_t art)
    {
        const ArtEffects::Blocks blocks = ArtEffects::blocks(stats, art);
        const auto labelOf = [](const std::wstring& line) { return line.substr(0, line.find(L": ")); };
        std::wstring text;
        for (size_t i = 1; i < (blocks.next.empty() ? blocks.now : blocks.next).size(); ++i)
        {
            const std::wstring line = plain((blocks.next.empty() ? blocks.now : blocks.next)[i]);
            const size_t value = line.find(L": ");
            if (blocks.next.empty())
            {
                text += line + L"\n";
                continue;
            }
            const std::wstring before = i < blocks.now.size() ? plain(blocks.now[i]) : std::wstring();
            if (value != std::wstring::npos && before != line && labelOf(before) == labelOf(line))
            {
                text += before + L" > " + line.substr(value + 2) + L"\n";
            }
        }
        return text;
    }

    // "Level: 3 > 4", "Regeneration: 8.4s > 9.1s", what else changes, and a line's end; empty for a rune the hero can't read.
    std::wstring preview(const void* item)
    {
        void* types = *reinterpret_cast<void**>(g_types);
        const uint32_t art = types ? g_runeArt(types, read<uint32_t>(item, kItemType)) : 0;
        cCreature* hero = localHero();
        if (!art || !hero)
        {
            return {};
        }
        void* weaponArt = g_weaponArt(art);
        void* spell = g_spell(art);
        const uint32_t heroType = read<uint32_t>(hero, kItemType);
        if (!(weaponArt && (g_weaponArtOf(weaponArt, heroType, 1) & 0xFF)) && !(spell && (g_spellOf(spell, heroType, 1) & 0xFF)))
        {
            return {};
        }
        uint8_t* stats = reinterpret_cast<uint8_t*>(hero) + kStats;
        const auto begin = read<uintptr_t>(stats, kArts), end = read<uintptr_t>(stats, kArts + 4);
        const size_t count = begin && end > begin ? (end - begin) / sizeof(Art) : 0;
        const uint32_t index = count ? g_artIndex(stats, art) : 0;

        Art known{};
        known.id = static_cast<uint16_t>(art);
        const bool knows = index < count;
        if (knows)
        {
            known = read<Art>(reinterpret_cast<const void*>(begin), index * sizeof(Art));
        }
        const float speed = read<float>(stats, known.id < 999 || known.id == 1019 ? kSpellSpeed : kArtSpeed);
        if (!(speed > 0.01f) || known.level == 0xFF)
        {
            return {};
        }
        const std::wstring level = Language::text(kLevel), regeneration = Language::text(kRegeneration);
        const float recordNext = g_regeneration(stats, known.id, known.level + 1u, known.bonus);
        if (!knows)
        {
            return Fmt::format(L"{}: 1\n{}: {:.1f}s\n", level, regeneration,
                shortened(stats, known.id, recordNext) / speed) + changes(stats, known.id);
        }
        // As the combat arts page foretells the next level: the hero's own time (its skills shorten it) grows as the
        // record's.
        const float recordNow = g_regeneration(stats, known.id, known.level, known.bonus);
        const float now = known.regeneration / speed;
        const float next = recordNow > 1e-6f ? now * recordNext / recordNow : recordNext / speed;
        const int shown = known.level + known.bonus;
        return Fmt::format(L"{}: {} > {}\n{}: {:.1f}s > {:.1f}s\n", level, shown, shown + 1, regeneration, now, next) +
            changes(stats, known.id);
    }

    // The text of the rune's hint line, nullptr for none.
    const wchar_t* __cdecl hintText(const void* item, uint32_t flags)
    {
        thread_local std::wstring text;
        text = preview(item);
        if (!(flags & kNoHint))
        {
            text += L"\\cffafafaf" + Language::text(kHintText);
        }
        else if (!text.empty())
        {
            text.pop_back();
        }
        return text.empty() ? nullptr : text.c_str();
    }

    __declspec(naked) void hint()
    {
        __asm
        {
            push dword ptr [esp + 58h]
            push ebx
            call hintText
            add esp, 8
            test eax, eax
            jz none
            push eax
            push 0FFFFFF80h             // the color of the tooltips' level lines
            push offset kFormat
            jmp dword ptr [g_write]
        none:
            jmp dword ptr [g_end]
        }
    }
}

void RunePreview::install()
{
    if (Sig::resolve(kSigs) != 0)
    {
        LOG("Rune preview: the item tooltip's code is not there, runes don't tell their regeneration time");
        return;
    }
    if (Sig::resolve(kShortenSigs) == 0)
    {
        Patch::begin();
        Patch::hook(g_origShorten, g_shorten, &hookShorten, "skill shortens arts");
        Patch::commit();
    }
    // In place of the test and its jump, 7 bytes; nothing jumps between them.
    uint8_t code[7] = {0xE9, 0, 0, 0, 0, 0x90, 0x90};
    const auto distance = static_cast<int32_t>(reinterpret_cast<uintptr_t>(&hint) - (g_hint + 5));
    std::memcpy(code + 1, &distance, sizeof distance);
    if (Patch::write(g_hint, code, sizeof code))
    {
        LOG("Rune preview: runes tell the art's level and regeneration time before and after");
    }
}

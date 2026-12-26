#include "game/art_effects.h"

#include "game/language.h"
#include "log.h"
#include "patch.h"
#include "sacred/address.h"
#include "sig.h"

#include <cstdint>
#include <cstring>
#include <string>

namespace
{
    // The art tooltip (ENG 005893B0) fills a string with an art's lines at a level, one pass for the level the hero has and
    // one for the next, by a switch over the arts whose cases all end at ENG 0058FF3C: `mov al, [esp+7Fh]; test al, al`.
    // There the string is at esp+44h, the level at esp+10h and the art's id at ebp+8.
    uintptr_t g_end = 0, g_resume = 0;

    // A spell's record: thirteen effects from +0x42, each a 16-bit base and step per level.
    constexpr uintptr_t kEffects = 0x42;
    Sacred::Cdecl<const uint8_t*(uint32_t art)> g_spell{};
    // Formats into the game's string (STLport: begin, end, end of storage).
    struct String
    {
        const wchar_t* begin;
        const wchar_t* end;
        const wchar_t* storage;
    };
    uintptr_t g_format = 0;     // cdecl (String*, const wchar_t* format, ...)

    constexpr const char* kPassEnd = "8A 44 24 7F 84 C0 0F 84 ?? ?? ?? ?? 8A 44 24 53 84 C0";
    const Sig::Entry kSigs[] = {
        {"artLinesEnd (ENG 0058FF3C)", kPassEnd, 0, Sig::Take::Match, &g_end},
        {"artLinesResume (ENG 0058FF42)", kPassEnd, 6, Sig::Take::Match, &g_resume},
        {"spellRecord", "55 E8 ?? ?? ?? ?? 55 8B F8 E8 ?? ?? ?? ?? 83 C4 08 3B FB 89 44 24 1C 74", 10, Sig::Take::Rel32,
            &g_spell},
        {"formatString", "B8 08 40 00 00 E8 ?? ?? ?? ?? 8B 8C 24 10 40 00 00 8D 84 24 14 40 00 00", 0, Sig::Take::Match,
            &g_format},
    };

    struct Missing
    {
        uint16_t art;
        uint16_t effect;            // its index in the record
        const char* name;           // its name's text
        const wchar_t* line;
    };
    constexpr wchar_t kPercent[] = L"%s\n%s: %+d%%", kPlain[] = L"%s\n%s: %+d";
    constexpr Missing kMissing[] = {
        {24, 5, "1167", kPercent},                      // Flameskin: "Defense"
        {27, 4, "1166", kPercent},                      // Cataract of Agility: "Attack"
        {37, 4, "1166", kPercent},                      // Quick as a Flash
        {30, 6, "INVENTAR_RES_PHYSICAL", kPlain},       // Shield Wall: "Physical Resistance"
    };

    void __cdecl addLines(String* lines, uint32_t art, uint32_t level)
    {
        for (const Missing& m : kMissing)
        {
            if (m.art != static_cast<uint16_t>(art) || !lines->begin || lines->end <= lines->begin)
            {
                continue;
            }
            const uint8_t* record = g_spell(m.art);
            if (!record)
            {
                return;
            }
            int16_t effect[2];      // base, step
            std::memcpy(effect, record + kEffects + m.effect * sizeof effect, sizeof effect);
            const int value = static_cast<int16_t>(effect[0] + effect[1] * static_cast<int>(level));
            const std::wstring name = Language::text(m.name);
            if (value != 0 && !name.empty())
            {
                // It formats into a buffer of its own first, so the string may be its own argument.
                reinterpret_cast<void(__cdecl*)(String*, const wchar_t*, ...)>(g_format)(lines, m.line, lines->begin,
                    name.c_str(), value);
            }
            return;
        }
    }

    __declspec(naked) void linesEnd()
    {
        __asm
        {
            movzx eax, word ptr [esp + 10h]
            push eax
            push dword ptr [ebp + 8]
            lea eax, [esp + 8 + 44h]
            push eax
            call addLines
            add esp, 0Ch
            mov al, byte ptr [esp + 7Fh]
            test al, al
            jmp dword ptr [g_resume]
        }
    }
}

void ArtEffects::install()
{
    if (Sig::resolve(kSigs) != 0)
    {
        LOG("Art effects: the art tooltip's code is not there, four spells keep some effects to themselves");
        return;
    }
    uint8_t code[6] = {0xE9, 0, 0, 0, 0, 0x90};
    const auto distance = static_cast<int32_t>(reinterpret_cast<uintptr_t>(&linesEnd) - (g_end + 5));
    std::memcpy(code + 1, &distance, sizeof distance);
    if (Patch::write(g_end, code, sizeof code))
    {
        LOG("Art effects: four spells' tooltips tell all they do");
    }
}

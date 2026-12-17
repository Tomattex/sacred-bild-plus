#include "game/voice_lines.h"

#include "game/language.h"
#include "log.h"
#include "patch.h"
#include "sacred/address.h"
#include "sig.h"

#include <windows.h>

#include <cstdint>
#include <cstring>
#include <string>

namespace
{
    // The companions cMSS::receive_event (ENG 0067A7A0) tells apart by name (from 0067E83F): the name of the
    // companion's dialog (cScriptResourceDlg +0x20, the name the game shows, in the language played) is compared with
    // these German names, each as a prefix (`std::string::compare(0, strlen(name), name)`), and a match picks the
    // companion's four click sounds. The text ids give the same names in global.res, the same companion in every
    // language (checked against the English and the Spanish text).
    struct Companion
    {
        const char* german;
        uint32_t textId;
    };
    constexpr Companion kCompanions[] = {
        {"Baroness Vilya", 0xA9ED7},
        {"Shareefa", 0xA9ED6},       // Spanish "Shafeera"
        {"Novizin", 0xA9DF4},        // English "Novice", Spanish "Novicia"
        {"Laurelinad", 0x60F88232},
        {"Maegal", 0x60F88233},      // "Maegalcarwen"
        {"Glubba", 0x187E},
        {"Rocheford", 0xA0618},
        {"Prinz Valor", 0xA0617},    // English "Prince Valor", Spanish "Príncipe Vorian"
        {"Wilbur", 0x18EB},
    };

    // std::string::compare(pos, count, const char*) (ENG 00691460), ret 0Ch: 0 when the string's count characters from
    // pos are the text.
    Sacred::Thiscall<int(void* string, uint32_t pos, uint32_t count, const char* text)> g_compare{};
    decltype(g_compare)::Ptr g_origCompare = nullptr;

    // The battle cries' `push 1; push 5; call soundSystem; mov ecx, eax; call receive_event` (type 5, sub 1: p2 the
    // cry, p4 the creature crying, whose type (+8) picks the voice). Two send ebx, 0: object 0 has type 0, no voice. The
    // third sends the creature, [ebp+0Ch].
    uintptr_t g_cryCalls[2] = {};
    uintptr_t g_receiveEvent = 0;

    const Sig::Entry kSigs[] = {
        {"stringCompare", "53 55 56 8B F1 57 8B 7C 24 14 8B 46 04 8B 16 2B C2 3B F8 76 0D 68 ?? ?? ?? ?? E8", 0,
            Sig::Take::Match, &g_compare},
        {"battleCryCall1", "25 FF FF 00 00 50 8B 85 F0 01 00 00 50 6A 01 6A 05 E8 ?? ?? ?? ?? 8B C8 E8", 24,
            Sig::Take::Match, &g_cryCalls[0]},
        {"battleCryCall2", "8B 95 F0 01 00 00 25 FF FF 00 00 50 52 6A 01 6A 05 E8 ?? ?? ?? ?? 8B C8 E8", 24,
            Sig::Take::Match, &g_cryCalls[1]},
        {"soundReceiveEvent", "8B 95 F0 01 00 00 25 FF FF 00 00 50 52 6A 01 6A 05 E8 ?? ?? ?? ?? 8B C8 E8", 25,
            Sig::Take::Rel32, &g_receiveEvent},
    };

    // The text of an id in the game's code page (the dialogs' names are 8-bit).
    std::string textOf(uint32_t id)
    {
        const std::wstring text = Language::text(id);
        std::string out(text.size() * 2, char{});
        out.resize(static_cast<size_t>(WideCharToMultiByte(CP_ACP, 0, text.data(), static_cast<int>(text.size()),
            out.data(), static_cast<int>(out.size()), nullptr, nullptr)));
        return out;
    }

    int __fastcall compare(void* string, void* edx, uint32_t pos, uint32_t count, const char* text)
    {
        const int result = g_origCompare(string, edx, pos, count, text);
        if (result == 0 || pos != 0 || !text)
        {
            return result;
        }
        for (const Companion& companion : kCompanions)
        {
            if (std::strcmp(text, companion.german) == 0)
            {
                const std::string name = textOf(companion.textId);
                if (!name.empty() && g_origCompare(string, edx, 0, static_cast<uint32_t>(name.size()), name.c_str()) == 0)
                {
                    return 0;
                }
                break;
            }
        }
        return result;
    }

    // In place of the call: the creature (ebp there) as p4, then on to receive_event.
    __declspec(naked) void cryOfCreature()
    {
        __asm
        {
            mov eax, dword ptr [ebp + 0x0C]
            mov dword ptr [esp + 0x1C], eax
            jmp dword ptr [g_receiveEvent]
        }
    }
}

void VoiceLines::install()
{
    if (Sig::resolve(kSigs) != 0)
    {
        LOG("Voice lines: not all of the game's code is there, some voice lines stay silent");
        return;
    }
    Patch::begin();
    Patch::hook(g_origCompare, g_compare, &compare, "std::string::compare (companion names)");
    const bool names = Patch::commit();
    bool cries = true;
    for (uintptr_t call : g_cryCalls)
    {
        cries = Patch::redirectCall(call, reinterpret_cast<const void*>(&cryOfCreature)) && cries;
    }
    LOG("Voice lines: companions' lines by name in any language {}, all battle cries {}", names ? "on" : "off",
        cries ? "on" : "off");
}

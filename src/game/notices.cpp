#include "game/notices.h"

#include "game/own_text.h"
#include "log.h"
#include "patch.h"
#include "sacred/address.h"
#include "sig.h"

#include <windows.h>

#include <cstdint>
#include <cstring>
#include <cwchar>

namespace
{
    // The game's wide string.
    struct String
    {
        const wchar_t* begin;
        const wchar_t* end;
        const wchar_t* storage;
    };

    // The interface's manager (ENG 00756F40) and its line maker (ENG 0075A770, thiscall (kind, font, text, color), ret 10h),
    // as cEngine::receiveEvent shows a script's InfoPlayer (ENG 006194E3): kind 10h, font 3 are the orange lines in the
    // middle, which glow, stay for CHAT_DELAY and fade.
    Sacred::Cdecl<void*()> g_manager{};
    Sacred::Thiscall<uint32_t(void* manager, uint32_t kind, uint32_t font, const String* text, uint32_t color)> g_line{};
    constexpr uint32_t kMiddle = 0x10, kFont = 3;

    // The hero's order to talk (ENG 0053B284): with the nearest hostile creature in reach, or next to it (`mov ecx, [its distance];
    // add eax, 0Fh; cmp ecx, eax; ja`), `mov word ptr [esi+0FCh], bx` drops the order and `jmp` leaves.
    uintptr_t g_talkDropped = 0, g_talkLeave = 0;
    constexpr size_t kDropSize = 12;

    constexpr const char* kTalk = "8B 0D ?? ?? ?? ?? 83 C0 0F 3B C8 77 0C 66 89 9E FC 00 00 00 E9 ?? ?? ?? ?? 66 8B 86 FC 00 00 00";
    const Sig::Entry kSigs[] = {
        {"uiManager", "8B 4D 14 8B 55 08 51 50 56 52 E8 ?? ?? ?? ?? 8B C8 E8", 11, Sig::Take::Rel32, &g_manager},
        {"uiInfoLine", "8B 4D 14 8B 55 08 51 50 56 52 E8 ?? ?? ?? ?? 8B C8 E8", 18, Sig::Take::Rel32, &g_line},
        {"talkOrderDropped", kTalk, 13, Sig::Take::Match, &g_talkDropped},
        {"talkOrderLeave", kTalk, 21, Sig::Take::Rel32, &g_talkLeave},
    };

    void __cdecl enemyTooClose()
    {
        // The hero's held click gives the order again and again.
        static ULONGLONG s_last = 0;
        const ULONGLONG now = GetTickCount64();
        if (s_last == 0 || now - s_last > 6000)
        {
            s_last = now;
            Notices::show(OwnText::get(OwnText::Id::enemyTooClose));
        }
    }

    __declspec(naked) void talkDropped()
    {
        __asm
        {
            mov word ptr [esi + 0xFC], bx
            pushad
            call enemyTooClose
            popad
            jmp dword ptr [g_talkLeave]
        }
    }
}

void Notices::show(const wchar_t* text)
{
    void* manager = g_line.address && text ? g_manager() : nullptr;
    if (manager)
    {
        const String line{text, text + std::wcslen(text), text + std::wcslen(text)};
        g_line(manager, kMiddle, kFont, &line, 0);
    }
}

void Notices::install()
{
    if (Sig::resolve(kSigs) != 0)
    {
        g_line.address = 0;
        LOG("Notices: the game's code for them is not there, some things still happen without a word");
        return;
    }
    uint8_t jump[kDropSize] = {0xE9, 0, 0, 0, 0, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90};
    const auto rel = static_cast<int32_t>(reinterpret_cast<uintptr_t>(&talkDropped) - (g_talkDropped + 5));
    std::memcpy(jump + 1, &rel, sizeof(rel));
    const bool talk = Patch::write(g_talkDropped, jump, sizeof(jump));
    LOG("Notices: an enemy too close to talk {}", talk ? "on" : "off");
}

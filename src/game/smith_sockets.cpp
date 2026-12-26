#include "game/smith_sockets.h"

#include "game/own_text.h"
#include "log.h"
#include "patch.h"
#include "sacred/address.h"
#include "sig.h"

#include <cstdint>
#include <cstring>

namespace
{
    struct String           // the game's (STLport)
    {
        const wchar_t* begin;
        const wchar_t* end;
        const wchar_t* storage;
    };

    // The smith's window drawing a socket's tooltip (ENG 006A3ADD): `push 1; push 0Bh; lea eax, [esp+60h]; push 0; ...;
    // push eax (the text); ...; call manager; mov ecx, eax; call tooltip`, the worked item in edi and the socket's index
    // at esp+14h (before the pushes).
    uintptr_t g_call = 0, g_tooltip = 0;
    constexpr const char* kTooltip = "6A 01 6A 0B 8D 44 24 60 6A 00 83 C1 10 50 83 C2 30 51 52 E8 ?? ?? ?? ?? 8B C8 E8";

    uintptr_t g_types = 0, g_format = 0;
    Sacred::Thiscall<uint32_t(void* item)> g_filled{};                              // how many sockets hold something
    Sacred::Thiscall<const uint32_t*(void* item, uint32_t index)> g_socketed{};     // what one holds, its type first
    Sacred::Thiscall<uint32_t(void* types, uint32_t type)> g_category{};
    constexpr uint32_t kUpgrade = 0x1A;     // the category of a smith's own work

    // The window's input takes an item out (ENG 006A27B0, thiscall on the window (the socket's index), one caller). The
    // window has four sockets from +0x4C4, 0x10C bytes each, which begin with this; it clears it in all four.
    struct Shown
    {
        uint16_t kind;
        uint16_t _02;
        uint32_t object;        // what waits to go in; 0 for a filled socket, of which only the picture's type is kept
        uint32_t type;          // what is drawn
        uint32_t _0c;
        uint32_t picture;
    };
    static_assert(sizeof(Shown) == 20);
    uintptr_t g_takeOutCall = 0;
    Sacred::Thiscall<void(void* window, uint32_t index)> g_takeOut{};
    constexpr uintptr_t kWaiting = 0x4C4, kSocketStride = 0x10C;
    constexpr size_t kSockets = 4;
    constexpr const char* kTakeOut = "56 8B CD E8 ?? ?? ?? ?? 8B 4C 24 14 8B 44 24 18 41 05 0C 01 00 00";

    const Sig::Entry kSigs[] = {
        {"smithSocketTooltipCall (ENG 006A3AF7)", kTooltip, 26, Sig::Take::Match, &g_call},
        {"smithSocketTooltip", kTooltip, 27, Sig::Take::Rel32, &g_tooltip},
        {"itemTypes", "8B 0D ?? ?? ?? ?? 50 8B 43 10 50 E8", 2, Sig::Take::Abs32, &g_types},
        {"itemSocketsFilled",
            "8B 91 04 01 00 00 8B 81 00 01 00 00 2B D0 B8 7F E0 07 7E F7 EA 8B C2 C1 F8 06 8B C8 C1 E9 1F 03 C1 C3", 0,
            Sig::Take::Match, &g_filled},
        {"itemSocketed", "66 8B 44 24 04 56 66 3D FF FF 0F 85 ?? ?? ?? ?? 66 8B 81 3C 01 00 00", 0, Sig::Take::Match,
            &g_socketed},
        {"itemCategory", "8B 44 24 04 85 C0 7E 15 3D 60 7E 00 00 7D 0E C1 E0 07 33 D2 8A 54 08 2E 8B C2 C2 04 00", 0,
            Sig::Take::Match, &g_category},
        {"formatString", "B8 08 40 00 00 E8 ?? ?? ?? ?? 8B 8C 24 10 40 00 00 8D 84 24 14 40 00 00", 0, Sig::Take::Match,
            &g_format},
    };
    const Sig::Entry kTakeOutSigs[] = {
        {"smithTakeOutCall (ENG 006A4B90)", kTakeOut, 3, Sig::Take::Match, &g_takeOutCall},
        {"smithTakeOut", kTakeOut, 4, Sig::Take::Rel32, &g_takeOut},
    };

    void __fastcall takeOut(void* window, void*, uint32_t index)
    {
        Shown before[kSockets];
        auto* sockets = static_cast<uint8_t*>(window) + kWaiting;
        for (size_t i = 0; i < kSockets; ++i)
        {
            std::memcpy(&before[i], sockets + i * kSocketStride, sizeof(Shown));
        }
        g_takeOut(window, index);
        // Only what waits: the filled sockets are empty now, and their pictures have to go.
        for (size_t i = 0; i < kSockets; ++i)
        {
            if (before[i].object)
            {
                std::memcpy(sockets + i * kSocketStride, &before[i], sizeof(Shown));
            }
        }
    }

    void __cdecl warn(String* text, void* item, uint32_t index)
    {
        const uint32_t filled = item ? g_filled(item) & 0xFFFF : 0;
        if (index >= filled || !text->begin)
        {
            return;     // empty, or what waits to go in
        }
        const auto add = [&](OwnText::Id id)
        {
            reinterpret_cast<void(__cdecl*)(String*, const wchar_t*, ...)>(g_format)(text, L"%s\n\\cffff5050%s", text->begin,
                OwnText::get(id));
        };
        const uint32_t* socketed = g_socketed(item, index);
        void* types = *reinterpret_cast<void**>(g_types);
        if (socketed && types && g_category(types, *socketed) == kUpgrade)
        {
            add(OwnText::Id::socketUpgradeLost);
        }
        if (filled > 1)
        {
            add(OwnText::Id::socketOthersLost);
        }
    }

    // In place of the tooltip's call: the manager in ecx, six arguments, the text the third.
    __declspec(naked) void socketTooltip()
    {
        __asm
        {
            push ecx
            mov eax, dword ptr [esp + 34h]      // 8 (ecx, the return address) + 18h (the arguments) + 14h
            push eax
            push edi
            push dword ptr [esp + 18h]          // 0Ch (the three pushed) + 4 + 8
            call warn
            add esp, 0Ch
            pop ecx
            jmp dword ptr [g_tooltip]
        }
    }
}

void SmithSockets::install()
{
    if (Sig::resolve(kTakeOutSigs) == 0 && Patch::redirectCall(g_takeOutCall, reinterpret_cast<const void*>(&takeOut)))
    {
        LOG("Smith's sockets: items that wait in them are kept when another is taken out");
    }
    else
    {
        LOG("Smith's sockets: the window's input is not there, items that wait in them can be lost");
    }
    if (Sig::resolve(kSigs) != 0 || !Patch::redirectCall(g_call, reinterpret_cast<const void*>(&socketTooltip)))
    {
        LOG("Smith's sockets: the window's tooltip is not there, no warning before a socket is emptied");
        return;
    }
    LOG("Smith's sockets: a filled one's tooltip tells what is lost");
}

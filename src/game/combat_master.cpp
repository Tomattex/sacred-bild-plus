#include "game/combat_master.h"

#include "game/voice_events.h"
#include "log.h"
#include "patch.h"
#include "sig.h"

#include <cstdint>
#include <cstring>

// What the cursor holds (cMouse +0x68, 0x655550): an entry of a word kind (1 an item, 4 a combo) and, for an item, a
// word category at +2 (0x1C a rune). Putting another entry there (0x655580) lets the old one go.
namespace
{
    // The exchange page's input (cUI_MasterLotto, ENG 006D5760), on a pressed slot (edi its index, [esp+28h] what the
    // cursor holds): `lea eax, [edi+edi*2]; xor ebx, ebx; ...`. A rune in the slot goes onto the cursor; a rune on the
    // cursor first goes into the slot.
    uintptr_t g_exchangeSlot = 0;
    uintptr_t g_exchangeSlotNext = 0;
    uintptr_t g_exchangeTaken = 0;     // `mov bl, 1`: the press taken, return
    // The combo page's input (cUI_MasterCombo, ENG 006D26D0) on the symbol frame with no combo on the cursor (esi what
    // it holds, ebp 0): `cmp [ebx+77Ch], ebp; je` (whether a combo is on the frame, which then goes onto the cursor).
    uintptr_t g_comboFrame = 0;
    uintptr_t g_comboFrameJe = 0;
    uintptr_t g_comboTaken = 0;        // after `mov byte [esp+13h], 1`: return it

    constexpr const char* kComboFrame = "C6 44 24 13 01 E9 ?? ?? ?? ?? 39 AB 7C 07 00 00 0F 84";
    const Sig::Entry kSigs[] = {
        {"masterExchangeSlot",
            "8D 04 7F 33 DB C1 E0 03 2B C7 8D 14 40 66 39 9C 95 4C 02 00 00 8D BC 95 4C 02 00 00", 0, Sig::Take::Match,
            &g_exchangeSlot},
        {"masterExchangeTaken", "8B CD E8 ?? ?? ?? ?? 6A 01 8B CD E8 ?? ?? ?? ?? E9", 17, Sig::Take::Rel32,
            &g_exchangeTaken},
        {"masterComboFrame", kComboFrame, 10, Sig::Take::Match, &g_comboFrame},
        {"masterComboTaken", kComboFrame, 6, Sig::Take::Rel32, &g_comboTaken},
    };

    // "You can't use that here!", recorded and never played.
    void __cdecl wrongItem()
    {
        VoiceEvents::craftsman("CM_WRONGITEM");
    }

    __declspec(naked) void exchangeSlot()
    {
        __asm
        {
            mov eax, dword ptr [esp + 0x28]
            test eax, eax
            jz original
            cmp word ptr [eax], 1
            jne original
            cmp word ptr [eax + 2], 0x1C
            jne keep
        original:
            lea eax, [edi + edi * 2]
            xor ebx, ebx
            jmp dword ptr [g_exchangeSlotNext]
        keep:
            pushad
            call wrongItem
            popad
            jmp dword ptr [g_exchangeTaken]
        }
    }

    __declspec(naked) void comboFrame()
    {
        __asm
        {
            test esi, esi
            jz original
            cmp word ptr [esi], 1
            jne original
            pushad
            call wrongItem
            popad
            mov byte ptr [esp + 0x13], 1
            jmp dword ptr [g_comboTaken]
        original:
            cmp dword ptr [ebx + 0x77C], ebp
            jmp dword ptr [g_comboFrameJe]
        }
    }

    // A jump to `target` over `size` bytes at `site` (the rest nops).
    bool jumpTo(uintptr_t site, size_t size, const void* target)
    {
        uint8_t code[8] = {0xE9, 0, 0, 0, 0, 0x90, 0x90, 0x90};
        const int32_t rel = static_cast<int32_t>(reinterpret_cast<uintptr_t>(target) - (site + 5));
        std::memcpy(code + 1, &rel, sizeof(rel));
        return Patch::write(site, code, size);
    }
}

void CombatMaster::install()
{
    if (Sig::resolve(kSigs) != 0)
    {
        LOG("Combat master: its window's code is not there, a press there can still lose the item on the cursor");
        return;
    }
    g_exchangeSlotNext = g_exchangeSlot + 5;
    g_comboFrameJe = g_comboFrame + 6;
    const bool exchange = jumpTo(g_exchangeSlot, 5, reinterpret_cast<const void*>(&exchangeSlot));
    const bool combo = jumpTo(g_comboFrame, 6, reinterpret_cast<const void*>(&comboFrame));
    LOG("Combat master: an item on the cursor is kept on the exchange's rune slots {}, on the combo's frame {}",
        exchange ? "on" : "off", combo ? "on" : "off");
}

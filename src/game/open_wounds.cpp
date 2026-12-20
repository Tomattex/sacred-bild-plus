#include "game/open_wounds.h"

#include "config/game.h"
#include "log.h"
#include "patch.h"
#include "sacred/object.h"
#include "sig.h"

#include <cstdint>
#include <cstring>

namespace
{
    using namespace Sacred;

    // `mov ecx, [ebx+8]; cmp ecx, eax; jnz skip; xor edi, edi; lea eax, [ebp+1A4h]; ...`: the strike's sender is the
    // local hero; the sum's walk starts at the struck creature's (ebp) equipment slots, 19 item ids from +0x1A4.
    uintptr_t g_items = 0;
    const Sig::Entry kSigs[] = {
        {"openWoundsItems", "8B 4B 08 3B C8 0F 85 ?? ?? ?? ?? 33 FF 8D 85 A4 01 00 00 C7 44 24 20 00 00 00 00 89 7C 24 14 "
            "89 44 24 38 83 FF 12", 13, Sig::Take::Match, &g_items},    // ENG 00534FD8
    };
    constexpr uint32_t kEquipment = 0x1A4;

    // The equipment slots the sum walks: the striker's (the event's sender, +0x08), the struck one's where the
    // striker is no creature any more.
    uintptr_t __cdecl summedItems(const uint8_t* event, uintptr_t struck)
    {
        const uint32_t striker = *reinterpret_cast<const uint32_t*>(event + 0x08);
        cObjectManager* objects = cObjectManager::instance();
        cCreature* creature = objects ? objects->creature(striker) : nullptr;
        return (creature ? reinterpret_cast<uintptr_t>(creature) : struck) + kEquipment;
    }

    // In place of `lea eax, [ebp+1A4h]` (6 bytes: a call and a nop): EAX gets the slots, the other registers are
    // kept (EBX the strike's event, EBP the struck creature).
    __declspec(naked) void itemsStub()
    {
        __asm
        {
            push ecx
            push edx
            push ebp
            push ebx
            call summedItems
            add esp, 8
            pop edx
            pop ecx
            ret
        }
    }
}

void OpenWounds::install()
{
    if (!Config::game.openWounds)
    {
        return;
    }
    Sig::resolve(kSigs);
    if (!g_items || !Patch::verify(g_items, {0x8D, 0x85, 0xA4, 0x01, 0x00, 0x00}))
    {
        LOG("Open wounds: the item bonus's code is not there, it still counts the struck one's own items");
        return;
    }
    uint8_t code[6] = {0xE8, 0, 0, 0, 0, 0x90};
    const int32_t rel = static_cast<int32_t>(reinterpret_cast<uintptr_t>(&itemsStub) - (g_items + 5));
    memcpy(code + 1, &rel, sizeof(rel));
    if (Patch::write(g_items, code, sizeof(code)))
    {
        LOG("Open wounds: an item's chance of open wounds wounds the foe its wearer strikes");
    }
}

#include "game/shown_damage.h"

#include "log.h"
#include "patch.h"
#include "sacred/address.h"
#include "sacred/object.h"
#include "sig.h"

#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <iterator>

namespace
{
    using namespace Sacred;

    // The damage the game shows, the least and the most of each kind (physical, fire, magic, poison: ENG 00563FD0,
    // 00564070, 00564110, 005641B0, each thiscall (least*, most*) on the creature's combat values), and the same sums
    // in 005642A0 (the character window), 00564470 and 00564800 (the kill statistics, the creature under the cursor),
    // is halved in each where the creature's weapon class (ENG 00546F80, thiscall (hand 0), ret 4) is 8, two
    // weapons, or 0 with an item in the right hand (+0x1D8): `push 0; call weaponClass; test ax, ax; jne whole;
    // mov r, [esi+4]; mov r, [r+1D8h]; test r, r; je whole`, 15 places from 00563FFB to 005649BF, all of them only
    // shown. The strike (ENG 004EA3F0) halves where the class is 8, or both hands hold items and the left is no shield
    // (004EA58F), so a weapon of the class 0 alone in the right hand, the fixed weapons (Weapon.pak +0x1E 0), strikes
    // whole. Those 15 calls go to shownClass, which answers the class 0 only where the strike halves too.
    constexpr uintptr_t kRightHand = 0x1D8, kLeftHand = 0x1D4;     // object ids
    constexpr const char* kHalving = "6A 00 E8 ?? ?? ?? ?? 66 85 C0 75 ?? 8B ?? 04 8B ?? D8 01 00 00 85 ?? 74";
    constexpr size_t kScanBytes = 0x1000;       // from the first getter: the 15 places end 0xA00 on
    constexpr size_t kExpected = 15;

    Thiscall<uint32_t(void* creature, uint32_t hand)> g_weaponClass{};
    Thiscall<uint8_t(void* items, uint32_t type)> g_isShield{};    // ENG 00427CD0: the type's category is 13
    uintptr_t g_items = 0;                                          // ENG 00AAB5E4: the items' table
    uintptr_t g_firstGetter = 0;

    // The strike's test: `call weaponClass; cmp ax, 8; je halve; cmp esi, ebx (right); je whole; mov eax, [esp+10h]
    // (left); cmp eax, ebx; je whole; mov eax, [eax+10h]; mov ecx, [items]; push eax; call isShield; test al, al; jne`.
    constexpr const char* kStrike =
        "E8 ?? ?? ?? ?? 66 3D 08 00 74 ?? 3B F3 74 ?? 8B 44 24 10 3B C3 74 ?? 8B 40 10 8B 0D ?? ?? ?? ?? 50 E8 ?? ?? ?? ?? "
        "84 C0 75";
    const Sig::Entry kSigs[] = {
        {"weaponClass", kStrike, 1, Sig::Take::Rel32, &g_weaponClass},
        {"itemsTable", kStrike, 28, Sig::Take::Abs32, &g_items},
        {"itemIsShield", kStrike, 34, Sig::Take::Rel32, &g_isShield},
        {"shownPhysicalDamage", "55 8B EC 51 53 8B 5D 08 56 8B F1 57 8B 7D 0C 8B 8E 86 00 00 00 8B 46 76", 0,
            Sig::Take::Match, &g_firstGetter},
    };

    // Whether a strike of the creature halves its damage, as the strike's test has it after the class.
    bool strikeHalves(const uint8_t* creature)
    {
        cObjectManager* objects = cObjectManager::instance();
        void* items = *reinterpret_cast<void* const*>(g_items);
        if (!objects || !items)
        {
            return false;
        }
        uint32_t right = 0, left = 0;
        std::memcpy(&right, creature + kRightHand, sizeof(right));
        std::memcpy(&left, creature + kLeftHand, sizeof(left));
        const cObject* leftItem = left ? objects->object(left) : nullptr;
        return right && objects->object(right) && leftItem && !(g_isShield(items, leftItem->type) & 0xFF);
    }

    // In place of the weapon class at the shown damage's test: not 0 for a class 0 weapon that strikes whole.
    uint32_t __fastcall shownClass(void* creature, void* edx, uint32_t hand)
    {
        const uint32_t weaponClass = g_weaponClass.ptr()(creature, edx, hand);
        if ((weaponClass & 0xFFFF) != 0 || strikeHalves(static_cast<const uint8_t*>(creature)))
        {
            return weaponClass;
        }
        return 0xFFFF;
    }

    // The halving tests from the first getter on: the `call weaponClass` of each.
    size_t findTests(uintptr_t (&calls)[kExpected + 1])
    {
        const auto* code = reinterpret_cast<const uint8_t*>(g_firstGetter);
        size_t found = 0;
        uint8_t pattern[32], mask[32];
        size_t length = 0;
        for (const char* p = kHalving; *p && length < sizeof(pattern);)
        {
            while (*p == ' ')
            {
                ++p;
            }
            if (p[0] == '?')
            {
                pattern[length] = 0;
                mask[length++] = 0;
            }
            else
            {
                char hex[3] = {p[0], p[1], 0};
                pattern[length] = static_cast<uint8_t>(std::strtoul(hex, nullptr, 16));
                mask[length++] = 0xFF;
            }
            p += 2;
        }
        for (size_t at = 0; at + length <= kScanBytes && found < std::size(calls); ++at)
        {
            bool match = true;
            for (size_t i = 0; i < length && match; ++i)
            {
                match = (code[at + i] & mask[i]) == pattern[i];
            }
            if (!match)
            {
                continue;
            }
            const uintptr_t call = g_firstGetter + at + 2;
            int32_t rel = 0;
            std::memcpy(&rel, code + at + 3, sizeof(rel));
            if (call + 5 + rel == g_weaponClass.address)
            {
                calls[found++] = call;
            }
        }
        return found;
    }
}

void ShownDamage::install()
{
    uintptr_t calls[kExpected + 1] = {};
    const size_t found = Sig::resolve(kSigs) == 0 ? findTests(calls) : 0;
    if (found != kExpected)
    {
        LOG("Shown damage: {} of the {} halving tests found, the fixed weapons still show half their damage", found,
            kExpected);
        return;
    }
    size_t redirected = 0;
    for (size_t i = 0; i < found; ++i)
    {
        redirected += Patch::redirectCall(calls[i], reinterpret_cast<const void*>(&shownClass)) ? 1 : 0;
    }
    LOG("Shown damage: the fixed weapons show their whole damage ({} of {} places)", redirected, found);
}

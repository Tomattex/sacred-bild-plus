#include "game/quest_drops.h"

#include "log.h"
#include "patch.h"
#include "sacred/address.h"
#include "sig.h"

#include <cstdint>
#include <cstring>

// The script interpreter (ENG 00AACF80) keeps the drops in a vector at +0x762C of {creature type, item type, chance in
// percent}, 12 bytes each; savegames and network games carry it as it is.
namespace
{
    struct Drop
    {
        uint32_t creature;
        uint32_t item;
        uint32_t chance;
    };

    struct DropList
    {
        Drop* begin;
        Drop* end;
        Drop* capacity;
    };

    constexpr uintptr_t kDrops = 0x762C;    // search() has it written out
    constexpr uint32_t kMaxRolled = 16;

    // The drop of a dying creature's loot (ENG 00559BF0) asks for each piece first (ENG 004B06D0, thiscall
    // (interpreter, creature type), ret 4) whether the scripts make it a quest item: the first entry of the creature,
    // after srand(time(0)), rand() % 100 + 1 <= chance and an item a creature can carry (ENG 00427920 on the types,
    // *00AAB5E4); else 0. Replaced: every entry of the creature is rolled, one of those that came up is the piece. No
    // srand: within a second it gave every roll the same number.
    Sacred::Thiscall<uint32_t(uint8_t* scripts, uint32_t creature)> g_roll{};
    decltype(g_roll)::Ptr g_origRoll = nullptr;
    Sacred::Cdecl<int()> g_rand{};
    Sacred::Thiscall<uint8_t(void* types, uint32_t item)> g_carriable{};
    Sacred::Global<void*> g_types{};

    // SetDrop (script command 137, ENG 004AFFF0): the creature at [esp+94h], the item at [esp+98h] (named: [esp+10h]
    // > 1), the chance at [esp+0B4h]. Its search of the list (ENG 004B017A) by the creature alone goes on, with ebp the
    // list's start and ecx the entry's index, to take the entry out (chance 0) or set its chance and item, else to
    // append one (also for the chance 0, an entry that drops nothing). The search takes the item into account now, and
    // a chance of 0 for an entry that is not there ends the command.
    uintptr_t g_search = 0;
    uintptr_t g_found = 0;
    uintptr_t g_notFound = 0;
    uintptr_t g_end = 0;

    constexpr const char* kSearch =
        "8B 95 30 76 00 00 8B BD 2C 76 00 00 8D B5 2C 76 00 00 2B D7 B8 AB AA AA 2A 33 C9 F7 EA D1 FA 8B C2 C1 E8 1F "
        "03 D0 74 35 8B EF 33 FF 8B 94 24 94 00 00 00 8B 04 2F 3B C2 0F 84 ?? ?? ?? ?? 8B 56 04 8B 06 2B D0 B8 AB AA "
        "AA 2A F7 EA D1 FA 8B C2 41 C1 E8 1F 03 D0 83 C7 0C 3B CA 72 CF 83 7C 24 10 01 0F 8E ?? ?? ?? ??";
    constexpr const char* kRoll =
        "53 55 56 8B F1 57 33 FF 8B 8E 30 76 00 00 8B 86 2C 76 00 00 2B C8 B8 AB AA AA 2A F7 E9 D1 FA 8B C2 C1 E8 1F "
        "03 D0 74 34 8B 9E 2C 76 00 00 8B 6C 24 14 39 2B 74 2F 8B 8E 30 76 00 00 8B 96 2C 76 00 00 2B CA B8 AB AA AA "
        "2A F7 E9 D1 FA 8B CA 47 C1 E9 1F 03 D1 83 C3 0C 3B FA 72 D6 5F 5E 5D 33 C0 5B C2 04 00 6A 00 E8 ?? ?? ?? ?? "
        "50 E8 ?? ?? ?? ?? 83 C4 08 E8 ?? ?? ?? ?? 99 B9 64 00 00 00 8D 3C 7F F7 F9 8B 86 2C 76 00 00 C1 E7 02 8B 4C "
        "07 08 42 3B D1 77 C5 8B 54 07 04 8B 0D ?? ?? ?? ?? 52 E8 ?? ?? ?? ??";
    const Sig::Entry kSigs[] = {
        {"setDropSearch", kSearch, 0, Sig::Take::Match, &g_search},
        {"setDropFound", kSearch, 58, Sig::Take::Rel32, &g_found},
        {"setDropNotFound", kSearch, 93, Sig::Take::Match, &g_notFound},
        {"setDropEnd", kSearch, 100, Sig::Take::Rel32, &g_end},
        {"scriptDropRoll", kRoll, 0, Sig::Take::Match, &g_roll},
        {"crtRand", kRoll, 0x76, Sig::Take::Rel32, &g_rand},
        {"itemTypes", kRoll, 0x9D, Sig::Take::Abs32, &g_types},
        {"typeCarriable", kRoll, 0xA3, Sig::Take::Rel32, &g_carriable},
    };

    __declspec(naked) void search()
    {
        __asm
        {
            lea esi, [ebp + 0x762C]
            mov edx, dword ptr [esi]
            xor ecx, ecx
        next:
            cmp edx, dword ptr [esi + 4]
            jae notFound
            mov eax, dword ptr [edx]
            cmp eax, dword ptr [esp + 0x94]
            jne skip
            cmp dword ptr [esp + 0x10], 1
            jle found
            mov eax, dword ptr [edx + 4]
            cmp eax, dword ptr [esp + 0x98]
            je found
        skip:
            add edx, 12
            inc ecx
            jmp next
        found:
            mov ebp, dword ptr [esi]
            jmp dword ptr [g_found]
        notFound:
            cmp dword ptr [esp + 0x10], 1
            jle append
            cmp dword ptr [esp + 0xB4], 0
            jne append
            jmp dword ptr [g_end]
        append:
            jmp dword ptr [g_notFound]
        }
    }

    uint32_t __fastcall roll(uint8_t* scripts, void*, uint32_t creature)
    {
        const auto* list = reinterpret_cast<const DropList*>(scripts + kDrops);
        uint32_t rolled[kMaxRolled];
        uint32_t count = 0;
        for (const Drop* drop = list->begin; drop != list->end && count < kMaxRolled; ++drop)
        {
            if (drop->creature != creature)
            {
                continue;
            }
            const uint32_t roll = static_cast<uint32_t>(g_rand() % 100) + 1;
            if (roll <= drop->chance && (g_carriable(*g_types, drop->item) & 0xFF))
            {
                rolled[count++] = drop->item;
            }
        }
        if (count == 0)
        {
            return 0;
        }
        return count == 1 ? rolled[0] : rolled[static_cast<uint32_t>(g_rand()) % count];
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

void QuestDrops::install()
{
    if (Sig::resolve(kSigs) != 0)
    {
        LOG("Quest drops: the scripts' drop code is not there, two quests on one creature type still share its drop");
        return;
    }
    Patch::begin();
    Patch::hook(g_origRoll, g_roll, &roll, "script drop roll");
    if (!Patch::commit())
    {
        return;
    }
    // `mov edx, [ebp+7630h]`, 6 bytes: the search's first instruction.
    if (jumpTo(g_search, 6, reinterpret_cast<const void*>(&search)))
    {
        LOG("Quest drops: an entry per creature type and item, two quests on one creature type both drop");
    }
}

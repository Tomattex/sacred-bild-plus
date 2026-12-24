#include "game/quest_companions.h"

#include "log.h"
#include "patch.h"
#include "sacred/address.h"
#include "sig.h"

#include <cstdint>
#include <cstring>

// The scripts' `befriedet_rg<region>` functions count a region's finished quests in a variable of the same name and make
// peace (command 124) when it is a number. The dialogs offer the companion in a branch with the test "variable greater
// than" (the IF tag 0x6D, ENG 00498F6A in the IF command 004987B0): region 2 `> 4` (Dialog:Tochter201) with the peace at
// 4, all of the region's quests, and region 23 `> 3` (Dialog:rg23g1_Anya_start) with the peace at 2 and three quests in
// all. Sacred 1.8 had the peace at 5 and 4. The scripts are read from FunkCode.bin as they run, so the number is replaced
// as the test compares it.
namespace
{
    constexpr uintptr_t kTestName = 0xA460;     // the interpreter's last name operand: the variable
    constexpr uintptr_t kTestNumber = 0xA860;   // and the number it is compared with

    struct Test
    {
        const char* var;
        int32_t asked;      // the script's number, greater than which the variable has to be
        int32_t atPeace;    // the one that is true from the region's peace on
    };
    // No other test in the scripts has one of these pairs (bin\TYPE_NPC_*, NetScriptCamp).
    constexpr Test kTests[] = {
        {"befriedet_rg2", 4, 3},
        {"befriedet_rg23", 3, 1},
    };

    // `mov eax, [esi+0A860h]` before `cmp ecx, eax; jle no`: esi the interpreter, ecx the variable's value.
    uintptr_t g_number = 0;
    uintptr_t g_compare = 0;
    Sacred::Global<uint8_t> g_network{};

    const Sig::Entry kSigs[] = {
        {"scriptGreaterNumber", "8D 54 ED 00 8B 4C 90 20 8B 86 60 A8 00 00 3B C8 0F 8E", 8, Sig::Take::Match, &g_number},
        {"scriptGreaterCompare", "8D 54 ED 00 8B 4C 90 20 8B 86 60 A8 00 00 3B C8 0F 8E", 14, Sig::Take::Match,
            &g_compare},
        {"companionsNetworkGame", "38 1D ?? ?? ?? ?? 74 0A E8 ?? ?? ?? ?? 38 58 01 74 63 8B 4E 38", 2,
            Sig::Take::Abs32, &g_network},
    };

    int32_t __cdecl numberOf(const uint8_t* scripts)
    {
        int32_t number = 0;
        std::memcpy(&number, scripts + kTestNumber, sizeof(number));
        if (*g_network)
        {
            return number;
        }
        const char* var = reinterpret_cast<const char*>(scripts + kTestName);
        for (const Test& test : kTests)
        {
            if (number == test.asked && _stricmp(var, test.var) == 0)
            {
                return test.atPeace;
            }
        }
        return number;
    }

    __declspec(naked) void minimum()
    {
        __asm
        {
            push ecx
            push edx
            push esi
            call numberOf
            add esp, 4
            pop edx
            pop ecx
            jmp dword ptr [g_compare]
        }
    }
}

void QuestCompanions::install()
{
    if (Sig::resolve(kSigs) != 0)
    {
        LOG("Quest companions: the scripts' comparison is not there, Adelina and Anya still never offer to come along");
        return;
    }
    uint8_t code[6] = {0xE9, 0, 0, 0, 0, 0x90};
    const int32_t rel = static_cast<int32_t>(reinterpret_cast<uintptr_t>(&minimum) - (g_number + 5));
    std::memcpy(code + 1, &rel, sizeof(rel));
    if (Patch::write(g_number, code, sizeof(code)))
    {
        LOG("Quest companions: Adelina and Anya offer to come along once their region is at peace");
    }
}

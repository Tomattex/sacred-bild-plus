#include "game/exit_granny.h"

#include "log.h"
#include "patch.h"
#include "sig.h"

#include <cstdint>

// terminateApp (ENG 00817580, from the window's WM_CLOSE) ends the engine, the menus, the interface, the models' cache
// (ENG 00411650, cGrannyModelManager::flushCache) and then Granny (ENG 004016D0, cdecl (), its only caller): it
// deletes cGranny (ENG 00AA42C4), whose destructor (ENG 00401410) closes the queued sequences, the poses and Granny
// itself under its critical section. Nothing of it is written anywhere.
namespace
{
    uintptr_t g_grannyEnd = 0;  // terminateApp's call of it

    const Sig::Entry kSigs[] = {
        // terminateApp's start: `mov eax, [running]; push ebx; xor ebx, ebx; cmp eax, ebx; je; push esi; push text;
        // mov [running], ebx; call logPrintf; add esp, 4`, then five calls: the engine, the menus, the interface, the
        // cache, Granny.
        {"terminateGrannyCall",
            "A1 ?? ?? ?? ?? 53 33 DB 3B C3 0F 84 ?? ?? ?? ?? 56 68 ?? ?? ?? ?? 89 1D ?? ?? ?? ?? E8 ?? ?? ?? ?? 83 C4 04 "
            "E8 ?? ?? ?? ?? E8 ?? ?? ?? ?? E8 ?? ?? ?? ?? E8 ?? ?? ?? ?? E8",
            0x38, Sig::Take::Match, &g_grannyEnd},
    };

    // The last thing the game does, its settings and its log written: `push 1000; call [Sleep]` (ENG 00818159).
    uintptr_t g_lastSleep = 0;
    const Sig::Entry kSleepSigs[] = {
        {"exitSleep", "83 C4 04 E8 ?? ?? ?? ?? 68 E8 03 00 00 FF 15 ?? ?? ?? ?? 68", 9, Sig::Take::Match, &g_lastSleep},
    };

    void __cdecl keepGranny()
    {
        LOG("Exit: Granny is left to the process's end");
    }
}

void ExitGranny::install()
{
    if (Sig::resolve(kSleepSigs) == 0 && Patch::imm32(g_lastSleep, 1000, 0))
    {
        LOG("Exit: without the second that the game slept at the end");
    }
    if (Sig::resolve(kSigs) != 0)
    {
        LOG("Exit: the game's end is not there, quitting after kills may still hang");
        return;
    }
    if (Patch::redirectCall(g_grannyEnd, reinterpret_cast<const void*>(&keepGranny)))
    {
        LOG("Exit: Granny is not taken down at the end");
    }
}

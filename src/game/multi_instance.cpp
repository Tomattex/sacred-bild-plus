#include "game/multi_instance.h"

#include "log.h"
#include "patch.h"

#include <windows.h>

#include <cstring>

// The game's single-instance check (start-up, ENG 00817B30): CreateMutexA(nullptr, TRUE, "SACRED_INSTANCE"), then
// "ERROR: Sacred is already running!" and out when GetLastError() is ERROR_ALREADY_EXISTS. The mutex guards nothing
// else; a second game shares the game folder (Settings.cfg, Save) as Sacred Gear's parallel runs do. Sacred Gear
// renames the mutex for its instances ("SACRED_INSTANCE-gear-NAME"), whichever of the two hooks is in front.
namespace
{
    using CreateMutexAFn = HANDLE(WINAPI*)(LPSECURITY_ATTRIBUTES, BOOL, LPCSTR);
    CreateMutexAFn g_origCreateMutexA = nullptr;

    constexpr char kInstanceMutex[] = "SACRED_INSTANCE";

    HANDLE WINAPI hookCreateMutexA(LPSECURITY_ATTRIBUTES attributes, BOOL owner, LPCSTR name)
    {
        HANDLE mutex = g_origCreateMutexA(attributes, owner, name);
        if (mutex && name && std::strncmp(name, kInstanceMutex, sizeof(kInstanceMutex) - 1) == 0 &&
            GetLastError() == ERROR_ALREADY_EXISTS)
        {
            LOG("Another game is running: this one starts as well");
            SetLastError(ERROR_SUCCESS);
        }
        return mutex;
    }
}

void MultiInstance::install()
{
    g_origCreateMutexA = static_cast<CreateMutexAFn>(
        Patch::iat("KERNEL32.dll", "CreateMutexA", reinterpret_cast<void*>(&hookCreateMutexA)));
    if (!g_origCreateMutexA)
    {
        LOG("Single-instance check: the game does not import CreateMutexA, left as it is");
    }
}

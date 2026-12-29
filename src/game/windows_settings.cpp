#include "game/windows_settings.h"

#include "log.h"
#include "patch.h"

#include <windows.h>

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cwctype>
#include <string>

namespace
{
    using InfoFn = BOOL(WINAPI*)(UINT action, UINT param, PVOID data, UINT profile);
    InfoFn g_info = nullptr;

    // The game's start (ENG 00811240) reads each value and then changes it, the filter keys last; its end (ENG 00811390) writes them back.
    struct Values
    {
        DWORD lock = 0, saver = 0, power = 0, sticky = 0, toggle = 0;
        FILTERKEYS filter{};
    };
    Values g_before;
    std::atomic<bool> g_changed{false};     // the game's values are in Windows, ours to set back
    bool g_guest = false;                   // another game changed them
    bool g_started = false;                 // the last change of the game's start has come
    constexpr DWORD kWindowsLock = 200000;  // Windows' own wait, in ms

    std::wstring file()
    {
        wchar_t dir[MAX_PATH] = {};
        const DWORD length = GetEnvironmentVariableW(L"LOCALAPPDATA", dir, MAX_PATH);
        return length && length < MAX_PATH ? std::wstring(dir) + L"\\SacredBild-windows.txt" : std::wstring();
    }

    Values now()
    {
        Values v;
        g_info(SPI_GETFOREGROUNDLOCKTIMEOUT, 0, &v.lock, 0);
        g_info(SPI_GETSCREENSAVEACTIVE, 0, &v.saver, 0);
        g_info(SPI_GETPOWEROFFACTIVE, 0, &v.power, 0);
        STICKYKEYS sticky{sizeof(sticky), 0};
        g_info(SPI_GETSTICKYKEYS, sizeof(sticky), &sticky, 0);
        TOGGLEKEYS toggle{sizeof(toggle), 0};
        g_info(SPI_GETTOGGLEKEYS, sizeof(toggle), &toggle, 0);
        v.sticky = sticky.dwFlags;
        v.toggle = toggle.dwFlags;
        v.filter.cbSize = sizeof(v.filter);
        g_info(SPI_GETFILTERKEYS, sizeof(v.filter), &v.filter, 0);
        return v;
    }

    // Only what still has the game's value: the user may have chosen another since.
    void put(const Values& to)
    {
        const Values is = now();
        if (is.lock != to.lock)
        {
            g_info(SPI_SETFOREGROUNDLOCKTIMEOUT, 0, reinterpret_cast<PVOID>(static_cast<uintptr_t>(to.lock)), SPIF_UPDATEINIFILE | SPIF_SENDCHANGE);
        }
        if (!is.saver && to.saver)
        {
            g_info(SPI_SETSCREENSAVEACTIVE, 1, nullptr, SPIF_SENDCHANGE);
        }
        if (!is.power && to.power)
        {
            g_info(SPI_SETPOWEROFFACTIVE, 1, nullptr, SPIF_SENDCHANGE);
        }
        if (!is.sticky && to.sticky)
        {
            STICKYKEYS sticky{sizeof(sticky), to.sticky};
            g_info(SPI_SETSTICKYKEYS, sizeof(sticky), &sticky, 0);
        }
        if (!is.toggle && to.toggle)
        {
            TOGGLEKEYS toggle{sizeof(toggle), to.toggle};
            g_info(SPI_SETTOGGLEKEYS, sizeof(toggle), &toggle, 0);
        }
        if (!is.filter.dwFlags && to.filter.dwFlags)
        {
            FILTERKEYS filter = to.filter;
            g_info(SPI_SETFILTERKEYS, sizeof(filter), &filter, 0);
        }
    }

    constexpr const char* kFormat = "SacredBild windows 1 %lu %lu %lu %lu %lu %lu %lu %lu %lu %lu %lu";

    bool keep(const Values& v)
    {
        FILE* out = nullptr;
        const std::wstring path = file();
        if (path.empty() || _wfopen_s(&out, path.c_str(), L"wb") != 0 || !out)
        {
            return false;
        }
        std::fprintf(out, kFormat, GetCurrentProcessId(), v.lock, v.saver, v.power, v.sticky, v.toggle, v.filter.dwFlags, v.filter.iWaitMSec,
            v.filter.iDelayMSec, v.filter.iRepeatMSec, v.filter.iBounceMSec);
        return std::fclose(out) == 0;
    }

    bool kept(Values& v, DWORD& process)
    {
        FILE* in = nullptr;
        const std::wstring path = file();
        if (path.empty() || _wfopen_s(&in, path.c_str(), L"rb") != 0 || !in)
        {
            return false;
        }
        v.filter.cbSize = sizeof(v.filter);
        const int read = std::fscanf(in, kFormat, &process, &v.lock, &v.saver, &v.power, &v.sticky, &v.toggle, &v.filter.dwFlags, &v.filter.iWaitMSec,
            &v.filter.iDelayMSec, &v.filter.iRepeatMSec, &v.filter.iBounceMSec);
        std::fclose(in);
        return read == 11;
    }

    // The process that wrote the file still runs, and it is a game: numbers are used again.
    bool runs(DWORD process)
    {
        const HANDLE handle = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION | SYNCHRONIZE, FALSE, process);
        if (!handle)
        {
            return false;
        }
        wchar_t path[MAX_PATH] = {};
        DWORD length = MAX_PATH;
        std::wstring name = QueryFullProcessImageNameW(handle, 0, path, &length) ? path : L"";
        std::transform(name.begin(), name.end(), name.begin(), [](wchar_t c) { return static_cast<wchar_t>(std::towlower(c)); });
        const bool alive = WaitForSingleObject(handle, 0) == WAIT_TIMEOUT;
        CloseHandle(handle);
        return alive && process != GetCurrentProcessId() && name.substr(name.find_last_of(L'\\') + 1).starts_with(L"sacred");
    }

    BOOL WINAPI hookInfo(UINT action, UINT param, PVOID data, UINT profile)
    {
        switch (action)
        {
        case SPI_GETFOREGROUNDLOCKTIMEOUT:
        {
            const BOOL done = g_info(action, param, data, profile);
            // What the game's end left there before: the value's address in the game.
            if (done && data && *static_cast<DWORD*>(data) == reinterpret_cast<uintptr_t>(data))
            {
                LOG("Windows' settings: the wait before a program may come to the front was the game's mistake, {} ms again", kWindowsLock);
                *static_cast<DWORD*>(data) = kWindowsLock;
                g_before.lock = kWindowsLock;
            }
            return done;
        }
        case SPI_SETFOREGROUNDLOCKTIMEOUT:
        case SPI_SETSCREENSAVEACTIVE:
        case SPI_SETPOWEROFFACTIVE:
        case SPI_SETSTICKYKEYS:
        case SPI_SETTOGGLEKEYS:
        case SPI_SETFILTERKEYS:
            if (g_guest)
            {
                return TRUE;
            }
            if (g_started)
            {
                WindowsSettings::restore();     // the game's end
                return TRUE;
            }
            if (!g_changed.exchange(true) && !keep(g_before))
            {
                LOG("Windows' settings: they could not be kept in a file, a crash would leave them changed");
            }
            g_started = action == SPI_SETFILTERKEYS;
            return g_info(action, param, data, profile & ~static_cast<UINT>(SPIF_UPDATEINIFILE));
        default:
            return g_info(action, param, data, profile);
        }
    }
}

void WindowsSettings::restore()
{
    if (g_changed.exchange(false))
    {
        put(g_before);
        DeleteFileW(file().c_str());
        LOG("Windows' settings: set back as they were");
    }
}

void WindowsSettings::keepAwake()
{
    constexpr ULONGLONG kEvery = 30000;
    static ULONGLONG s_last = 0;
    const ULONGLONG time = GetTickCount64();
    if (!s_last || time - s_last >= kEvery)
    {
        s_last = time;
        SetThreadExecutionState(ES_DISPLAY_REQUIRED | ES_SYSTEM_REQUIRED);
    }
}

void WindowsSettings::install()
{
    g_info = static_cast<InfoFn>(Patch::importTarget("USER32.dll", "SystemParametersInfoA"));
    if (!g_info)
    {
        return;
    }
    Values left;
    DWORD process = 0;
    if (kept(left, process))
    {
        g_guest = runs(process);
        if (!g_guest)
        {
            put(left);
            DeleteFileW(file().c_str());
            LOG("Windows' settings: the last game did not set them back, done now");
        }
    }
    g_before = now();
    Patch::iat("USER32.dll", "SystemParametersInfoA", reinterpret_cast<void*>(&hookInfo));
    LOG("Windows' settings: {}", g_guest ? "another game has changed them, this one leaves them alone" : "set back after a crash as well");
}

#include "log.h"

#include <windows.h>
#include <share.h>
#include <cerrno>
#include <cstdio>
#include <mutex>
#include <string>

namespace
{
    std::mutex g_mutex;
    FILE* g_file = nullptr;
}

void Log::init(const wchar_t* path)
{
    std::scoped_lock lock(g_mutex);
    auto with = [](const std::wstring& file, const std::wstring& suffix) {
        std::wstring name = file;
        const size_t dot = name.rfind(L'.');
        name.insert(dot == std::wstring::npos ? name.size() : dot, suffix);
        return name;
    };
    // A game already running from this folder writes the log: this one takes SacredBild.2.log (.3 ...).
    for (int n = 1; n <= 9 && !g_file; ++n)
    {
        const std::wstring name = n == 1 ? std::wstring(path) : with(path, L"." + std::to_wstring(n));
        if (FILE* probe = _wfsopen(name.c_str(), L"r+", _SH_DENYWR))
        {
            std::fclose(probe);
        }
        else if (errno == EACCES)
        {
            continue;
        }
        // Keep the two previous runs' logs (SacredBild.log -> .prev.log -> .prev2.log).
        MoveFileExW(with(name, L".prev").c_str(), with(name, L".prev2").c_str(), MOVEFILE_REPLACE_EXISTING);
        MoveFileExW(name.c_str(), with(name, L".prev").c_str(), MOVEFILE_REPLACE_EXISTING);
        g_file = _wfsopen(name.c_str(), L"w", _SH_DENYWR);
    }
}

void Log::write(std::string_view line)
{
    SYSTEMTIME t;
    GetLocalTime(&t);
    std::scoped_lock lock(g_mutex);
    if (!g_file)
    {
        return;
    }
    std::fprintf(g_file, "%02u:%02u:%02u.%03u [%5lu] %.*s\n", t.wHour, t.wMinute, t.wSecond, t.wMilliseconds,
        GetCurrentThreadId(), static_cast<int>(line.size()), line.data());
    std::fflush(g_file);
}

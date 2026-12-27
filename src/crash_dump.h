#pragma once
#include <string>

// Writes a minidump (`<prefix>-YYYYMMDD-HHMMSS.dmp` in `dir`) when the process crashes, then hands the crash on to
// the filter the game set ([Debug] CrashDump).
namespace CrashDump
{
    // Call early in DllMain, before the game's CRT starts and sets its own filter.
    void install(const std::wstring& dir, const wchar_t* prefix);
    // Writes one of the process as it is, `SacredBild-<what>-...dmp`: from a thread of its own, for a game that hangs.
    // Always the small kind. Its path, empty if there is none ([Debug] CrashDump=0, or it failed).
    std::wstring writeNow(const wchar_t* what);
}

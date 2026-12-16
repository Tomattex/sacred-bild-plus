#pragma once
#include <map>
#include <string>
#include <utility>
#include <vector>

// The game's own settings file, Settings.cfg next to the exe: "KEY : value" lines, which the game reads as it starts
// and writes back with its options (a key it misses gets its default).
namespace SettingsCfg
{
    // Keys in upper case.
    using Values = std::map<std::wstring, std::wstring>;

    // The file's keys and values; empty if there is no file.
    Values read(const std::wstring& path);
    // Sets each key (upper case) to its value: in its line where the file has it, else in a line at the end. False if
    // the file couldn't be written.
    bool write(const std::wstring& path, const std::vector<std::pair<std::wstring, std::wstring>>& values);
}

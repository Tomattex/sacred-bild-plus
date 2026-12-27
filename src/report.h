#pragma once
#include <string>
#include <vector>

// One file a player can send with a bug report: the logs, the settings, what is wrong with the install, facts about the PC
// and the newest crash dumps, as a zip on the desktop. What is private is taken out first: of Settings.cfg nothing about the
// network (it holds the account, its password and the CD keys), and everywhere the account's and the Windows user's names,
// the PC's name and every IP address. The dumps are searched for the account, password and keys too.
namespace Report
{
    // `findings`: lines about the install, in English. The file's path, empty with `error` set if it could not be written.
    std::wstring write(const std::wstring& gameDir, const std::vector<std::wstring>& findings, std::wstring& error);
    // Opens the file's folder in Explorer with it chosen.
    void show(const std::wstring& path);
}

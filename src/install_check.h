#pragma once
#include <string>
#include <vector>

// What is wrong with an install, for the settings window's Help page and the report: only looks, changes nothing.
namespace InstallCheck
{
    enum class Level
    {
        Good,
        Note,       // worth knowing when something does not work
        Problem,
    };
    struct Finding
    {
        Level level;
        std::wstring text;      // in the settings window's language
    };
    // `known`: SacredBild found its way in this sacred.exe.
    std::vector<Finding> run(const std::wstring& gameDir, bool known);
}

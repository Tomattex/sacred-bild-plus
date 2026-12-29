#pragma once
#include <string>

// [Launcher] in SacredBild.ini (read by config.cpp).
namespace Config
{
    struct Launcher
    {
        // The settings window before the game starts ([Launcher] HideSettingsWindow=0).
        bool settingsWindow = true;
        // Its language: "EN", "ES", or empty for the one Windows is in.
        std::wstring language;
        // Ask GitHub for the latest release while the window shows (update_check.h): 0 no, 1 yes, 2 test versions too.
        int checkUpdates = 1;
    };
    inline Launcher launcher;
}

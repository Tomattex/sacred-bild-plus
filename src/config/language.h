#pragma once
#include <string>

// [Language] in SacredBild.ini (read by config.cpp). The language itself is the game's LANGUAGE in Settings.cfg.
namespace Config
{
    struct Language
    {
        // The voices: empty = those of the game's language, "own" = the game's own PAK\sound.pak, or a code ("DE") for
        // PAK\sound.de.pak whatever the texts are.
        std::wstring speech;
    };
    inline Language language;
}

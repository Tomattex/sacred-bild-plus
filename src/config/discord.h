#pragma once

// [Discord] in SacredBild.ini (read by config.cpp).
namespace Config
{
    struct Discord
    {
        // Discord shows what the player does (menu, single player or online, the hero, the region) under their name.
        bool richPresence = true;
    };
    inline Discord discord;
}

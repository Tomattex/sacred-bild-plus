#pragma once
#include <string>

// [Game] in SacredBild.ini (read by config.cpp): fixes of the game's own behaviour, and how it is played.
namespace Config
{
    struct Game
    {
        // The game's area collector (combat arts like Multi-Hit, area attacks, creature searches) looks into the
        // sectors around a spot only when the spot is within 80 units of them, so an area with a larger radius misses
        // creatures next door. On: the eight neighbour sectors are always searched (every creature is still tested
        // against the radius).
        bool areaSectors = true;
        // A key or mouse button that uses the selected combat art or spell as the right mouse button does, at the
        // cursor (game/cast_key.cpp has the names); empty: none.
        std::wstring castKey;
        // An item's "Chance of open wounds" (effect 857) only ever counted the struck creature's own items, so it never
        // wounded the foe its wearer strikes (a monster wears none). On: the striker's items count (game/open_wounds.h).
        bool openWounds = false;
        // A single player game waits while another window has the focus (game/background_pause.h).
        bool pauseInBackground = true;
        // The land's music plays on without the turns of its own sounds, at night too (game/music.h).
        bool steadyMusic = false;
        // A chime as a foe drops a unique item or a part of a set (game/item_sounds.h).
        bool valuableDrops = true;
        // A click far away takes the hero all the way, through closed doors too (game/click_walk.h).
        bool walkOn = true;
    };
    inline Game game;
}

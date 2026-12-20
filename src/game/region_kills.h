#pragma once

// Each region counts down the enemies killed in it (the Tab map's "(7500/7500)" after its name); below 1000 the game
// announces it and gives the region's boss quest. The game kept the counts in memory only: every start of the game
// (and every return to the main menu) set them back to the full number, so a region's boss needed some 6500 kills in
// one sitting (also in the original game). The counts now go with the savegame: saving Save\GAMEnn.PAK writes them to
// Save\GAMEnn.kills, and loading the savegame puts them back, with whether the boss was announced, so its quest never
// comes twice. A savegame without that file (made without SacredBild, or before) loads as before; so does one the file
// does not belong to (written over by the game without SacredBild). Single player.
namespace RegionKills
{
    // Its own Detours transaction.
    void install();
}

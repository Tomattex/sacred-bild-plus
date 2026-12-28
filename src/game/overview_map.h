#pragma once

// The overview map (Tab) and the world map's magnifier:
//   - The names of the settlements the hero has explored stand where the settlements are. The game's code for them never ran, and
//     its places were those of the world map's curved letters.
//   - A line tells how many of a region's quests are done of those that bring it to peace. No text of the game told it.
//   - The last foes of a quest have an arrow at the map's edge (white), as the compass has a blinking pin for them. That pin
//     went out after a minute, now it stays until the foe is found.
//   - The titles of quests close together no longer lie over each other.
namespace OverviewMap
{
    void install();
}

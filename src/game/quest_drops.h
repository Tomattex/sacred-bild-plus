#pragma once

// Quest items that monsters drop: a quest's script names a creature type and the item it drops with a chance
// (SetDrop), and the chance 0 again once enough were collected. The game kept one entry per creature type, so of two
// open quests on the same type (Stolen Iron Bars and Collect Orc Rings on orcs, Ornate Staff of Rituals and Books of
// Faith, Antidote and Special Flavor, A Brother in Need and New Potions, The Epidemic and Salvation of the Doomed) the
// later one took the entry over, and its end took the entry away: the earlier quest's item never dropped again and the
// quest could not be finished (also in the original game). There is an entry per creature type and item now, a kill
// rolls each of them, and a chance of 0 takes away only the entry of its item.
namespace QuestDrops
{
    // Its own Detours transaction.
    void install();
}

#pragma once

// The log book's quest items: a list of (item, key) per player, the key 0 for an item without one. The game asks
// whether an item is there by its id or its key, mostly with the key 0 (none); an item kept without a key matched
// that 0, so once one was in the list (the vase of "The Riddle in the Desert"), the answer was always yes: every
// item picked up after it counted as there already and was not added, and the quests waiting for one could not be
// finished (Whispers in the Wind, The Painting and others; also in the original game). The key 0 now matches nothing.
namespace QuestItems
{
    // Its own Detours transaction.
    void install();
}

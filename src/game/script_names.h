#pragma once

// The scripts find a named object (a quest's door, an NPC) through a map of names to object ids, which answered the id
// it kept for a name without asking whether that object still existed, or was another object by now. A state a script
// set on such a name went to nothing and was lost; OpenSacred reads this as why the catacomb gate of The Scroll of
// Mhic'Dar-Mon and the dungeon door of The Spider Monster of Moorbrook stay locked for good when the place was visited
// before the quest (also in the original game). An id whose object is gone, or is another object now, counts as no
// answer: the scripts look for the name among the objects as they do for a name the map does not hold, and a state
// set on a name no object has is kept for the object that next takes the name, as the game does for a door not made
// yet.
namespace ScriptNames
{
    // Its own Detours transaction.
    void install();
}

#pragma once

// A quest's monster that shares its name with ordinary creatures is made even if one of those is about. A script that
// makes a creature with a name first looks whether the creature of that name exists and, if so, only moves it. The
// search also takes a creature without a name of its own whose type goes by that name: Remembrance's Restless Pirate
// (Underworld) was any ordinary pirate, often a dead one, and then there was nothing to kill (also in the original
// game).
namespace QuestSpawns
{
    void install();
}

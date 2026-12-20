#pragma once

// A script that teleported a hero on horseback moved only the horse, which carries its rider, and was told it worked
// even where the horse could not go: into a dungeon the horse stayed, and so did the hero. Riding onto H'Runga'zz's
// altar (quest 5003) took the ritual's trigger away without taking the hero to the god, and the quest was stuck (also
// in the original game). Where the horse cannot go now, the hero gets off and goes alone; the horse waits where it
// stood and stays the hero's.
namespace MountedTeleport
{
    // Its own Detours transaction.
    void install();
}

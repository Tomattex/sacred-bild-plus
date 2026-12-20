#pragma once

// The rain's sound played in dungeons and at the lowest detail level, where no rain falls (also in the original game):
// the weather's update started the rain's loop and set its volume by the drops' count without the two tests its
// drawing makes. It makes them now, and stops a loop that plays when one holds.
namespace RainSound
{
    // Its own Detours transaction.
    void install();
}

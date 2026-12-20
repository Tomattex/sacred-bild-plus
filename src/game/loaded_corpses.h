#pragma once

// Corpses lie on after a savegame is loaded as they lay before (also in the original game). A creature's record plays
// its clip in play anew from its start before the record's AI and action states are read, so the check that keeps
// the dead to their dying clips saw a living creature: every corpse stood up and fell again. And a body vanishes 20 s
// after its death (5 s, 2 s at the lower detail levels) by the computer's clock, which no savegame holds: a load more
// than 20 s after the deaths, or after the computer was restarted, made every body vanish at once. Once a dead or
// dying creature's record is read, its clip is put at its end; a save keeps how long each body has lain, and the body
// lies the rest of its time after the load.
namespace LoadedCorpses
{
    // Its own Detours transaction.
    void install();
}

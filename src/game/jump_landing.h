#pragma once

// The jumping arts (Combat Jump, Stomping Jump, the dryads' leap) always land. The game plays a jump's clip slower the
// farther it goes, in whole steps: 5 - distance / 99, and 1 from 501 units on. From 495 to 500 units, some nine cells,
// that is 0: the clip never ends, the flight gets an endless time, and the hero stays "in the air" for good. He walks
// and strikes, but starts no combo, after trying one no art either, and with the pick-up animation he picks nothing up.
// Savegames and hero files keep that state (also in the original game; players report it since 2012). Those distances
// now get the slowest rate too, and a creature that was saved in an endless flight is let go as it is loaded.
namespace JumpLanding
{
    void install();

    // From LoadedCorpses, which hooks the creatures' record: its reading is over.
    void creatureLoaded(void* creature);
}

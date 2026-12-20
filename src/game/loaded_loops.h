#pragma once

// Effects that sound while they last sound again after a savegame is loaded (also in the original game): the load
// makes each effect's particle system anew and reads its record, but a system's looping sound is started only by its
// start, which a load doesn't run, so a lit torch's crackle, the holy light, a twister and 20 other kinds of effects
// went on in silence. Once the load lets the sounds play again, the loaded systems of those kinds play their loops.
namespace LoadedLoops
{
    // Its own Detours transaction.
    void install();
}

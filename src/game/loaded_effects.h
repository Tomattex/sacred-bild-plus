#pragma once

// Effects that follow a creature or a thing go on after a savegame is loaded (also in the original game). An effect
// object keeps the id and the stamp of its caster, its target and the object it follows, and takes an object whose
// stamp differs for one gone, ending at once. The savegame holds the ids but not the stamps, which the effect's
// constructor clears, so a load ended every effect that checks one at its first frame: a lit torch's flame (the
// torch stayed unlit), the hits' bleeds, a lich's ground poison, the glows of arts. Once the load has read every
// object, the effects take the stamps of the objects they name.
namespace LoadedEffects
{
    // Its own Detours transaction.
    void install();
}

#pragma once

// The Will-o'-the-Wisps of the Dryad Forest are an invisible body (creature type 1249) with an effect that is all one
// sees of them (type 0x48A, cParticleSystem_dryad_ghost). An effect that belongs to a creature asks for a place on its
// body in each update and stops for good when there is none. A body has one only while its model is loaded, near the
// screen: of a sector's wisps, made as the hero enters it, only those in view kept their light, and the hero met the
// others later as invisible enemies (also in the original game). The wisp's effect never uses that place, so it goes
// on without one.
namespace WispLights
{
    void install();
}

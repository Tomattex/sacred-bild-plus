#pragma once

struct IDirect3DDevice7;
namespace Sacred { struct cWorldView; }

// Footprints in sand and snow, kept and drawn by SacredBild. The game has 64 for everybody about, and shows one on each tile:
//   - A thousand of them: a crowd no longer takes the hero's away, and all on a tile show.
//   - They fade at the end of their eight seconds.
//   - Left and right foot stand side by side. The drawing knew both, the step never told which.
//   - They are as large as who made them, and horses leave hooves.
//   - Blood stays longer on the ground: the puddle under a body for 45 seconds (20), a blow's drops for about 30 (13).
// The ripples of who walks through water, in the same 64, stay the game's.
namespace Footprints
{
    void install();
    // After the ground and the water, before the objects.
    void draw(Sacred::cWorldView* view, IDirect3DDevice7* device);
}

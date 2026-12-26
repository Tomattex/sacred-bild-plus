#pragma once

// Pictures of the game with a flaw in them, repaired as they are loaded (also in the original game). A file in PAK that
// replaces one is left as it is.
// - The log book's Hero page shows the hero's portrait, a texture that fades out towards its edges into the paper.
//   Underworld's two (the Dwarf's and the Daemon's) are still half opaque at the edge, so the picture ends in a hard line
//   there. They fade out like the others here.
// - The lava's frames have a row of texels their tool never wrote, seen as short streaks of changing colors, one every
//   four cells. These take the color of the nearest good texel of their column.
// - One of the twelve pieces of Underworld's menu picture is see-through where the others are opaque.
namespace TextureRepairs
{
    void install();
}

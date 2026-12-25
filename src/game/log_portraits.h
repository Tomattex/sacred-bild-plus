#pragma once

// The log book's Hero page shows the hero's portrait, a texture that fades out towards its edges into the paper.
// Underworld's two (the Dwarf's and the Daemon's) are still half opaque at the edge, so the picture ends in a hard
// line there (also in the original game). They fade out like the others here, unless a file in PAK replaces them.
namespace LogPortraits
{
    void install();
}

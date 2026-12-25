#pragma once

// The overview map (Tab) and the preview the world map shows while its button is held are drawn from 25 sectors around
// a point (both by one function). Where the world has no sector (at its edges and in holes between regions) the
// original game draws no fog of war: the world, or the neighbours' pictures and their edges, show through there. The
// clearest case is the Dwarf's start: a dim diamond on an otherwise black map. North and west of the world's corner
// it also puts the 25 sectors one place off, which leaves notches at the preview's top. Both also in the original game.
namespace MapFog
{
    void install();
}

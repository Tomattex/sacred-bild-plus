#pragma once

// A tree over several creatures lets you see all of them. The game makes the corners of a tree's (or a roof's) picture
// see-through near your hero, your followers and the enemies about, but each of them wrote its own value over the one
// before, so an enemy a few steps away covered your hero with leaves again (also in the original game). The most
// see-through value of all of them stays now.
namespace TreeFade
{
    void install();
}

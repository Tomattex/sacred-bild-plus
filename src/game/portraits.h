#pragma once

namespace Sacred
{
    struct cUI_Manager;
}

// The column of portraits at the right edge, and what stands about it:
//   - Creatures that follow the hero without having been hired (summoned, raised) have a portrait too, in the places that are free.
//   - A click on the hero's own portrait, its ring or its bars no longer goes through to the ground behind it.
//   - The "+" tells how many points are left to spend.
//   - The signs of the kinds of damage under a pair of weapons: two shares of over a half summed up to a pale sign, now to a full one.
namespace Portraits
{
    void install();
    // Before the UI manager draws, in its UI scope (as EffectsBar::requestTooltip).
    void requestTooltip(Sacred::cUI_Manager* manager);
}

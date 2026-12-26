#pragma once

struct IDirect3DDevice7;

namespace Sacred
{
    struct cUI_Manager;
}

// The effects on the local hero (buffs, auras, potions, debuffs) as a row of the game's icons on the HUD, with the
// time each has left and, under the cursor, its name in the game's own tooltip. An icon fades in and out for the last five
// seconds of its effect.
namespace EffectsBar
{
    void install();
    // Before the UI manager draws, in its UI scope: the tooltip of the icon under the cursor, which the game shows
    // only in the frame it is asked for.
    void requestTooltip(Sacred::cUI_Manager* manager);
    // After the UI manager drew, in its UI scope.
    void draw(Sacred::cUI_Manager* manager, IDirect3DDevice7* device);
}

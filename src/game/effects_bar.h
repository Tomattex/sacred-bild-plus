#pragma once

struct IDirect3DDevice7;

namespace Sacred
{
    struct cCreature;
    struct cUI_Manager;
}

// The effects on the local hero (buffs, auras, potions, debuffs) as a row of the game's icons on the HUD, with the
// time each has left and, under the cursor, its name in the game's own tooltip. An icon fades in and out for the last five
// seconds of its effect. Two states of the hero that the game tells nowhere show there too: that he is on guard (Shift held in a
// fight), and that a deadly blow has only struck him down, which happens twice at most. The tooltip also tells what each effect
// changes; those that harm him have a red rim and stand first; Battle Rage, the vampire's thirst and Call of Death show the per
// cent gathered so far; statues of power and the hero's circles on the ground are there too. Smaller rows stand beside the
// followers' portraits and over the panel of the enemy under the cursor.
namespace EffectsBar
{
    void install();
    // Before the UI manager draws, in its UI scope: the tooltip of the icon under the cursor, which the game shows
    // only in the frame it is asked for.
    void requestTooltip(Sacred::cUI_Manager* manager);
    // After the UI manager drew, in its UI scope: only where the rows could not go under the game's tooltips, before which
    // install() has them drawn.
    void draw(Sacred::cUI_Manager* manager, IDirect3DDevice7* device);
    // A small row for one creature around `middle`, its foot at `bottom`, in the calling frame.
    void drawRow(IDirect3DDevice7* device, const Sacred::cCreature* creature, float middle, float bottom);
}

#pragma once

namespace Sacred
{
    struct cUI_Manager;
}

// The cursor over the taskbar's compass tells what its needle and pins point at, and how many steps away it is: the main quest,
// the newest side quest, the player's mark on the map and the last foe of a quest. The game has a help text for the compass
// that it never shows.
namespace CompassTip
{
    void install();
    // Before the UI manager draws, in its UI scope (as EffectsBar::requestTooltip).
    void requestTooltip(Sacred::cUI_Manager* manager);
}

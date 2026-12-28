#pragma once

// The panel of the enemy under the cursor in two rows ([UI] EnemyDetails): its name and its life, also in numbers, on the bar of its
// life; its resistances in numbers beside the game's icons, and how often the hero hits it and it hits the hero. The game shows the
// bar with the name, and the resistances as icons that are fainter the weaker they are.
// And while the backpack is open, which lies where the panel goes, it shows at the top of the screen, the game's own too. The game
// leaves it out.
namespace EnemyPanel
{
    void install();
}

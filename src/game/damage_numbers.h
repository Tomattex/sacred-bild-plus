#pragma once

// The numbers over the fights say more:
//   - A blow of the hero's or at the hero that misses says so. The game shows nothing, as for a blow too weak to hurt.
//   - The numbers over the enemies have the color of the damage: yellow as before for physical damage, orange for fire, blue for
//     magic, green for poison. A blow of several kinds shows each one's part in its color, "120+38". Those of blows that aren't the
//     hero's (the companions', other players') are paler.
//   - Life the hero wins back (a potion, a spell, a weapon that steals life; not what comes back by itself) floats up in green, the
//     little gains of a second together.
// What shows is up to the player ([UI] Floating..., DamageColors); see floating_texts.h.
namespace DamageNumbers
{
    void install();
}

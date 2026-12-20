#pragma once

// [Game] OpenWounds: an item's "Chance of open wounds" (effect 857) never wounded the foe the hero strikes (also in the
// original game). When a creature survives a strike of the local hero, its event handler (ENG 0052E590, at
// 00534FAB..0053514A) sums the 857 of the struck creature's own worn items and sockets and, on a roll below that sum,
// gives the struck creature the open wound (effect 23, the strike's damage over 10 for 10 s, from the hero). A monster
// wears no items, so the hero's 857 never counted; the sets' chance of open wounds right after it reads the attacker's
// pieces and works. On: the striker's items are summed, so the hero's 857 wounds the foe it strikes.
namespace OpenWounds
{
    void install();
}

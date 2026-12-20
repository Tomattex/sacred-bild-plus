#pragma once

// The ground zones of spells are kept through a savegame (also in the original game): the Battle Mage's banishing
// circle, the ring of frost and the Dark Elf's fog trap (art 1053) are zones on the ground that act on the creatures
// stepping in, kept in a list that the savegame doesn't hold and the hero's load emptied, so a load gave back the
// runes, icebergs or fog over a ground that banished and held nothing. The zones and their seconds left are written
// next to the savegame (Save\GAMEnn.PAK.zones) and put back when it is loaded. And a zone no longer loses 0.3 s each
// time a zone after it in the list ends first: the countdown started over after a removal (also in the original game).
namespace SpellZones
{
    // Its own Detours transaction.
    void install();
}

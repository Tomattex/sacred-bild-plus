#pragma once

namespace Sacred
{
    struct cObject;
}

// The lines of an item's description, corrected and completed (all of it is so in the original game too):
//   - A bonus that grows with an attribute ("+15 % Strength") tells how much that is for the hero.
//   - Life leech tells what the difficulty leaves of it: 80, 70, 60 and 50 per cent from silver to niobium.
//   - A flat resistance has no per cent sign, and a line against a kind of enemy that the game never applies is gone.
//   - While Alt is held, the rare bonuses are explained (Split, Shock Opponent, ...).
//   - The two prices that the Trading skill shows have words: what a merchant pays, and what the item is worth.
//   - What the sockets hold is there by its name, in the color of the socket's kind.
// Beside them: "Find Additional Potions" works for the items that have it alone, the Dwarf's cannon doesn't claim to slow him, and
// the smith's upgrades have their names.
namespace ItemLines
{
    void install();
    // Its price is what a merchant pays, though it isn't the hero's yet; nullptr for none.
    void found(const Sacred::cObject* item);
}

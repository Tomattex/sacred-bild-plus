#pragma once

// Errors of the game's own in the combat arts and the spells (all also in the original game):
//   - Attack (1002) with a bow strikes by its level, as its text says, in every class; the game knew only the Wood Elf's.
//   - Multi-Hit with a bow sends an arrow to each of the nearest foes; the nearest one got none, the target sometimes two.
//   - Whom a Ring of Ice held as its frost ran out moves again; it stayed frozen for good.
//   - The banishing circle's foes run away from it; they ran down the screen, some through it.
//   - Throwing Blades throws the weapon, not the shield in the other hand.
//   - The Dwarf's Attack with a gun turns to the next foe once its target is dead, and the last shot of his Wrath has a target.
//   - A kick pushes straight away at any frame rate.
//   - An undead torn apart by Tentacles gives its experience and what it holds.
//   - Stomping Jump's light is on those it stuns, not on the Gladiator.
//   - A protection or healing spell pointed at a foe goes to the hero himself; the game refused it. In a combo too, once the foe is dead.
//   - The Fire Daemon raises her fire damage; the form raised the poison damage.
//   - A combo whose first places are empty starts at its first art.
namespace ArtFixes
{
    void install();
}

#pragma once

// Errors of the game's own in the fights and in the creatures' behaviour (all also in the original game):
//   - A shooter on horseback has its aim by its own skills. The game read those of whoever it shot at, so a riding hero always
//     aimed with a third of the attack.
//   - "Damage paid with health" takes from the foe what it costs and shows. The raise came after the foe's health had fallen.
//   - Life leech gives all it takes. The game cut each strike's to a whole number, so small ones gave nothing; what is left now
//     counts for the next.
//   - A horse tramples at most sixty times a second, as at the original's frame rate.
//   - Nobody flinches at a strike that missed.
//   - Casters, bosses and goblins finish the few steps they take in a fight instead of trembling on the spot.
//   - Flying creatures turn where they mean to, not always toward the map's diagonal.
//   - A dryad that finds no place to leap to stays where she was.
//   - Shaddar's riders fight from where their horse has carried them, so they go on shooting.
//   - Creatures of a place the hero left keep their wounds, the undead are still there, and saving the game no longer brings the
//     dead ones back. A wisp's invisible body goes with its light.
//   - Townsfolk don't walk up to a corpse to chat.
//   - A healer beside the hero heals too, not only one some way off.
namespace FightFixes
{
    void install();

    // Another game was loaded: what is kept of the places left belongs to the one before.
    void forget();
}

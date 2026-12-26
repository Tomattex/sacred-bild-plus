#pragma once

// Thieves and brigands no longer turn peaceful together with the soldiers. After the battle quests (quest 72 for one)
// the scripts exchange the hostile soldiers of whole regions for good ones, and an exchange also gives the group's side.
// The game sets that side on every creature of a group in which it exchanged one, so the thieves, brigands and
// cutthroats that share a group with the soldiers came out friendly too, with a blue name (also in the original game). Now an
// exchange to the good side goes for the creatures it exchanged, and the others keep their own. An exchange that
// names no side at all (two in the scripts) leaves the group's as it is. To the evil side it goes for the whole group
// as before.
namespace SpawnSides
{
    void install();
}

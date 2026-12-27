#pragma once

// Quests that the scripts themselves leave without an end (also in the original game), mended as their functions run, so
// a savegame that is already stuck goes on too:
//   - The dying soldier in the desert (act 2, main quest) speaks to a hero who found his water before meeting him.
//   - Tussock the Trader, who ends The Magical Thistle, no longer vanishes with a knight of another quest: its script
//     names him where it means the knight.
//   - Vladimir's Panem et Circenses can still be taken by a hero who left his house without a word.
//   - The dungeon gate of Mhic'Dar-Mon's scroll and the cellar door of the Spider Monster of Moorbrook open for a hero
//     who was there before the quest: the scripts' unlocking then reached another door.
//   - Jacquaire comes to Braverock after his escort whichever way the hero leaves the forest.
// Single player games only.
namespace QuestScripts
{
    void install();
}

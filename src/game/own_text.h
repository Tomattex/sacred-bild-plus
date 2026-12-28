#pragma once

// SacredBild's own sentences in the game, where the game has no text to say it with, in the game's language: English,
// German, French, Spanish and Italian, else English.
namespace OwnText
{
    enum class Id
    {
        socketOthersLost,       // the smith's tooltip: the other sockets' items go with this one
        socketUpgradeLost,      // the same for a smith's upgrade itself
        enemyTooClose,          // why a click on somebody to talk to does nothing
        portalNotUsed,          // the world map: a portal the hero can't travel to yet
        caveMouth,              // the world map: a cave's mouth
        compassPin,             // the compass: the player's own mark on the map
        compassFoe,             // the compass: the nearest foe a quest still needs dead
        compassSteps,           // the compass: how far, %d the steps
        compassExit,            // the compass: the same to a cave's exit first
        regionPeace,            // the overview map: %d of %d quests until the area is at peace
        count,
    };
    const wchar_t* get(Id id);
}

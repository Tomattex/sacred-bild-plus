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
        miss,                   // floating up over the one a blow missed
        guard,                  // the effects' tooltip while Shift is held: what it does
        secondChanceLeft,       // the effects' tooltip once the hero was saved from a deadly blow: he can be once more
        secondChanceGone,       // the same: the next one kills him
        companionDied,          // a line on the screen: %s the companion's name
        horseLevel,             // a line on the screen: %d the horse's new level
        goldLost,               // a line on the screen as the hero wakes: %d the gold
        goldLostAt,             // the same with the place, %s
        count,
    };
    const wchar_t* get(Id id);
}

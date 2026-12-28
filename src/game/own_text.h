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
        artUpToLevel,           // an art's description, before a number: the strongest enemy it works on
        artUpToLevelNoBoss,     // the same, and on no boss
        artSunBurns,            // the vampire's form by day: before the health that the sun takes
        artCuresPoison,         // a healing art
        artEndsWithForm,        // Awaken Dead: how long the dead one follows her
        artMagicDamage,         // the Daemon's form: before its per cent
        artWheel,               // the arts' page: what the mouse wheel does over an art
        statueOfPower,          // the effects' tooltip: a statue raised a kind of the hero's damage
        count,
    };
    const wchar_t* get(Id id);
}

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
        // The second table (own_text_items.inc), a text beside its languages.
        itemsBefore = count - 1,
        potionLasts,            // a potion's tooltip: %d its seconds
        potionExperience,       // the Mentor's potion: %d the per cent more
        bookRead,               // a book's tooltip: its page is in the diary already
        leechHere,              // an item's line of life leech, at its end: %d the per cent it gives at this difficulty
        priceSell,              // an item's prices with the Trading skill: %d what a merchant pays, %d what it is worth
        priceBuy,               // the same of a merchant's goods: %d what they cost
        socketHolds,            // an item's description: %s the name of what is in a socket
        rareHint,               // an item's description, for one of the bonuses explained below
        rareOwnLife,            // what a rare bonus does, while Alt is held: 842
        rareSplit,              // 846
        rareNight,              // 850
        rareDay,                // 851
        rareTerror,             // 852
        rareSight,              // 853
        rareFlyers,             // 855
        rareSpells,             // 858
        rareNoStun,             // 861
        rareStun,               // 862
        rareUndead,             // 863
        rareGoldShield,         // 866
        rareWounds,             // 867
        rarePotions,            // 868
        buyItem,                // the purchase window: %s the item
        sellItem,               // the same for a sale
        goldAfter,              // the purchase window, after the price: %d the gold that the hero has then
        goldAfterSale,          // the same after a sale
        goldMissing,            // the purchase window: %d the gold that the hero lacks
        tradeBuy,               // the Trading skill's description: what a merchant takes over what a thing is worth
        tradeSell,              // the same: what he pays less
        tradeMost,              // Trading's and Charisma's descriptions: %d the most that a merchant pays the hero for one thing
        attrStrength,           // what an attribute does, in its panel
        attrEndurance,          // the same
        attrDexterity,          // the same
        attrPhysical,           // the same
        attrMental,             // the same
        attrCharisma,           // the same
        attrSources,            // an attribute's panel: %d its own with the level, %d the points spent, %d what items give
        attrOnePoint,           // the same, over what one more point changes
        attrArts,               // the same: a line's label
        attrSpells,             // the same
        attrLife,               // Physical Regeneration's panel: %.1f the health that comes back each second, fighting, near enemies, far from them
        skillSources,           // a skill's panel: %d the points spent, %d what items give
        skillAtLevel,           // a skill's panel, and a line on the screen: why it can't be raised
        setWithPieces,          // the sets' window: %d pieces are needed for %s, which is not there yet
        setPotions,             // what a set does that the game doesn't tell: 22 with 5 pieces
        setFire,                // the same: 23 with 6
        setFlight,              // the same: 58 with 6
        elementCount,           // the resistances' panel, beside a kind: the items that have it as their highest damage or resistance: %d of %d of them for the hidden bonus
        elementGiven,           // the same once the bonus is there: %d the items
        socketBronze,           // the smith's window, an empty socket: its kind
        socketSilver,           // the same
        socketGold,             // the same
        socketMore,             // the same: %s the kind, %d the per cent that this smith gets out of it
        noSockets,              // a line on the screen: an item sent to the smith's table
        noRoomBack,             // the same: what lies on the smith's table has no room in the backpack
        companionKind,          // a line on the screen: %s the companion's name, who does not take what is given
        companionOnly,          // the same for an item that is neither a weapon nor a shield
        companionNeeds,         // the same: %s the name, %s what is missing (Level, Strength, ...), %d how much, %d what there is
        portraitSelf,           // the hero's portrait: what a right click there does
        portraitTake,           // a companion's portrait: what a click there does while they carry a weapon
        portraitGive,           // the same: what else it is for
        clockNight,             // the compass's tooltip, under the date: %d:%02d when the night begins, %d:%02d when it ends
        shotSaved,              // a screenshot was written: its file
        shotFailed,             // a screenshot could not be written
        saveFailed,             // a line on the screen: a save that the disk did not take
        saveFailedWhy,          // the same: %s the reason in Windows' words
        saveDamaged,            // the box of the saves' window, and a line on the screen: a save that is not loaded
        padLost,                // under "Pause": the controller in use went away
    };
    const wchar_t* get(Id id);
}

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
        count,
    };
    const wchar_t* get(Id id);
}

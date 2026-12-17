#pragma once

// Voice lines the game has but did not play (also in the original game):
// - a companion's lines when clicked (Valor, the novice, Shareefa ...): the sound system picks them by the companion's
//   name in the game's language, compared with the German names, so outside German some never played ("Prinz Valor"
//   is "Prince Valor" in English, "Príncipe Vorian" in Spanish). A German name now also matches the name of the same
//   text in the language played.
// - the hero's battle cries from two of the three places that send them: they named no creature, and the sound system
//   found no voice for object 0. They name the creature now, as the third place does.
namespace VoiceLines
{
    // Its own Detours transaction.
    void install();
}

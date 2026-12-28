#pragma once

// The hero's window (all of it is so in the original game too):
//   - The panel of the attribute under the cursor tells all that it does, where its number comes from, and what one more point gives.
//     The game's texts left things out: Charisma doesn't lower what merchants charge, Physical Regeneration gives health, Endurance all
//     resistances. Physical Regeneration's tells how much health comes back each second.
//   - A skill's tells what items add to it, and that it can't be higher than the hero's level. Raising one sounds, and a raise that isn't
//     possible says why; the game did nothing.
namespace AttributePanels
{
    void install();
}

#pragma once

// The Dark Elf's, the Daemon's and the Vampiress's fixed weapons (their claws and the like) show their whole damage in
// the character window, over a creature under the cursor and in the kill statistics (also in the original game): the
// game showed half of it, as it does for two weapons, while their strikes deal it whole (the Dark Elf at her start
// showed 11-19 and struck for 23 to 25). The shown damage is halved now where a strike halves it: two weapons, or both
// hands holding something and the left no shield. What the strikes deal does not change.
namespace ShownDamage
{
    void install();
}

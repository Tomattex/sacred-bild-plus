#pragma once

// Sounds the game has for things that happened in silence, or that sounded for something else:
//   - A quest failed, a new objective, and each kill that a quest counts.
//   - The entries of the escape menu, and the world map as it opens.
//   - A creature hurt by a spell or an art cries out, as it does for a weapon.
//   - A strike that misses somebody with empty hands whistles through the air; it rang as if it had been parried.
//   - A door that a quest keeps shut rattles when the hero tries it.
//   - A rune read.
//   - The Daemon taking wing (Soaring Daemon), as her other forms.
//   - Each creature near the hero makes its own noises. The game kept the noise it had rolled for one for the others after it.
//   - A shot far away is not louder than one beside the hero.
namespace SoundEvents
{
    void install();

    void questFailed();
    void mapOpened();
    void click();
    void refused();
}

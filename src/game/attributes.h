#pragma once

namespace Sacred
{
    struct cCreature;
}

// What one more point of an attribute gives the hero, by the game's own making of his values: a point more, the values made anew, the
// point back. On the thread that runs the game, at his next step after somebody asks.
namespace Attributes
{
    constexpr int kCount = 6;       // strength, endurance, dexterity, physical and mental regeneration, charisma

    struct Values
    {
        float attack, defense;
        int health;
        float damage[4];            // the factors of the physical, fire, magic and poison damage
        float resistance[4];
        float arts, spells;         // the factors of how fast they regenerate
        int life;                   // what the hero's life comes back by
    };
    struct Answer
    {
        bool known = false;
        Values now, then;
    };
    void install();
    // Asks for it too; it is known some moments later.
    Answer ask(int attribute);
}

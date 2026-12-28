#pragma once

namespace Sacred
{
    struct cCreature;
}

// Calls others at each step of the local hero (the game's own of every creature: its effects run on, it gets life back), on the
// thread that runs the game.
namespace HeroStep
{
    using Listener = void (*)(Sacred::cCreature* hero);

    void before(Listener listener);
    void after(Listener listener);
    void install();
}

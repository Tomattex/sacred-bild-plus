#pragma once

namespace Sacred
{
    struct cCreature;
    struct cEngine;
    struct cOrder;
}

// The way to where the player clicked ([Game] WalkOn). The game looks for one in the 55 x 55 tiles around the hero; where there is none
// he runs straight at the place and stops at the first wall. While the button is held he always heads straight at the cursor. A
// closed door is a wall to both.
// Here the whole way is sought, 60 tiles far, by the game's own test of a step, through its stairs and entrances, and through the
// doors that he could open. It answers the game's search where that one finds no way, so that the hero walks it as any other, and he opens
// the doors as a click on them does. With no way to the place he goes to the reachable tile nearest to it.
// The same goes for whom he attacks, by an art or a spell too, or talks to and what he picks up: the game had him run up to the wall before it.
namespace HeroRoute
{
    // Before HeroStep's install. False if the game's code for it is not there.
    bool install();

    // The hero (or the horse he rides) has just been given `order` by the player; `held` as the button stays down.
    void ordered(Sacred::cCreature* walker, const Sacred::cOrder& order, bool held);
    // Whether an order of the held button leads where he is already on his way to: nothing to do.
    bool onTheWayTo(Sacred::cCreature* walker, const Sacred::cOrder& order);
    // Anything else is about to be ordered.
    void dropped(const Sacred::cOrder& order);
    // Whether he is opening a door on his way to the one that `order` sends him to: nothing to do.
    bool opensFor(const Sacred::cOrder& order);

    // Whether a way leads the hero to that place (or beside it, where somebody stands on it), through doors he could open.
    bool leadsTo(const Sacred::cCreature* walker, int x, int y, int floor);
}

#pragma once

namespace Sacred
{
    struct cEngine;
    struct cEvent;
}

// The right button held over the world uses the chosen art or spell again each time it is ready and the hero stands idle, at the place where the
// cursor is then. The game took one press for one use; only the left button went on.
namespace RepeatArt
{
    // The world got a mouse event.
    void event(Sacred::cEngine* engine, Sacred::cEvent* event, int flag);
    // Once per presented frame.
    void onFrame();
}

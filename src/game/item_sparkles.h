#pragma once

// [Render] BatchSprites, items on the ground: after an item's model the game draws 3 to 8 sparkles over it (the
// detail setting; cGranny_drawSparkles), each with a world matrix of its own and two textured quads: SetTransform and
// twice SetTexture and DrawPrimitive, ~40 device calls per item (with ~250 items in view ~0.5 ms per frame in the
// device proxy). The function draws through a stand-in device that collects the quads, moved to world space as the
// batcher would move them; they are then drawn with one call per texture. They are added onto the frame (blending
// ONE, ONE without Z writes), so their order does not change the result; with other states they go to the device in
// the game's order, as does anything else the function draws or sets.
namespace ItemSparkles
{
    // Queues the hook in the caller's Patch transaction.
    void install();
}

#pragma once

namespace Sacred
{
    struct cWorldView;
}

// Zoomed, the world view's images keep their own texels, and the world moves by whole pixels.
//
// The game draws the world from sheets of 256x256 texels: a sprite in square pieces of 64 texels and less, packed side
// by side without a gap, the ground in diamonds with one gray or black texel between them. It places both at
// (x - camera) / zoom around the screen's center and samples a pixel at its corner. At zoom 1 that hits every texel
// right at its edge, which works out; at other zooms the pixels at a piece's edge now and then read the texel beyond
// it, from another image: a thin line between two pieces, dots along the tiles' edges, others with every step of the
// camera. And a camera step is a fraction of a pixel then, so which texels show twice or not at all changed with every
// step: the picture crawled while the hero walked.
//
// So, for everything the world view draws (sprites, ground, water, 3D models), in every frame:
//   - half a pixel up and left: a pixel samples at its middle, as today's graphics cards do. No change at zoom 1.
//   - the texture coordinates of sprite pieces (SpriteQuads) and ground tiles keep off the edges of their image.
//   - with point sampling, the rest of the pixel that makes the camera's way since the last zoom change whole pixels.
namespace WorldAlign
{
    // Before GroundMesh's hooks: its row hook must see the rows where the game has them.
    void install();

    // From cWorldView0::render, before the original and GroundMesh::beginFrame, and after it.
    void beginFrame(Sacred::cWorldView* view);
    void endFrame();

    // This frame's pixels sample at their middle and the images are point sampled: a sprite piece's texture
    // coordinates may move in by a small part of a texel without a pixel landing on another one.
    bool insetsPieces();

    // What the ground's rows need on top of the game's position to lie where the statics do, in view units.
    float rowOffsetX();
    float rowOffsetY();
}

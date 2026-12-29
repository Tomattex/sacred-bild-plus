#pragma once
#include "game/model_camera.h"
#include "game/quad_batch.h"

#include <cstdint>

// The light of the effects' sparks on the ground, for SpellLights: only a few spells have a light of the game's own (a fireball), the
// others are nothing but sparks. Each spark shines in its color, the more the larger and the nearer to the ground it is.
namespace SparkLight
{
    void start();
    // A draw of sparks (D3DLVERTEX, four corners each), with the device's state as it is drawn with.
    void drawn(IDirect3DDevice7* device, const void* vertices, uint32_t count);
    // Around the drawing of what glows on an item: a thin line on one blade, a large spot on another. Each gives the same light, so strong (1 for a
    // fire as large as a hero), in its glow's color.
    void itemBegins();
    void itemEnds(float strong);
    // A light of the game's own, as it is in this frame.
    void lit(const D3DLIGHT7& light);
    // What all of them since the last time give the ground, `passed` seconds later.
    void gather(const ModelCamera& camera, float passed);
    void add(const ModelCamera& camera, float strong, QuadBatch& batch);
}

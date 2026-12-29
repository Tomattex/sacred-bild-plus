#pragma once

struct IDirect3DDevice7;

// [Render] SpellLights: the ground takes the color of the spells that shine on it, orange around fire and green around poison. In the game a few
// spells have a light, which only colors the characters beside it; the ground, trees and houses at best get brighter at night, in no color.
namespace SpellLights
{
    void install();
    // Once the ground and the water are drawn, before what stands on them.
    void ground(IDirect3DDevice7* device);
}

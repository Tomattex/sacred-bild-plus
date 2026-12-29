#pragma once

struct IDirect3DDevice7;

// [UI] LowHealthEdges: the edges of the view turn red while the hero's health is below a quarter, the more the less is left. Steady, under the
// interface.
namespace LowHealth
{
    // After the world was drawn, before the interface, in the window's pixels.
    void draw(IDirect3DDevice7* device);
}

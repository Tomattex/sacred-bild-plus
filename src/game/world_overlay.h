#pragma once

struct IDirect3DDevice7;

// SacredBild's own marks over the world, under the interface: drawn once the world is, before the game's floating texts, in the
// screen's pixels.
namespace WorldOverlay
{
    using Drawing = void (*)(IDirect3DDevice7* device);

    // Before install.
    void add(Drawing drawing);
    void install();

    // Where a place of the world lies on the screen, and how many units of the world's plane a pixel is. False without a view.
    bool toScreen(double x, double y, float& screenX, float& screenY, float& zoom);
}

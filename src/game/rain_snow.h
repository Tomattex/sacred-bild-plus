#pragma once
#include <cstdint>

struct IDirect3DDevice7;
namespace Sacred { struct cWorldView; }

// The rain and the snow, drawn by SacredBild with the game's own amounts, wind and light (the original draws them wrong or thin on
// anything but 1024x768):
//   - A drop was a new line somewhere else in every frame. It falls now, slanted by the wind, and splashes where it lands.
//   - Snow covered the screen's first 1024 pixels only and drifted faster the more frames there were.
//   - As much of both on a large screen as on the game's, in the same size.
//   - None falls in the house that the hero is in.
//   - The weather goes on in the next part of the map if that part has the same; it ended at each border.
//   - A share of the rains are thunderstorms. The game has the lightning and the thunder, but asks for more rain than any part of its
//     map has. The flash is a soft one that takes the same time at any frame rate.
//   - Rings on the water where drops fall into it: the game has their pictures and never shows them.
namespace RainSnow
{
    void install();
    // Around the game's drawing of the weather (its fog and the rest): the view's place, its zoom.
    void before(uint8_t* weather, IDirect3DDevice7* device);
    void after(uint8_t* weather, IDirect3DDevice7* device, int x, int y, float zoom);
    // The light at a point of the screen as RGB, white by day.
    uint32_t lightAt(int x, int y);
    // After the water: the `count` tiles (Sacred::WaterTile) that were drawn.
    void water(Sacred::cWorldView* view, IDirect3DDevice7* device, const void* tiles, uint32_t count);
}

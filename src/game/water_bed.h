#pragma once
#include <cstdint>

struct IDirect3DDevice7;
namespace Sacred { struct cWorldView; }

// What lies and shines at the bottom of the water:
//   - An item that falls into the water shows as on the ground. It was drawn before the water's surface, as crabs and fish are.
//   - A net of light dances on the ground under the water. The game loads the 32 pictures of it and never uses them.
namespace WaterBed
{
    void install();
    // After the game has drawn the water's `count` tiles (Sacred::WaterTile).
    void after(const Sacred::cWorldView* view, IDirect3DDevice7* device, const void* tiles, uint32_t count);
}

#pragma once
#include <cstdint>

struct IDirect3DDevice7;

// The light of the night and of the dungeons over the ground that GroundMesh keeps on the graphics card. The game asks for the light at each corner
// of each tile and layer it draws; here each corner is asked for once, and the ground is multiplied by it in one draw.
namespace GroundLight
{
    // `left`, `top`: where the first loaded tile stands, in the view's units (a pixel is `zoom` of them).
    void draw(IDirect3DDevice7* device, float left, float top, float zoom);
}

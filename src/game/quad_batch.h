#pragma once
#include <ddraw.h>
#include <d3d.h>

#include <algorithm>
#include <cstdint>
#include <iterator>
#include <vector>

// Quads over the world in one draw per picture, in the screen's pixels; the device's state comes back as it was.
class QuadBatch
{
public:
    struct Point
    {
        float x, y;
    };
    struct Vertex
    {
        float x, y, z, rhw;
        uint32_t color;
        float u, v;
    };

    void add(const Vertex& a, const Vertex& b, const Vertex& c, const Vertex& d) { m_vertices.insert(m_vertices.end(), {a, b, c, b, d, c}); }
    // The whole picture: left top, right top, left bottom, right bottom.
    void quad(Point a, Point b, Point c, Point d, uint32_t color)
    {
        add({a.x, a.y, 0, 1, color, 0, 0}, {b.x, b.y, 0, 1, color, 1, 0}, {c.x, c.y, 0, 1, color, 0, 1}, {d.x, d.y, 0, 1, color, 1, 1});
    }
    // `glow`: added to what is there.
    void draw(IDirect3DDevice7* device, IDirectDrawSurface7* surface, bool glow);

private:
    std::vector<Vertex> m_vertices;
};

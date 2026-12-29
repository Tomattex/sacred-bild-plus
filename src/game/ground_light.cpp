#include "game/ground_light.h"

#include "game/quad_batch.h"
#include "game/rain_snow.h"
#include "game/resolution.h"

#include <cmath>
#include <cstdint>
#include <vector>

namespace
{
    // A tile is a diamond, its corners so far from its middle.
    constexpr float kAcross = 48.0f, kAlong = 24.0f;
    QuadBatch g_batch;
}

void GroundLight::draw(IDirect3DDevice7* device, float left, float top, float zoom)
{
    const float width = static_cast<float>(Resolution::width()), height = static_cast<float>(Resolution::height());
    // The middles and the corners of the tiles lie on one grid, by turns as on a chessboard.
    const int firstColumn = static_cast<int>(std::floor(-left / kAcross)) - 1, lastColumn = static_cast<int>(std::ceil((width * zoom - left) / kAcross)) + 1;
    const int firstRow = static_cast<int>(std::floor(-top / kAlong)) - 1, lastRow = static_cast<int>(std::ceil((height * zoom - top) / kAlong)) + 1;
    const int columns = lastColumn - firstColumn + 3, rows = lastRow - firstRow + 3;
    constexpr int kMost = 1000;
    if (!(zoom > 0.0f) || columns <= 0 || rows <= 0 || columns > kMost || rows > kMost)
    {
        return;
    }
    static std::vector<QuadBatch::Vertex> s_corners;
    s_corners.resize(static_cast<size_t>(columns) * rows);
    const auto corner = [&](int column, int row) -> QuadBatch::Vertex& { return s_corners[static_cast<size_t>(row - firstRow + 1) * columns + (column - firstColumn + 1)]; };
    const auto tile = [](int column, int row) { return ((column + row) & 1) == 0; };
    for (int row = firstRow - 1; row <= lastRow + 1; ++row)
    {
        for (int column = firstColumn - 1; column <= lastColumn + 1; ++column)
        {
            if (!tile(column, row))
            {
                const float x = (left + kAcross * static_cast<float>(column)) / zoom, y = (top + kAlong * static_cast<float>(row)) / zoom;
                corner(column, row) = {x, y, 0.0f, 1.0f, 0xFF000000 | RainSnow::lightAt(static_cast<int>(std::lround(x)), static_cast<int>(std::lround(y))), 0.0f, 0.0f};
            }
        }
    }
    for (int row = firstRow; row <= lastRow; ++row)
    {
        for (int column = firstColumn; column <= lastColumn; ++column)
        {
            if (tile(column, row))
            {
                g_batch.add(corner(column - 1, row), corner(column, row - 1), corner(column, row + 1), corner(column + 1, row));
            }
        }
    }
    g_batch.draw(device, nullptr, QuadBatch::Blend::Multiply);
}

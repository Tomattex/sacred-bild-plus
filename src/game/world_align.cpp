#include "game/layout_check.h"
#include "game/world_align.h"
#include "game/device_proxy.h"
#include "game/resolution.h"
#include "config/render.h"
#include "log.h"
#include "patch.h"
#include "sacred/world.h"

#include <cmath>
#include <cstring>

namespace
{
    using namespace Sacred;

    decltype(Addr::cWorldView_initRowWalk)::Ptr g_origInitRowWalk = nullptr;
    decltype(Addr::cWorldView_renderTileRow)::Ptr g_origTileRow = nullptr;

    // A ground tile's texture cell: a diamond of 100x49 texels in steps of 2:1, 18 of them to a sheet of 256x256 with a
    // line of gray or black between them. The quad's corners (left, top, bottom, right) in it, in texels from the
    // cell's corner, as the game has them (its right one lies outside the diamond) and as they are here: in the
    // diamond's middle, at the game's scale (0.99 texels a pixel at zoom 1), which leaves room on all sides for any zoom
    // and slope and for bilinear sampling. Made for pixels that sample at their middle; at zoom 1 most then show the
    // same texel as the game's, the others the one beside it.
    constexpr float kTexel = 1.0f / 256.0f;
    constexpr float kGameCell[8] = {2.51f, 24.01f, 50.51f, 1.01f, 50.0f, 48.51f, 98.01f, 23.5f};
    constexpr float kCell[8] = {2.282f, 24.4f, 50.0f, 0.442f, 50.0f, 48.358f, 97.718f, 24.4f};

    // The render thread's.
    struct State
    {
        cWorldView* view = nullptr;     // the view being drawn
        bool aligned = false;           // this frame's offsets are set
        bool shifted = false;           // the sprites and models are moved
        float rowX = 0, rowY = 0;       // rowOffsetX, rowOffsetY
        // Where the camera was when the zoom last changed: from there on it moves by whole pixels.
        bool anchored = false;
        float zoom = 0;
        int32_t anchorX = 0, anchorY = 0;
    };
    State g;

    float g_cells[cWorldView::tileUvCells][8];      // the view's cell table with kCell
    bool g_cellsKnown = false;
    bool g_cellsLogged = false;

    bool pointSampled()
    {
        return Config::render.textureFilter == 0;
    }

    // The part of a pixel that brings the camera's way since `anchor` to whole pixels, half a pixel less: -1 .. 0.
    float pixelShift(int32_t camera, int32_t anchor, float zoom)
    {
        const double way = static_cast<double>(camera - anchor) / static_cast<double>(zoom);
        return static_cast<float>(way - std::floor(way + 0.5) - 0.5);
    }

    // The view starts at camera - size / 2 with size = the whole units of the zoomed screen, so the rows, measured
    // from there, miss a fraction of a unit against the statics, which are placed around the screen's center. (A line
    // of the ground, the snow under a cliff, showed past a static's edge.)
    float cornerFraction(int screen, float zoom, int32_t viewSize)
    {
        const double half = static_cast<double>(screen / 2) * static_cast<double>(zoom);
        const double missing = half - static_cast<double>(viewSize / 2);
        return static_cast<float>(missing > -1.0 && missing < 2.0 ? missing : half - std::floor(half));
    }

    // The camera is this frame's now, and nothing of the world is drawn yet.
    void align(cWorldView* view)
    {
        const float zoom = view->zoom;
        if (!(zoom > 0.0f))
        {
            return;
        }
        g.aligned = true;
        g.rowX = cornerFraction(Resolution::width(), zoom, view->viewWidth);
        g.rowY = cornerFraction(Resolution::height(), zoom, view->viewHeight);
        DeviceProxy* proxy = DeviceProxy::instance();
        if (!proxy || !Resolution::placesWorld())
        {
            return;
        }
        const int32_t x = *Addr::g_viewCameraX, y = *Addr::g_viewCameraY;
        if (!g.anchored || zoom != g.zoom || !pointSampled())
        {
            // While the zoom changes, every frame has its own texels anyway; bilinear sampling moves smoothly.
            g.anchored = true;
            g.zoom = zoom;
            g.anchorX = x;
            g.anchorY = y;
        }
        const float shiftX = pixelShift(x, g.anchorX, zoom), shiftY = pixelShift(y, g.anchorY, zoom);
        g.rowX += shiftX * zoom;
        g.rowY += shiftY * zoom;
        g.shifted = true;
        Resolution::placeWorld(shiftX, shiftY);
        proxy->setWorldShift(shiftX, shiftY);
    }

    void __fastcall hookInitRowWalk(cWorldView* self, void* edx, const int32_t* pos, cMapData* map)
    {
        if (self == g.view && !g.aligned)
        {
            align(self);
        }
        g_origInitRowWalk(self, edx, pos, map);
    }

    void __fastcall hookTileRow(cWorldView* self, void* edx, IDirect3DDevice7* device, RowPos* row, int detail)
    {
        if (self != g.view || !g.aligned)
        {
            g_origTileRow(self, edx, device, row, detail);
            return;
        }
        // The caller steps the row on from where it was.
        const float x = row->x, y = row->y;
        row->x = x + g.rowX;
        row->y = y + g.rowY;
        g_origTileRow(self, edx, device, row, detail);
        row->x = x;
        row->y = y;
    }

    // The game fills the table when it makes the view: changed once, and again should it be filled again.
    void centerTiles(cWorldView* view)
    {
        if (g_cellsKnown && std::memcmp(view->tileUvs, g_cells, sizeof(g_cells)) == 0)
        {
            return;
        }
        for (uint32_t c = 0; c < cWorldView::tileUvCells; ++c)
        {
            const float* game = view->tileUvs[c];
            const float origin[2] = {std::round(game[0] / kTexel - kGameCell[0]), std::round(game[1] / kTexel - kGameCell[1])};
            for (int i = 0; i < 8; ++i)
            {
                if (std::abs(game[i] / kTexel - origin[i % 2] - kGameCell[i]) > 0.05f)
                {
                    if (!g_cellsLogged)
                    {
                        g_cellsLogged = true;
                        LOG("World align: the ground's texture cells are not the expected ones, left as they are");
                    }
                    g_cellsKnown = false;
                    return;
                }
                g_cells[c][i] = (origin[i % 2] + kCell[i]) * kTexel;
            }
        }
        std::memcpy(view->tileUvs, g_cells, sizeof(g_cells));
        g_cellsKnown = true;
    }
}

void WorldAlign::install()
{
    if (!Addr::cWorldView_initRowWalk || !Addr::cWorldView_renderTileRow || !Addr::g_viewCameraX.address ||
        !Addr::g_viewCameraY.address)
    {
        LOG("World align: off, game code not found");
        return;
    }
    if (!Sacred::Layout::worldRows() || !Sacred::Layout::worldZoom())
    {
        LOG("World align: off, the world view is laid out differently in this exe");
        return;
    }
    Patch::begin();
    Patch::hook(g_origInitRowWalk, Addr::cWorldView_initRowWalk, &hookInitRowWalk, "cWorldView::initRowWalk (world align)");
    Patch::hook(g_origTileRow, Addr::cWorldView_renderTileRow, &hookTileRow, "cWorldView::renderTileRow (world align)");
    if (!Patch::commit())
    {
        g_origInitRowWalk = nullptr;
    }
}

void WorldAlign::beginFrame(cWorldView* view)
{
    g.view = nullptr;
    g.aligned = g.shifted = false;
    g.rowX = g.rowY = 0.0f;
    if (!g_origInitRowWalk || !view)
    {
        return;
    }
    g.view = view;
    centerTiles(view);
}

void WorldAlign::endFrame()
{
    if (g.shifted)
    {
        g.shifted = false;
        Resolution::placeWorld(0.0f, 0.0f);
        if (DeviceProxy* proxy = DeviceProxy::instance())
        {
            proxy->setWorldShift(0.0f, 0.0f);
        }
    }
    g.view = nullptr;
}

bool WorldAlign::insetsPieces()
{
    return g.shifted && pointSampled();
}

float WorldAlign::rowOffsetX() { return g.rowX; }
float WorldAlign::rowOffsetY() { return g.rowY; }

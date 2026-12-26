#include "game/sprite_quads.h"
#include "game/device_proxy.h"
#include "game/world_align.h"
#include "config/render.h"
#include "log.h"
#include "patch.h"
#include "sacred/render.h"

#include <cmath>
#include <cstdint>

namespace
{
    using namespace Sacred;

    decltype(Addr::cSpriteBatcher_setTexture)::Ptr g_origSetTexture = nullptr;
    decltype(Addr::cSpriteBatcher_flush)::Ptr g_origFlush = nullptr;

    // The texture manager's surface for a handle, as the game's flush looks it up.
    IDirectDrawSurface7* lookup(uint32_t handle)
    {
        cTexture* texture = cTextureManager::instance()->get(handle);
        return texture ? texture->surface : nullptr;
    }

    struct Vertex
    {
        float x, y, z, rhw;
        uint32_t diffuse, specular;
        float u, v;
    };
    static_assert(sizeof(Vertex) == cSpriteBatcher::vertexSize);

    // Moves the texture coordinates of upright image rectangles (the pieces of the sprites; the water's tiles are
    // diamonds) in by a small part of a texel: a pixel right at a piece's edge read the next image of the sheet when
    // the graphics card rounded its coordinate the other way (WorldAlign). Vertices 0 and 3 are opposite corners.
    void insetPieces(Vertex* q, uint32_t count)
    {
        constexpr float kIn = 0.05f / 256.0f;   // the sheets are 256x256
        for (; count >= 4; count -= 4, q += 4)
        {
            const float u0 = q[0].u, v0 = q[0].v, u3 = q[3].u, v3 = q[3].v;
            const bool sideFirst = q[1].u == u0 && q[1].v == v3 && q[2].u == u3 && q[2].v == v0;
            const bool topFirst = q[1].u == u3 && q[1].v == v0 && q[2].u == u0 && q[2].v == v3;
            if ((!sideFirst && !topFirst) || std::abs(u3 - u0) < 4 * kIn || std::abs(v3 - v0) < 4 * kIn)
            {
                continue;
            }
            const float du = u3 > u0 ? kIn : -kIn, dv = v3 > v0 ? kIn : -kIn;
            q[0].u = u0 + du;
            q[0].v = v0 + dv;
            q[3].u = u3 - du;
            q[3].v = v3 - dv;
            q[1].u = sideFirst ? u0 + du : u3 - du;
            q[1].v = sideFirst ? v3 - dv : v0 + dv;
            q[2].u = sideFirst ? u3 - du : u0 + du;
            q[2].v = sideFirst ? v0 + dv : v3 - dv;
        }
    }

    // The game's flush with the batcher instead of SetTexture + DrawIndexedPrimitive; false if the proxy isn't the
    // device (then the game's own code runs).
    bool flush(cSpriteBatcher* self, IDirect3DDevice7* device)
    {
        DeviceProxy* proxy = DeviceProxy::instance();
        if (!proxy || device != proxy)
        {
            return false;
        }
        const uint32_t vertCount = self->vertCount;
        if (vertCount == 0)
        {
            return true;
        }
        if (WorldAlign::insetsPieces())
        {
            insetPieces(reinterpret_cast<Vertex*>(self->vertices), vertCount);
        }
        proxy->drawQuads(&lookup, self->texture, 0, cSpriteBatcher::fvf, self->vertices, vertCount, self->indices,
            self->indexCount);
        // The game's own bookkeeping (it counts vertices / 3 as triangles).
        self->indexCount = 0;
        ++self->flushes;
        self->vertCount = 0;
        self->triangles += vertCount / 3;
        return true;
    }

    void __fastcall hookSetTexture(cSpriteBatcher* self, void* edx, IDirect3DDevice7* device, uint32_t handle)
    {
        if (handle == self->texture)
        {
            return;
        }
        if (!flush(self, device))
        {
            g_origSetTexture(self, edx, device, handle);
            return;
        }
        self->texture = handle;
    }

    void __fastcall hookFlush(cSpriteBatcher* self, void* edx, IDirect3DDevice7* device)
    {
        if (!flush(self, device))
        {
            g_origFlush(self, edx, device);
        }
    }
}

void SpriteQuads::install()
{
    if (!Config::render.batch || !Config::render.batchSprites || !Addr::cTextureManager_get || !Addr::g_pTextureManager)
    {
        return;
    }
    if (Patch::hook(g_origSetTexture, Addr::cSpriteBatcher_setTexture, &hookSetTexture, "cSpriteBatcher::setTexture") &&
        Patch::hook(g_origFlush, Addr::cSpriteBatcher_flush, &hookFlush, "cSpriteBatcher::flush"))
    {
        LOG("Sprites: sprite batcher flushes go to the batcher directly");
    }
}

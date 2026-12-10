#include "game/item_sparkles.h"
#include "game/device_proxy.h"
#include "game/sacred_addr.h"
#include "config/render.h"
#include "log.h"
#include "patch.h"

#include <cstdint>
#include <cstring>

namespace
{
    using namespace Sacred;

    decltype(Addr::cGranny_drawSparkles)::Ptr g_origDraw = nullptr;

    const D3DMATRIX kIdentity = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};

    // The function draws through this device. SetTransform(WORLD), SetTexture(0) and quads (D3DLVERTEX strips) are
    // recorded; any other call first sends what was recorded to the device in the game's order, and from then on
    // every call goes straight to it.
    class SparkleDevice final : public IDirect3DDevice7
    {
    public:
        explicit SparkleDevice(IDirect3DDevice7* device) : m_device(device) {}

        // Draws the recorded quads: grouped by texture when their order doesn't matter, else as recorded. The device
        // ends up with the world matrix and texture the function set last.
        void flush()
        {
            if (!m_passThrough && !drawGrouped())
            {
                replay();
            }
            m_passThrough = true;
        }

        STDMETHOD(SetTransform)(D3DTRANSFORMSTATETYPE type, LPD3DMATRIX m) override
        {
            if (m_passThrough || type != D3DTRANSFORMSTATE_WORLD || !m || m_callCount == kMaxCalls ||
                m_worldCount == kMaxQuads)
            {
                passThrough();
                return m_device->SetTransform(type, m);
            }
            m_worlds[m_worldCount] = *m;
            m_calls[m_callCount++] = {Call::World, m_worldCount++};
            return D3D_OK;
        }

        STDMETHOD(SetTexture)(DWORD stage, LPDIRECTDRAWSURFACE7 texture) override
        {
            if (m_passThrough || stage != 0 || m_callCount == kMaxCalls || m_textureCount == kMaxCalls)
            {
                passThrough();
                return m_device->SetTexture(stage, texture);
            }
            m_textures[m_textureCount] = texture;
            m_calls[m_callCount++] = {Call::Texture, m_textureCount++};
            return D3D_OK;
        }

        STDMETHOD(DrawPrimitive)(D3DPRIMITIVETYPE type, DWORD fvf, LPVOID verts, DWORD count, DWORD flags) override
        {
            if (m_passThrough || type != D3DPT_TRIANGLESTRIP || fvf != D3DFVF_LVERTEX || count != 4 || flags != 0 ||
                !verts || m_callCount == kMaxCalls || m_quadCount == kMaxQuads)
            {
                passThrough();
                return m_device->DrawPrimitive(type, fvf, verts, count, flags);
            }
            std::memcpy(m_quads[m_quadCount], verts, sizeof(m_quads[0]));
            m_calls[m_callCount++] = {Call::Quad, m_quadCount++};
            return D3D_OK;
        }

#define SPARKLE_FORWARD(name, params, args) \
        STDMETHOD(name) params override     \
        {                                   \
            passThrough();                  \
            return m_device->name args;     \
        }

        SPARKLE_FORWARD(QueryInterface, (REFIID riid, LPVOID* ppvObj), (riid, ppvObj))
        STDMETHOD_(ULONG, AddRef)() override { return m_device->AddRef(); }
        STDMETHOD_(ULONG, Release)() override { return m_device->Release(); }
        SPARKLE_FORWARD(GetCaps, (LPD3DDEVICEDESC7 desc), (desc))
        SPARKLE_FORWARD(EnumTextureFormats, (LPD3DENUMPIXELFORMATSCALLBACK cb, LPVOID ctx), (cb, ctx))
        SPARKLE_FORWARD(BeginScene, (), ())
        SPARKLE_FORWARD(EndScene, (), ())
        SPARKLE_FORWARD(GetDirect3D, (LPDIRECT3D7* d3d), (d3d))
        SPARKLE_FORWARD(SetRenderTarget, (LPDIRECTDRAWSURFACE7 surface, DWORD flags), (surface, flags))
        SPARKLE_FORWARD(GetRenderTarget, (LPDIRECTDRAWSURFACE7* surface), (surface))
        SPARKLE_FORWARD(Clear, (DWORD count, LPD3DRECT rects, DWORD flags, D3DCOLOR color, D3DVALUE z, DWORD stencil),
            (count, rects, flags, color, z, stencil))
        SPARKLE_FORWARD(GetTransform, (D3DTRANSFORMSTATETYPE type, LPD3DMATRIX m), (type, m))
        SPARKLE_FORWARD(SetViewport, (LPD3DVIEWPORT7 vp), (vp))
        SPARKLE_FORWARD(MultiplyTransform, (D3DTRANSFORMSTATETYPE type, LPD3DMATRIX m), (type, m))
        SPARKLE_FORWARD(GetViewport, (LPD3DVIEWPORT7 vp), (vp))
        SPARKLE_FORWARD(SetMaterial, (LPD3DMATERIAL7 mat), (mat))
        SPARKLE_FORWARD(GetMaterial, (LPD3DMATERIAL7 mat), (mat))
        SPARKLE_FORWARD(SetLight, (DWORD index, LPD3DLIGHT7 light), (index, light))
        SPARKLE_FORWARD(GetLight, (DWORD index, LPD3DLIGHT7 light), (index, light))
        SPARKLE_FORWARD(SetRenderState, (D3DRENDERSTATETYPE state, DWORD value), (state, value))
        SPARKLE_FORWARD(GetRenderState, (D3DRENDERSTATETYPE state, LPDWORD value), (state, value))
        SPARKLE_FORWARD(BeginStateBlock, (), ())
        SPARKLE_FORWARD(EndStateBlock, (LPDWORD handle), (handle))
        SPARKLE_FORWARD(PreLoad, (LPDIRECTDRAWSURFACE7 texture), (texture))
        SPARKLE_FORWARD(DrawIndexedPrimitive, (D3DPRIMITIVETYPE type, DWORD fvf, LPVOID verts, DWORD vertCount,
            LPWORD indices, DWORD indexCount, DWORD flags), (type, fvf, verts, vertCount, indices, indexCount, flags))
        SPARKLE_FORWARD(SetClipStatus, (LPD3DCLIPSTATUS status), (status))
        SPARKLE_FORWARD(GetClipStatus, (LPD3DCLIPSTATUS status), (status))
        SPARKLE_FORWARD(DrawPrimitiveStrided, (D3DPRIMITIVETYPE type, DWORD fvf, LPD3DDRAWPRIMITIVESTRIDEDDATA data,
            DWORD count, DWORD flags), (type, fvf, data, count, flags))
        SPARKLE_FORWARD(DrawIndexedPrimitiveStrided, (D3DPRIMITIVETYPE type, DWORD fvf,
            LPD3DDRAWPRIMITIVESTRIDEDDATA data, DWORD vertCount, LPWORD indices, DWORD indexCount, DWORD flags),
            (type, fvf, data, vertCount, indices, indexCount, flags))
        SPARKLE_FORWARD(DrawPrimitiveVB, (D3DPRIMITIVETYPE type, LPDIRECT3DVERTEXBUFFER7 vb, DWORD start, DWORD count,
            DWORD flags), (type, vb, start, count, flags))
        SPARKLE_FORWARD(DrawIndexedPrimitiveVB, (D3DPRIMITIVETYPE type, LPDIRECT3DVERTEXBUFFER7 vb, DWORD start,
            DWORD vertCount, LPWORD indices, DWORD indexCount, DWORD flags),
            (type, vb, start, vertCount, indices, indexCount, flags))
        SPARKLE_FORWARD(ComputeSphereVisibility, (LPD3DVECTOR centers, LPD3DVALUE radii, DWORD count, DWORD flags,
            LPDWORD result), (centers, radii, count, flags, result))
        SPARKLE_FORWARD(GetTexture, (DWORD stage, LPDIRECTDRAWSURFACE7* texture), (stage, texture))
        SPARKLE_FORWARD(GetTextureStageState, (DWORD stage, D3DTEXTURESTAGESTATETYPE type, LPDWORD value),
            (stage, type, value))
        SPARKLE_FORWARD(SetTextureStageState, (DWORD stage, D3DTEXTURESTAGESTATETYPE type, DWORD value),
            (stage, type, value))
        SPARKLE_FORWARD(ValidateDevice, (LPDWORD passes), (passes))
        SPARKLE_FORWARD(ApplyStateBlock, (DWORD handle), (handle))
        SPARKLE_FORWARD(CaptureStateBlock, (DWORD handle), (handle))
        SPARKLE_FORWARD(DeleteStateBlock, (DWORD handle), (handle))
        SPARKLE_FORWARD(CreateStateBlock, (D3DSTATEBLOCKTYPE type, LPDWORD handle), (type, handle))
        SPARKLE_FORWARD(Load, (LPDIRECTDRAWSURFACE7 dst, LPPOINT dstPoint, LPDIRECTDRAWSURFACE7 src, LPRECT srcRect,
            DWORD flags), (dst, dstPoint, src, srcRect, flags))
        SPARKLE_FORWARD(LightEnable, (DWORD index, BOOL enable), (index, enable))
        SPARKLE_FORWARD(GetLightEnable, (DWORD index, BOOL* enable), (index, enable))
        SPARKLE_FORWARD(SetClipPlane, (DWORD index, D3DVALUE* plane), (index, plane))
        SPARKLE_FORWARD(GetClipPlane, (DWORD index, D3DVALUE* plane), (index, plane))
        SPARKLE_FORWARD(GetInfo, (DWORD id, LPVOID info, DWORD size), (id, info, size))
#undef SPARKLE_FORWARD

    private:
        // Eight sparkles make 40 calls: SetTransform, then SetTexture and DrawPrimitive twice. More go to the device.
        static constexpr uint32_t kMaxCalls = 48;
        static constexpr uint32_t kMaxQuads = 16;
        static constexpr uint32_t kMaxGroups = 4;       // textures

        struct Call
        {
            enum Kind : uint8_t { World, Texture, Quad } kind;
            uint32_t index;     // into m_worlds, m_textures or m_quads
        };

        DWORD renderState(D3DRENDERSTATETYPE state)
        {
            DWORD value = 0;
            return SUCCEEDED(m_device->GetRenderState(state, &value)) ? value : ~0u;
        }

        // Additive blending without Z or stencil writes: every quad adds to the pixels it passes the tests on, whatever
        // was drawn before it in the group (the sum saturates the same way in any order).
        bool orderFree()
        {
            return renderState(D3DRENDERSTATE_ALPHABLENDENABLE) == TRUE &&
                renderState(D3DRENDERSTATE_SRCBLEND) == D3DBLEND_ONE &&
                renderState(D3DRENDERSTATE_DESTBLEND) == D3DBLEND_ONE &&
                renderState(D3DRENDERSTATE_ZWRITEENABLE) == FALSE && renderState(D3DRENDERSTATE_STENCILENABLE) == FALSE;
        }

        // One draw per texture, the quads moved to world space and drawn with the identity; false if the quads must
        // keep their order or one can't be moved (a world matrix that isn't affine).
        bool drawGrouped()
        {
            if (m_quadCount == 0 || !orderFree())
            {
                return false;
            }
            const D3DMATRIX* world = nullptr;
            D3DMATRIX deviceWorld;
            IDirectDrawSurface7* texture = nullptr;
            bool textureSet = false;
            IDirectDrawSurface7* groupTexture[kMaxGroups];
            D3DLVERTEX groupVerts[kMaxGroups][kMaxQuads * 4];
            WORD groupIndices[kMaxGroups][kMaxQuads * 6];
            uint32_t groupQuads[kMaxGroups] = {};
            uint32_t groups = 0;
            for (uint32_t c = 0; c < m_callCount; ++c)
            {
                const Call& call = m_calls[c];
                if (call.kind == Call::World)
                {
                    world = &m_worlds[call.index];
                    continue;
                }
                if (call.kind == Call::Texture)
                {
                    texture = m_textures[call.index];
                    textureSet = true;
                    continue;
                }
                if (!world)
                {
                    if (FAILED(m_device->GetTransform(D3DTRANSFORMSTATE_WORLD, &deviceWorld)))
                    {
                        return false;
                    }
                    world = &deviceWorld;
                }
                if (!textureSet)
                {
                    LPDIRECTDRAWSURFACE7 current = nullptr;
                    if (FAILED(m_device->GetTexture(0, &current)))
                    {
                        return false;
                    }
                    if (current)
                    {
                        current->Release();
                    }
                    texture = current;
                    textureSet = true;
                }
                const D3DMATRIX& m = *world;
                if (m._14 != 0 || m._24 != 0 || m._34 != 0 || m._44 != 1)
                {
                    return false;
                }
                uint32_t g = 0;
                while (g < groups && groupTexture[g] != texture)
                {
                    ++g;
                }
                if (g == groups)
                {
                    if (groups == kMaxGroups)
                    {
                        return false;
                    }
                    groupTexture[groups++] = texture;
                }
                // As the batcher moves a small draw without normals and turns a strip into triangles (Batcher::append).
                const uint32_t q = groupQuads[g]++;
                D3DLVERTEX* out = &groupVerts[g][q * 4];
                for (int i = 0; i < 4; ++i)
                {
                    const D3DLVERTEX& v = m_quads[call.index][i];
                    out[i] = v;
                    out[i].x = v.x * m._11 + v.y * m._21 + v.z * m._31 + m._41;
                    out[i].y = v.x * m._12 + v.y * m._22 + v.z * m._32 + m._42;
                    out[i].z = v.x * m._13 + v.y * m._23 + v.z * m._33 + m._43;
                }
                const WORD base = static_cast<WORD>(q * 4);
                const WORD strip[6] = {base, WORD(base + 1), WORD(base + 2), WORD(base + 1), WORD(base + 3), WORD(base + 2)};
                std::memcpy(&groupIndices[g][q * 6], strip, sizeof(strip));
            }

            m_device->SetTransform(D3DTRANSFORMSTATE_WORLD, const_cast<D3DMATRIX*>(&kIdentity));
            for (uint32_t g = 0; g < groups; ++g)
            {
                m_device->SetTexture(0, groupTexture[g]);
                m_device->DrawIndexedPrimitive(D3DPT_TRIANGLELIST, D3DFVF_LVERTEX, groupVerts[g], groupQuads[g] * 4,
                    groupIndices[g], groupQuads[g] * 6, 0);
            }
            // What the function left set.
            if (world)
            {
                m_device->SetTransform(D3DTRANSFORMSTATE_WORLD, const_cast<D3DMATRIX*>(world));
            }
            if (texture != groupTexture[groups - 1])
            {
                m_device->SetTexture(0, texture);
            }
            return true;
        }

        // The recorded calls as the function made them.
        void replay()
        {
            for (uint32_t c = 0; c < m_callCount; ++c)
            {
                const Call& call = m_calls[c];
                switch (call.kind)
                {
                case Call::World:
                    m_device->SetTransform(D3DTRANSFORMSTATE_WORLD, &m_worlds[call.index]);
                    break;
                case Call::Texture:
                    m_device->SetTexture(0, m_textures[call.index]);
                    break;
                case Call::Quad:
                    m_device->DrawPrimitive(D3DPT_TRIANGLESTRIP, D3DFVF_LVERTEX, m_quads[call.index], 4, 0);
                    break;
                }
            }
        }

        void passThrough()
        {
            if (!m_passThrough)
            {
                replay();
                m_passThrough = true;
            }
        }

        IDirect3DDevice7* m_device;
        bool m_passThrough = false;
        Call m_calls[kMaxCalls];
        uint32_t m_callCount = 0;
        D3DMATRIX m_worlds[kMaxQuads];
        uint32_t m_worldCount = 0;
        IDirectDrawSurface7* m_textures[kMaxCalls];
        uint32_t m_textureCount = 0;
        D3DLVERTEX m_quads[kMaxQuads][4];
        uint32_t m_quadCount = 0;
    };

    void __fastcall hookDraw(void* self, void* edx, IDirect3DDevice7* device, float x, float y, float z,
        int32_t timeOffset)
    {
        if (!device || device != DeviceProxy::instance())
        {
            g_origDraw(self, edx, device, x, y, z, timeOffset);
            return;
        }
        SparkleDevice sparkles(device);
        g_origDraw(self, edx, &sparkles, x, y, z, timeOffset);
        sparkles.flush();
    }
}

void ItemSparkles::install()
{
    if (!Config::render.batch || !Config::render.batchSprites || !Addr::cGranny_drawSparkles)
    {
        return;
    }
    if (Patch::hook(g_origDraw, Addr::cGranny_drawSparkles, &hookDraw, "cGranny::drawSparkles"))
    {
        LOG("Sprites: the sparkles over items on the ground are drawn with one call per texture");
    }
}

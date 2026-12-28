#include "game/ui_draw.h"

#include "game/sacred_addr.h"
#include "sacred/render.h"
#include "sacred/ui.h"

#include <ddraw.h>
#include <d3d.h>

#include <algorithm>
#include <cstring>
#include <cwchar>

namespace
{
    Sacred::cFont* fontOf(uint16_t number)
    {
        Sacred::cFontManager* fonts = Sacred::cFontManager::instance();
        return fonts && number < fonts->fonts.size() ? fonts->fonts[number] : nullptr;
    }
}

void UiDraw::quad(IDirect3DDevice7* device, IDirectDrawSurface7* surface, float left, float top, float right, float bottom,
    const float* uv, uint32_t color)
{
    struct Vertex
    {
        float x, y, z, rhw;
        DWORD color;
        float u, v;
    };
    const float u0 = uv ? uv[0] : 0.0f, v0 = uv ? uv[1] : 0.0f, u1 = uv ? uv[2] : 0.0f, v1 = uv ? uv[3] : 0.0f;
    const Vertex vertices[4] = {
        {left, top, 0.0f, 1.0f, color, u0, v0}, {right, top, 0.0f, 1.0f, color, u1, v0},
        {left, bottom, 0.0f, 1.0f, color, u0, v1}, {right, bottom, 0.0f, 1.0f, color, u1, v1},
    };
    struct RenderState
    {
        D3DRENDERSTATETYPE state;
        DWORD value, saved;
    };
    RenderState states[] = {
        {D3DRENDERSTATE_ALPHABLENDENABLE, TRUE}, {D3DRENDERSTATE_SRCBLEND, D3DBLEND_SRCALPHA},
        {D3DRENDERSTATE_DESTBLEND, D3DBLEND_INVSRCALPHA}, {D3DRENDERSTATE_ALPHATESTENABLE, FALSE},
        {D3DRENDERSTATE_ZENABLE, FALSE},
    };
    struct StageState
    {
        DWORD stage;
        D3DTEXTURESTAGESTATETYPE type;
        DWORD value, saved;
    };
    const DWORD arg = surface ? D3DTA_TEXTURE : D3DTA_DIFFUSE;
    const DWORD op = surface ? D3DTOP_MODULATE : D3DTOP_SELECTARG1;
    StageState stages[] = {
        {0, D3DTSS_COLOROP, op}, {0, D3DTSS_COLORARG1, arg}, {0, D3DTSS_COLORARG2, D3DTA_DIFFUSE},
        {0, D3DTSS_ALPHAOP, op}, {0, D3DTSS_ALPHAARG1, arg}, {0, D3DTSS_ALPHAARG2, D3DTA_DIFFUSE},
        {0, D3DTSS_MINFILTER, D3DTFN_LINEAR}, {0, D3DTSS_MAGFILTER, D3DTFG_LINEAR},
        {0, D3DTSS_ADDRESS, D3DTADDRESS_CLAMP}, {1, D3DTSS_COLOROP, D3DTOP_DISABLE},
    };
    IDirectDrawSurface7* texture = nullptr;
    device->GetTexture(0, &texture);
    for (RenderState& s : states)
    {
        device->GetRenderState(s.state, &s.saved);
        device->SetRenderState(s.state, s.value);
    }
    for (StageState& s : stages)
    {
        device->GetTextureStageState(s.stage, s.type, &s.saved);
        device->SetTextureStageState(s.stage, s.type, s.value);
    }
    device->SetTexture(0, surface);
    device->DrawPrimitive(D3DPT_TRIANGLESTRIP, D3DFVF_XYZRHW | D3DFVF_DIFFUSE | D3DFVF_TEX1,
        const_cast<Vertex*>(vertices), 4, 0);
    device->SetTexture(0, texture);
    if (texture)
    {
        texture->Release();
    }
    for (const StageState& s : stages)
    {
        device->SetTextureStageState(s.stage, s.type, s.saved);
    }
    for (const RenderState& s : states)
    {
        device->SetRenderState(s.state, s.saved);
    }
}

void UiDraw::fillRect(IDirect3DDevice7* device, float left, float top, float right, float bottom, uint32_t color)
{
    quad(device, nullptr, left, top, right, bottom, nullptr, color);
}

void UiDraw::image(IDirect3DDevice7* device, uint32_t number, float left, float top, float right, float bottom, uint32_t color)
{
    if (!Sacred::Addr::uiImageTextures)
    {
        return;
    }
    constexpr size_t kRecord = 0x54, kTexture = 0x28, kUv = 0x2C;
    const uint8_t* record = reinterpret_cast<const uint8_t*>(Sacred::Addr::uiImageTextures.get()) - kTexture + number * kRecord;
    uint32_t handle;
    float uv[4];
    std::memcpy(&handle, record + kTexture, sizeof(handle));
    std::memcpy(uv, record + kUv, sizeof(uv));
    // Its part of a 256x256 sheet: in the sheet's pixels until the UI has started; half a texel in, so that the next
    // images of the sheet don't bleed into it.
    const float scale = uv[2] > 1.5f || uv[3] > 1.5f ? 1.0f / 256.0f : 1.0f, inset = 0.5f / 256.0f;
    for (int i = 0; i < 4; ++i)
    {
        uv[i] = uv[i] * scale + (i < 2 ? inset : -inset);
    }
    Sacred::cTextureManager* textures = Sacred::cTextureManager::instance();
    Sacred::cTexture* texture = textures && handle ? textures->get(handle) : nullptr;
    if (texture && texture->surface)
    {
        quad(device, texture->surface, left, top, right, bottom, uv, color);
    }
}

void UiDraw::text(IDirect3DDevice7* device, uint16_t font, int x, int y, const wchar_t* text, uint32_t color)
{
    if (Sacred::cFont* f = fontOf(font))
    {
        f->draw(device, Sacred::UiRect{x, y, static_cast<int16_t>(std::min<int>(f->textWidth(text) + 16, 1024)), 32}, text, color, 0);
    }
}

int UiDraw::textWidth(uint16_t font, const wchar_t* text)
{
    Sacred::cFont* f = fontOf(font);
    return f ? f->textWidth(text) : 0;
}

void UiDraw::triangles(IDirect3DDevice7* device, const Corner* corners, uint32_t count)
{
    const D3DRENDERSTATETYPE states[] = {D3DRENDERSTATE_ALPHABLENDENABLE, D3DRENDERSTATE_SRCBLEND, D3DRENDERSTATE_DESTBLEND,
        D3DRENDERSTATE_ALPHATESTENABLE, D3DRENDERSTATE_ZENABLE, D3DRENDERSTATE_CULLMODE, D3DRENDERSTATE_SHADEMODE};
    const DWORD values[] = {TRUE, D3DBLEND_SRCALPHA, D3DBLEND_INVSRCALPHA, FALSE, FALSE, D3DCULL_NONE, D3DSHADE_GOURAUD};
    DWORD saved[std::size(states)];
    const D3DTEXTURESTAGESTATETYPE stages[] = {D3DTSS_COLOROP, D3DTSS_COLORARG1, D3DTSS_ALPHAOP, D3DTSS_ALPHAARG1};
    const DWORD stageValues[] = {D3DTOP_SELECTARG1, D3DTA_DIFFUSE, D3DTOP_SELECTARG1, D3DTA_DIFFUSE};
    DWORD stageSaved[std::size(stages)], second = 0;
    IDirectDrawSurface7* texture = nullptr;
    device->GetTexture(0, &texture);
    for (size_t i = 0; i < std::size(states); ++i)
    {
        device->GetRenderState(states[i], &saved[i]);
        device->SetRenderState(states[i], values[i]);
    }
    for (size_t i = 0; i < std::size(stages); ++i)
    {
        device->GetTextureStageState(0, stages[i], &stageSaved[i]);
        device->SetTextureStageState(0, stages[i], stageValues[i]);
    }
    device->GetTextureStageState(1, D3DTSS_COLOROP, &second);
    device->SetTextureStageState(1, D3DTSS_COLOROP, D3DTOP_DISABLE);
    device->SetTexture(0, nullptr);
    constexpr uint32_t kAtOnce = 3000;
    for (uint32_t i = 0; i < count; i += kAtOnce)
    {
        device->DrawPrimitive(D3DPT_TRIANGLELIST, D3DFVF_XYZRHW | D3DFVF_DIFFUSE, const_cast<Corner*>(corners + i),
            std::min(kAtOnce, count - i), 0);
    }
    device->SetTexture(0, texture);
    if (texture)
    {
        texture->Release();
    }
    device->SetTextureStageState(1, D3DTSS_COLOROP, second);
    for (size_t i = 0; i < std::size(stages); ++i)
    {
        device->SetTextureStageState(0, stages[i], stageSaved[i]);
    }
    for (size_t i = 0; i < std::size(states); ++i)
    {
        device->SetRenderState(states[i], saved[i]);
    }
}

void UiDraw::panel(IDirect3DDevice7* device, float left, float top, float right, float bottom)
{
    fillRect(device, left - 1, top - 1, right + 1, bottom + 1, 0xFF8C6A3A);
    fillRect(device, left, top, right, bottom, 0xEC140F0A);
}

#include "game/quad_batch.h"

void QuadBatch::draw(IDirect3DDevice7* device, IDirectDrawSurface7* surface, Blend blend)
{
    if (m_vertices.empty())
    {
        return;
    }
    D3DBLEND from = D3DBLEND_SRCALPHA, to = D3DBLEND_INVSRCALPHA;
    switch (blend)
    {
    case Blend::Over: break;
    case Blend::Add: from = D3DBLEND_ONE, to = D3DBLEND_ONE; break;
    case Blend::Light: from = D3DBLEND_DESTCOLOR, to = D3DBLEND_ONE; break;
    case Blend::Multiply: from = D3DBLEND_ZERO, to = D3DBLEND_SRCCOLOR; break;
    }
    const D3DRENDERSTATETYPE states[] = {D3DRENDERSTATE_ALPHABLENDENABLE, D3DRENDERSTATE_SRCBLEND, D3DRENDERSTATE_DESTBLEND, D3DRENDERSTATE_ALPHATESTENABLE,
        D3DRENDERSTATE_ZENABLE, D3DRENDERSTATE_CULLMODE, D3DRENDERSTATE_SHADEMODE, D3DRENDERSTATE_FOGENABLE, D3DRENDERSTATE_SPECULARENABLE};
    const DWORD values[] = {TRUE, static_cast<DWORD>(from), static_cast<DWORD>(to), FALSE, FALSE, D3DCULL_NONE, D3DSHADE_GOURAUD,
        FALSE, FALSE};
    const D3DTEXTURESTAGESTATETYPE stages[] = {D3DTSS_COLOROP, D3DTSS_COLORARG1, D3DTSS_COLORARG2, D3DTSS_ALPHAOP, D3DTSS_ALPHAARG1, D3DTSS_ALPHAARG2, D3DTSS_MINFILTER,
        D3DTSS_MAGFILTER};
    const DWORD op = surface ? D3DTOP_MODULATE : D3DTOP_SELECTARG2;
    const DWORD stageValues[] = {op, D3DTA_TEXTURE, D3DTA_DIFFUSE, op, D3DTA_TEXTURE, D3DTA_DIFFUSE, D3DTFN_LINEAR, D3DTFG_LINEAR};
    DWORD saved[std::size(states)], stageSaved[std::size(stages)], second = 0;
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
    device->SetTexture(0, surface);
    constexpr size_t kAtOnce = 6000;
    for (size_t i = 0; i < m_vertices.size(); i += kAtOnce)
    {
        device->DrawPrimitive(D3DPT_TRIANGLELIST, D3DFVF_XYZRHW | D3DFVF_DIFFUSE | D3DFVF_TEX1, &m_vertices[i], static_cast<DWORD>(std::min(kAtOnce, m_vertices.size() - i)), 0);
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
    m_vertices.clear();
}

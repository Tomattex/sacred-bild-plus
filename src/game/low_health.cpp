#include "game/low_health.h"

#include "config/ui.h"
#include "game/aim_assist.h"
#include "game/resolution.h"
#include "game/ui_draw.h"
#include "game/ui_state.h"

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstdint>

void LowHealth::draw(IDirect3DDevice7* device)
{
    static float s_shown = 0.0f;        // follows the health within a moment
    static ULONGLONG s_last = 0;
    const ULONGLONG now = GetTickCount64();
    const float passed = std::min(0.1f, static_cast<float>(now - s_last) / 1000.0f);
    s_last = now;
    if (!Config::ui.lowHealthEdges || !device || UiState::mode() != UiState::Mode::Game || UiState::exclusiveWindow())
    {
        s_shown = 0.0f;
        return;
    }
    constexpr float kBelow = 0.25f;     // where the portrait begins to pulse
    int health = 0, most = 0;
    float strength = 0.0f;
    if (AimAssist::heroHealth(health, most) && most > 0 && health > 0)
    {
        const float part = static_cast<float>(health) / static_cast<float>(most);
        strength = part < kBelow ? 0.35f + 0.65f * (1.0f - part / kBelow) : 0.0f;
    }
    constexpr float kPerSecond = 3.0f;
    s_shown += std::clamp(strength - s_shown, -kPerSecond * passed, kPerSecond * passed);
    if (s_shown < 0.01f)
    {
        return;
    }
    // Three frames one within the other, the color gone at the innermost; between them it fades.
    const auto width = static_cast<float>(Resolution::width()), height = static_cast<float>(Resolution::height());
    const float reach = std::min(width, height) * 0.16f;
    constexpr float kAt[] = {0.0f, 0.4f, 1.0f}, kLeft[] = {1.0f, 0.36f, 0.0f};
    constexpr float kMost = 150.0f;     // of 255, at the very edge
    constexpr uint32_t kRed = 0x00A00808;
    UiDraw::Corner corners[2 * 4 * 6];
    uint32_t count = 0;
    const auto corner = [&](int ring, int which)
    {
        const float in = reach * kAt[ring];
        const auto alpha = static_cast<uint32_t>(std::lround(kMost * s_shown * kLeft[ring]));
        return UiDraw::Corner{which == 0 || which == 3 ? in : width - in, which < 2 ? in : height - in, 0.0f, 1.0f, (alpha << 24) | kRed};
    };
    for (int ring = 0; ring < 2; ++ring)
    {
        for (int side = 0; side < 4; ++side)
        {
            const int next = (side + 1) % 4;
            const UiDraw::Corner a = corner(ring, side), b = corner(ring, next), c = corner(ring + 1, side), d = corner(ring + 1, next);
            for (const UiDraw::Corner& one : {a, b, c, b, d, c})
            {
                corners[count++] = one;
            }
        }
    }
    UiDraw::triangles(device, corners, count);
}

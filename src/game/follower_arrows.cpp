#include "game/follower_arrows.h"

#include "game/resolution.h"
#include "game/ui_draw.h"
#include "game/ui_state.h"
#include "game/world_overlay.h"
#include "sacred/address.h"
#include "sacred/object.h"
#include "sacred/text.h"
#include "sig.h"
#include "log.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <iterator>

namespace
{
    using namespace Sacred;

    // The text of a creature's name, as companion_items.cpp's.
    Thiscall<uint32_t(const cCreature* creature)> g_nameOf{};
    const Sig::Entry kSigs[] = {
        {"arrowNameText", "56 8B F1 8B 46 3C 85 C0 75 24 8B 46 10 8B 0D ?? ?? ?? ?? 50 E8 ?? ?? ?? ?? 85 C0 74 11 8B 4E 10 51 8B 0D ?? ?? ?? ?? E8 "
                          "?? ?? ?? ?? 5E C3 8B 46 3C 5E C3", 0, Sig::Take::Match, &g_nameOf},
    };

    template <class T>
    T at(const void* base, size_t offset)
    {
        T value;
        std::memcpy(&value, static_cast<const uint8_t*>(base) + offset, sizeof(value));
        return value;
    }

    void arrow(IDirect3DDevice7* device, const cCreature* companion, float x, float y)
    {
        const float width = static_cast<float>(Resolution::width()), height = static_cast<float>(Resolution::height());
        constexpr float kSeen = 24.0f;          // this far outside he still shows
        if (x > -kSeen && x < width + kSeen && y > -kSeen && y < height + 2 * kSeen)
        {
            return;
        }
        // On the way from the middle to him, at the edges of the view above the taskbar.
        const float scale = std::max(1.0f, std::floor(height / 768.0f)), edge = 12.0f * scale, bottom = height - 110.0f * scale;
        const float cx = width / 2.0f, cy = height / 2.0f, dx = x - cx, dy = y - cy;
        const float across = dx == 0.0f ? 1.0e9f : (dx < 0.0f ? cx - edge : width - edge - cx) / std::abs(dx);
        const float along = dy == 0.0f ? 1.0e9f : (dy < 0.0f ? cy - edge : bottom - cy) / std::abs(dy);
        const float part = std::min(across, along), px = cx + dx * part, py = cy + dy * part;
        // The game's arrows: up, down, left, right (the interface's images 234 to 237), in the color of its dot on the area map.
        constexpr uint32_t kUp = 234, kDown = 235, kLeft = 236, kRight = 237, kColor = 0xFFFFE400;
        const bool sideways = across < along;
        const uint32_t image = sideways ? (dx < 0.0f ? kLeft : kRight) : (dy < 0.0f ? kUp : kDown);
        const float halfWidth = (sideways ? 13.0f : 6.5f) * scale, halfHeight = (sideways ? 6.5f : 13.0f) * scale;
        const float ax = std::clamp(px, edge + halfWidth, width - edge - halfWidth), ay = std::clamp(py, edge + halfHeight, bottom - halfHeight);
        UiDraw::image(device, image, ax - halfWidth, ay - halfHeight, ax + halfWidth, ay + halfHeight, kColor);
        cTextResources* texts = cTextResources::instance();
        const wchar_t* const* name = texts && g_nameOf ? texts->text(g_nameOf(companion)) : nullptr;
        if (!name || !*name)
        {
            return;
        }
        constexpr uint16_t kFont = 1;
        const float wide = static_cast<float>(UiDraw::textWidth(kFont, *name)), high = 18.0f;
        float left = ax - wide / 2.0f, top = ay - high / 2.0f;
        switch (image)
        {
        case kUp: top = ay + halfHeight + 2.0f; break;
        case kDown: top = ay - halfHeight - high - 2.0f; break;
        case kLeft: left = ax + halfWidth + 6.0f; break;
        default: left = ax - halfWidth - 6.0f - wide; break;
        }
        left = std::clamp(left, edge, std::max(edge, width - edge - wide));
        UiDraw::fillRect(device, left - 3.0f, top, left + wide + 3.0f, top + high, 0x7F000000);
        UiDraw::text(device, kFont, static_cast<int>(left), static_cast<int>(top), *name, 0xFFFFFFFF);
    }

    void draw(IDirect3DDevice7* device)
    {
        constexpr size_t kList = 0x39C, kFollower = 9, kHired = 8, kMost = 100;
        cObjectManager* objects = cObjectManager::instance();
        const cCreature* hero = objects ? objects->hero() : nullptr;
        if (!hero || UiState::mode() != UiState::Mode::Game || UiState::exclusiveWindow())
        {
            return;
        }
        const auto begin = at<uintptr_t>(hero, kList), end = at<uintptr_t>(hero, kList + 4);
        const size_t count = begin && end > begin ? std::min((end - begin) / kFollower, kMost) : 0;
        for (size_t i = 0; i < count; ++i)
        {
            const void* follower = reinterpret_cast<const void*>(begin + i * kFollower);
            const cCreature* companion = at<uint8_t>(follower, kHired) ? objects->creature(at<uint32_t>(follower, 0)) : nullptr;
            float x = 0.0f, y = 0.0f, zoom = 1.0f;
            if (companion && companion->health > 0 && WorldOverlay::toScreen(companion->x, companion->y, x, y, zoom))
            {
                arrow(device, companion, x, y);
            }
        }
    }
}

void FollowerArrows::install()
{
    if (Sig::resolve(kSigs) != 0)
    {
        LOG("Follower arrows: the names were not found, arrows only");
    }
    WorldOverlay::add(&draw);
}

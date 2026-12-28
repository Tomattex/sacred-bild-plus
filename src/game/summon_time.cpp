#include "game/summon_time.h"

#include "config/ui.h"
#include "game/ui_draw.h"
#include "game/world_overlay.h"
#include "sacred/object.h"

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <cwchar>
#include <iterator>

namespace
{
    using namespace Sacred;

    template <class T>
    T at(const void* base, size_t offset)
    {
        T value;
        std::memcpy(&value, static_cast<const uint8_t*>(base) + offset, sizeof(value));
        return value;
    }

    constexpr float kLast = 10.0f;

    // The seconds left of a creature's effect 1Dh (a raised one's or a spider's life) or 0Eh (turned to another side), 0 for none: in its
    // list of effects, 32 bytes each, the kind first, the seconds at +18h.
    float timeOf(const cCreature* creature)
    {
        constexpr size_t kList = 0x4C2, kSize = 0x20, kSeconds = 0x18;
        constexpr uint32_t kLife = 0x1D, kTurned = 0x0E;
        const auto begin = at<uintptr_t>(creature, kList), end = at<uintptr_t>(creature, kList + 4);
        float time = 0.0f;
        for (uintptr_t e = begin; begin && e + kSize <= end && e < begin + 64 * kSize; e += kSize)
        {
            const void* effect = reinterpret_cast<const void*>(e);
            if (const uint32_t kind = at<uint32_t>(effect, 0); kind == kLife || kind == kTurned)
            {
                time = std::max(time, at<float>(effect, kSeconds));
            }
        }
        return time;
    }

    uint32_t g_shown[32];
    size_t g_count = 0;

    // Those near the hero that have such an effect, looked for four times a second.
    void look(cObjectManager* objects, const cCreature* hero)
    {
        constexpr double kNear = 1600.0;
        g_count = 0;
        const auto* first = at<cObject* const*>(objects, 4);
        const auto* last = at<cObject* const*>(objects, 8);
        for (auto p = first; first && p != last && g_count < std::size(g_shown); ++p)
        {
            cObject* object = *p;
            if (!object || object == hero || std::abs(static_cast<double>(at<int32_t>(object, 0x1C)) - hero->x) > kNear ||
                std::abs(static_cast<double>(at<int32_t>(object, 0x20)) - hero->y) > kNear)
            {
                continue;
            }
            const cCreature* creature = object->asCreature();
            if (creature && creature->health > 0 && timeOf(creature) > 0.0f)
            {
                g_shown[g_count++] = creature->id;
            }
        }
    }

    void draw(IDirect3DDevice7* device)
    {
        cObjectManager* objects = cObjectManager::instance();
        const cCreature* hero = objects ? objects->hero() : nullptr;
        if (!Config::ui.effectsBar || !hero)
        {
            return;
        }
        static ULONGLONG s_looked = 0;
        if (const ULONGLONG now = GetTickCount64(); now - s_looked > 250)
        {
            s_looked = now;
            look(objects, hero);
        }
        for (size_t i = 0; i < g_count; ++i)
        {
            const cCreature* creature = objects->creature(g_shown[i]);
            const float time = creature && creature->health > 0 ? timeOf(creature) : 0.0f;
            float x = 0.0f, y = 0.0f, zoom = 1.0f;
            if (time <= 0.0f || time > kLast || !WorldOverlay::toScreen(creature->x, creature->y, x, y, zoom))
            {
                continue;
            }
            constexpr uint16_t kFont = 1;
            constexpr float kHead = 190.0f;             // over a man's head, in units of the plane
            wchar_t text[8];
            std::swprintf(text, std::size(text), L"%d", static_cast<int>(std::ceil(time)));
            const int left = static_cast<int>(x) - UiDraw::textWidth(kFont, text) / 2, top = static_cast<int>(y - kHead / zoom);
            UiDraw::text(device, kFont, left + 1, top + 1, text, 0xC0000000);
            UiDraw::text(device, kFont, left, top, text, 0xFFFFFF80);
        }
    }
}

void SummonTime::install()
{
    WorldOverlay::add(&draw);
}

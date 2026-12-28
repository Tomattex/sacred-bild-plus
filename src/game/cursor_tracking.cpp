#include "game/cursor_tracking.h"

#include "game/focus.h"
#include "game/resolution.h"
#include "game/world_overlay.h"
#include "log.h"
#include "patch.h"
#include "sacred/object.h"
#include "sacred/world.h"
#include "sig.h"

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace
{
    // In cEngine_scrollViewAndWarpCursor (ENG 006105B0), the only place that moves the cursor: `fild [way]; fdiv st(1)`
    // (the view's way over the zoom), `call __ftol` for x (ENG 00610713) and y (0061073D), added to the cursor; esi is
    // the view. The function's x and y (its esp + 0DCh, 0E0h then) are the position asked for the view, the cursor from
    // GetCursorPos is at esp + 1Ch, 20h. For y, zoomed out, a part of half a pixel or more then
    // counts as one, which a negative one never is; that rounding's `jne` (00610759, not zoomed out) becomes a `jmp`.
    uintptr_t g_ftolX = 0, g_ftolY = 0, g_noRounding = 0;
    constexpr const char* kY =
        "D9 C0 E8 ?? ?? ?? ?? D9 86 60 0B 00 00 D8 1D ?? ?? ?? ?? 8B C8 89 4C 24 2C DF E0 F6 C4 41 75 18";
    const Sig::Entry kSigs[] = {
        {"cursorTrackX", "DB 44 24 2C D8 F1 E8 ?? ?? ?? ?? 8B 7C 24 1C 03 F8", 6, Sig::Take::Match, &g_ftolX},
        {"cursorTrackY", kY, 2, Sig::Take::Match, &g_ftolY},
        {"cursorTrackRounding", kY, 30, Sig::Take::Match, &g_noRounding},
    };

    constexpr int kAsked = 0xDC / 4, kCursor = 0x1C / 4;    // of the function's frame, y after x

    // What the cursor still has to go, below half a pixel.
    double g_rest[2] = {};
    // The zoom at the last frame that moved the cursor, and what it became since: around the middle of the screen, the
    // cursor's spot of the world goes that much closer or further.
    float g_zoom = 0.0f;
    double g_scale = 1.0;
    DWORD g_movedAt = 0;
    constexpr DWORD kPause = 100;       // ms: the frames before are another run's
    constexpr int kMargin = 8;          // pixels: zooming in doesn't take the cursor out of the window

    // Whether the cursor (in the window) is on the one that the hero goes for: his target is at +104h as he fights or shoots (his state
    // at +0FCh is 4 or 8), else at +158h.
    bool onTarget(int x, int y)
    {
        constexpr float kAside = 130.0f, kAbove = 220.0f, kBelow = 90.0f;     // units of the world's plane
        Sacred::cObjectManager* objects = Sacred::cObjectManager::instance();
        const auto* hero = objects ? reinterpret_cast<const uint8_t*>(objects->hero()) : nullptr;
        if (!hero)
        {
            return false;
        }
        uint16_t state;
        uint32_t id;
        std::memcpy(&state, hero + 0xFC, sizeof(state));
        std::memcpy(&id, hero + (state == 4 || state == 8 ? 0x104 : 0x158), sizeof(id));
        const Sacred::cObject* target = objects->object(id);
        float tx = 0.0f, ty = 0.0f, zoom = 1.0f;
        if (!target || !WorldOverlay::toScreen(target->x, target->y, tx, ty, zoom))
        {
            return false;
        }
        const float dx = (static_cast<float>(x) - tx) * zoom, dy = (static_cast<float>(y) - ty) * zoom;
        return std::fabs(dx) < kAside && dy > -kAbove && dy < kBelow;
    }

    // After a pause (a menu, a window) the hero goes on, but the cursor is where the menu's button was: not taken along until it is on
    // the enemy again.
    bool g_away = false;

    int32_t __cdecl step(double way, uint32_t axis, const int32_t* frame, const Sacred::cWorldView* view)
    {
        if (axis == 0)
        {
            const DWORD now = GetTickCount();
            if (g_away || now - g_movedAt > kPause)
            {
                POINT origin = {};
                ClientToScreen(Focus::window(), &origin);
                g_away = !onTarget(frame[kCursor] - origin.x, frame[kCursor + 1] - origin.y);
            }
            g_scale = now - g_movedAt <= kPause && view->zoom > 0.0f ? g_zoom / view->zoom : 1.0;
            g_zoom = view->zoom;
            g_movedAt = now;
        }
        if (g_away)
        {
            g_rest[axis] = 0.0;
            return 0;
        }
        // Zoomed out, the view takes the next even position (ENG 0062A656), whichever way it goes.
        if (view->zoom > 1.0f && (frame[kAsked + axis] & 1))
        {
            way -= 1.0 / view->zoom;
        }
        double whole = way + g_rest[axis];
        if (g_scale != 1.0)
        {
            POINT origin = {};
            ClientToScreen(Focus::window(), &origin);
            const int size = axis == 0 ? Resolution::width() : Resolution::height();
            const int at = frame[kCursor + axis] - (axis == 0 ? origin.x : origin.y);
            whole += (at + g_rest[axis] - size / 2) * (g_scale - 1.0);
            if (at >= kMargin && at < size - kMargin)
            {
                whole = std::clamp<double>(whole, kMargin - at, size - 1 - kMargin - at);
            }
        }
        if (!(std::fabs(whole) < 1e6))
        {
            g_rest[axis] = 0.0;
            return 0;
        }
        const double pixels = std::nearbyint(whole);
        g_rest[axis] = whole - pixels;
        return static_cast<int32_t>(pixels);
    }

    // In __ftol's place: takes st(0), the answer in eax, ecx kept.
    __declspec(naked) void stepX()
    {
        __asm
        {
            push ecx
            push esi
            lea eax, [esp + 0Ch]
            push eax
            push 0
            sub esp, 8
            fstp qword ptr [esp]
            call step
            add esp, 20
            pop ecx
            ret
        }
    }

    __declspec(naked) void stepY()
    {
        __asm
        {
            push ecx
            push esi
            lea eax, [esp + 0Ch]
            push eax
            push 1
            sub esp, 8
            fstp qword ptr [esp]
            call step
            add esp, 20
            pop ecx
            ret
        }
    }
}

void CursorTracking::install()
{
    if (Sig::resolve(kSigs) != 0 || !Patch::verify(g_ftolX, {0xE8}) || !Patch::verify(g_ftolY, {0xE8}) ||
        !Patch::verify(g_noRounding, {0x75, 0x18}))
    {
        LOG("Cursor tracking: the code that keeps the cursor on an attacked enemy is not there, left as it is");
        return;
    }
    const bool ok = Patch::redirectCall(g_ftolX, reinterpret_cast<const void*>(&stepX)) &&
        Patch::redirectCall(g_ftolY, reinterpret_cast<const void*>(&stepY)) &&
        Patch::value<uint8_t>(g_noRounding, 0xEB);
    LOG("Cursor tracking: the cursor stays on its spot while the hero runs to an enemy {}", ok ? "on" : "off");
}

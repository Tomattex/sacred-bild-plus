#include "game/repeat_art.h"

#include "game/focus.h"
#include "game/sacred_addr.h"
#include "game/ui_state.h"
#include "log.h"
#include "sacred/engine.h"
#include "sacred/mouse.h"
#include "sacred/object.h"
#include "sacred/ui.h"

#include <windows.h>

#include <cstdint>
#include <cstring>

namespace
{
    using namespace Sacred;

    // A mouse event's button at +4: 1 the left, 2 the right (ENG 00617BC7).
    constexpr size_t kButton = 4;
    constexpr uint32_t kRight = 2;
    // The engine's art or spell of the right button; the hero's order and action, 0 while he stands; his abilities, as art_keys.cpp has them,
    // with the seconds each still rests at +12h.
    constexpr size_t kChosen = 0x5A, kTask = 0xFC, kAction = 0x150;
    constexpr size_t kStats = 0x3A8, kAbilities = 0x102, kAbilitySize = 0x16, kAbilityId = 4, kAbilityRest = 0x12;
    constexpr uint16_t kNoArt = 0x4B0;      // from here on the right button has no art

    struct Press
    {
        alignas(4) uint8_t bytes[sizeof(cEventMouse)];
        cEngine* engine;
        int flag;
        uint16_t art;
    };
    // The thread that presents the frames hands the world its events as well.
    Press g_press{};
    DWORD g_thread = 0;
    bool g_held = false;                    // it went down over the world and is down since
    bool g_used = false;                    // the art of the last press was seen resting
    bool g_ours = false;
    ULONGLONG g_last = 0;

    template <class T>
    T at(const void* base, size_t offset)
    {
        T value;
        std::memcpy(&value, static_cast<const uint8_t*>(base) + offset, sizeof(value));
        return value;
    }

    bool playing()
    {
        return UiState::mode() == UiState::Mode::Game && !UiState::typing() && !UiState::exclusiveWindow() && !UiState::escapeMenu() &&
               !UiState::messageBox() && !UiState::inputBlocked() && Focus::keyDown(VK_RBUTTON);
    }

    enum class Art { None, Rests, Waits, Ready };   // Waits: the hero is at something

    Art state()
    {
        const cEngine* engine = cEngine::instance();
        cObjectManager* objects = cObjectManager::instance();
        const cCreature* hero = objects ? objects->hero() : nullptr;
        if (!engine || !hero || hero->health <= 0)
        {
            return Art::None;
        }
        const auto art = at<uint16_t>(engine, kChosen);
        const auto* stats = reinterpret_cast<const uint8_t*>(hero) + kStats;
        const auto* entry = at<const uint8_t*>(stats, kAbilities);
        const auto* end = at<const uint8_t*>(stats, kAbilities + 4);
        for (; art && art < kNoArt && entry && entry + kAbilitySize <= end; entry += kAbilitySize)
        {
            if (at<uint16_t>(entry, kAbilityId) == art)
            {
                return at<float>(entry, kAbilityRest) > 0.0f ? Art::Rests
                    : at<uint16_t>(hero, kTask) || at<uint16_t>(hero, kAction) ? Art::Waits : Art::Ready;
            }
        }
        return Art::None;
    }
}

void RepeatArt::event(cEngine* engine, cEvent* event, int flag)
{
    if (g_ours)
    {
        return;
    }
    const bool down = *reinterpret_cast<const uintptr_t*>(event) == Addr::cEventMouseDown_vtable;
    if (at<uint32_t>(event, kButton) != kRight)
    {
        g_held = g_held && !down;           // a left click meanwhile: the player wants something else
        return;
    }
    if (down)
    {
        std::memcpy(g_press.bytes, event, sizeof(g_press.bytes));
        g_press.engine = engine;
        g_press.flag = flag;
        g_press.art = at<uint16_t>(engine, kChosen);
        g_last = GetTickCount64();
        g_thread = GetCurrentThreadId();
        g_used = false;
    }
    g_held = down;
}

void RepeatArt::onFrame()
{
    // An order while the art is still about to begin would begin it anew: only once it was seen used. One that didn't begin, for want of a
    // foe in reach, is tried again after a while.
    constexpr ULONGLONG kApart = 300, kTryAgain = 1500;
    if (!g_held || GetCurrentThreadId() != g_thread)
    {
        return;
    }
    const cMouse* mouse = cMouse::instance();
    if (!mouse || !playing() || at<uint16_t>(g_press.engine, kChosen) != g_press.art)
    {
        g_held = false;
        return;
    }
    const Art art = state();
    g_used = g_used || art == Art::Rests;
    const ULONGLONG now = GetTickCount64();
    if (art != Art::Ready || now - g_last < (g_used ? kApart : kTryAgain))
    {
        return;
    }
    g_last = now;
    g_used = false;
    static int s_logged = 0;
    if (s_logged++ < 12)
    {
        LOG("Repeat: art {} again, the right button is held", g_press.art);
    }
    auto* event = reinterpret_cast<cEventMouse*>(g_press.bytes);
    event->x = mouse->x;
    event->y = mouse->y;
    g_ours = true;
    Addr::cEngine_worldMouse(g_press.engine, event, g_press.flag);
    g_ours = false;
}

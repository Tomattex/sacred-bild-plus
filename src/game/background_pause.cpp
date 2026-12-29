#include "game/background_pause.h"

#include "config/game.h"
#include "game/focus.h"
#include "game/frame_hooks.h"
#include "game/language.h"
#include "game/own_text.h"
#include "game/script_state.h"
#include "game/ui_draw.h"
#include "game/ui_state.h"
#include "input/gamepad.h"
#include "input/input_mode.h"
#include "log.h"
#include "sacred/address.h"
#include "sacred/engine.h"
#include "sacred/ui.h"
#include "sig.h"

#include <atomic>
#include <cstdint>
#include <string>

namespace
{
    using namespace Sacred;

    // The game's clock: its first byte is set while the game waits; the setter keeps the time it stood.
    Cdecl<const uint8_t*()> g_clock{};
    Thiscall<void(const void* clock, uint32_t paused)> g_setPaused{};
    const Sig::Entry kSigs[] = {
        {"clock (ENG 006413E0)", "A1 ?? ?? ?? ?? 53 33 DB 3B C3 0F 85 ?? ?? ?? ?? 56 6A 60 E8", 0, Sig::Take::Match, &g_clock},
        {"clockSetPaused (ENG 00641720)", "8A 54 24 04 84 D2 74 1B DD 05 ?? ?? ?? ?? 88 11", 0, Sig::Take::Match, &g_setPaused},
    };
    bool g_ready = false;
    std::atomic<bool> g_ours{false};    // the game waits because of this
    std::atomic<bool> g_padLost{false};

    constexpr uint16_t kFont = 4;       // the largest
    constexpr uint32_t kColor = 0xFFF0E6C8;
    constexpr int kCenterX = 512, kTop = 250, kMarginX = 28, kMarginY = 8;

    bool playing()
    {
        const cEngine* engine = FrameHooks::engine();
        constexpr uint32_t kBusy = cEngine::loading | cEngine::fadeOut | cEngine::fadeIn | cEngine::black;
        return engine && !(engine->flags & kBusy) && UiState::mode() == UiState::Mode::Game && !ScriptState::networkGame();
    }
}

void BackgroundPause::install()
{
    g_ready = Sig::resolve(kSigs) == 0 && ScriptState::resolve();
    LOG("Background pause: {}", g_ready ? (Config::game.pauseInBackground
                                          ? "a single player game waits while another window has the focus, and when the controller goes away"
                                          : "a single player game waits when the controller goes away")
                                        : "the game's clock is not there, the game goes on in the background");
}

void BackgroundPause::onFrame()
{
    if (!g_ready)
    {
        return;
    }
    // The controller that the player used went away; a key or the mouse goes on without it.
    g_padLost = Gamepad::lost() && InputMode::controller();
    const bool away = g_padLost || (Config::game.pauseInBackground && !Focus::foreground());
    if (!g_ours && !away)
    {
        return;
    }
    const uint8_t* clock = g_clock();
    if (g_ours && (!away || !playing()))
    {
        g_ours = false;
        if (*clock)
        {
            g_setPaused(clock, 0);
        }
    }
    else if (away && !*clock && playing())
    {
        g_setPaused(clock, 1);
        g_ours = true;
    }
}

void BackgroundPause::draw(IDirect3DDevice7* device)
{
    cFontManager* fonts = g_ours && device ? cFontManager::instance() : nullptr;
    if (!fonts || fonts->fonts.size() <= kFont || !fonts->fonts[kFont])
    {
        return;
    }
    const std::wstring text = Language::text("UI_BUSY_PAUSE");
    cFont* font = fonts->fonts[kFont];
    const int width = font->textWidth(text.c_str()), height = font->lineHeight(L'P');
    const int x = kCenterX - width / 2;
    UiDraw::panel(device, static_cast<float>(x - kMarginX), static_cast<float>(kTop - kMarginY),
        static_cast<float>(x + width + kMarginX), static_cast<float>(kTop + height + kMarginY));
    font->draw(device, UiRect{x, kTop, 512, 64}, text.c_str(), kColor, 0);
    if (g_padLost)
    {
        constexpr uint16_t kSmaller = 1;
        const wchar_t* why = OwnText::get(OwnText::Id::padLost);
        UiDraw::text(device, kSmaller, kCenterX - UiDraw::textWidth(kSmaller, why) / 2, kTop + height + 2 * kMarginY, why, kColor);
    }
}

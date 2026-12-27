#include "game/cast_key.h"
#include "config/game.h"
#include "game/ui_state.h"
#include "input/inject.h"
#include "input/key_names.h"
#include "log.h"

#include <cwchar>
#include <string>

// The right mouse button uses the selected combat art or spell where the cursor is (the controller's Secondary does
// the same through Inject). The cast key presses that button through Inject while it is held, in game while the HUD
// is up and nobody types; its own messages (and the character of a key) don't reach the game then. Elsewhere it is an
// ordinary key.
namespace
{
    int g_key = 0;              // a virtual key; VK_MBUTTON, VK_XBUTTON1 or VK_XBUTTON2 for a mouse button
    bool g_typesChar = false;   // its key down makes a WM_CHAR (TranslateMessage)
    bool g_held = false;        // the right button is down for it
    bool g_swallowChar = false; // the WM_CHAR of its swallowed key down comes next

    // The game plays and takes the right button as a cast: the HUD is up, nobody types, no menu or message box.
    bool casting()
    {
        return UiState::mode() == UiState::Mode::Game && !UiState::typing() && !UiState::exclusiveWindow() &&
               !UiState::escapeMenu() && !UiState::messageBox() && !UiState::inputBlocked();
    }

    std::string utf8(const std::wstring& text)
    {
        std::string out(WideCharToMultiByte(CP_UTF8, 0, text.c_str(), -1, nullptr, 0, nullptr, nullptr), '\0');
        WideCharToMultiByte(CP_UTF8, 0, text.c_str(), -1, out.data(), static_cast<int>(out.size()), nullptr, nullptr);
        out.resize(out.empty() ? 0 : out.size() - 1);
        return out;
    }

    void release()
    {
        if (g_held)
        {
            g_held = false;
            Inject::button(VK_RBUTTON, false);
        }
    }
}

void CastKey::install()
{
    const std::wstring& name = Config::game.castKey;
    if (name.empty() || _wcsicmp(name.c_str(), L"None") == 0)
    {
        return;
    }
    g_key = KeyNames::parse(name);
    g_typesChar = KeyNames::typesChar(g_key);
    if (!g_key)
    {
        LOG("Cast key: '{}' is no key name (a letter, a digit, F1..F24, Space, Tab, MouseMiddle, Mouse4, Mouse5, ...), none", utf8(name));
        return;
    }
    LOG("Cast key: {} uses the selected combat art", utf8(name));
}

bool CastKey::message(UINT message, WPARAM wParam)
{
    if (!g_key)
    {
        return false;
    }
    if ((message == WM_ACTIVATE && LOWORD(wParam) == WA_INACTIVE) || (message == WM_ACTIVATEAPP && !wParam) ||
        message == WM_KILLFOCUS)
    {
        release();
        return false;
    }
    if (message == WM_CHAR || message == WM_SYSCHAR)
    {
        const bool swallow = g_swallowChar;
        g_swallowChar = false;
        return swallow;
    }
    bool down = false;
    if (KeyNames::input(message, wParam, down) != g_key)
    {
        g_swallowChar = g_swallowChar && message != WM_KEYDOWN && message != WM_SYSKEYDOWN;
        return false;
    }
    if (!down)
    {
        const bool held = g_held;
        release();
        return held;
    }
    if (!g_held)
    {
        if (!casting())
        {
            return false;
        }
        g_held = true;
        Inject::button(VK_RBUTTON, true);
    }
    // A held key repeats its key down (and character): the button stays down.
    g_swallowChar = g_typesChar;
    return true;
}

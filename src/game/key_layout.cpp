#include "game/key_layout.h"
#include "game/sacred_addr.h"
#include "game/ui_state.h"
#include "log.h"

#include <imm.h>

namespace
{
    using namespace Sacred;

    // g_languageCodes: JP 7, VC 8 (Chinese) handle the IME themselves.
    constexpr int kJapanese = 7;
    constexpr int kChinese = 8;

    bool held(int vk)
    {
        return GetKeyState(vk) < 0;
    }

    bool latinLetter(WPARAM c)
    {
        return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z');
    }
}

void KeyLayout::windowCreated(HWND window)
{
    const int language = Addr::g_language ? *Addr::g_language : -1;
    if (language == kJapanese || language == kChinese)
    {
        LOG("Keys: letter keys by their place on any layout; the input method left to the game (its language {})", language);
        return;
    }
    ImmAssociateContext(window, nullptr);
    LOG("Keys: letter keys by their place on any layout; no input method on the game's window");
}

void KeyLayout::message(UINT message, WPARAM& wParam, LPARAM lParam)
{
    // Ctrl makes the control characters (Ctrl+B, Ctrl+Z), AltGr (Ctrl+Alt) a layout's third letters.
    if (message != WM_CHAR || latinLetter(wParam) || (wParam >= '0' && wParam <= '9') || wParam < 0x20 || held(VK_CONTROL) ||
        held(VK_MENU) || UiState::typing())
    {
        return;
    }
    // TranslateMessage keeps the key's scan code; non-Latin layouts give the letter keys the US virtual keys.
    const UINT scan = (static_cast<UINT>(lParam) >> 16) & 0xFF;
    const UINT vk = scan ? MapVirtualKeyA(scan, MAPVK_VSC_TO_VK) : 0;
    // The row of digits types other characters without Shift on some layouts ('&' on the French '1').
    if (vk >= '0' && vk <= '9' && !held(VK_SHIFT))
    {
        wParam = vk;
        return;
    }
    if (vk < 'A' || vk > 'Z')
    {
        return;
    }
    const bool upper = held(VK_SHIFT) != ((GetKeyState(VK_CAPITAL) & 1) != 0);
    wParam = upper ? vk : vk - 'A' + 'a';
}

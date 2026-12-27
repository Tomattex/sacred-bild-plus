#pragma once
#include <windows.h>

#include <string>

// Keys and mouse buttons by name, for SacredBild.ini ([Keys], [Game] CastKey) and the screen. A key is its virtual key;
// the mouse buttons are VK_MBUTTON, VK_XBUTTON1 and VK_XBUTTON2. 0 = none.
namespace KeyNames
{
    // A letter, a digit, F1..F24, a name of the table in key_names.cpp (Space, NumAdd, Mouse4, ...) or a virtual key's
    // number (0xBA); 0 for anything else.
    int parse(const std::wstring& name);
    // The name parse() takes; "None" for 0.
    std::wstring name(int vk);
    // The name a player knows it by: what the keyboard's layout calls it.
    std::wstring shown(int vk);

    // The key or mouse button a message of a window is about, going down or up; 0 if none, or the left or right button.
    int input(UINT message, WPARAM wParam, bool& down);
    // TranslateMessage makes a character of its key down.
    bool typesChar(int vk);
}

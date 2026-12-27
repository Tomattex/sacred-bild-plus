#pragma once
// The game's hotkeys are characters, not keys: its window procedure makes the key event of WM_CHAR and compares the
// character in upper case ('1', 'Q', ' '). A key pressed on the player's behalf has to come with the US character of its
// virtual key: the layout may type another (French AZERTY '&' on the '1' key, a Cyrillic one a Cyrillic letter on 'Q'),
// and Shift held to walk makes '!' of '1'; the hotkey does not fire then.

// The character for the game's key `vk`, 0 for a key that is no digit, letter or space.
inline char hotkeyChar(int vk)
{
    if ((vk >= '0' && vk <= '9') || vk == ' ')
    {
        return static_cast<char>(vk);
    }
    return vk >= 'A' && vk <= 'Z' ? static_cast<char>(vk - 'A' + 'a') : '\0';
}

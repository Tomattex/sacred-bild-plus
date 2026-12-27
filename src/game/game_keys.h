#pragma once
#include <windows.h>

#include <cstdint>
#include <vector>

// [Keys] in SacredBild.ini: other keys (or mouse buttons) for what the game does with fixed ones, e.g. Inventory=Tab. The
// player's key presses the game's own through Inject, so both the game's messages and its polls see it; the game's own key
// does nothing then unless another action has it. Only in game while nobody types: elsewhere every key is itself. Ctrl
// (attack without moving) and Alt (names on the ground) go on working beside the key that was chosen for them.
namespace GameKeys
{
    void install();
    // From the main window's procedure, before the game's. True: swallow the message.
    bool message(UINT message, WPARAM wParam);
    // The game's polls must not see the player press this key: it stands for another one now, or for none.
    bool hidden(int vk);

    // By the action's name in the ini (Bindings::Info::id): the game's own key, and the one the ini has for it (the game's
    // own if it has none). Virtual keys, 0 = none.
    int original(const wchar_t* action);
    int chosen(const wchar_t* action);

    // Any key is another one than the game's.
    bool moved();
    // Puts the keys chosen into the game's texts that name one ("Inventory [I]"); `texts` is a global.res.
    void relabel(std::vector<uint8_t>& texts);
}

#pragma once
#include <string>

// [UI] ClassicFolder: the interface textures of Sacred 1.x that Sacred Gold keeps no copy of (GUI_MAIN_15, the frames
// and buttons of the portrait and the dialogs, and GUI_MAIN_ICONS), taken from an install of it.
namespace ClassicTextures
{
    // Before the game loads its textures. False (logged) when the folder or a texture is missing.
    bool install(const std::wstring& sacredFolder);
}

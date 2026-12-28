#pragma once

// The saves' window:
//   - Each save's second line tells the hero's class, his level and region (in saves made with SacredBild), the difficulty and the
//     campaign. The game writes the file's name there.
//   - The save that was chosen stays chosen as the list moves. The game chose the place in the window, and so another save.
//   - The questions name the save that would be overwritten, deleted or loaded.
//   - The picture of a save is sharp (save_picture.cpp), and the hero of the chosen one stands beside the list (save_hero.cpp).
//   - Loading from the main menu asks nothing: no game is lost there.
namespace SaveList
{
    void install();
    // The game has written a save ("SAVE/GAME07.PAK"): what its header doesn't hold goes beside it (Save\GAME07.info).
    void saved(const char* path);
}

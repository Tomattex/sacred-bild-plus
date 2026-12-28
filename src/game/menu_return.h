#pragma once

// Where one comes back to in the menus:
//   - The options and the saves that the pause menu opened lead back to it. The game went on at once.
//   - The heroes' screen keeps nothing of a hero that was deleted: no name, nobody chosen, no button to start. The same on the way
//     back from the import.
//   - The name of a new hero has the keyboard again once the list of the difficulties closes.
namespace MenuReturn
{
    void install();
    // Before the UI manager draws.
    void frame();
}

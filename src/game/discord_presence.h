#pragma once

// Discord Rich Presence ([Discord] RichPresence, net/discord_rpc.h): what the player does. In the menus the screen
// (main menu, choosing a hero, logging on, the lobby, the LAN list); in game the hero (name, class, level), single
// player or the kind of network game with its players, the difficulty and the region.
namespace DiscordPresence
{
    // Finds the difficulty and the region table (optional: without them those parts are left out) and starts the
    // Discord thread.
    void install();

    // From the frame hook, on the thread that presents (the UI thread in the menus, the engine thread in game):
    // looks at the game once a second.
    void onFrame();
}

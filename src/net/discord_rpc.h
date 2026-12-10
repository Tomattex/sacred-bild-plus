#pragma once
#include <cstdint>
#include <string>

// Discord Rich Presence through the Discord client's local pipe (\\.\pipe\discord-ipc-N, the protocol of Discord's
// discord-rpc library): what the player does shows under their name in Discord. A thread of its own connects, tries
// again while Discord isn't running, and sends the latest activity, at most one every few seconds (Discord takes 5
// in 20 s).
namespace DiscordRpc
{
    struct Activity
    {
        // UTF-8. Discord shows the application's name, then details and state on a line each.
        std::string details;
        std::string state;
        int64_t start = 0;          // Unix time (s) the shown elapsed time counts from; 0 = none
        // Art assets of the application (their keys) and the texts over them.
        std::string largeImage, largeText;
        std::string smallImage, smallText;

        bool operator==(const Activity&) const = default;
    };

    // Starts the thread, for the Discord application `clientId`.
    void start(std::string clientId);

    // The activity to show from now on; an empty one clears it.
    void set(const Activity& activity);
}

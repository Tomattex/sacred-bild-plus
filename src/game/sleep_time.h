#pragma once

// The time that the computer slept does not pass in the game. Its clock goes on during the sleep, so everything that waits for a time
// (arts, effects, the day) had it all at once after waking up.
namespace SleepTime
{
    void install();
}

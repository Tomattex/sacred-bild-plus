#pragma once

// Five or more followers no longer damage the game's memory. The window of the followers' portraits has places for four
// of them, but it notes every follower there, each 0x194 bytes on: the fifth lands on the hero's last health (so the
// low-health alarm stays silent), the sixth past the window's end, in memory of something else, in every frame. A side
// quest hires six soldiers at once (also in the original game). The first four are noted, as they are the ones shown.
namespace FollowerPortraits
{
    void install();
}

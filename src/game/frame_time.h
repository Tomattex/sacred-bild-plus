#pragma once

// Game code that counts the time of each drawn frame in a way only right at the original's 60 frames a second:
// - the hero's look for the creatures about it (which wakes them and puts the hero in its fight stance) reached
//   (frame rate + 45) * 25 units in single player: 2625 at 60, 4725 at 144. It is held at 2625 above 60.
// - the survival counter (the survival bonus, a kill's drop bonus) added each frame's milliseconds without their
//   fraction: 4 % short at 60, 13 % at 144. The fraction is carried to the next frame.
// - the texts floating over the world (damage, gold, experience) faded by a whole step of alpha per frame at least, so
//   they went in 1.8 s at 144 instead of 4.25 s, and one at no alpha kept its slot until a frame slower than 1/60 s.
//   The fraction is carried, so they fade over the same 4.25 s at any frame rate.
// - footprints in sand and snow stayed for 500 frames: 8 s at 60, 2.5 s at 200. They count 60ths of a second now.
// - the ghosts of the Dwarf's war cry grew by a fixed step per frame, over twice as large at 200. They grow by time.
namespace FrameTime
{
    // Its own Detours transaction.
    void install();
}

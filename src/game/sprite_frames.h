#pragma once

// Animated objects (banners, signs, waterfalls, lava cracks, fires; drawn as a run of sprites) showed other objects'
// pictures for moments, a banner a corpse, lava cracks running the other way, a sign blinking out (also in the original
// game). Both object passes (ENG 0062E410, 0062FF60) take a frame of such an object as its first sprite plus
// (t mod loop) * frames / loop, with t the performance counter in milliseconds, which counts from the moment Windows
// started (a shutdown with Fast Startup doesn't start it again), cut to a signed 32-bit number: after 24.9 days of
// Windows running it is negative for the next 24.9 days, the remainder too, and the frames before the first one are
// the sprites of other objects. The milliseconds the passes get are kept within 0..2^31-1 now.
namespace SpriteFrames
{
    void install();
}

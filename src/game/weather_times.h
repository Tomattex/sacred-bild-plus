#pragma once

// The weather's rain, fog and snow come and go on timers (also in the original game):
// - The snow was taken for falling by the rain's flag, so in a sector of snow it began again at each end of its time
//   off and never stopped. It goes by its own flag now.
// - A time off or on was the entry's shortest plus its span divided by a byte of the game's rolls, nearly always the
//   shortest, and for a byte of 0 endless: that weather stayed for the rest of the run. It is the shortest plus the
//   byte's share of the span now (0 to 255: the shortest to the longest).
namespace WeatherTimes
{
    void install();
}

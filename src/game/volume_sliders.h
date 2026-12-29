#pragma once

// The options window's volume sliders (also in the original game): the mouse wheel, Page Up / Page Down and Home / End
// moved a slider and what OK saves, but the volume heard changed only while the left button was held on a slider, or
// at the next start; and Cancel or Esc kept a volume dragged there. Each change is heard at once now, and Cancel and Esc
// put back the volumes the window opened with. A held "-" or "+" moved one step each drawn frame, at 144 frames a second
// more than twice as fast as at 60; it moves at the pace of 60 frames now.
namespace VolumeSliders
{
    // Its own Detours transaction.
    void install();
    // For the movies, which don't go through the game's sound system: the louder of the effects and the speech, 0 to 1.
    float movieVolume();
}

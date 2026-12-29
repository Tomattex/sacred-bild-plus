#pragma once

// The light of the night, of dusk and dawn and in the dungeons:
//   - Dusk and dawn were plain gray steps between day and night: dusk is golden and dawn rosy now.
//   - The light of lamps and fires is warm. The game's strongest light was its bluest.
//   - Lamps and fires flicker a little, each in its own time.
//   - Characters' shadows are faint at night, as the scenery's are; they stayed as black as at noon.
//   - The scenery's shadows in a dungeon followed the hour of the world above.
namespace NightLight
{
    void install();
    // Before the world is drawn, and before its objects are (the game knows by then whether the view is in a dungeon).
    void frame();
    void objects();
}

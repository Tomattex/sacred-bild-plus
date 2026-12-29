#pragma once

// The light of the night, of dusk and dawn and in the dungeons:
//   - Dusk and dawn were plain gray steps between day and night: dusk is golden and dawn rosy now.
//   - The light of lamps and fires is warm. The game's strongest light was its bluest.
//   - Lamps and fires flicker a little, each in its own time.
//   - Characters' shadows are faint at night, as the scenery's are; they stayed as black as at noon.
//   - The scenery's shadows in a dungeon followed the hour of the world above.
//   - A lamp or fire beyond the screen's edge already shines into it. The game lights only those it draws, up to 200 pixels above the screen,
//     and most shine 300 or 450 far: walking, their light appeared at once.
namespace NightLight
{
    void install();
    // Before the world is drawn, and before its objects are (the game knows by then whether the view is in a dungeon).
    void frame();
    void objects();
    // How dark it is where the view is, 0 by day to 1.
    float darkness();
}

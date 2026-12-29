#pragma once

// Where the world's view stands:
//   - The hero is back in the middle once the backpack closes. The game left him 60 lines higher for the rest of the run.
//   - On a wide screen, whose backpack and hero's window leave the middle free ([UI] Anchor), the view stays as they open.
//   - At the rim of the world the view stops where its edge is, up and down too: there it took half its width for half its height,
//     and lost the hero.
namespace ViewPlace
{
    void install();
}

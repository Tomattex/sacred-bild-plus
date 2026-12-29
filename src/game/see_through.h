#pragma once

// Trees, models and wings:
//   - The first tree over the hero opens as far as the others. It left a veil: its point was given its strength a frame late.
//   - Zombies and other models whose texture has holes for a moving layer keep that layer at low detail, where one saw through them.
//   - The Seraphim's wings (and all streaks of light) move at any frame rate. Above 200 frames a second they stood still.
namespace SeeThrough
{
    void install();
}

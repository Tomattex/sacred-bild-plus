#pragma once

// AUTOTRACKENEMY (the game's options): while the hero runs to the enemy it was told to attack, the game moves the cursor
// against the scrolling view each frame, so it stays on the spot of the world it points at. It slid off that spot, also
// in the original game, by something in every frame: about 25 pixels in an attack at 30 frames a second, 100 and more
// at today's frame rates.
// - Zoomed out, the view only takes even positions and rounds up to them, but the cursor went the way to the position
//   asked for: too far down and to the right, also in the frames in which the view didn't move at all.
// - Zoomed in or out, a frame's way is no whole number of pixels, and the rest was dropped (zoomed out, for the height,
//   rounded up only).
// - A change of the zoom on the way moved the spot, but not the cursor.
// The cursor now goes the way the view goes and stays on its spot through the zoom, and the rest is kept for the next
// frame.
namespace CursorTracking
{
    void install();
}

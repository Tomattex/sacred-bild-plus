#pragma once

// The music:
//   - A quest of the main story done has a fanfare of its own, one of ten that lie in mp3\ and were never played.
//   - It really goes down while somebody speaks or a fanfare plays. The game started that but ended it after a frame, because it
//     took a falling volume for one that had arrived.
//   - The end of every fight has its jingle. One time in two the game rolled an empty list; the other half are the eight
//     that never played.
//   - [Game] SteadyMusic (off by default): no turns of three minutes of music and three of the land's own sounds, and music at
//     night too.
namespace Music
{
    void install();
}

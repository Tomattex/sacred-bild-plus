#pragma once

// The game no longer stops for good as a spoken line ends (also in the original game). The sound library tells the end of a line from its
// own thread, inside its own lock, and the game took its sound lock there to bring the music back; if another thread was starting a sound at
// that moment (a footstep: inside the game's lock, it waits for the library's), each waited for the other forever. The music comes back at
// the next frame now, from the thread that draws.
namespace VoiceEnd
{
    void install();
    void frame();
}

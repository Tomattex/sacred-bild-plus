#pragma once

// What the game changes in Windows while it runs: it turns off the screen saver, the display's rest, the shortcuts of the sticky, toggle and
// filter keys, and the wait before a program may come to the front. It set them back only as it quit, so a crash left them changed for
// good, and it wrote the last one back wrong (the address of the value).
//   - The changes stay out of the user's profile, and the values from before are kept in a file while the game runs: a crash sets them
//     back, or the next start does.
//   - A second game at the same time leaves them alone.
namespace WindowsSettings
{
    void install();
    // Sets them back as they were. The crash handler calls it; the game's own end comes here as well.
    void restore();
    // The display stays on for its usual time from now: a controller's input doesn't count for Windows. Once per frame at will.
    void keepAwake();
}

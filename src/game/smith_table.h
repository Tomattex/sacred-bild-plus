#pragma once

// The smith's window:
//   - What waits in a socket goes into that one. The original game filled the first free socket, whatever its kind.
//   - An empty socket's tooltip says of which kind it is and what that is worth with this smith.
//   - Shift and a click on an item of the backpack lay it on his table. The original game dropped it on the ground.
namespace SmithTable
{
    void install();
}

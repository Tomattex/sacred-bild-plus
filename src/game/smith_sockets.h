#pragma once

// Taking an item out of a socket in the blacksmith's window (also in the original game):
// - It destroys everything in the other sockets, and a smith's upgrade is lost itself, but the game says so nowhere. The
//   tooltip of the filled socket under the cursor has a red line about it now. What the click does stays as it is.
// - It also lost the items that only waited in the other sockets for the smith's work: the window forgot them and they
//   were nowhere, in no backpack and not on the ground. They go on waiting in their sockets now.
namespace SmithSockets
{
    void install();
}

#pragma once
#include <string>

// Saves that can be trusted:
//   - A save that the disk did not take is told, with Windows' reason. The game said nothing and took it for written.
//   - A damaged save is not loaded. Each one holds two sums of its bytes, which the game worked out while loading and never compared.
namespace SaveCheck
{
    void install();
    // The last save could not be written whole.
    bool failed();
    // The save's bytes are not those that were written. A file that isn't there or has no sums is not damaged.
    bool damaged(const std::string& path);
    // Tells that a save isn't loaded because of it.
    void tellDamaged();
    // Once per frame of the interface: what the saving thread has to tell.
    void frame();
}

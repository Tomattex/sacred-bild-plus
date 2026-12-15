#pragma once
#include <windows.h>

#include <string>

namespace Gear
{
    // A file gear.rc embeds in `module`, by its resource id; the gzipped ones (the Lua and RML texts) come inflated.
    // Empty when there is none.
    std::string embeddedResource(HMODULE module, int id);
}

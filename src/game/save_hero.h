#pragma once
#include <string>

struct IDirect3DDevice7;

// The hero of a save in 3D, with what he wears, his name and his level: the figure of the heroes' screen, in the saves' window. The game
// keeps what it needs for one in each save, the old ones too.
namespace SaveHero
{
    void install();
    // In the saves' window, beside its list: the hero of this file, nobody for an empty name.
    void draw(IDirect3DDevice7* device, const std::string& path);
    // The window closes: the figure's models are the running game's.
    void drop();
}

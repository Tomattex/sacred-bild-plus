#pragma once
#include <string>

struct IDirect3DDevice7;

// The picture of a save: the game keeps one of 128 x 96 points in 4096 colors. SacredBild writes one of 512 x 384 beside each new save
// (Save\GAMEnn.jpg) and the saves' window draws it over the game's.
namespace SavePicture
{
    // The game takes its picture: `desc` (a DDSURFACEDESC2) is the locked back buffer, the whole screen.
    void take(const void* desc);
    // The save is written: the picture taken last goes into this file.
    void write(const std::string& path);
    // In the interface's layout units; false if there is no such picture.
    bool draw(IDirect3DDevice7* device, const std::string& path, float left, float top, float right, float bottom);
}

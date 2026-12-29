#pragma once
#include <cstdint>
#include <string>
#include <vector>

struct IDirect3DDevice7;
namespace Sacred
{
    struct dxDriver7;
}

// Screenshots (Print Screen, Ctrl+B). The game saves the top-left 1024x768 of the back buffer as Capture\shotNNNN.tga
// and converts that to a JPEG, both with a 1024x768 layout; at other resolutions the pictures come out sheared.
// SacredBild saves the whole screen instead, as PNG or JPEG ([Screenshot] Format), encoded on a worker thread.
namespace Screenshot
{
    // Hooks the game's capture start; call inside a Patch transaction.
    void install();
    // Before each flip, with the finished frame in the back buffer: takes a requested screenshot.
    void beforeFlip(Sacred::dxDriver7* driver);
    // While the frame of a requested screenshot is drawn: its cursor is left out.
    bool hidesCursor();
    // Over the interface, in its scope: which file the last one is in, for some seconds.
    void draw(IDirect3DDevice7* device);
    // Writes a picture of 24 bits a point, blue first, as PNG or JPEG.
    bool write(const std::wstring& path, unsigned width, unsigned height, std::vector<uint8_t> bgr, bool jpeg);
}

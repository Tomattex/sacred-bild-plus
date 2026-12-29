#pragma once
#include "ddraw9/format.h"

#include <atomic>
#include <cstdint>
#include <memory>
#include <vector>

// A texture as 3D models are drawn with it. The game's have 16 colors a channel, which show as bands on skin and cloth, and one
// size only, of which a character far away shows every fourth or eighth texel. This one has 32 bits a pixel, neighbors that are one
// step of a channel apart evened out (more is a drawn edge and stays), and smaller sizes. It takes some milliseconds, so a thread
// makes it while the model shows the game's.
namespace DDraw9
{
    class ModelTexture
    {
    public:
        struct Level
        {
            uint32_t width = 0, height = 0;
            std::vector<uint32_t> pixels;       // ARGB
        };
        struct Job
        {
            std::vector<uint8_t> source;        // tightly packed
            uint32_t width = 0, height = 0;
            DDPIXELFORMAT format = {};
            std::vector<Level> levels;
            std::atomic<bool> done{false};
        };

        // Of a size and format it can be made from.
        static bool suits(d9::D3DFORMAT format, uint32_t width, uint32_t height);
        static std::shared_ptr<Job> start(const uint8_t* bits, int pitch, uint32_t width, uint32_t height, d9::D3DFORMAT format);
        // The finished one on the graphics card, null if that fails.
        static d9::IDirect3DTexture9* upload(d9::IDirect3DDevice9Ex* device, const Job& job);

        static void make(Job& job);
    };
}

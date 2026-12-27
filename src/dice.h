#pragma once
#include <windows.h>

#include <random>

// Chance for the small things (which of a hero's lines is spoken). The CRT's rand() in this DLL would roll the same numbers in
// every game: nothing seeds it, and the game's own is another one.
namespace Dice
{
    // 0 to sides - 1.
    inline int roll(int sides)
    {
        static std::minstd_rand s_engine = [] {
            LARGE_INTEGER now;
            QueryPerformanceCounter(&now);
            return std::minstd_rand(static_cast<unsigned>(now.QuadPart ^ GetTickCount64()) | 1u);
        }();
        return static_cast<int>(s_engine() % static_cast<unsigned>(sides));
    }
}

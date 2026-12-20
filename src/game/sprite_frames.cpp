#include "game/sprite_frames.h"
#include "log.h"
#include "patch.h"
#include "sig.h"

#include <cstdint>

namespace
{
    // In each pass: `call __alldiv` (counter * 1000 / frequency, the game timer's +0x10 and +0x20), then
    // `mov ecx, [loop]; cdq; idiv ecx; mov eax, edx; imul eax, [frames]; cdq; idiv ecx`: the low dword of the
    // milliseconds, its signed remainder, the frame; the sprite drawn is the type's first (+0x10) plus that frame.
    uintptr_t g_passA = 0, g_passB = 0, g_divA = 0, g_divB = 0;
    constexpr const char* kPassA = "E8 ?? ?? ?? ?? 8B 4C 24 10 99 F7 F9 8B C2 0F AF 44 24 48 99 F7 F9";
    constexpr const char* kPassB = "E8 ?? ?? ?? ?? 8B 4C 24 14 99 F7 F9 8B C2 0F AF 44 24 44 99 F7 F9";
    const Sig::Entry kSigs[] = {
        {"spriteFramesCallA", kPassA, 0, Sig::Take::Match, &g_passA},   // ENG 0062E6D2
        {"spriteFramesDivA", kPassA, 1, Sig::Take::Rel32, &g_divA},     // __alldiv, ENG 0084A220
        {"spriteFramesCallB", kPassB, 0, Sig::Take::Match, &g_passB},   // ENG 006302F8
        {"spriteFramesDivB", kPassB, 1, Sig::Take::Rel32, &g_divB},
    };

    // __alldiv's place (stdcall: the dividend, the divisor; the quotient in edx:eax): the milliseconds within
    // 0..2^31-1, so their low dword is never negative. The frames jump once each 24.9 days of Windows running.
    int64_t __stdcall milliseconds(int64_t scaled, int64_t frequency)
    {
        return frequency > 0 ? (scaled / frequency) & 0x7FFFFFFF : 0;
    }
}

void SpriteFrames::install()
{
    if (Sig::resolve(kSigs) != 0 || g_divA != g_divB)
    {
        LOG("Sprite frames: the object passes' frame times were not found, left as they are");
        return;
    }
    const bool a = Patch::redirectCall(g_passA, reinterpret_cast<const void*>(&milliseconds));
    const bool b = Patch::redirectCall(g_passB, reinterpret_cast<const void*>(&milliseconds));
    LOG("Sprite frames: animated objects' frames stay their own after 24.9 days of Windows running ({} of 2 passes)",
        int(a) + int(b));
}

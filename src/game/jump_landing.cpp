#include "game/jump_landing.h"

#include "log.h"
#include "patch.h"
#include "sig.h"

#include <cmath>
#include <cstdint>

namespace
{
    // In the three jumps' executors, the distance d in ecx: `cmp ecx, 1F4h; jle divide; mov [esp+14h], 1; jmp`, divide:
    // 5 - d / 99, which is 0 from 495 on. The compare's operand becomes 494. The code is the same in all three up to
    // the stack slot the rate goes into.
#define JUMP_RATE "81 F9 F4 01 00 00 7E 0A C7 44 24 14 01 00 00 00 EB 1E B8 03 B5 7E A5 F7 E9 03 D1 B9 05 00 00 00 " \
    "C1 FA 06 8B C2 C1 E8 1F 03 D0 2B CA 89 4C 24 14 DB 44 24 14 8B CE D9 5C 24 "
    constexpr uint32_t kLongest = 0x1F4, kLongestDivided = 494;
    uintptr_t g_distances[3] = {};

    const Sig::Entry kSigs[] = {
        {"jumpRate (ENG 005025CB)", JUMP_RATE "3C", 2, Sig::Take::Match, &g_distances[0]},
        {"jumpRate (ENG 00505C5B)", JUMP_RATE "1C", 2, Sig::Take::Match, &g_distances[1]},
        {"jumpRate (ENG 0050C168)", JUMP_RATE "34", 2, Sig::Take::Match, &g_distances[2]},
    };
#undef JUMP_RATE

    // A flight (ENG 0044DED0) sets the flag; its step (ENG 0044DFE0) clears it at the end. A jump has -1000 at +0xC0 and
    // its time in seconds at +0xC8, about one, endless at the rate 0; other flights (thrown creatures, drops) keep other
    // things there. The clip after the jump's waits at +0x214, for good where the jump's never ends, and as long as the
    // stance waits there the idle action (ENG 0054532B) does not start it.
    constexpr uintptr_t kFlags = 0x14, kKind = 0xC0, kFlightTime = 0xC8, kNextClip = 0x214;
    constexpr uint32_t kFlying = 0x100000;
    constexpr float kJump = -1000.0f;
    constexpr float kLongestFlight = 60.0f;

    template <class T>
    T& field(void* object, uintptr_t offset)
    {
        return *reinterpret_cast<T*>(static_cast<uint8_t*>(object) + offset);
    }
}

void JumpLanding::install()
{
    int patched = 0;
    Sig::resolve(kSigs);
    for (const uintptr_t distance : g_distances)
    {
        patched += distance && Patch::imm32(distance, kLongest, kLongestDivided) ? 1 : 0;
    }
    LOG("Jump landing: {} of 3 jumps land from every distance{}", patched,
        patched == 3 ? "" : ", the others can still leave the hero in the air");
}

void JumpLanding::creatureLoaded(void* creature)
{
    uint32_t& flags = field<uint32_t>(creature, kFlags);
    const float time = field<float>(creature, kFlightTime);
    if ((flags & kFlying) && field<float>(creature, kKind) == kJump && !(std::isfinite(time) && time < kLongestFlight))
    {
        // It stays where it stands: the flight's end is the old jump's.
        flags &= ~kFlying;
        field<uint32_t>(creature, kNextClip) = 0;
        LOG("Jump landing: a creature was saved in an endless jump, let go");
    }
}

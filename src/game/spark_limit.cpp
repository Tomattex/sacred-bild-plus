#include "game/spark_limit.h"

#include "dice.h"
#include "log.h"
#include "patch.h"
#include "sacred/address.h"
#include "sig.h"

#include <windows.h>

#include <algorithm>
#include <cstdint>
#include <cstring>

namespace
{
    // An effect gives off one of its sparks (ENG 00764760, thiscall (how they are, how many seconds passed, what they are, from where,
    // which)), by its own clock. It keeps them itself: +68h to +6Ch, 40h bytes each.
    Sacred::Thiscall<void(uint8_t* effect, void* a, uint32_t b, void* c, int32_t d, uint32_t e)> g_give{};
    decltype(g_give)::Ptr g_origGive = nullptr;
    const Sig::Entry kSigs[] = {
        {"effectGivesSpark", "81 EC 98 00 00 00 8B 84 24 A8 00 00 00 53 55 56 57 8B F9 8B 8C 24 BC 00 00 00 83 F8 FF C7 44 24 58 00 00 00 00", 0, Sig::Take::Match,
            &g_give},
    };
    uint32_t g_count = 0, g_inTheAir = 0;

    void __fastcall give(uint8_t* effect, void* edx, void* a, uint32_t b, void* c, int32_t d, uint32_t e)
    {
        constexpr uint32_t kMany = 2500;
        if (g_inTheAir > kMany)
        {
            constexpr size_t kSparks = 0x68, kSpark = 0x40, kFew = 20;
            uintptr_t sparks[2];
            std::memcpy(sparks, effect + kSparks, sizeof(sparks));
            // As many as keep about that number in the air, never less than a quarter.
            constexpr int kOf = 1000, kLeast = 250;
            const int share = std::max(kLeast, static_cast<int>(static_cast<uint64_t>(kOf) * kMany / g_inTheAir));
            if (sparks[1] - sparks[0] >= kFew * kSpark && Dice::roll(kOf) >= share)
            {
                return;
            }
        }
        g_origGive(effect, edx, a, b, c, d, e);
    }
}

void SparkLimit::drawn(uint32_t count)
{
    g_count += count;
}

void SparkLimit::onFrame()
{
    // What the last frames had, not a single one's.
    g_inTheAir = (3 * g_inTheAir + g_count) / 4;
    g_count = 0;
}

void SparkLimit::install()
{
    const bool found = Sig::resolve(kSigs) == 0;
    Patch::begin();
    if (found)
    {
        Patch::hook(g_origGive, g_give, &give, "effect gives off a spark");
    }
    if (!Patch::commit() || !found)
    {
        LOG("Spark limit: off");
        return;
    }
    LOG("Spark limit: fewer new ones in big battles");
}

#include "game/map_fog.h"

#include "log.h"
#include "patch.h"
#include "sacred/address.h"
#include "sig.h"

#include <cstdint>
#include <cstring>

namespace
{
    // The map's drawing (ENG 006CCBD0). Its second pass lays the fog over each sector, a texture made from the sector's
    // explored tiles (32 x 32 bits, copied by ENG 00622B80), and skips the places without a sector (ENG 006CDF81).
    constexpr size_t kMaskSize = 0x80;
    Sacred::Thiscall<void(const void* sector, uint8_t* mask)> g_exploredMask{};
    uintptr_t g_skipMissing = 0;    // `jz` over a place without a sector
    uintptr_t g_maskCall = 0;
    // Without a sector at the map's point the 25 places start at the point's tile rounded to a multiple of 64 (a
    // sector's side), towards zero: `and ecx, 8000003Fh` and the sign's correction after it, then edx for the other
    // axis. Without the sign bit the remainder is never negative: both round down, for tiles below 0 as well.
    uintptr_t g_roundRow = 0, g_roundColumn = 0;
    constexpr uint32_t kSignedRemainder = 0x8000003F, kRemainder = 0x3F;

    constexpr const char* kRounding =
        "8B C8 81 E1 3F 00 00 80 79 05 49 83 C9 C0 41 2B C1 50 8B 44 24 68 8B D0 81 E2 3F 00 00 80 79";
    // `mov [esp+1A4h], 3F800000h; call exploredMask; mov eax, [esp+734h]`
    constexpr const char* kMaskCall = "C7 84 24 A4 01 00 00 00 00 80 3F E8 ?? ?? ?? ?? 8B 84 24 34 07 00 00";
    const Sig::Entry kSigs[] = {
        // `mov eax, [esp+28h]; mov eax, [eax]; test eax, eax; mov [esp+0FCh], eax; jz`
        {"mapFogSkipMissing", "8B 44 24 28 8B 00 85 C0 89 84 24 FC 00 00 00 0F 84", 15, Sig::Take::Match,
            &g_skipMissing},
        {"mapFogMaskCall", kMaskCall, 11, Sig::Take::Match, &g_maskCall},
        {"sectorExploredMask", kMaskCall, 12, Sig::Take::Rel32, &g_exploredMask},
        {"mapOriginRow", kRounding, 4, Sig::Take::Match, &g_roundRow},
        {"mapOriginColumn", kRounding, 26, Sig::Take::Match, &g_roundColumn},
    };

    // A place without a sector is one nobody has explored.
    void __fastcall exploredMask(const void* sector, void*, uint8_t* mask)
    {
        if (sector)
        {
            g_exploredMask(sector, mask);
        }
        else
        {
            std::memset(mask, 0, kMaskSize);
        }
    }
}

void MapFog::install()
{
    if (Sig::resolve(kSigs) != 0)
    {
        LOG("Map fog: the map's drawing is not there, places without a sector stay without fog");
        return;
    }
    // The call first: once the skip is gone it gets places without a sector.
    const bool fog = Patch::verify(g_skipMissing, {0x0F, 0x84}) &&
                     Patch::redirectCall(g_maskCall, reinterpret_cast<const void*>(&exploredMask)) &&
                     Patch::write(g_skipMissing, "\x90\x90\x90\x90\x90\x90", 6);
    const bool origin = Patch::imm32(g_roundRow, kSignedRemainder, kRemainder) &&
                        Patch::imm32(g_roundColumn, kSignedRemainder, kRemainder);
    LOG("Map fog: places without a sector {}, the map beyond the world's corner {}", fog ? "are unexplored" : "unchanged",
        origin ? "in its place" : "unchanged");
}

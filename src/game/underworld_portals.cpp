#include "game/underworld_portals.h"

#include "log.h"
#include "patch.h"
#include "sig.h"

#include <cstdint>
#include <cstring>

namespace
{
    // The map's loop over the portals (ENG 006C8F5A..006C9244): a switch gives each number's cell, 0 to 20, and the
    // empty cell from 21 on. Number 13 has a cell that is no portal's: it takes the empty one.
    constexpr uint8_t kDrawn = 13, kPortals = 21;
    constexpr size_t kNoPortal = 13;
    uintptr_t g_limit = 0, g_cells = 0;

    // The item types' table (0x80 bytes each, their flags first, in ebp): the loader's end sets the flag "no label" for
    // the portal 802. The same bytes set it for the gate, 1180, too.
    uintptr_t g_noLabel = 0;
    constexpr uint8_t kNoLabel[] = {
        0x5F,                                                           // pop edi
        0x81, 0x8D, 0x00, 0x91, 0x01, 0x00, 0x00, 0x00, 0x00, 0x04,     // or dword ptr [ebp+19100h], 4000000h
        0x80, 0x8D, 0x03, 0x4E, 0x02, 0x00, 0x04,                       // or byte ptr [ebp+24E03h], 4
        0x5E,                                                           // pop esi
    };

    const Sig::Entry kSigs[] = {
        {"mapPortalsLimit (ENG 006C923D)", "8B 44 24 20 40 83 F8 0D 89 44 24 20 0F 8C", 7, Sig::Take::Match, &g_limit},
        {"mapPortalCells (ENG 006C8F5E)", "25 FF FF 00 00 83 F8 1B 0F 87 ?? ?? ?? ?? FF 24 85 ?? ?? ?? ??", 17,
            Sig::Take::Abs32, &g_cells},
        // mov eax, [ebp+19100h]; pop edi; or eax, 4000000h; pop esi; mov [ebp+19100h], eax
        {"itemTypesNoLabel (ENG 00429926)", "8B 85 00 91 01 00 5F 0D 00 00 00 04 5E 89 85 00 91 01 00", 0, Sig::Take::Match,
            &g_noLabel},
    };
    static_assert(sizeof kNoLabel == 19);
}

void UnderworldPortals::install()
{
    Sig::resolve(kSigs);
    bool map = false;
    if (g_limit && g_cells && Patch::verify(g_limit, {kDrawn}))
    {
        const auto* cells = reinterpret_cast<const uint32_t*>(g_cells);
        const uint32_t none = cells[kPortals];
        map = Patch::imm32(g_cells + kNoPortal * sizeof(uint32_t), cells[kNoPortal], none) && Patch::value(g_limit, kPortals);
    }
    const bool label = g_noLabel && Patch::write(g_noLabel, kNoLabel, sizeof kNoLabel);
    LOG("Underworld portals: {} on the world map, the gate's empty label {}", map ? "shown" : "not there",
        label ? "off" : "on");
}

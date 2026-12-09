#include "game/inventory_cells.h"
#include "game/sacred_addr.h"
#include "sacred/render.h"
#include "log.h"
#include "patch.h"

namespace
{
    using namespace Sacred;

    constexpr uint32_t kAlphaTest = 0x4000;

    // Replaces the grid's renderFlags.set(Z, off) before its cells.
    uint32_t __fastcall cellPassFlags(RenderFlags* flags, void*, uint32_t flag, uint32_t on)
    {
        flags->set(kAlphaTest, false);
        return Addr::renderFlags_set(flags, flag, on);
    }
}

void InventoryCells::install()
{
    const uintptr_t site = Addr::inventoryCellFlagsCall;
    if (!site || !Addr::renderFlags_set || !Patch::verify(site, {0xE8}))
    {
        LOG("Inventory cells: call site not found, the alpha test stays as the game leaves it");
        return;
    }
    Patch::redirectCall(site, reinterpret_cast<const void*>(&cellPassFlags));
}

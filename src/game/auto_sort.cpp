#include "game/auto_sort.h"
#include "game/sacred_addr.h"
#include "log.h"
#include "patch.h"

#include <cstdint>
#include <cstring>

// ENG 006C62DB: `push 1388h; call [Sleep]` -> `jmp 006C63B6`, the handler's own exit (pop edi, esi; mov al, bl;
// pop ebp, ebx; ret 4) that its other early outs take: the event counts as handled, the sort and its timestamp are
// skipped.
void AutoSort::install()
{
    const uintptr_t at = Sacred::Addr::autoSortSleep;
    const uintptr_t exit = at + 0xDB;
    if (!at || !Patch::verify(at, {0x68, 0x88, 0x13, 0x00, 0x00, 0xFF, 0x15}) ||
        !Patch::verify(exit, {0x5F, 0x5E, 0x8A, 0xC3, 0x5D, 0x5B, 0xC2, 0x04, 0x00}))
    {
        LOG("Sort Items: code not as expected, network games keep the 5 s pause");
        return;
    }
    uint8_t jmp[5] = {0xE9};
    const int32_t rel = static_cast<int32_t>(exit - (at + 5));
    std::memcpy(jmp + 1, &rel, sizeof(rel));
    Patch::write(at, jmp, sizeof(jmp));
}

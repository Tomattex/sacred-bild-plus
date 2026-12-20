#include "game/collect_button.h"

#include "log.h"
#include "patch.h"
#include "sig.h"

#include <cstdint>
#include <cstring>

namespace
{
    // The creature's receive (ENG 0052E590) takes the Collect button's event 0x113 at ENG 00530C9F: nothing in a network
    // game, nor while the AI's state (di, +0xFC) is 10, 4, 8, 11 or 6 or the action (+0x150) is 7, each a jump to the
    // receive's end (00536C4F); else it posts the interface's message 0x12 of the flag 0x10 to UI_TB_COLLECT through
    // the kernel 150 ms on (00530CEC .. 00530D4A: the button's flag cleared, its image let up), then takes the state 12
    // with no target (00530D4F: +0xFC 12 from si, +0xFE and +0x104 0 from edi) and jumps to the end.
    // The refusals but the network game's go to the post now, and the state is taken only where nothing was refused.
    constexpr const char* kCollect =
        "A0 ?? ?? ?? ?? 84 C0 0F 85 ?? ?? ?? ?? 66 83 FF 0A 0F 84 ?? ?? ?? ?? 66 83 BD 50 01 00 00 07 0F 84 ?? ?? ?? ?? "
        "66 83 FF 04 0F 84 ?? ?? ?? ?? 66 83 FF 08 0F 84 ?? ?? ?? ?? 66 83 FF 0B 0F 84 ?? ?? ?? ?? 66 83 FF 06 0F 84 "
        "?? ?? ?? ?? 33 FF 8D 8C 24 ?? ?? ?? ?? 57 57 57 57 57 6A 10 68 ?? ?? ?? ?? 68 ?? ?? ?? ?? 6A 12 E8 ?? ?? ?? ?? "
        "68 96 00 00 00 6A 01 50 C7 84 24 ?? ?? ?? ?? ?? 00 00 00 E8 ?? ?? ?? ?? 8B C8 E8 ?? ?? ?? ?? C7 84 24 ?? ?? ?? "
        "?? ?? ?? ?? ?? BE ?? 00 00 00 8D 8C 24 ?? ?? ?? ?? 89 B4 24 ?? ?? ?? ?? E8 ?? ?? ?? ?? 66 89 B5 FC 00 00 00 66 "
        "89 BD FE 00 00 00 89 BD 04 01 00 00 E9";
    constexpr uint16_t kRefusals[] = {0x11, 0x1F, 0x29, 0x33, 0x3D, 0x47};  // the `je` (0F 84 rel32) of each state
    constexpr uint16_t kPostOffset = 0x4D;      // xor edi, edi: the post
    constexpr uint16_t kStateOffset = 0xB0;     // the state's three stores (20 bytes), then `jmp end`
    constexpr uint16_t kExitOffset = 0xC5;      // that jump's rel32

    uintptr_t g_block = 0, g_exit = 0, g_post = 0;
    bool g_refused = false;     // the game's thread, from a refusal to the stores after the post

    const Sig::Entry kSigs[] = {
        {"collectEvent", kCollect, 0, Sig::Take::Match, &g_block},
        {"collectEventEnd", kCollect, kExitOffset, Sig::Take::Rel32, &g_exit},
    };

    // A refused order: let the button up as a taken one does.
    __declspec(naked) void refused()
    {
        __asm
        {
            mov byte ptr [g_refused], 1
            jmp dword ptr [g_post]
        }
    }

    // In place of the stores after the post: the state 12 only for an order taken.
    __declspec(naked) void afterPost()
    {
        __asm
        {
            cmp byte ptr [g_refused], 0
            jne skip
            mov word ptr [ebp + 0xFC], si
            mov word ptr [ebp + 0xFE], di
            mov dword ptr [ebp + 0x104], edi
            jmp dword ptr [g_exit]
        skip:
            mov byte ptr [g_refused], 0
            jmp dword ptr [g_exit]
        }
    }

    // A jump's rel32 from the instruction ending at `end` to `to`.
    int32_t rel(uintptr_t end, const void* to)
    {
        return static_cast<int32_t>(reinterpret_cast<uintptr_t>(to) - end);
    }
}

void CollectButton::install()
{
    if (Sig::resolve(kSigs) != 0)
    {
        LOG("Collect button: its order's code is not there, a refused click leaves the button down");
        return;
    }
    g_post = g_block + kPostOffset;
    const uintptr_t stores = g_block + kStateOffset;
    bool ok = Patch::verify(stores, {0x66, 0x89, 0xB5, 0xFC, 0x00, 0x00, 0x00});
    for (uint16_t offset : kRefusals)
    {
        ok = ok && Patch::verify(g_block + offset, {0x0F, 0x84});
    }
    if (ok)
    {
        uint8_t jump[5] = {0xE9};
        const int32_t to = rel(stores + 5, reinterpret_cast<const void*>(&afterPost));
        std::memcpy(jump + 1, &to, sizeof(to));
        ok = Patch::write(stores, jump, sizeof(jump));
        for (uint16_t offset : kRefusals)
        {
            const uintptr_t site = g_block + offset;
            ok = ok && Patch::value<int32_t>(site + 2, rel(site + 6, reinterpret_cast<const void*>(&refused)));
        }
    }
    LOG("Collect button: {}", ok ? "comes up after a refused click" : "not patched (unexpected code)");
}

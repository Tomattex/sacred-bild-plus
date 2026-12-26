#include "game/follower_portraits.h"

#include "log.h"
#include "patch.h"
#include "sig.h"

#include <cstdint>
#include <cstring>

namespace
{
    // The window's render (ENG 006D70F0) walks the hero's followers with the next portrait's place at [esp+14h] and the
    // window at [esp+10h]: `mov ecx, [esp+14h]; mov [ecx], eax; add ecx, 194h; mov [esp+14h], ecx`, then on to the next
    // one (ENG 006D72CC .. 006D72DC). It draws window + 2E8h + i * 194h for i below 4 afterwards.
    constexpr uint32_t kNoteSize = 16;
    uintptr_t g_note = 0;
    uintptr_t g_next = 0;

    const Sig::Entry kSigs[] = {
        {"followerPortraitNote", "8B 4C 24 14 89 01 81 C1 94 01 00 00 89 4C 24 14 8B 7C 24 10 43 83 C5 09", 0,
            Sig::Take::Match, &g_note},
    };

    __declspec(naked) void note()
    {
        __asm
        {
            mov ecx, [esp + 0x14]
            mov edx, [esp + 0x10]
            add edx, 0x2E8 + 4 * 0x194
            cmp ecx, edx
            jae full
            mov [ecx], eax
            add ecx, 0x194
            mov [esp + 0x14], ecx
        full:
            jmp dword ptr [g_next]
        }
    }
}

void FollowerPortraits::install()
{
    if (Sig::resolve(kSigs) != 0)
    {
        LOG("Follower portraits: the window's code is not there, a fifth follower still writes past the portraits");
        return;
    }
    g_next = g_note + kNoteSize;
    uint8_t jump[kNoteSize] = {0xE9};
    const int32_t rel = static_cast<int32_t>(reinterpret_cast<uintptr_t>(&note) - (g_note + 5));
    std::memcpy(jump + 1, &rel, sizeof(rel));
    std::memset(jump + 5, 0x90, sizeof(jump) - 5);
    if (Patch::write(g_note, jump, sizeof(jump)))
    {
        LOG("Follower portraits: only the four shown are noted in the window");
    }
}

#include "game/tree_fade.h"

#include "log.h"
#include "patch.h"
#include "sig.h"

#include <cstdint>

namespace
{
    // The end of a point's loop over the corners (edi: the vertex, its color at +0xC, opaque at first), the alpha in eax:
    // `mov ecx, [edi+0Ch]; mov edx, [esp+X]; shl eax, 18h; and ecx, 0FFFFFFh; or eax, ecx; mov ecx, [esp+30h];
    // mov [edi+0Ch], eax`, the same code in the two sprite renderers but for X.
    uintptr_t g_sites[2] = {};
    const Sig::Entry kSigs[] = {
        {"cornerAlpha (ENG 0062EB68)", "8B 4F 0C 8B 54 24 24 C1 E0 18 81 E1 FF FF FF 00 0B C1 8B 4C 24 30 89 47 0C", 0,
            Sig::Take::Match, &g_sites[0]},
        {"cornerAlpha (ENG 0063079E)", "8B 4F 0C 8B 54 24 40 C1 E0 18 81 E1 FF FF FF 00 0B C1 8B 4C 24 30 89 47 0C", 0,
            Sig::Take::Match, &g_sites[1]},
    };
    constexpr uint8_t kSlots[2] = {0x24, 0x40};
}

void TreeFade::install()
{
    int patched = 0;
    Sig::resolve(kSigs);
    for (int i = 0; i < 2; ++i)
    {
        const uint8_t code[] = {
            0x8B, 0x4F, 0x0C,               // mov ecx, [edi+0Ch]
            0xC1, 0xE9, 0x18,               // shr ecx, 18h
            0x3B, 0xC1,                     // cmp eax, ecx
            0x73, 0x03,                     // jae keep
            0x88, 0x47, 0x0F,               // mov [edi+0Fh], al
            0x8B, 0x54, 0x24, kSlots[i],    // keep: mov edx, [esp+X]
            0x8B, 0x4C, 0x24, 0x30,         // mov ecx, [esp+30h]
            0x90, 0x90, 0x90, 0x90,
        };
        static_assert(sizeof code == 25);
        patched += g_sites[i] && Patch::write(g_sites[i], code, sizeof code) ? 1 : 0;
    }
    LOG("Tree fade: {} of 2 renderers keep the most see-through value", patched);
}

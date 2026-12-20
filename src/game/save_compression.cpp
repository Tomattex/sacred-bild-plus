#include "game/save_compression.h"

#include "log.h"
#include "patch.h"
#include "sig.h"

#include <cstdint>

namespace
{
    // `mov eax, [esi+10h]; mov ecx, [ebx+4]; push 9; add ecx, eax; push edi; lea edx, [esp+3Ch]; push ecx; push edx;
    // push ebp; call compress2` (ENG 00664CD0: dest, destLen, source, sourceLen, level).
    uintptr_t g_level = 0;
    const Sig::Entry kSigs[] = {
        {"saveCompressLevel", "8B 46 10 8B 4B 04 6A 09 03 C8 57 8D 54 24 3C 51 52 55 E8", 6, Sig::Take::Match,
            &g_level},  // ENG 006075C3
    };
    constexpr uint8_t kLevel = 6;
}

void SaveCompression::install()
{
    Sig::resolve(kSigs);
    if (g_level && Patch::verify(g_level, {0x6A, 0x09}) && Patch::value<uint8_t>(g_level + 1, kLevel))
    {
        LOG("Save compression: savegames and hero files at zlib level {} instead of 9", kLevel);
    }
    else
    {
        LOG("Save compression: the code is not there, saves stay at zlib level 9");
    }
}

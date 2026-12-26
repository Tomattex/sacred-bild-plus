#include "game/smith_price.h"

#include "log.h"
#include "patch.h"
#include "sig.h"

#include <cstdint>

namespace
{
    // The skill's two tooltips print 100 / (skill + 79) by "%5.2f%%": `fdivr [the game's 100.0]; fstp qword ptr [esp]`.
    // The price takes the same number as a factor.
    constexpr float kFactor = 100.0f;
    const float g_percent = 100.0f * kFactor;
    uintptr_t g_operands[2] = {};
    const Sig::Entry kSigs[] = {
        {"forgeLoreCost (ENG 005688BB)", "8B 08 83 EC 08 89 4C 24 38 D8 3D ?? ?? ?? ?? DD 1C 24", 11, Sig::Take::Match,
            &g_operands[0]},
        {"forgeLoreCost (ENG 006B8171)", "8B 38 83 EC 08 D8 3D ?? ?? ?? ?? DD 1C 24", 7, Sig::Take::Match, &g_operands[1]},
    };
}

void SmithPrice::install()
{
    int patched = 0;
    Sig::resolve(kSigs);
    for (const uintptr_t operand : g_operands)
    {
        const uint32_t constant = operand ? *reinterpret_cast<const uint32_t*>(operand) : 0;
        if (constant && *reinterpret_cast<const float*>(constant) == kFactor)
        {
            const auto percent = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(&g_percent));
            patched += Patch::imm32(operand, constant, percent) ? 1 : 0;
        }
    }
    LOG("Smith's price: {} of 2 tooltips of Forge Lore show it in percent", patched);
}

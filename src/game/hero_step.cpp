#include "game/hero_step.h"

#include "log.h"
#include "patch.h"
#include "sacred/address.h"
#include "sacred/object.h"
#include "sig.h"

#include <cstdint>
#include <cstring>
#include <vector>

namespace
{
    using namespace Sacred;

    // The creature's stats' step (ENG 00562730, thiscall (seconds)): its effects and what it gets back by itself.
    uintptr_t g_step = 0;
    const Sig::Entry kSigs[] = {
        {"creatureStep", "64 A1 00 00 00 00 6A FF 68 ?? ?? ?? ?? 50 D9 05 ?? ?? ?? ?? 64 89 25 00 00 00 00 81 EC 90 03 00 00 53 55 8B E9 33 DB "
                         "56 57 D8 9D 40 01 00 00", 0, Sig::Take::Match, &g_step},
    };

    std::vector<HeroStep::Listener>& listeners(bool first)
    {
        static std::vector<HeroStep::Listener> s_before, s_after;
        return first ? s_before : s_after;
    }

    uint32_t(__fastcall* g_origStep)(uint8_t* stats, void* edx, float seconds) = nullptr;

    uint32_t __fastcall step(uint8_t* stats, void* edx, float seconds)
    {
        constexpr uint32_t kHeroes = 16;        // ids up to this one are the players'
        cCreature* creature = nullptr;
        std::memcpy(&creature, stats + 4, sizeof(creature));
        cObjectManager* objects = cObjectManager::instance();
        if (!creature || creature->id > kHeroes || !objects || objects->hero() != creature)
        {
            return g_origStep(stats, edx, seconds);
        }
        for (const HeroStep::Listener listener : listeners(true))
        {
            listener(creature);
        }
        const uint32_t result = g_origStep(stats, edx, seconds);
        for (const HeroStep::Listener listener : listeners(false))
        {
            listener(creature);
        }
        return result;
    }
}

void HeroStep::before(Listener listener)
{
    listeners(true).push_back(listener);
}

void HeroStep::after(Listener listener)
{
    listeners(false).push_back(listener);
}

void HeroStep::install()
{
    if (Sig::resolve(kSigs) != 0)
    {
        LOG("Hero's step: not found, life won back shows no number and a walk ends where the game ends it");
        return;
    }
    Patch::begin();
    const bool hooked = Patch::hook(g_origStep, g_step, &step, "creature's step");
    if (Patch::commit() && hooked)
    {
        LOG("Hero's step: followed by {}", listeners(true).size() + listeners(false).size());
    }
}

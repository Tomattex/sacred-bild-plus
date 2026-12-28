#include "game/attributes.h"

#include "game/hero_step.h"
#include "game/script_state.h"
#include "log.h"
#include "sacred/address.h"
#include "sacred/object.h"
#include "sig.h"

#include <windows.h>

#include <atomic>
#include <cstdint>
#include <cstring>
#include <mutex>

namespace
{
    using namespace Sacred;

    // The raise of an attribute (ENG 00580E90): `push -1; push 7; mov ecx, esi; call add; xor ebx, ebx; push 1; push ebx; mov ecx, esi;
    // call make`: the adder to the points spent (thiscall on the stats (which, how many), 7 the points that wait) and the making of the
    // values (005796A0, thiscall on the stats (0, 1)).
    Thiscall<uint32_t(uint8_t* stats, uint32_t which, int count)> g_add{};
    Thiscall<uint32_t(uint8_t* stats, uint32_t a, uint32_t b)> g_make{};
    Thiscall<float(const void* stats)> g_attack{}, g_defense{};
    constexpr const char* kRaise = "6A FF 6A 07 8B CE E8 ?? ?? ?? ?? 33 DB 6A 01 53 8B CE E8";
    const Sig::Entry kSigs[] = {
        {"attributeAdd", kRaise, 7, Sig::Take::Rel32, &g_add},
        {"heroValuesMake", kRaise, 19, Sig::Take::Rel32, &g_make},
        {"attributesAttack", "D9 81 E6 00 00 00 8B 41 04 D8 49 5A 83 78 0C 10 76", 0, Sig::Take::Match, &g_attack},
        {"attributesDefense", "D9 81 EA 00 00 00 8B 41 04 D8 49 5E 83 78 0C 10 76", 0, Sig::Take::Match, &g_defense},
    };
    bool g_on = false;

    // The stats (the creature's +3A8h).
    constexpr size_t kStats = 0x3A8, kResistances = 0x66, kResistanceFactors = 0xD6, kDamage = 0x96, kDamageMore = 0xA6, kSpells = 0xEE, kArts = 0xF2,
        kMostHealth = 0x12C, kHealth = 0x130, kLife = 0x138, kLifeRest = 0x13C;

    template <class T>
    T at(const uint8_t* base, size_t offset)
    {
        T value;
        std::memcpy(&value, base + offset, sizeof(value));
        return value;
    }

    Attributes::Values take(const uint8_t* stats)
    {
        Attributes::Values v{};
        v.attack = g_attack(stats);
        v.defense = g_defense(stats);
        v.health = at<int>(stats, kMostHealth);
        for (size_t i = 0; i < 4; ++i)
        {
            v.damage[i] = at<float>(stats, kDamage + 4 * i) + at<float>(stats, kDamageMore + 4 * i);
            v.resistance[i] = at<float>(stats, kResistances + 4 * i) * at<float>(stats, kResistanceFactors + 4 * i);
        }
        v.arts = at<float>(stats, kArts);
        v.spells = at<float>(stats, kSpells);
        v.life = at<int>(stats, kLife);
        return v;
    }

    constexpr ULONGLONG kFresh = 1000;
    std::mutex g_mutex;
    Attributes::Answer g_answers[Attributes::kCount];
    ULONGLONG g_made[Attributes::kCount] = {};
    std::atomic<int> g_asked{-1};

    void afterStep(cCreature* hero)
    {
        const int which = g_asked.exchange(-1);
        if (which < 0 || which >= Attributes::kCount || ScriptState::networkGame())
        {
            return;
        }
        auto* stats = reinterpret_cast<uint8_t*>(hero) + kStats;
        const int health = at<int>(stats, kHealth), rest = at<int>(stats, kLifeRest);
        Attributes::Answer answer{true, take(stats), {}};
        g_add(stats, static_cast<uint32_t>(which), 1);
        g_make(stats, 0, 1);
        answer.then = take(stats);
        g_add(stats, static_cast<uint32_t>(which), -1);
        g_make(stats, 0, 1);
        std::memcpy(stats + kHealth, &health, sizeof(health));
        std::memcpy(stats + kLifeRest, &rest, sizeof(rest));
        std::lock_guard lock(g_mutex);
        g_answers[which] = answer;
        g_made[which] = GetTickCount64();
    }
}

Attributes::Answer Attributes::ask(int attribute)
{
    if (!g_on || attribute < 0 || attribute >= kCount)
    {
        return {};
    }
    std::lock_guard lock(g_mutex);
    if (GetTickCount64() - g_made[attribute] > kFresh)
    {
        g_asked = attribute;
    }
    return g_answers[attribute];
}

void Attributes::install()
{
    g_on = Sig::resolve(kSigs) == 0;
    if (!g_on)
    {
        LOG("Attributes: the hero's values are not made as expected, no numbers for one more point");
        return;
    }
    HeroStep::after(&afterStep);
}

#include "game/fight_notices.h"

#include "game/hero_step.h"
#include "game/language.h"
#include "game/notices.h"
#include "game/own_text.h"
#include "game/towns.h"
#include "log.h"
#include "patch.h"
#include "sacred/address.h"
#include "sacred/object.h"
#include "sacred/text.h"
#include "sig.h"

#include <windows.h>

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <cwchar>
#include <iterator>
#include <string>
#include <vector>

namespace
{
    using namespace Sacred;

    // The dying state of a creature with a master (ENG 0053FB8F, thiscall on the master: the creature, 1): off the master's list.
    uintptr_t g_dismissCall = 0;
    Thiscall<uint32_t(cCreature* master, cCreature* creature, uint32_t how)> g_dismiss{};
    // A kill's experience for the mount of who made it (ENG 00531A37, thiscall on the stats), and for a hero's own.
    uintptr_t g_experienceCall = 0;
    Thiscall<uint32_t(uint8_t* stats, uint32_t experience)> g_experience{};
    // The rise of a dead hero (ENG 0053E537, thiscall on the stats): the part of his gold it takes, below 0. He is already back
    // in the place where he wakes.
    uintptr_t g_goldCall = 0;
    Thiscall<uint32_t(uint8_t* stats, int32_t gold)> g_gold{};
    // The text that names an object: its own, else its type's (ENG 0044A1C0, thiscall).
    Thiscall<uint32_t(const cCreature* creature)> g_nameOf{};

    constexpr const char* kDismiss = "83 C4 14 3B C3 74 0A 6A 01 56 8B C8 E8 ?? ?? ?? ?? 8B 86 51 02 00 00 8A 15";
    constexpr const char* kExperience = "83 C4 14 85 C0 74 0F 8B 4B 20 51 8D 88 A8 03 00 00 E8 ?? ?? ?? ?? A0";
    constexpr const char* kGold = "F7 D8 3B C3 74 0C 50 8D 8E A8 03 00 00 E8 ?? ?? ?? ?? 8D BE A8 03 00 00 53";
    const Sig::Entry kSigs[] = {
        {"followerDeadCall", kDismiss, 12, Sig::Take::Match, &g_dismissCall},
        {"followerDismiss", kDismiss, 13, Sig::Take::Rel32, &g_dismiss},
        {"mountExperienceCall", kExperience, 17, Sig::Take::Match, &g_experienceCall},
        {"creatureExperience", kExperience, 18, Sig::Take::Rel32, &g_experience},
        {"riseGoldCall", kGold, 13, Sig::Take::Match, &g_goldCall},
        {"creatureGold", kGold, 14, Sig::Take::Rel32, &g_gold},
        {"objectNameText", "56 8B F1 8B 46 3C 85 C0 75 24 8B 46 10 8B 0D ?? ?? ?? ?? 50 E8 ?? ?? ?? ?? 85 C0 74 11 8B 4E 10 51 8B 0D ?? ?? ?? ?? E8 "
                           "?? ?? ?? ?? 5E C3 8B 46 3C 5E C3", 0, Sig::Take::Match, &g_nameOf},
    };

    constexpr size_t kId = 0x0C, kLinked = 0x1EC;       // of a creature; kLinked: a horse's rider, a rider's horse
    constexpr double kUnitsPerCell = 53.66563;

    template <class T>
    T at(const void* object, size_t offset)
    {
        T value;
        std::memcpy(&value, static_cast<const uint8_t*>(object) + offset, sizeof(value));
        return value;
    }

    cCreature* localHero()
    {
        cObjectManager* objects = cObjectManager::instance();
        return objects ? objects->hero() : nullptr;
    }

    template <class... Args>
    void show(OwnText::Id id, Args... args)
    {
        wchar_t line[192];
        std::swprintf(line, std::size(line), OwnText::get(id), args...);
        Notices::show(line);
    }

    void died(const std::wstring& name)
    {
        // A swarm that the hero called dies one after the other.
        static std::wstring s_last;
        static ULONGLONG s_when = 0;
        const ULONGLONG now = GetTickCount64();
        if (s_last != name || now - s_when > 10000)
        {
            show(OwnText::Id::companionDied, name.c_str());
        }
        s_last = name;
        s_when = now;
    }

    // Calls `take` with each of the hero's followers (nine bytes each: the id, and at +8 whether he hired them), until it answers true.
    template <class F>
    void eachFollower(const cCreature* hero, F&& take)
    {
        constexpr size_t kList = 0x39C, kFollower = 9, kHired = 8, kMost = 100;
        cObjectManager* objects = cObjectManager::instance();
        const auto begin = at<uintptr_t>(hero, kList), end = at<uintptr_t>(hero, kList + 4);
        for (size_t i = 0; objects && begin && begin + (i + 1) * kFollower <= end && i < kMost; ++i)
        {
            const void* follower = reinterpret_cast<const void*>(begin + i * kFollower);
            const cCreature* creature = objects->creature(at<uint32_t>(follower, 0));
            if (creature && take(creature, at<uint8_t>(follower, kHired) != 0))
            {
                return;
            }
        }
    }

    // An art that calls a creature again takes the last one away, which dies as in a fight. So a called one's death waits for a moment:
    // where another of its type has come just before or comes now, nobody was lost.
    constexpr ULONGLONG kReplaced = 3000;
    struct Called
    {
        uint32_t id, type;
        ULONGLONG since;
    };
    std::vector<Called> g_called;               // the living ones and since when they follow
    struct Death
    {
        uint32_t id, type;
        std::wstring name;
        ULONGLONG at;
    };
    std::vector<Death> g_deaths;

    void step(cCreature* hero)
    {
        const ULONGLONG now = GetTickCount64();
        std::vector<Called> living;
        eachFollower(hero, [&](const cCreature* creature, bool hired)
        {
            if (!hired && creature->health > 0)
            {
                const auto known = std::ranges::find(g_called, creature->id, &Called::id);
                living.push_back({creature->id, creature->type, known != g_called.end() ? known->since : now});
            }
            return false;
        });
        g_called = std::move(living);
        std::erase_if(g_deaths, [&](const Death& death)
        {
            if (std::ranges::any_of(g_called, [&](const Called& c) { return c.id != death.id && c.type == death.type && c.since + kReplaced > death.at; }))
            {
                return true;
            }
            if (now - death.at < kReplaced)
            {
                return false;
            }
            died(death.name);
            return true;
        });
    }

    uint32_t __fastcall dismiss(cCreature* master, void*, cCreature* creature, uint32_t how)
    {
        if (master && creature && master == localHero())
        {
            cTextResources* texts = cTextResources::instance();
            const wchar_t* const* name = texts ? texts->text(g_nameOf(creature)) : nullptr;
            bool hired = true;
            eachFollower(master, [&](const cCreature* one, bool was)
            {
                hired = one == creature ? was : hired;
                return one == creature;
            });
            if (name && *name && **name)
            {
                if (hired)
                {
                    died(*name);
                }
                else
                {
                    g_deaths.push_back({creature->id, creature->type, *name, GetTickCount64()});
                }
            }
        }
        return g_dismiss(master, creature, how);
    }

    uint32_t __fastcall experience(uint8_t* stats, void*, uint32_t amount)
    {
        const cCreature* creature = at<const cCreature*>(stats, 4);
        const cCreature* hero = localHero();
        const bool mount = creature && hero && creature != hero && at<uint32_t>(creature, kLinked) == at<uint32_t>(hero, kId);
        const uint16_t before = mount ? creature->level : 0;
        const uint32_t result = g_experience(stats, amount);
        if (mount && creature->level > before)
        {
            show(OwnText::Id::horseLevel, static_cast<int>(creature->level));
        }
        return result;
    }

    uint32_t __fastcall gold(uint8_t* stats, void*, int32_t amount)
    {
        const cCreature* creature = at<const cCreature*>(stats, 4);
        if (creature && amount < 0 && creature == localHero())
        {
            const Towns::Town* town = Towns::at(static_cast<int>(creature->x / kUnitsPerCell), static_cast<int>(creature->y / kUnitsPerCell));
            const std::wstring name = town ? Language::text(town->key) : std::wstring{};
            if (name.empty())
            {
                show(OwnText::Id::goldLost, static_cast<int>(-amount));
            }
            else
            {
                show(OwnText::Id::goldLostAt, static_cast<int>(-amount), name.c_str());
            }
        }
        return g_gold(stats, amount);
    }
}

void FightNotices::install()
{
    if (Sig::resolve(kSigs) != 0)
    {
        LOG("Fight notices: the game's code for them is not there, deaths and levels pass without a word");
        return;
    }
    HeroStep::after(&step);
    const bool dead = Patch::redirectCall(g_dismissCall, reinterpret_cast<const void*>(&dismiss));
    const bool horse = Patch::redirectCall(g_experienceCall, reinterpret_cast<const void*>(&experience));
    const bool lost = Patch::redirectCall(g_goldCall, reinterpret_cast<const void*>(&gold));
    LOG("Fight notices: a companion's death {}, the horse's level {}, the gold lost {}", dead ? "on" : "off", horse ? "on" : "off",
        lost ? "on" : "off");
}

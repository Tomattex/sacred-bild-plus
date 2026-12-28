#include "game/potions.h"

#include "game/ui_state.h"
#include "log.h"
#include "patch.h"
#include "sacred/address.h"
#include "sacred/object.h"
#include "sig.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace
{
    using namespace Sacred;
    using Kind = Potions::Kind;

    template <class T>
    T at(const void* base, size_t offset)
    {
        T value;
        std::memcpy(&value, static_cast<const uint8_t*>(base) + offset, sizeof(value));
        return value;
    }

    // The engine's use of a potion by key (ENG 00612FA0, thiscall (the taskbar's button from 1 on or 6 for Space, whether it goes to a
    // companion)) asks the backpack for the item (005DA8C0, thiscall (kind, by the wound) -> its id) and has the hero drink it.
    using UseFn = uint32_t(__fastcall*)(void* engine, void* edx, uint32_t button, uint32_t give);
    uintptr_t g_use = 0, g_chooseCall = 0;
    UseFn g_origUse = nullptr;
    Thiscall<uint32_t(void* container, uint32_t kind, uint32_t byWound)> g_choose{};
    // An item type's kind of potion, and how much of the life a healing one gives (ENG 005CA9E0).
    Global<void*> g_types{};
    Thiscall<uint32_t(void* types, uint32_t type)> g_kind{};
    Thiscall<uint32_t(const cObject* potion)> g_heals{};
    // Balance.bin: the seconds of the small Mentor's by difficulty, then the medium's and the large one's (five each), the share of
    // Undead Death, and its small, medium and large ones' seconds. The Mentor's share stands before.
    Global<float> g_mentorSmall{}, g_undeadLarge{}, g_mentorShare{};
    Global<uint32_t> g_difficulty{};
    constexpr size_t kDifficulties = 5, kUndeadSmall = 16, kUndeadLarge = 26;

    constexpr const char* kUse = "8B 0D ?? ?? ?? ?? 83 EC 08 53 55 56 57 E8 ?? ?? ?? ?? 8B F8 85 FF 0F 84 ?? ?? ?? ?? 8B 47 0C";
    constexpr const char* kChoose = "6A 01 56 8B CD E8 ?? ?? ?? ?? 8B D8 85 DB 89 5C 24 10";
    constexpr const char* kKind = "8B 46 10 8B 0D ?? ?? ?? ?? 50 E8 ?? ?? ?? ?? 8B 4C 24 2C 3B C1";
    const Sig::Entry kSigs[] = {
        {"potionUse", kUse, 0, Sig::Take::Match, &g_use},
        {"potionChooseCall", kChoose, 5, Sig::Take::Match, &g_chooseCall},
        {"potionChoose", kChoose, 6, Sig::Take::Rel32, &g_choose},
        {"potionTypes", kKind, 5, Sig::Take::Abs32, &g_types},
        {"potionKindOf", kKind, 11, Sig::Take::Rel32, &g_kind},
        {"potionHeals", "8B 41 10 3D C2 13 00 00 7F 16 74 4E 2D 9F 0F 00 00 74 47 2D 21 04 00 00", 0, Sig::Take::Match, &g_heals},
        {"potionMentorSmall", "D9 04 85 ?? ?? ?? ?? E8 ?? ?? ?? ?? 89 AC 24 B0 02 00 00", 3, Sig::Take::Abs32, &g_mentorSmall},
        {"potionUndeadLarge", "00 00 0F 85 ?? ?? ?? ?? D9 04 85 ?? ?? ?? ?? E8 ?? ?? ?? ?? 89 6C 24 18 89 5C 24 1C", 11, Sig::Take::Abs32,
            &g_undeadLarge},
        {"potionMentorShare", "8B 5B 18 A1 ?? ?? ?? ?? 6A 00 89 5C 24 48", 4, Sig::Take::Abs32, &g_mentorShare},
        {"potionDifficulty", "8B 0D ?? ?? ?? ?? 33 C0 8D 51 FF 83 FA 03 77 21 FF 24 95", 2, Sig::Take::Abs32, &g_difficulty},
    };

    cObject* object(uint32_t id)
    {
        cObjectManager* objects = cObjectManager::instance();
        return objects && id ? objects->object(id) : nullptr;
    }

    // --- Which healing potion. ---

    constexpr size_t kColumns = 0x115C, kRows = 0x115E, kCells = 0x18, kCellSize = 0x0C;
    bool g_give = false;                // the use that runs is for a companion

    // The companion that the game gives it to (ENG 00613099): the one with the least share of its life, if any is hurt.
    const cCreature* mostHurt(const cCreature* hero)
    {
        constexpr size_t kFollowers = 0x39C, kFollower = 9, kMost = 100;
        const auto begin = at<uintptr_t>(hero, kFollowers), end = at<uintptr_t>(hero, kFollowers + 4);
        const size_t count = begin && end > begin ? std::min((end - begin) / kFollower, kMost) : 0;
        const cCreature* found = nullptr;
        float least = 0.99f;
        for (size_t i = 0; i < count; ++i)
        {
            cObject* follower = object(at<uint32_t>(reinterpret_cast<const void*>(begin), i * kFollower));
            const cCreature* creature = follower ? follower->asCreature() : nullptr;
            const float share = creature && creature->maxHealth > 0 ? static_cast<float>(creature->health) / creature->maxHealth : 1.0f;
            if (share < least)
            {
                least = share;
                found = creature;
            }
        }
        return found;
    }

    // Large before medium before small, for potions that heal as much: the difficulty makes them equal.
    int size(uint32_t type)
    {
        constexpr uint32_t kSmall = 0x1433, kMedium = 0x1419;
        return type == kSmall ? 0 : type == kMedium ? 1 : 2;
    }

    uint32_t __fastcall choose(void* container, void*, uint32_t kind, uint32_t byWound)
    {
        cObjectManager* objects = cObjectManager::instance();
        const cCreature* hero = objects ? objects->hero() : nullptr;
        if (kind != static_cast<uint32_t>(Kind::healing) || !hero)
        {
            return g_choose(container, kind, byWound);
        }
        const cCreature* who = g_give ? mostHurt(hero) : hero;
        if (!who || who->maxHealth <= 0)
        {
            return g_choose(container, kind, byWound);
        }
        const float need = 100.0f - 100.0f * static_cast<float>(who->health) / who->maxHealth;
        const uint32_t cells = static_cast<uint32_t>(at<uint16_t>(container, kColumns)) * at<uint16_t>(container, kRows);
        uint32_t best = 0, bestHeals = 0;
        int bestSize = 0;
        for (uint32_t i = 0; i < cells; ++i)
        {
            const uint32_t id = at<uint32_t>(container, kCells + i * kCellSize);
            const cObject* item = object(id);
            if (!item || Potions::kind(item) != Kind::healing)
            {
                continue;
            }
            const uint32_t heals = g_heals(item);
            const int itsSize = size(item->type);
            const bool enough = heals >= need, bestEnough = bestHeals >= need;
            const bool better = !best || (enough != bestEnough ? enough : heals != bestHeals ? (heals < bestHeals) == enough : itsSize < bestSize);
            if (better)
            {
                best = id;
                bestHeals = heals;
                bestSize = itsSize;
            }
        }
        return best;
    }

    uint32_t __fastcall use(void* engine, void* edx, uint32_t button, uint32_t give)
    {
        g_give = (give & 0xFF) != 0;
        const uint32_t used = g_origUse(engine, edx, button, give);
        g_give = false;
        return used;
    }
}

Potions::Kind Potions::kind(const cObject* item)
{
    void* types = item && g_types && g_kind ? *g_types : nullptr;
    const uint32_t kind = types ? g_kind(types, item->type) : 0;
    return kind <= static_cast<uint32_t>(Kind::concentration) ? static_cast<Kind>(kind) : Kind::none;
}

int Potions::seconds(const cObject* item)
{
    if (!item || !g_mentorSmall || !g_difficulty)
    {
        return 0;
    }
    size_t first = 0;
    switch (item->type)
    {
    case 0x1431: first = 0; break;
    case 0x1417: first = kDifficulties; break;
    case 0x1412: first = 2 * kDifficulties; break;
    case 0x1430: first = kUndeadSmall; break;
    case 0x1416: first = kUndeadSmall + kDifficulties; break;
    case 0x1411: first = kUndeadLarge; break;
    default: return 0;
    }
    return static_cast<int>(g_mentorSmall.get()[first + std::min<size_t>(*g_difficulty, kDifficulties - 1)]);
}

int Potions::mentorBonus()
{
    return g_mentorShare ? static_cast<int>(std::lround(*g_mentorShare * 100.0f)) : 0;
}

bool Potions::message(UINT message, WPARAM wParam, LPARAM lParam)
{
    constexpr LPARAM kWasDown = 1 << 30;
    if (message != WM_CHAR || !(lParam & kWasDown) || !g_origUse || !std::strchr("qwerQWER", static_cast<int>(wParam & 0xFF)) || wParam > 0x7F ||
        !wParam)
    {
        return false;
    }
    return UiState::mode() == UiState::Mode::Game && !UiState::typing();
}

void Potions::install()
{
    if (Sig::resolve(kSigs) != 0 || g_undeadLarge.address != g_mentorSmall.address + kUndeadLarge * sizeof(float))
    {
        g_mentorSmall.address = 0;
        g_mentorShare.address = 0;
        LOG("Potions: not as expected, they stay as the game has them");
        return;
    }
    Patch::begin();
    const bool hooked = Patch::hook(g_origUse, g_use, &use, "potion use");
    const bool ok = Patch::commit() && hooked && Patch::redirectCall(g_chooseCall, reinterpret_cast<const void*>(&choose));
    LOG("Potions: one for each key press, the one that fits the wound: {}", ok ? "on" : "off");
}

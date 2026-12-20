#include "game/mounted_teleport.h"

#include "log.h"
#include "patch.h"
#include "sacred/address.h"
#include "sacred/object.h"
#include "sig.h"

#include <cstdint>

// sdk_ENGINE_TP (ENG 0054D9D0, thiscall (creature, x, y, layer, a4) -> moved, ret 10h) does not place a creature out of
// the world (+0x14 bit 2) whose slot 18 (ENG 00556F50) holds a horse (ENG 004266F0) or the boat 1879: it teleports that
// instead and answers 1 whatever the horse's teleport answered (ENG 0054DBAC..0054DC34). A horse's teleport refuses a
// dungeon's sector (ENG 0063D1C0) and a cell the horse may not stand on, and the script's Teleport (ENG 00491D40) tries
// other cells only on an answer of 0. The rider's teleport is watched for the horse's answer; on a refusal the horse
// throws its rider off as at its death without a killer (ENG 00551E40: the control back to the local hero, slot 18
// emptied on both, the rider put into the world where he sat, the bits of riding cleared, his link to the horse
// cleared), the link is made again (ENG 0055C640), the stats are made again as the hero's own dismount makes them
// (ENG 005796A0 on +0x3A8, the share of health kept, ENG 0053E145) and the rider is teleported on foot.
namespace
{
    using Sacred::cCreature;

    Sacred::Thiscall<uint8_t(cCreature* creature, int32_t x, int32_t y, int32_t layer, uint32_t a4)> g_teleport{};
    decltype(g_teleport)::Ptr g_origTeleport = nullptr;
    Sacred::Thiscall<uint32_t(cCreature* creature, uint32_t slot)> g_slot{};
    Sacred::Thiscall<uint8_t(void* types, uint32_t type)> g_isHorse{};
    Sacred::Global<void*> g_types{};
    Sacred::Thiscall<void(cCreature* horse)> g_throwOff{};
    Sacred::Thiscall<void(cCreature* owner, uint32_t horse, uint32_t notify)> g_link{};
    Sacred::Thiscall<void(void* stats, uint32_t a, uint32_t b)> g_remakeStats{};
    Sacred::Global<uint8_t> g_network{};

    constexpr uintptr_t kFlags = 0x14, kStats = 0x3A8;
    constexpr uint32_t kOutOfWorld = 2, kMountSlot = 18, kPlayers = 0x10;

    cCreature* g_horse = nullptr;       // the horse whose teleport the rider's makes
    int g_horseMoved = -1;

    constexpr const char* kRider =
        "F6 45 14 02 0F 84 ?? ?? ?? ?? 6A 12 8B CD E8 ?? ?? ?? ?? 85 C0 74 ?? 8B 0D ?? ?? ?? ?? 6A 00 68 ?? ?? ?? ?? 68 "
        "?? ?? ?? ?? 6A 00 50 E8 ?? ?? ?? ?? 50 E8 ?? ?? ?? ?? 8B F0 83 C4 14 85 F6 74 ?? 8B 46 10 8B 0D ?? ?? ?? ?? 50 "
        "E8 ?? ?? ?? ??";
    const Sig::Entry kSigs[] = {
        {"sdk_ENGINE_TP", "81 EC 9C 00 00 00 53 8B 9C 24 A8 00 00 00 55 8B E9 56 57 83 7D 0C 10 0F 87", 0,
            Sig::Take::Match, &g_teleport},
        {"creatureSlot", kRider, 15, Sig::Take::Rel32, &g_slot},
        {"itemTypes", kRider, 69, Sig::Take::Abs32, &g_types},
        {"typeIsHorse", kRider, 75, Sig::Take::Rel32, &g_isHorse},
        {"horseThrowOff",
            "64 A1 00 00 00 00 6A FF 68 ?? ?? ?? ?? 50 64 89 25 00 00 00 00 83 EC 24 55 56 57 8B F9 F6 47 14 02 0F 85", 0,
            Sig::Take::Match, &g_throwOff},
        {"creatureLinkHorse",
            "6A FF 68 ?? ?? ?? ?? 64 A1 00 00 00 00 50 64 89 25 00 00 00 00 83 EC 70 53 55 8B AC 24 88 00 00 00 56 8B F1 "
            "33 DB 57 8B 86 70 05 00 00",
            0, Sig::Take::Match, &g_link},
        {"statsRemake", "57 6A 00 8D 8D A8 03 00 00 E8", 10, Sig::Take::Rel32, &g_remakeStats},
        {"networkGame", "38 1D ?? ?? ?? ?? 74 0A E8 ?? ?? ?? ?? 38 58 01 74 63 8B 4E 38", 2, Sig::Take::Abs32, &g_network},
    };

    uint32_t flagsOf(const cCreature* c)
    {
        return *reinterpret_cast<const uint32_t*>(reinterpret_cast<const uint8_t*>(c) + kFlags);
    }

    // A player's hero on a horse (not the boat), in single player.
    cCreature* horseOf(cCreature* rider)
    {
        Sacred::cObjectManager* objects = Sacred::cObjectManager::instance();
        if (!objects || *g_network || rider->id > kPlayers || !(flagsOf(rider) & kOutOfWorld))
        {
            return nullptr;
        }
        cCreature* horse = objects->creature(g_slot(rider, kMountSlot));
        return horse && (g_isHorse(*g_types, horse->type) & 0xFF) ? horse : nullptr;
    }

    // The horse throws its rider off and stays his; false if the rider still sits.
    bool getOff(cCreature* rider, cCreature* horse)
    {
        const float share = rider->maxHealth > 0 ? static_cast<float>(rider->health) / rider->maxHealth : 1.0f;
        g_throwOff(horse);
        if (flagsOf(rider) & kOutOfWorld)
        {
            return false;
        }
        g_link(rider, horse->id, 0);
        g_remakeStats(reinterpret_cast<uint8_t*>(rider) + kStats, 0, 1);
        const int32_t health = static_cast<int32_t>(static_cast<float>(rider->maxHealth) * share + 0.5f);
        rider->health = health > 0 ? health : 1;
        return true;
    }

    uint8_t __fastcall teleport(cCreature* creature, void* edx, int32_t x, int32_t y, int32_t layer, uint32_t a4)
    {
        if (creature == g_horse)
        {
            g_horse = nullptr;
            const uint8_t moved = g_origTeleport(creature, edx, x, y, layer, a4);
            g_horseMoved = moved & 0xFF;
            return moved;
        }
        cCreature* horse = horseOf(creature);
        if (!horse)
        {
            return g_origTeleport(creature, edx, x, y, layer, a4);
        }
        g_horse = horse;
        g_horseMoved = -1;
        const uint8_t answer = g_origTeleport(creature, edx, x, y, layer, a4);
        g_horse = nullptr;
        if (g_horseMoved != 0 || !getOff(creature, horse))
        {
            return answer;
        }
        const uint8_t moved = g_origTeleport(creature, edx, x, y, layer, a4);
        LOG("Mounted teleport: the horse cannot go to {},{} (layer {}), the hero got off and {}", x, y, layer,
            (moved & 0xFF) ? "went alone" : "stayed");
        return moved;
    }
}

void MountedTeleport::install()
{
    if (Sig::resolve(kSigs) != 0)
    {
        LOG("Mounted teleport: the teleport's code is not there, a hero on horseback may still stay where the horse can't go");
        return;
    }
    Patch::begin();
    Patch::hook(g_origTeleport, g_teleport, &teleport, "sdk_ENGINE_TP");
    if (Patch::commit())
    {
        LOG("Mounted teleport: where the horse cannot go, the hero gets off and goes alone");
    }
}

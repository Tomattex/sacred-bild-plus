#include "game/fight_fixes.h"

#include "log.h"
#include "patch.h"
#include "sacred/address.h"
#include "sacred/object.h"
#include "sig.h"

#include <windows.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <iterator>
#include <map>
#include <utility>

namespace
{
    using Sacred::cCreature;

    // A creature's stats lie in it; +4 there leads back to the creature, +12Ch and +130h are its most health and its health.
    constexpr size_t kStats = 0x3A8;

    template <class T>
    T& at(void* base, size_t offset)
    {
        return *reinterpret_cast<T*>(static_cast<uint8_t*>(base) + offset);
    }

    bool jumpOrCall(uintptr_t site, size_t size, const void* target, uint8_t opcode)
    {
        uint8_t code[16];
        if (size > sizeof(code))
        {
            return false;
        }
        std::memset(code, 0x90, sizeof(code));
        code[0] = opcode;
        const auto rel = static_cast<int32_t>(reinterpret_cast<uintptr_t>(target) - (site + 5));
        std::memcpy(code + 1, &rel, sizeof(rel));
        return Patch::write(site, code, size);
    }
    constexpr uint8_t kCall = 0xE8, kJump = 0xE9;

    // --- A strike's resolution (ENG 0056B130): the attacker in esi ---

    // A mounted shooter (ENG 0056B4A6): its attack is divided by 3 to 1 by half its skill 7 and its skill 22 (riding), left as
    // bytes at [esp+2Ch] and [esp+28h]; the game looked for them in ebx, the struck one's stats.
    uintptr_t g_shooter = 0, g_shooterOn = 0;
    // The level of the skill in one of a stats' eight slots (ENG 00582400, thiscall).
    Sacred::Thiscall<uint32_t(void* stats, uint32_t slot, uint32_t a)> g_skillLevel{};

    uint32_t __cdecl skillOf(cCreature* creature, uint32_t skill)
    {
        void* stats = reinterpret_cast<uint8_t*>(creature) + kStats;
        for (uint32_t slot = 0; slot < 8; ++slot)
        {
            if (at<uint8_t>(stats, 0x24 + slot) == skill)
            {
                return g_skillLevel(stats, slot, 0) & 0xFF;
            }
        }
        return 0;
    }

    __declspec(naked) void shooterStub()
    {
        __asm
        {
            pushad
            push 7
            push esi
            call skillOf
            add esp, 8
            mov [esp + 0x20 + 0x2C], eax
            push 22
            push esi
            call skillOf
            add esp, 8
            mov [esp + 0x20 + 0x28], eax
            popad
            jmp dword ptr [g_shooterOn]
        }
    }

    // The strike paid with health, bonus 842 (ENG 005707F1): the attacker's health falls by the raise, in edi, and the damage
    // returned has it, but the struck one's health (its stats in ebp) fell before.
    uintptr_t g_paidCall = 0;
    Sacred::Thiscall<uint32_t(void* creature, uint32_t health, uint32_t a)> g_setHealth{};

    void __cdecl raise(void* struck, int32_t by)
    {
        int32_t& health = at<int32_t>(struck, 0x130);
        if (health > 0 && by > 0)
        {
            health = std::max(health - by, 0);      // what comes after sees to a death
        }
    }

    __declspec(naked) void paidStub()
    {
        __asm
        {
            pushad
            push edi
            push ebp
            call raise
            add esp, 8
            popad
            jmp dword ptr [g_setHealth]
        }
    }

    // --- Life leech (ENG 00570A78): the attacker's new health, its health and the leech ([esp+18h], at most what it lacks) in
    // st(0), is cut to a whole number by __ftol; the attacker in esi. So a leech below one point, that of small strikes, gave
    // nothing, and every other one lost its fraction. ---
    uintptr_t g_leechCall = 0;

    // What is left of each attacker's leeches, always below one point. Two of the same slot only lose that.
    struct Rest
    {
        uint32_t creature = 0;
        double points = 0.0;
    };
    Rest g_rests[64];

    int32_t __cdecl leech(cCreature* attacker, float points)
    {
        const int32_t health = at<int32_t>(attacker, 0x4D8), most = at<int32_t>(attacker, 0x4D4);
        const uint32_t id = at<uint32_t>(attacker, 0x0C);
        Rest& rest = g_rests[id % std::size(g_rests)];
        if (rest.creature != id || health <= 0 || !(points > 0.0f))
        {
            rest = {id, 0.0};
        }
        const double all = rest.points + points;
        const auto whole = static_cast<int32_t>(all);
        rest.points = health > 0 && health + whole < most ? all - whole : 0.0;
        return most > health ? std::min(health + whole, most) : health + static_cast<int32_t>(points);
    }

    __declspec(naked) void leechStub()
    {
        __asm
        {
            fstp st(0)
            push dword ptr [esp + 0x1C]
            push esi
            call leech
            add esp, 8
            ret
        }
    }

    // --- The trample (ENG 00596E4B): `test eax, eax; je leave`, the horse in ebp; it strikes with each step of a unit ---

    uintptr_t g_trample = 0, g_trampleOn = 0, g_trampleLeave = 0;

    bool __cdecl mayTrample(const cCreature* horse)
    {
        struct Horse
        {
            uint32_t id;
            int64_t next;
        };
        static Horse s_horses[8];
        static size_t s_oldest = 0;
        LARGE_INTEGER now, frequency;
        QueryPerformanceCounter(&now);
        QueryPerformanceFrequency(&frequency);
        const int64_t step = frequency.QuadPart / 60;
        auto* found = std::find_if(std::begin(s_horses), std::end(s_horses), [horse](const Horse& h) { return h.id == horse->id; });
        if (found == std::end(s_horses))
        {
            found = &s_horses[s_oldest++ % std::size(s_horses)];
            *found = {horse->id, now.QuadPart};
        }
        if (now.QuadPart < found->next)
        {
            return false;
        }
        found->next = std::max(found->next + step, now.QuadPart - step);
        return true;
    }

    __declspec(naked) void trampleStub()
    {
        __asm
        {
            test eax, eax
            je leave_
            pushad
            push ebp
            call mayTrample
            add esp, 4
            test al, al
            popad
            je leave_
            jmp dword ptr [g_trampleOn]
        leave_:
            jmp dword ptr [g_trampleLeave]
        }
    }

    // --- The flinch (ENG 00535981, thiscall (175, 3.0, how likely)): the damage at [esp+30h] in the handler's frame ---

    uintptr_t g_flinchCall = 0, g_flinch = 0;

    __declspec(naked) void flinchStub()
    {
        __asm
        {
            cmp dword ptr [esp + 0x30 + 0x10], 0
            jle none
            jmp dword ptr [g_flinch]
        none:
            ret 0x0C
        }
    }

    // --- Melee: a few steps to the side (ENG 004D58DB the casters', 004DB650 the goblins'), the creature in esi. The melee's
    // sub-state (+0FEh) stayed 0, which stops a walk and decides anew at the next look; 6 lets it go on for the looks counted at
    // +129h, under the mark +128h. ---

    uintptr_t g_casterSteps = 0, g_goblinSteps = 0;

    __declspec(naked) void casterStepsStub()
    {
        __asm
        {
            mov [esi + 0x1F8], ecx
            or byte ptr [esi + 0x128], 1
            mov word ptr [esi + 0xFE], 6
            ret
        }
    }
    __declspec(naked) void goblinStepsStub()
    {
        __asm
        {
            mov dword ptr [esi + 0x1F8], 2
            mov word ptr [esi + 0xFE], 6
            ret
        }
    }

    // --- A flyer's turn (ENG 004E2E11): the heading (+70h, +74h) by 0.05, to a point 300 ahead (the target's words at ebx), from
    // the place at [esp+24h], [esp+28h]. The game added and took away the same two products for both parts. One value stays on
    // the FPU's stack. ---

    uintptr_t g_turn = 0;
    constexpr size_t kTurnSize = 0x4E2E6F - 0x4E2E11;

    void __cdecl turn(const cCreature* flyer, int32_t* walk, const int32_t* from)
    {
        const float x = at<float>(const_cast<cCreature*>(flyer), 0x70), y = at<float>(const_cast<cCreature*>(flyer), 0x74);
        constexpr float kAngle = 0.05f, kAhead = 300.0f;
        const float c = std::cos(kAngle), s = std::sin(kAngle);
        const float tx = c * x - s * y, ty = s * x + c * y;
        const float length = std::max(std::sqrt(tx * tx + ty * ty), 1e-4f);
        walk[1] = from[0] + static_cast<int32_t>(tx * kAhead / length);
        walk[2] = from[1] + static_cast<int32_t>(ty * kAhead / length);
    }

    __declspec(naked) void turnStub()
    {
        __asm
        {
            lea eax, [esp + 4 + 0x24]
            pushad
            push eax
            push ebx
            push ebp
            call turn
            add esp, 12
            popad
            fldz
            ret
        }
    }

    // --- The dryad's leap (ENG 004D8857): `lea edx, [esp+38h]`, the point tried, where she goes back; [esp+48h] is her place ---

    uintptr_t g_dryadBack = 0;

    // --- A rider's place (ENG 0059879F): `test byte ptr [ebp+200h], 8`, whether the horse's place goes to its rider. The fill that
    // makes the black riders sets no such mark on their horses (type 261). ---

    uintptr_t g_riderPlace = 0;

    __declspec(naked) void riderPlaceStub()
    {
        __asm
        {
            cmp dword ptr [ebp + 0x10], 261
            jne others
            test esp, esp       // not zero
            ret
        others:
            test byte ptr [ebp + 0x200], 8
            ret
        }
    }

    // --- The places the hero leaves: a sector's list (+5A0h begin, +5A4h end) of its creatures, 30h bytes each ---

    // As a creature is kept (ENG 004959DE), in ebp, the sector's record at [esp+20h]; the record has no health.
    uintptr_t g_keptCall = 0, g_clock = 0;
    // As it is made again (ENG 00493D1C, thiscall on its stats (level, 1, 0)), which fills its health: it in ebp, the sector's
    // record in edi, its place in the list in esi.
    uintptr_t g_madeCall = 0, g_setLevel = 0;
    constexpr size_t kRecord = 0x30;
    struct Kept
    {
        uint32_t type;
        int32_t health;
    };
    std::map<std::pair<const void*, uint32_t>, Kept> g_kept;

    void __cdecl keep(void* sector, const cCreature* creature)
    {
        const auto begin = at<uintptr_t>(sector, 0x5A0), end = at<uintptr_t>(sector, 0x5A4);
        if (end <= begin)
        {
            return;
        }
        const auto index = static_cast<uint32_t>((end - begin) / kRecord - 1);
        const std::pair<const void*, uint32_t> key{sector, index * kRecord};
        if (creature->health > 0 && creature->health < creature->maxHealth)
        {
            g_kept[key] = {creature->type, creature->health};
        }
        else
        {
            g_kept.erase(key);
        }
    }

    __declspec(naked) void keptStub()
    {
        __asm
        {
            pushad
            mov eax, [esp + 0x20 + 4 + 0x20]
            push ebp
            push eax
            call keep
            add esp, 8
            popad
            jmp dword ptr [g_clock]
        }
    }

    void __cdecl wound(cCreature* creature, const void* sector, uint32_t offset)
    {
        const auto kept = g_kept.find({sector, offset});
        if (kept == g_kept.end())
        {
            return;
        }
        if (kept->second.type == creature->type && kept->second.health < creature->health)
        {
            creature->health = kept->second.health;
        }
        g_kept.erase(kept);
    }

    __declspec(naked) void madeStub()
    {
        __asm
        {
            push dword ptr [esp + 0x0C]
            push dword ptr [esp + 0x0C]
            push dword ptr [esp + 0x0C]
            call dword ptr [g_setLevel]
            pushad
            push esi
            push edi
            push ebp
            call wound
            add esp, 12
            popad
            ret 0x0C
        }
    }

    // The undead are left out of the list (ENG 0049586F, `jne`), the list out of a savegame made 300 seconds after (ENG 00623332,
    // `je`), which also empties it in the game that goes on.
    uintptr_t g_undeadOut = 0, g_oldOut = 0;

    // What goes with the sector without a mark of the fill's (ENG 00495719), by its type less 771 in eax: `cmp eax, 73h; ja
    // stays`. A wisp's invisible body (type 1249) stayed.
    uintptr_t g_leaveTypes = 0, g_leaveOthers = 0, g_leaveStays = 0, g_leaveGoes = 0;

    __declspec(naked) void leaveStub()
    {
        __asm
        {
            cmp eax, 1249 - 771
            je goes
            cmp eax, 0x73
            ja stays
            jmp dword ptr [g_leaveOthers]
        stays:
            jmp dword ptr [g_leaveStays]
        goes:
            jmp dword ptr [g_leaveGoes]
        }
    }

    // --- Townsfolk (ENG 004EF341): `cmp edi, ebx; je leave`, the partner in edi, the one who talks in esi, ebx 0 ---

    uintptr_t g_partner = 0, g_partnerOn = 0, g_partnerLeave = 0;
    Sacred::Thiscall<uint8_t(const void* creature)> g_alive{};      // ENG 00549080

    __declspec(naked) void partnerStub()
    {
        __asm
        {
            cmp edi, ebx
            je leave_
            mov ecx, edi
            call dword ptr [g_alive]
            test al, al
            jne on
            mov dword ptr [esi + 0x251], ebx        // its partner
        leave_:
            jmp dword ptr [g_partnerLeave]
        on:
            jmp dword ptr [g_partnerOn]
        }
    }

    // --- Followers ---

    // A standing follower (ENG 005446B0): `cmp edi, 0F0h`, how far its master is; from 150 to 240 it does nothing, also a healer
    // (+2B6h 7), whose spell is only thought of on the way.
    uintptr_t g_standing = 0;
    constexpr uint8_t kHealing = 7;

    bool __cdecl mustHeal(const cCreature* follower)
    {
        auto* self = const_cast<cCreature*>(follower);
        if (at<uint8_t>(self, 0x2B6) != kHealing)
        {
            return false;
        }
        auto* objects = Sacred::cObjectManager::instance();
        const cCreature* master = objects ? objects->creature(at<uint32_t>(self, 0x251)) : nullptr;
        return master && master->health > 0 && master->health <= master->maxHealth * 2 / 3;
    }

    __declspec(naked) void standingStub()
    {
        __asm
        {
            pushad
            push esi
            call mustHeal
            add esp, 4
            test al, al
            popad
            jne heal
            cmp edi, 0xF0
            ret
        heal:
            push eax            // the flags of "greater", as if the master were far
            mov eax, 1
            cmp eax, 0
            pop eax
            ret
        }
    }

    constexpr const char* kPaid = "6A 02 8B CE E8 ?? ?? ?? ?? 2B C7 6A 02 50 8B CE E8 ?? ?? ?? ?? 8B 0D ?? ?? ?? ?? 53 53 8D 56 18";
    constexpr const char* kLeech = "89 44 24 3C DB 44 24 3C D8 44 24 18 E8 ?? ?? ?? ?? 50 8B CE E8 ?? ?? ?? ?? 8D 4C 24 4C";
    constexpr const char* kFlinch = "68 00 00 40 40 68 AF 00 00 00 E8 ?? ?? ?? ?? EB 05 BF 01 00 00 00";
    constexpr const char* kKept = "8B 44 24 20 8A 95 B6 02 00 00 88 8C 24 94 00 00 00 8B 88 A8 05 00 00 8D B8 A0 05 00 00";
    constexpr const char* kMade = "66 0F B6 4C 06 18 51 8D 8D A8 03 00 00 E8";
    constexpr const char* kLeave = "05 FD FC FF FF 83 F8 73 0F 87 5E 07 00 00";
    constexpr const char* kPartner = "3B FB 0F 84 5A 4D 00 00 8B 57 0C 8B CE 52";
    constexpr const char* kTrample = "83 C4 14 85 C0 0F 84 31 03 00 00 8B 8D C2 04 00 00";
    const Sig::Entry kSigs[] = {
        {"shooterSkills", "33 C0 80 7C 03 24 07 74 1C 40 83 F8 08 72 F3 C6 44 24 2C 00", 0, Sig::Take::Match, &g_shooter},
        {"skillLevelOfSlot", "6A 00 50 8B CB E8 ?? ?? ?? ?? 88 44 24 2C EB", 6, Sig::Take::Rel32, &g_skillLevel},
        {"strikePaid", kPaid, 16, Sig::Take::Match, &g_paidCall},
        {"creatureSetHealth", kPaid, 17, Sig::Take::Rel32, &g_setHealth},
        {"leechRounded", kLeech, 12, Sig::Take::Match, &g_leechCall},
        {"trample", kTrample, 3, Sig::Take::Match, &g_trample},
        {"trampleLeave", kTrample, 7, Sig::Take::Rel32, &g_trampleLeave},
        {"flinchCall", kFlinch, 10, Sig::Take::Match, &g_flinchCall},
        {"flinch", kFlinch, 11, Sig::Take::Rel32, &g_flinch},
        {"casterSteps", "89 8E F8 01 00 00 8B C1 E9 51 06 00 00", 0, Sig::Take::Match, &g_casterSteps},
        {"goblinSteps", "C7 86 F8 01 00 00 02 00 00 00 E9 DA A8 FF FF", 0, Sig::Take::Match, &g_goblinSteps},
        {"flyersTurn", "DD 05 ?? ?? ?? ?? D9 FF D8 4D 70 DD 05 ?? ?? ?? ?? D9 FE D8 4D 74 D9 C1 D8 E1 D9 5C 24 14", 0, Sig::Take::Match,
            &g_turn},
        {"dryadBack", "8D 54 24 38 52 50 E8 ?? ?? ?? ?? D9 44 24 20 D8 05", 3, Sig::Take::Match, &g_dryadBack},
        {"riderPlace", "F6 85 00 02 00 00 08 74 40 6A 12 8B CD E8", 0, Sig::Take::Match, &g_riderPlace},
        {"creatureKept", kKept, 0x67, Sig::Take::Match, &g_keptCall},
        {"creatureKeptClock", kKept, 0x68, Sig::Take::Rel32, &g_clock},
        {"creatureMade", kMade, 13, Sig::Take::Match, &g_madeCall},
        {"creatureSetLevel", kMade, 14, Sig::Take::Rel32, &g_setLevel},
        {"undeadLeftOut", "84 C0 0F 85 B0 03 00 00 8B CD", 2, Sig::Take::Match, &g_undeadOut},
        {"oldListLeftOut", "DF E0 F6 C4 01 0F 84 02 01 00 00 8B 8D A4 05 00 00", 5, Sig::Take::Match, &g_oldOut},
        {"leavingTypes", kLeave, 5, Sig::Take::Match, &g_leaveTypes},
        {"leavingStays", kLeave, 10, Sig::Take::Rel32, &g_leaveStays},
        {"leavingGoes", "84 C0 0F 85 B0 03 00 00 8B CD", 4, Sig::Take::Rel32, &g_leaveGoes},
        {"talkPartner", kPartner, 0, Sig::Take::Match, &g_partner},
        {"talkPartnerLeave", kPartner, 4, Sig::Take::Rel32, &g_partnerLeave},
        {"creatureAlive", "66 83 B9 FC 00 00 00 09 74 17 66 83 B9 50 01 00 00 06 74 0D 8B 81 D8 04 00 00 85 C0", 0, Sig::Take::Match, &g_alive},
        {"standingFollower", "81 FF F0 00 00 00 7F 08 81 FF 96 00 00 00 7D 10 66 C7 86 FC 00 00 00 02 00", 0, Sig::Take::Match, &g_standing},
    };

    const char* onOff(bool on) { return on ? "on" : "off"; }
}

void FightFixes::forget()
{
    g_kept.clear();
    std::fill(std::begin(g_rests), std::end(g_rests), Rest{});
}

void FightFixes::install()
{
    if (Sig::resolve(kSigs) != 0)
    {
        LOG("Fight fixes: the code is not the expected one, the fights stay as they were");
        return;
    }
    const auto address = [](auto* function) { return reinterpret_cast<const void*>(function); };
    constexpr uint8_t kNops[] = {0x90, 0x90, 0x90, 0x90, 0x90, 0x90};
    g_shooterOn = g_shooter + (0x4F0 - 0x4A6);
    g_trampleOn = g_trample + 8;
    g_leaveOthers = g_leaveTypes + 9;
    g_partnerOn = g_partner + 8;

    const bool shooters = jumpOrCall(g_shooter, 5, address(&shooterStub), kJump);
    const bool paid = Patch::redirectCall(g_paidCall, address(&paidStub));
    const bool leeches = Patch::redirectCall(g_leechCall, address(&leechStub));
    const bool horses = jumpOrCall(g_trample, 8, address(&trampleStub), kJump);
    const bool flinches = Patch::redirectCall(g_flinchCall, address(&flinchStub));
    LOG("Fight fixes: aim on horseback {}, damage paid with health {}, whole life leech {}, the trample {}, no flinch at a miss {}",
        onOff(shooters), onOff(paid), onOff(leeches), onOff(horses), onOff(flinches));

    const bool steps = jumpOrCall(g_casterSteps, 6, address(&casterStepsStub), kCall) &&
        jumpOrCall(g_goblinSteps, 10, address(&goblinStepsStub), kCall);
    uint8_t turning[kTurnSize];
    std::memset(turning, 0x90, sizeof(turning));
    turning[0] = kCall;
    const auto rel = static_cast<int32_t>(reinterpret_cast<uintptr_t>(&turnStub) - (g_turn + 5));
    std::memcpy(turning + 1, &rel, sizeof(rel));
    const bool flyers = Patch::write(g_turn, turning, sizeof(turning));
    const bool dryads = Patch::value<uint8_t>(g_dryadBack, 0x48);
    const bool riders = jumpOrCall(g_riderPlace, 7, address(&riderPlaceStub), kCall);
    const bool healers = jumpOrCall(g_standing, 6, address(&standingStub), kCall);
    LOG("Fight fixes: steps to the side {}, flyers {}, dryads {}, black riders {}, healers {}", onOff(steps), onOff(flyers),
        onOff(dryads), onOff(riders), onOff(healers));

    const bool wounds = Patch::redirectCall(g_keptCall, address(&keptStub)) && Patch::redirectCall(g_madeCall, address(&madeStub));
    const bool undead = Patch::write(g_undeadOut, kNops, 6);
    const bool saves = Patch::write(g_oldOut, kNops, 6);
    const bool wisps = jumpOrCall(g_leaveTypes, 9, address(&leaveStub), kJump);
    const bool talks = jumpOrCall(g_partner, 8, address(&partnerStub), kJump);
    LOG("Fight fixes: wounds kept {}, the undead kept {}, saves without new foes {}, wisps gone {}, talks with the living {}",
        onOff(wounds), onOff(undead), onOff(saves), onOff(wisps), onOff(talks));
}

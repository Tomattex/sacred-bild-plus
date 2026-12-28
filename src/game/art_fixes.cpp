#include "game/art_fixes.h"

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

namespace
{
    using namespace Sacred;

    template <class T>
    T& at(void* base, size_t offset)
    {
        return *reinterpret_cast<T*>(static_cast<uint8_t*>(base) + offset);
    }
    template <class T>
    T at(const void* base, size_t offset)
    {
        T value;
        std::memcpy(&value, static_cast<const uint8_t*>(base) + offset, sizeof(value));
        return value;
    }

    constexpr size_t kPlace = 0x18, kX = 0x1C, kY = 0x20, kLeftHand = 0x1D4, kRightHand = 0x1D8, kStats = 0x3A8;
    constexpr size_t kTarget = 0x158;                   // of the action that a creature is in
    constexpr double kTileSize = 53.66563;

    constexpr uint8_t kCall = 0xE8, kJump = 0xE9;
    // `target` called or jumped to from `site`, the rest of its `size` bytes nops.
    bool detour(uintptr_t site, size_t size, const void* target, uint8_t opcode)
    {
        uint8_t code[32];
        if (size > sizeof(code) || size < 5)
        {
            return false;
        }
        std::memset(code, 0x90, sizeof(code));
        code[0] = opcode;
        const auto rel = static_cast<int32_t>(reinterpret_cast<uintptr_t>(target) - (site + 5));
        std::memcpy(code + 1, &rel, sizeof(rel));
        return Patch::write(site, code, size);
    }

    // The foes that the local hero's look has found, the nearest first (ENG 00AD3CE0, their count 00AD3BC8).
    struct Foe
    {
        uint32_t id, distance;
    };
    uintptr_t g_foes = 0;
    Global<uint32_t> g_foeCount{};
    Thiscall<uint8_t(const cCreature* creature)> g_alive{};

    // --- The bow's arts. The shot's start asks for its art's level (ENG 004DEA11, by 1000 + the art's byte): 1061 Multi-Hit, 1062
    // Hard Hit and 1063 Attack, the Wood Elf's, of which ENG 00580A10 (thiscall on the stats: the art, where the level goes, 0) takes the
    // first two to the class's own. ---
    uintptr_t g_shotLevel = 0;
    Thiscall<uint32_t(void* stats, uint32_t art, uint32_t* level, uint32_t a)> g_artOf{};

    uint32_t __fastcall shotArt(void* stats, void*, uint32_t art, uint32_t* level, uint32_t a)
    {
        constexpr uint32_t kAttack = 1063;
        if ((art & 0xFFFF) == kAttack)
        {
            switch (at<cCreature*>(stats, 4)->type)
            {
            case 1: art = 1071; break;                  // Seraphim, Gladiator, Dark Elf, Vampiress, Dwarf, Daemon
            case 2: art = 1059; break;
            case 4: art = 1067; break;
            case 6:
            case 7: art = 1075; break;
            case 8: art = 1080; break;
            case 9: art = 1092; break;
            default: break;
            }
        }
        return g_artOf(stats, art, level, a);
    }

    // Multi-Hit's arrows (ENG 004DEDFD: `cmp [count], ebx; jbe fanned; mov ecx, [ebx*8 + list]`), ebx the arrow from 1 on, 0 the target's,
    // esi the shooter.
    uintptr_t g_arrow = 0, g_arrowAimed = 0, g_arrowFanned = 0;
    uint32_t g_arrowFoe = 0;

    void __cdecl aimArrow(const cCreature* shooter, uint32_t arrow)
    {
        const auto* foes = reinterpret_cast<const Foe*>(g_foes);
        const uint32_t target = at<uint32_t>(shooter, kTarget), count = *g_foeCount;
        cObjectManager* objects = cObjectManager::instance();
        g_arrowFoe = 0;
        for (uint32_t i = 0; objects && i < count && arrow; ++i)
        {
            const cCreature* foe = foes[i].id != target ? objects->creature(foes[i].id) : nullptr;
            if (foe && (g_alive(foe) & 0xFF) && --arrow == 0)
            {
                g_arrowFoe = foes[i].id;
            }
        }
    }

    __declspec(naked) void arrowStub()
    {
        __asm
        {
            pushad
            push ebx
            push esi
            call aimArrow
            add esp, 8
            popad
            mov ecx, [g_arrowFoe]
            test ecx, ecx
            jz fanned
            jmp dword ptr [g_arrowAimed]
        fanned:
            jmp dword ptr [g_arrowFanned]
        }
    }

    // --- The end of the frost (the effect 15; ENG 00587757) in a Ring of Ice: it is given another second, but its remover answered 0, not
    // 2 as for the fog, so that the effect was gone and the creature's speed stayed. ---
    uintptr_t g_frost = 0, g_frostDone = 0;

    __declspec(naked) void frostStub()
    {
        __asm
        {
            mov ecx, [esp + 0x24]
            mov eax, [esp + 0x14]
            mov dword ptr [esp + 0x18], 2
            mov edx, [ecx]
            mov dword ptr [eax + edx + 0x18], 0x3F800000
            jmp dword ptr [g_frostDone]
        }
    }

    // --- The banishing circle: where a creature runs, as the circle is made (ENG 0059FD21) and at its steps in it (00597D73), by ENG
    // 00539F60 (thiscall on the creature: the place). The game loads the difference of their tiles as unsigned, and at the steps it is the
    // wrong way round. The zones of the arts: a vector at ENG 00AD2530. ---
    struct Zone
    {
        int32_t x, y;               // tiles
        uint32_t reach, level, kind;
        uint32_t _14;
    };
    static_assert(sizeof(Zone) == 0x18);
    constexpr uint32_t kFear = 2;
    struct Place
    {
        uint32_t words[4];          // the sector, x, y, the floor
    };
    uintptr_t g_fearCast = 0, g_fearStep = 0;
    Global<const Zone*> g_zones{};  // its first, and after it its end
    Thiscall<uint32_t(cCreature* creature, Place* to)> g_run{};

    uint32_t __fastcall runAway(cCreature* creature, void*, Place* to)
    {
        constexpr double kFar = 700.0;
        const Zone* const* zones = g_zones.get();
        const double cx = creature->x / kTileSize, cy = creature->y / kTileSize;
        double dx = 0.0, dy = 0.0, nearest = 1e9;
        for (const Zone* zone = zones[0]; zone && zone != zones[1]; ++zone)
        {
            const double x = cx - (zone->x + 0.5), y = cy - (zone->y + 0.5), distance = std::hypot(x, y);
            if (zone->kind == kFear && distance < nearest)
            {
                nearest = distance;
                dx = x;
                dy = y;
            }
        }
        if (nearest < 1e9)
        {
            if (nearest < 0.05)
            {
                const double angle = creature->id * 2.4;        // in its very middle: any way
                dx = std::cos(angle);
                dy = std::sin(angle);
                nearest = 1.0;
            }
            to->words[1] = static_cast<uint32_t>(creature->x + static_cast<int32_t>(std::lround(dx / nearest * kFar)));
            to->words[2] = static_cast<uint32_t>(creature->y + static_cast<int32_t>(std::lround(dy / nearest * kFar)));
        }
        return g_run(creature, to);
    }

    // --- Throwing Blades: the item thrown (ENG 00501D39) and the hand it leaves (00501E49: edx not 0 for the left one), and the one
    // whose damage the art's text gives (0058D984): the left hand's first, whatever that is. ---
    uintptr_t g_thrown = 0, g_thrownHand = 0, g_thrownText = 0;
    Thiscall<uint8_t(void* types, uint32_t type)> g_isWeapon{};
    Global<void*> g_types{};

    uint32_t __cdecl thrownItem(const cCreature* thrower)
    {
        const uint32_t left = at<uint32_t>(thrower, kLeftHand), right = at<uint32_t>(thrower, kRightHand);
        if (!left || !right)
        {
            return left ? left : right;
        }
        cObjectManager* objects = cObjectManager::instance();
        const cObject* item = objects ? objects->object(left) : nullptr;
        return item && (g_isWeapon(*g_types, item->type) & 0xFF) ? left : right;
    }

    __declspec(naked) void thrownStub()
    {
        __asm
        {
            push ecx
            push edx
            push esi
            call thrownItem
            add esp, 4
            pop edx
            pop ecx
            ret
        }
    }

    __declspec(naked) void thrownHandStub()
    {
        __asm
        {
            push eax
            push ecx
            push esi
            call thrownItem
            add esp, 4
            xor edx, edx
            cmp eax, [esi + 0x1D4]
            sete dl
            pop ecx
            pop eax
            ret
        }
    }

    __declspec(naked) void thrownTextStub()
    {
        __asm
        {
            push ecx
            call thrownItem
            pop ecx
            ret
        }
    }

    // --- The Dwarf's guns. His Attack (ENG 00514B9B, eax the class of what he holds, 13 and 14 the guns; ebp he, esi its target): with a
    // gun it stayed at a dead one, where with another weapon it takes the next in the list within reach (00514C40, esi it, its number
    // at [esp+20h]) or ends (00514C83). ---
    uintptr_t g_gun = 0, g_gunOther = 0, g_gunShoots = 0, g_gunNext = 0, g_gunEnds = 0;
    // Whether the straight way between two places is clear (ENG 004FCC80, thiscall): whom not to mind, 1 for a line of flight. And how far
    // an object is (ENG 005370B0, thiscall).
    Thiscall<uint8_t(const cCreature* walker, Place from, Place to, uint32_t id, uint32_t flight)> g_lineClear{};
    Thiscall<uint32_t(const cCreature* creature, uint32_t id)> g_distance{};
    uint32_t g_nextNumber = 0;
    cCreature* g_nextFoe = nullptr;

    // The nearest of the foes that a shot reaches, none of `not`.
    template <size_t N>
    bool nextInSight(cCreature* shooter, const uint32_t (&others)[N])
    {
        constexpr uint32_t kRange = 1000;               // as far as the shot's start allows
        cObjectManager* objects = cObjectManager::instance();
        const auto* foes = reinterpret_cast<const Foe*>(g_foes);
        for (uint32_t i = 0; objects && i < *g_foeCount; ++i)
        {
            const uint32_t id = foes[i].id;
            cCreature* foe = std::find(std::begin(others), std::end(others), id) == std::end(others) ? objects->creature(id) : nullptr;
            if (foe && shooter->isEnemy(foe) && g_distance(shooter, id) <= kRange &&
                (g_lineClear(shooter, at<Place>(static_cast<const void*>(shooter), kPlace), at<Place>(static_cast<const void*>(foe), kPlace), id, 1) & 0xFF))
            {
                g_nextNumber = i;
                g_nextFoe = foe;
                return true;
            }
        }
        return false;
    }

    // 0 to shoot on at the same one, 1 for the next, 2 to end.
    uint32_t __cdecl gunTarget(cCreature* shooter, const cCreature* target)
    {
        if (target && (g_alive(target) & 0xFF))
        {
            return 0;
        }
        const uint32_t others[] = {target ? target->id : 0};
        return nextInSight(shooter, others) ? 1 : 2;
    }

    __declspec(naked) void gunStub()
    {
        __asm
        {
            cmp eax, 13
            je gun
            cmp eax, 14
            je gun
            jmp dword ptr [g_gunOther]
        gun:
            push esi
            push ebp
            call gunTarget
            add esp, 8
            cmp eax, 1
            je next
            ja ends
            jmp dword ptr [g_gunShoots]
        next:
            mov eax, [g_nextNumber]
            mov [esp + 0x20], eax
            mov esi, [g_nextFoe]
            jmp dword ptr [g_gunNext]
        ends:
            jmp dword ptr [g_gunEnds]
        }
    }

    // His Wrath (ENG 00515C95: `mov ecx, [ebp + eax*4 + 17Ch]`, eax the shot from 1 on): three more targets are kept, the fifth shot read
    // what lies after them, its own number.
    uintptr_t g_wrath = 0;

    uint32_t __cdecl wrathTarget(cCreature* shooter, uint32_t shot)
    {
        constexpr size_t kKept = 0x17C;
        constexpr uint32_t kLast = 4;
        if (shot < kLast)
        {
            return at<uint32_t>(shooter, kKept + 4 * shot);
        }
        const uint32_t others[] = {at<uint32_t>(shooter, kTarget), at<uint32_t>(shooter, kKept + 4), at<uint32_t>(shooter, kKept + 8),
            at<uint32_t>(shooter, kKept + 12)};
        return nextInSight(shooter, others) ? g_nextFoe->id : others[0];
    }

    __declspec(naked) void wrathStub()
    {
        __asm
        {
            push eax
            push ebp
            call wrathTarget
            add esp, 8
            mov ecx, eax
            ret
        }
    }

    // --- Who was kicked slides away (ENG 00594D12, ebp it): the step of each frame, 400 units a second, was cut to whole units along each
    // axis, which bends its way toward one of them, the more the shorter the frames. The length left over was kept for the next (+379h). Now
    // the rest of each axis is, and of the length. ---
    uintptr_t g_slideRest = 0, g_slideX = 0, g_slideY = 0, g_slideLength = 0;
    struct Slide
    {
        const cCreature* who = nullptr;
        ULONGLONG at = 0;
        double x = 0.0, y = 0.0, length = 0.0;
    };
    Slide g_slides[16];

    Slide& slideOf(const cCreature* who)
    {
        const ULONGLONG now = GetTickCount64();
        Slide* oldest = &g_slides[0];
        for (Slide& slide : g_slides)
        {
            if (slide.who == who)
            {
                oldest = &slide;
                break;
            }
            if (slide.at < oldest->at)
            {
                oldest = &slide;
            }
        }
        if (oldest->who != who || now - oldest->at > 400)
        {
            *oldest = Slide{who};
        }
        oldest->at = now;
        return *oldest;
    }

    int32_t whole(double& rest, float by)
    {
        rest += by;
        const double part = std::trunc(rest);
        rest -= part;
        return static_cast<int32_t>(part);
    }

    float g_slid = 0.0f;
    int32_t __cdecl slidX(const cCreature* who) { return whole(slideOf(who).x, g_slid); }
    int32_t __cdecl slidY(const cCreature* who) { return whole(slideOf(who).y, g_slid); }
    int32_t __cdecl slidLength(const cCreature* who) { return whole(slideOf(who).length, g_slid); }

    __declspec(naked) void slideXStub()         // in __ftol's place
    {
        __asm
        {
            fstp dword ptr [g_slid]
            push ecx
            push ebp
            call slidX
            add esp, 4
            pop ecx
            ret
        }
    }

    __declspec(naked) void slideYStub()
    {
        __asm
        {
            fstp dword ptr [g_slid]
            push ecx
            push ebp
            call slidY
            add esp, 4
            pop ecx
            ret
        }
    }

    __declspec(naked) void slideLengthStub()    // the length wanted in st(0), which stays; what is taken off the way left goes to esi
    {
        __asm
        {
            fst dword ptr [g_slid]
            push ebp
            call slidLength
            add esp, 4
            mov esi, eax
            ret
        }
    }

    // --- An undead dies twice: as long as it is to rise again its most health is kept, and its drop (ENG 00533C88) and its experience
    // (0053477E) wait for the second death. The Tentacles (the effect 41 of its killer, ebx) destroy its body at the first. ---
    uintptr_t g_undeadDrop = 0, g_undeadReward = 0;
    Thiscall<void*(void* stats, uint32_t effect)> g_effectOf{};

    uint32_t __cdecl risesAgain(cCreature* dead, cCreature* killer)
    {
        constexpr uint32_t kTentacles = 41;
        int32_t& most = dead->maxHealth;
        if (most && killer && g_effectOf(reinterpret_cast<uint8_t*>(killer) + kStats, kTentacles))
        {
            most = 0;
        }
        return static_cast<uint32_t>(most);
    }

    __declspec(naked) void undeadStub()
    {
        __asm
        {
            push ecx
            push edx
            push ebx
            push ebp
            call risesAgain
            add esp, 8
            pop edx
            pop ecx
            ret
        }
    }

    // --- Stomping Jump's light of a stunned creature (ENG 005009EC): its place, its time and its id were the Gladiator's (esi), not
    // the creature's (edi). ---
    uintptr_t g_stunPlace = 0, g_stunTime = 0, g_stunId = 0, g_stunIdOn = 0;
    const void* g_stunned = nullptr;

    __declspec(naked) void stunTimeStub()
    {
        __asm
        {
            mov [g_stunned], edi
            fld dword ptr [edi + 0x204]
            fsub dword ptr [edi + 0x208]
            ret
        }
    }

    __declspec(naked) void stunIdStub()
    {
        __asm
        {
            mov edi, [g_stunned]
            mov edi, [edi + 0x0C]
            push ebx
            push ecx
            jmp dword ptr [g_stunIdOn]
        }
    }

    // --- The test of an art's launch (ENG 0051D840, esi who makes it, ebp the order: its target, its art at +20h) for one on a friend: a
    // target that is none is refused (0051DE52), but for the Daemon's forms, where no target means himself (0051DE46 grants). ---
    uintptr_t g_launch = 0, g_launchDaemon = 0, g_launchRefused = 0, g_launchGranted = 0;

    bool isForm(uint32_t art) { return art == 1094 || (art >= 1097 && art <= 1100); }

    uint32_t __cdecl onHimself(const cCreature* maker, void* order)
    {
        cObjectManager* objects = cObjectManager::instance();
        if (!objects || maker != objects->hero() || isForm(at<uint16_t>(order, 0x20)))
        {
            return 0;
        }
        at<uint32_t>(order, 0) = maker->id;
        return 1;
    }

    __declspec(naked) void launchStub()
    {
        __asm
        {
            push ebp
            push esi
            call onHimself
            add esp, 8
            test eax, eax
            jz refused
            jmp dword ptr [g_launchGranted]
        refused:
            cmp dword ptr [esi + 0x10], 9
            je daemon
            jmp dword ptr [g_launchRefused]
        daemon:
            jmp dword ptr [g_launchDaemon]
        }
    }

    // --- Combos. A step on a friend goes to the hero where the target is one he may strike (ENG 004FEF3C, 00549000 thiscall: the id); a
    // dead one was neither. And a combo's first step (00542B8B, 0056AB10 thiscall on the stats: the combo, the step), without an art,
    // ended it (+2B3h the step that runs). ---
    uintptr_t g_comboFriend = 0, g_comboFirst = 0;
    Thiscall<uint8_t(const cCreature* creature, uint32_t id)> g_mayStrike{};
    Thiscall<uint32_t(void* stats, uint32_t combo, uint32_t step)> g_comboArt{};

    uint32_t __fastcall comboFriend(const cCreature* hero, void*, uint32_t id)
    {
        if (g_mayStrike(hero, id) & 0xFF)
        {
            return 1;
        }
        cObjectManager* objects = cObjectManager::instance();
        const cCreature* target = objects ? objects->creature(id) : nullptr;
        return target && !(g_alive(target) & 0xFF) ? 1 : 0;
    }

    uint32_t __fastcall comboFirst(void* stats, void*, uint32_t combo, uint32_t step)
    {
        constexpr uint32_t kSteps = 4;
        for (uint32_t i = step; i < kSteps; ++i)
        {
            if (const uint32_t art = g_comboArt(stats, combo, i); art & 0xFFFF)
            {
                at<uint8_t>(at<cCreature*>(stats, 4), 0x2B3) = static_cast<uint8_t>(i);
                return art;
            }
        }
        return g_comboArt(stats, combo, step);
    }

    // --- The Daemon's forms raise a kind of her weapon's damage by 2 per cent a level (ENG 0057B57F): the Fire Daemon the poison's
    // (the stats' +B2h) as the Poison Daemon, not the fire's (+AAh). ---
    uintptr_t g_fireForm = 0;

    constexpr const char* kShotLevel = "8A D0 6A 00 81 C2 E8 03 00 00 51 52 8D 8E A8 03 00 00 E8 ?? ?? ?? ?? 33 C0 8A 43 3A";
    constexpr const char* kArrow = "81 FD FD 0B 00 00 75 7E 85 DB 76 7A 39 1D ?? ?? ?? ?? 76 72 8B 0C DD ?? ?? ?? ?? 6A 00 68";
    constexpr const char* kFearCast = "8D 44 24 24 8B CF 50 E8 ?? ?? ?? ?? 8B 0D ?? ?? ?? ?? 6A 00 6A 00 6A 00";
    constexpr const char* kFrost = "8B 4C 24 24 8B 44 24 14 8B 11 C7 44 10 18 00 00 80 3F EB 12 81 A1 F4 01 00 00";
    constexpr const char* kHands = "8B 86 D8 01 00 00 3B C3 75 0E 8B 86 D4 01 00 00 3B C3 0F 84 ?? ?? ?? ?? 8B 0D ?? ?? ?? ?? 53 68 ?? ?? ?? ?? 68 ?? ?? ?? "
                                   "?? 53 50 E8 ?? ?? ?? ?? 50 E8 ?? ?? ?? ?? 83 C4 14 3B C3 0F 84 ?? ?? ?? ?? 8B 40 10 8B 0D ?? ?? ?? ?? 50 E8";
    constexpr const char* kGun = "6A 01 8B CD E8 ?? ?? ?? ?? 25 FF FF 00 00 83 F8 0D 0F 84 04 01 00 00 83 F8 0E 0F 84 FB 00 00 00 C7 44 24 20 00 00 00 00";
    constexpr const char* kLine = "8B 49 0C 89 4A 0C 8B CE E8 ?? ?? ?? ?? 84 C0 74 0E 39 BE 4D 02 00 00 7C";
    constexpr const char* kAlive = "8B CE E8 ?? ?? ?? ?? 84 C0 74 20 8B 4E 0C 51 8B CD E8 ?? ?? ?? ?? 56 8B CD 8B F8 E8";
    constexpr const char* kUndead = "50 E8 ?? ?? ?? ?? 84 C0 74 0E 8B 85 D4 04 00 00 85 C0 0F 85 CD 0A 00 00";
    constexpr const char* kTentacled = "8D B3 A8 03 00 00 6A 29 8B CE E8 ?? ?? ?? ?? 85 C0 0F 84 BC 01 00 00 6A 02 6A 01";
    constexpr const char* kStun = "6A 01 8D 46 18 53 50 68 30 03 00 00 E8 ?? ?? ?? ?? 3B C3 0F 84 ?? ?? ?? ?? 8B 0D ?? ?? ?? ?? 50 E8 ?? ?? ?? ?? 3B C3 89 "
                                  "44 24 34 0F 84 ?? ?? ?? ?? D9 86 04 02 00 00 D8 A6 08 02 00 00";
    constexpr const char* kLaunch = "B0 01 5F 5E 5D 5B 83 C4 44 C2 08 00 83 7E 10 09 0F 85 CE 01 00 00";
    constexpr const char* kComboFriend = "8B 55 00 8B CE 52 E8 ?? ?? ?? ?? 84 C0 74 2E 81 FB 4A 04 00 00";
    constexpr const char* kComboFirst = "66 0F B6 C0 33 DB 48 53 50 8D 8E A8 03 00 00 E8 ?? ?? ?? ?? 53 50 8B CE";
    const Sig::Entry kSigs[] = {
        {"shotArtLevel", kShotLevel, 18, Sig::Take::Match, &g_shotLevel},
        {"artOf", kShotLevel, 19, Sig::Take::Rel32, &g_artOf},
        {"multiHitArrow", kArrow, 12, Sig::Take::Match, &g_arrow},
        {"foesInLookCount", kArrow, 14, Sig::Take::Abs32, &g_foeCount},
        {"foesInLook", kArrow, 23, Sig::Take::Abs32, &g_foes},
        {"frostEnds", kFrost, 0, Sig::Take::Match, &g_frost},
        {"fearCast", kFearCast, 7, Sig::Take::Match, &g_fearCast},
        {"fearStep", "8D 44 24 68 89 4C 24 70 50 8B CD E8 ?? ?? ?? ?? 8B 0D", 11, Sig::Take::Match, &g_fearStep},
        {"runTo", kFearCast, 8, Sig::Take::Rel32, &g_run},
        {"artZones", "8B 2D ?? ?? ?? ?? 8B 1D ?? ?? ?? ?? 8B CD B8 AB AA AA 2A 2B CB 33 FF F7 E9 C1 FA 02 8B CA C1 E9 1F 03 D1 74 50", 8, Sig::Take::Abs32, &g_zones},
        {"thrownItem", "8B 86 D4 01 00 00 3B C3 75 0E 8B 86 D8 01 00 00 3B C3 0F 84 ?? ?? ?? ?? 8B 0D", 0, Sig::Take::Match, &g_thrown},
        {"thrownHand", "8B 96 D4 01 00 00 6A 01 F7 DA 1B D2 8B CE 83 C2 0D 52 E8", 0, Sig::Take::Match, &g_thrownHand},
        {"thrownText", "8B 81 D4 01 00 00 85 C0 75 0A 8B 81 D8 01 00 00 85 C0 74 44", 0, Sig::Take::Match, &g_thrownText},
        {"itemTypes", kHands, 70, Sig::Take::Abs32, &g_types},
        {"isWeapon", kHands, 76, Sig::Take::Rel32, &g_isWeapon},
        {"dwarfGun", kGun, 14, Sig::Take::Match, &g_gun},
        {"lineOfFlight", kLine, 9, Sig::Take::Rel32, &g_lineClear},
        {"aliveCreature", kAlive, 3, Sig::Take::Rel32, &g_alive},
        {"distanceTo", kAlive, 18, Sig::Take::Rel32, &g_distance},
        {"wrathTarget", "8B 8C 85 7C 01 00 00 51 8B 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? 8B F0", 0, Sig::Take::Match, &g_wrath},
        {"slideRest", "DB 85 79 03 00 00 2B CF 2B C6 8B D1", 0, Sig::Take::Match, &g_slideRest},
        {"slideStep", "DB 44 24 1C D8 CA D8 F1 E8 ?? ?? ?? ?? DB 44 24 60 8B D8 D8 CA D8 F1 E8", 8, Sig::Take::Match, &g_slideX},
        {"slideLength", "89 74 24 10 DB 44 24 10 D8 E9 D8 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? 89 85 79 03 00 00 8B 44 24 18 2B C6", 4, Sig::Take::Match,
            &g_slideLength},
        {"undeadDrop", kUndead, 10, Sig::Take::Match, &g_undeadDrop},
        {"undeadReward", "84 C0 74 0E 8B 85 D4 04 00 00 85 C0 0F 85 1F F0 FF FF", 4, Sig::Take::Match, &g_undeadReward},
        {"creatureEffectOf", kTentacled, 11, Sig::Take::Rel32, &g_effectOf},
        {"stunLight", kStun, 2, Sig::Take::Match, &g_stunPlace},
        {"stunLightId", "8B 7E 0C 53 51 53 53 83 EC 0C 89 84 24 B8 02 00 00", 0, Sig::Take::Match, &g_stunId},
        {"launchOnFriend", kLaunch, 0, Sig::Take::Match, &g_launchGranted},
        {"fireDaemonsForm", "BA 4A 04 00 00 39 50 1C 74 09 83 C0 20 3B C8 75 F4 EB 38 8D 44 24 60 56 50 52 8B CD E8", 63, Sig::Take::Match, &g_fireForm},
        {"comboOnFriend", kComboFriend, 6, Sig::Take::Match, &g_comboFriend},
        {"mayStrike", kComboFriend, 7, Sig::Take::Rel32, &g_mayStrike},
        {"comboFirstStep", kComboFirst, 15, Sig::Take::Match, &g_comboFirst},
        {"comboStepArt", kComboFirst, 16, Sig::Take::Rel32, &g_comboArt},
    };

    const char* onOff(bool on) { return on ? "on" : "off"; }
}

void ArtFixes::install()
{
    if (Sig::resolve(kSigs) != 0)
    {
        LOG("Art fixes: the code is not the expected one, the combat arts stay as they were");
        return;
    }
    const auto address = [](auto* function) { return reinterpret_cast<const void*>(function); };

    const bool bows = Patch::redirectCall(g_shotLevel, address(&shotArt));
    g_arrowAimed = g_arrow + 15;
    g_arrowFanned = g_arrow + 0x7A;
    const bool arrows = detour(g_arrow, 15, address(&arrowStub), kJump);
    g_frostDone = g_frost + 0x26;
    const bool frost = detour(g_frost, 20, address(&frostStub), kJump);
    const bool fear = Patch::redirectCall(g_fearCast, address(&runAway)) && Patch::redirectCall(g_fearStep, address(&runAway));
    const bool blades = detour(g_thrown, 16, address(&thrownStub), kCall) && detour(g_thrownHand, 6, address(&thrownHandStub), kCall) &&
        detour(g_thrownText, 16, address(&thrownTextStub), kCall);
    LOG("Art fixes: Attack with a bow {}, Multi-Hit's arrows {}, the frost's end {}, the banishing circle {}, blades thrown {}", onOff(bows),
        onOff(arrows), onOff(frost), onOff(fear), onOff(blades));

    g_gunOther = g_gun + 18;
    g_gunShoots = g_gun + (0xCA8 - 0xB9B);
    g_gunNext = g_gun + (0xC40 - 0xB9B);
    g_gunEnds = g_gun + (0xC83 - 0xB9B);
    const bool guns = detour(g_gun, 18, address(&gunStub), kJump);
    const bool wrath = detour(g_wrath, 7, address(&wrathStub), kCall);
    g_slideY = g_slideX + 15;
    constexpr uint8_t kNoRest[] = {0xD9, 0xEE, 0x90, 0x90, 0x90, 0x90};         // fldz
    const bool slides = Patch::verify(g_slideY, {0xE8}) && Patch::write(g_slideRest, kNoRest, sizeof(kNoRest)) &&
        Patch::redirectCall(g_slideX, address(&slideXStub)) && Patch::redirectCall(g_slideY, address(&slideYStub)) &&
        detour(g_slideLength, 23, address(&slideLengthStub), kCall);
    const bool undead = detour(g_undeadDrop, 6, address(&undeadStub), kCall) && detour(g_undeadReward, 6, address(&undeadStub), kCall);
    g_stunTime = g_stunPlace + (0xA1B - 0x9EC);
    g_stunIdOn = g_stunId + 5;
    const bool stuns = Patch::value<uint8_t>(g_stunPlace + 1, 0x47) && detour(g_stunTime, 12, address(&stunTimeStub), kCall) &&
        detour(g_stunId, 5, address(&stunIdStub), kJump);
    LOG("Art fixes: the Dwarf's guns {}, his Wrath's last shot {}, kicks {}, Tentacles' undead {}, stunned ones' light {}", onOff(guns),
        onOff(wrath), onOff(slides), onOff(undead), onOff(stuns));

    g_launch = g_launchGranted + 12;
    g_launchDaemon = g_launch + 10;
    g_launchRefused = g_launchDaemon + 0x1CE;
    const bool guards = detour(g_launch, 10, address(&launchStub), kJump);
    const bool friends = Patch::redirectCall(g_comboFriend, address(&comboFriend));
    const bool firsts = Patch::redirectCall(g_comboFirst, address(&comboFirst));
    const bool form = Patch::verify(g_fireForm, {0xD8, 0x85, 0xB2, 0x00, 0x00, 0x00, 0xD9, 0x9D, 0xB2, 0x00, 0x00, 0x00}) &&
        Patch::value<uint8_t>(g_fireForm + 2, 0xAA) && Patch::value<uint8_t>(g_fireForm + 8, 0xAA);
    LOG("Art fixes: protections on the hero {}, in combos {}, combos with empty places {}, the Fire Daemon's fire {}", onOff(guards), onOff(friends),
        onOff(firsts), onOff(form));
}

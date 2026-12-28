#include "game/hero_remarks.h"

#include "dice.h"
#include "game/towns.h"
#include "log.h"
#include "patch.h"
#include "sacred/address.h"
#include "sacred/object.h"
#include "sig.h"

#include <cstdint>

namespace
{
    // NOARMOR and NOWEAPON (ENG 0056DCE0, 0056DE47, in the strike): the shares of the damage let through, physical
    // [esp+20h], fire [esp+1Ch], magic [esp+14h], poison [esp+28h]; the remark names fire where twice its share passes
    // the physical's, magic and poison where three times the fire's share does (`fld [esp+1Ch]; fmul 3.0; fcomp
    // [esp+20h]` after testing their own share for 0). Each reads its own share now (the fld's disp8).
    // The magic's and the poison's tests of each remark: `fld [esp+own]; fcomp 0.0; fnstsw; test ah, 40h; jnz; fld
    // [esp+1Ch]; fmul 3.0; fcomp [esp+20h]; fnstsw; test ah, 41h; jnz; fld [esp+...]; fcomp [esp+...]; fnstsw; test ah,
    // (01h NOARMOR / 41h NOWEAPON); jnz / jz`.
#define SB_SHARE_TEST(own, last, jump)                                                                                \
    "D9 44 24 " own " D8 1D ?? ?? ?? ?? DF E0 F6 C4 40 75 ?? D9 44 24 1C D8 0D ?? ?? ?? ?? D8 5C 24 20 DF E0 F6 C4 41 " \
    "75 ?? D9 84 24 " last " 00 00 00 D8 9C 24 ?? 01 00 00 DF E0 F6 C4 " jump
    constexpr uint16_t kShareDisp = 20;     // the disp8 of the `fld [esp+1Ch]`
    struct Share
    {
        const char* name;
        uint8_t own;
        uintptr_t at;
    };
    Share g_shares[] = {
        {"NOARMOR magic", 0x14, 0},
        {"NOARMOR poison", 0x28, 0},
        {"NOWEAPON magic", 0x14, 0},
        {"NOWEAPON poison", 0x28, 0},
    };

    // The region's remarks (cMSS::receive_event's case 9/0x30, ENG 0067C32B): the value 2 (too weak) picks the class's
    // lines by `rand() % 6` (jump table ENG 00684C58); the Gladiator's (0067C3DE) sends the roll 0 to his first "too
    // strong" line (0067C9F6, `je`), which the compiler merged with it: the source named that line there. The roll 0
    // plays his REGIONTOOWEAK_01_GLAD now, as the rolls 1 to 5 play theirs: `mov cx, [ebp+0AF40h]; mov edx,
    // [ebp+8Ch]; push 0; push ecx; push edx; push name; jmp play` (the play: `mov ecx, ebp; call cMSS::playLine`).
    constexpr const char* kGladiatorTooWeak =
        "66 8B 85 42 AF 00 00 48 83 F8 08 0F 87 ?? ?? ?? ?? FF 24 85 ?? ?? ?? ?? 85 D2 0F 84 ?? ?? ?? ?? 83 FA 01 75 ?? "
        "66 8B 8D 40 AF 00 00 8B 95 8C 00 00 00 6A 00 51 52 68 ?? ?? ?? ?? E9";
    constexpr uint16_t kRollZeroJump = 26;
    uintptr_t g_tooWeak = 0, g_playTail = 0;
    const char* g_tooWeakFirst = "SOUND_FX_REGIONTOOWEAK_01_GLAD";

    // REGIONPACIFIED (ENG 006268B5, the world view's pass as the hero's area changes): `push area; call areas; mov
    // ecx, eax; call isPacified` for the area before (not pacified) and the new one (pacified) posts (9, 0x35). The
    // table (ENG 0061D450, isPacified 0061DB10, thiscall (index), ret 4) is by region: the scripts' RegionFrei
    // pacifies the region of its number. The two calls get the area's region now (ENG 00602250, cdecl, the table
    // ENG 0095CBFC of 69 areas), as the regions' Enter does (00492CDE).
    constexpr const char* kPacified =
        "53 E8 ?? ?? ?? ?? 8B C8 E8 ?? ?? ?? ?? 84 C0 75 ?? 55 E8 ?? ?? ?? ?? 8B C8 E8 ?? ?? ?? ?? 84 C0 74";
    constexpr uint32_t kAreas = 69;
    uintptr_t g_pacifiedCalls[2] = {};
    Sacred::Thiscall<uint8_t(void* areas, uint32_t index)> g_isPacified{};
    Sacred::Cdecl<int16_t(uint32_t area)> g_regionOf{};

    // Coming to a settlement (cMSS::receive_event's case 9/0xCC, ENG 0067F7A9): `call rand; cdq; mov ecx, 12; idiv ecx` over six
    // lines about a town (0 to 5) and six about a village, whichever it is.
    uintptr_t g_settlementRoll = 0;

    const Sig::Entry kSigs[] = {
        {"settlementRoll", "E8 ?? ?? ?? ?? 99 B9 0C 00 00 00 F7 F9 83 BC 24 E0 00 00 00 01 0F 85", 0, Sig::Take::Match,
            &g_settlementRoll},
        {"noArmorMagic", SB_SHARE_TEST("14", "DC", "01 75"), kShareDisp, Sig::Take::Match, &g_shares[0].at},
        {"noArmorPoison", SB_SHARE_TEST("28", "E0", "01 75"), kShareDisp, Sig::Take::Match, &g_shares[1].at},
        {"noWeaponMagic", SB_SHARE_TEST("14", "DC", "41 74"), kShareDisp, Sig::Take::Match, &g_shares[2].at},
        {"noWeaponPoison", SB_SHARE_TEST("28", "E0", "41 74"), kShareDisp, Sig::Take::Match, &g_shares[3].at},
        {"gladiatorTooWeak", kGladiatorTooWeak, kRollZeroJump, Sig::Take::Match, &g_tooWeak},
        {"regionRemarkPlay", kGladiatorTooWeak, 60, Sig::Take::Rel32, &g_playTail},
        {"pacifiedBefore", kPacified, 8, Sig::Take::Match, &g_pacifiedCalls[0]},
        {"pacifiedNew", kPacified, 25, Sig::Take::Match, &g_pacifiedCalls[1]},
        {"areaIsPacified", kPacified, 9, Sig::Take::Rel32, &g_isPacified},
        {"regionOfArea", "8B 44 24 04 25 FF FF 00 00 66 0F BE 80 ?? ?? ?? ?? C3", 0, Sig::Take::Match, &g_regionOf},
    };
#undef SB_SHARE_TEST

    __declspec(naked) void gladiatorTooWeakFirst()
    {
        __asm
        {
            mov cx, word ptr [ebp + 0xAF40]
            mov edx, dword ptr [ebp + 0x8C]
            push 0
            push ecx
            push edx
            push dword ptr [g_tooWeakFirst]
            jmp dword ptr [g_playTail]
        }
    }

    int __cdecl settlementRoll()
    {
        constexpr float kUnitsPerCell = 53.66563f;
        constexpr int kLines = 6;
        auto* objects = Sacred::cObjectManager::instance();
        const Sacred::cCreature* hero = objects ? objects->hero() : nullptr;
        const Towns::Town* town = hero ? Towns::at(static_cast<int>(hero->x / kUnitsPerCell), static_cast<int>(hero->y / kUnitsPerCell))
            : nullptr;
        return (town && town->city ? 0 : kLines) + Dice::roll(kLines);
    }

    uint8_t __fastcall regionPacified(void* areas, void* edx, uint32_t area)
    {
        const uint32_t index = (area & 0xFFFF) < kAreas ? static_cast<uint32_t>(g_regionOf(area & 0xFFFF) & 0xFF) : area;
        return g_isPacified.ptr()(areas, edx, index);
    }
}

void HeroRemarks::install()
{
    if (Sig::resolve(kSigs) != 0)
    {
        LOG("Hero remarks: not all of their code is there, some remarks stay wrong");
        return;
    }
    int shares = 0;
    for (const Share& s : g_shares)
    {
        shares += Patch::verify(s.at, {0x1C}) && Patch::value<uint8_t>(s.at, s.own) ? 1 : 0;
    }
    bool gladiator = Patch::verify(g_tooWeak, {0x0F, 0x84});
    if (gladiator)
    {
        const auto to = static_cast<int32_t>(reinterpret_cast<uintptr_t>(&gladiatorTooWeakFirst) - (g_tooWeak + 6));
        gladiator = Patch::value<int32_t>(g_tooWeak + 2, to);
    }
    bool pacified = true;
    for (uintptr_t call : g_pacifiedCalls)
    {
        pacified = Patch::redirectCall(call, reinterpret_cast<const void*>(&regionPacified)) && pacified;
    }
    const bool settlements = Patch::redirectCall(g_settlementRoll, reinterpret_cast<const void*>(&settlementRoll));
    LOG("Hero remarks: armour and weapon remarks by their own kind {} of 4, the Gladiator's first too weak line {}, "
        "peace by region {}, towns and villages {}", shares, gladiator ? "on" : "off", pacified ? "on" : "off",
        settlements ? "on" : "off");
}

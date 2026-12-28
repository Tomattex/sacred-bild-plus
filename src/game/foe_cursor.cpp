#include "game/foe_cursor.h"

#include "game/hero_route.h"
#include "game/sacred_addr.h"
#include "log.h"
#include "patch.h"
#include "sacred/address.h"
#include "sacred/object.h"
#include "sacred/ui.h"
#include "sig.h"

#include <windows.h>

#include <cstdint>
#include <cstring>

namespace
{
    using namespace Sacred;

    // The engine's choice of the cursor (ENG 00611E70), over an enemy that lives: `mov ecx, edi; call holdsAGun; test al, al; je`,
    // esi the enemy, edi the hero (ENG 0054A340, thiscall; holdsABow 0054A2A0 after it).
    uintptr_t g_gunCall = 0;
    uintptr_t g_holdsAGun = 0;
    Thiscall<uint8_t(const void* creature)> g_holdsABow{};
    // The same function's end, whatever was chosen: `xor ebx, ebx; mov al, [esp+114h]`, the cursor's texture at [esp+10h], the
    // glow (the right button's art is ready and takes the target) at [esp+54h], at [esp+34h] the art's record if it is no spell.
    // The early leaves jump to the `mov`, ebx 0 already.
    uintptr_t g_glow = 0, g_glowBack = 0;
    // The cursor's draw (ENG 00655450): `push 1; push -1 (the color); push 40h; push 40h; push y; push x; push device; call draw`.
    uintptr_t g_drawCall = 0;
    Thiscall<void(void* self, void* device, int x, int y, int width, int height, uint32_t color, uint32_t)> g_draw{};
    // The way along a straight line (ENG 004FCC80, thiscall on the creature): two places (its own +18h), whom not to mind, and 1
    // for a line of flight.
    struct Place
    {
        uint32_t words[4];
    };
    Thiscall<uint8_t(const void* creature, Place from, Place to, uint32_t id, uint32_t flight)> g_lineClear{};

    constexpr const char* kChoice = "8B CF E8 ?? ?? ?? ?? 84 C0 74 33 68 ?? ?? ?? ?? E8 ?? ?? ?? ?? 8B C8 E8 ?? ?? ?? ?? 85 C0 89 44 24 10 0F 85";
    constexpr const char* kBow = "E8 ?? ?? ?? ?? E9 C8 06 00 00 8B CF E8";
    constexpr const char* kGlow = "88 44 24 54 33 DB 8A 84 24 14 01 00 00 84 C0 74 58 8B 44 24 10 3B C3 74";
    constexpr const char* kDraw = "8B 46 08 8B 56 04 6A 01 6A FF 6A 40 6A 40 50 8B 44 24 20 52 50 E8";
    constexpr const char* kLine = "8B 49 0C 89 4A 0C 8B CE E8 ?? ?? ?? ?? 84 C0 74 0E 39 BE 4D 02 00 00 7C";
    const Sig::Entry kSigs[] = {
        {"foeCursorGunCall", kChoice, 2, Sig::Take::Match, &g_gunCall},
        {"foeCursorGun", kChoice, 3, Sig::Take::Rel32, &g_holdsAGun},
        {"foeCursorBow", kBow, 13, Sig::Take::Rel32, &g_holdsABow},
        {"foeCursorGlow", kGlow, 6, Sig::Take::Match, &g_glow},
        {"cursorDrawCall", kDraw, 21, Sig::Take::Match, &g_drawCall},
        {"cursorDraw", kDraw, 22, Sig::Take::Rel32, &g_draw},
        {"straightLine", kLine, 9, Sig::Take::Rel32, &g_lineClear},
    };

    constexpr size_t kId = 0x0C, kState = 0x14, kPlace = 0x18, kFloor = 0x24;
    constexpr uint32_t kNight = 0x2000;      // in kState: the Vampiress's other form
    constexpr uint32_t kDark = 0xFF868686, kPlain = 0xFFFFFFFF;

    template <class T>
    T at(const void* object, size_t offset)
    {
        T value;
        std::memcpy(&value, static_cast<const uint8_t*>(object) + offset, sizeof(value));
        return value;
    }

    // The enemy and the hero of this frame's choice, and the color the cursor gets. The thread that draws the world.
    const void* g_foe = nullptr;
    const void* g_hero = nullptr;
    uint32_t g_color = kPlain;

    __declspec(naked) void gunStub()
    {
        __asm
        {
            mov dword ptr [g_foe], esi
            mov dword ptr [g_hero], edi
            jmp dword ptr [g_holdsAGun]
        }
    }

    bool reaches(const void* hero, const void* foe)
    {
        const bool inAir = !(at<uint32_t>(hero, kState) & kNight) && (g_holdsABow(hero) & 0xFF);     // guns are among the bows
        if (inAir)
        {
            return g_lineClear(hero, at<Place>(hero, kPlace), at<Place>(foe, kPlace), at<uint32_t>(hero, kId), 1) & 0xFF;
        }
        // Hand to hand: whether a way leads to it. Asked now and then: with none, all the land around is searched.
        static uint32_t s_foe = 0;
        static bool s_leads = true;
        static ULONGLONG s_until = 0;
        const ULONGLONG now = GetTickCount64();
        if (s_foe != at<uint32_t>(foe, kId) || now >= s_until)
        {
            s_foe = at<uint32_t>(foe, kId);
            s_leads = HeroRoute::leadsTo(static_cast<const cCreature*>(hero), at<int32_t>(foe, kPlace + 4), at<int32_t>(foe, kPlace + 8),
                at<uint8_t>(foe, kFloor));
            s_until = now + (s_leads ? 400 : 1200);
        }
        return s_leads;
    }

    uint32_t magicCursor()
    {
        static uint32_t handle = 0;
        static bool looked = false;
        if (!looked && Addr::g_pTextureNames && *Addr::g_pTextureNames && Addr::cTextureNames_find)
        {
            looked = true;
            handle = Addr::cTextureNames_find(*Addr::g_pTextureNames, "MOUSE_MAGIC.TGA");
        }
        return handle;
    }

    uint32_t __cdecl cursorFor(uint32_t chosen, const void* weaponArt, uint32_t glow)
    {
        const void* foe = g_foe;
        const void* hero = g_hero;
        g_foe = g_hero = nullptr;
        g_color = kPlain;
        if (!foe || !hero)
        {
            return chosen;
        }
        if (!weaponArt && (glow & 0xFF))
        {
            const uint32_t magic = magicCursor();
            return magic ? magic : chosen;
        }
        if (!reaches(hero, foe))
        {
            g_color = kDark;
        }
        return chosen;
    }

    __declspec(naked) void glowStub()
    {
        __asm
        {
            mov eax, [esp + 0x54]
            mov ecx, [esp + 0x34]
            mov edx, [esp + 0x10]
            push eax
            push ecx
            push edx
            call cursorFor
            add esp, 12
            mov [esp + 0x10], eax
            mov al, [esp + 0x114]
            jmp dword ptr [g_glowBack]
        }
    }

    void __fastcall draw(void* self, void*, void* device, int x, int y, int width, int height, uint32_t color, uint32_t last)
    {
        const uint32_t tint = g_color;
        g_color = kPlain;       // the menus' cursor and the windows' are drawn through here too
        g_draw(self, device, x, y, width, height, tint == kPlain ? color : tint, last);
    }
}

void FoeCursor::install()
{
    if (Sig::resolve(kSigs) != 0)
    {
        LOG("Cursor over enemies: its choice is not as expected, it stays as the game has it");
        return;
    }
    constexpr size_t kGlowSize = 7;
    g_glowBack = g_glow + kGlowSize;
    uint8_t jump[kGlowSize] = {0xE9, 0, 0, 0, 0, 0x90, 0x90};
    const auto rel = static_cast<int32_t>(reinterpret_cast<uintptr_t>(&glowStub) - (g_glow + 5));
    std::memcpy(jump + 1, &rel, sizeof(rel));
    const bool ok = Patch::redirectCall(g_drawCall, reinterpret_cast<const void*>(&draw)) && Patch::write(g_glow, jump, sizeof(jump)) &&
        Patch::redirectCall(g_gunCall, reinterpret_cast<const void*>(&gunStub));
    LOG("Cursor over enemies: the casting hand and what the hero can't reach {}", ok ? "on" : "off");
}

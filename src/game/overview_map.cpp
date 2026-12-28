#include "game/overview_map.h"

#include "game/cave_ways.h"
#include "game/ground_items.h"
#include "game/language.h"
#include "game/own_text.h"
#include "game/quest_log.h"
#include "game/sacred_addr.h"
#include "game/script_state.h"
#include "game/towns.h"
#include "game/ui_draw.h"
#include "log.h"
#include "patch.h"
#include "sacred/address.h"
#include "sacred/object.h"
#include "sacred/render.h"
#include "sig.h"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <iterator>
#include <string>

struct IDirect3DDevice7;

namespace
{
    constexpr float kUnitsPerCell = 53.66563f;

    // The map's drawing (ENG 006CCBD0, cdecl), as the overview's render (ENG 006C6C50) calls it: the device, the view's
    // rectangle, the point in its middle (the iso plane: (x - y) * 48, (x + y) * 24 for a cell), what to draw. It shows the
    // plane at a twelfth about (512, 384).
    struct LensCall
    {
        IDirect3DDevice7* device;
        uint32_t view[6];
        int32_t x, y;
        uint32_t options[8];
    };
    static_assert(sizeof(LensCall) == 0x44);
    using LensFn = void(__cdecl*)(LensCall call);
    LensFn g_lens = nullptr;
    uintptr_t g_lensCall = 0;
    // The second drawing of the window's frame, after the texts: `mov ecx, [esp+44h]; push ebp (the device); call`; the last
    // line's place is at [esp+1Ch] before the push.
    uintptr_t g_frameCall = 0, g_frame = 0;
    // The edge's arrows: `mov ebx, colors` and `cmp ebx, their end`, for the markers 0 to 2.
    uintptr_t g_arrowColors = 0, g_arrowEnd = 0;
    uint32_t g_colors[] = {0xFFFFFF00, 0xFF0000FF, 0xFFFF0000, 0xFFFFFFFF};     // the game's three and the last foe's
    // The last foe's pin on the compass: `mov dword ptr [esi+771Ch], 60000`, milliseconds.
    uintptr_t g_foeTime = 0;
    constexpr uint32_t kMinute = 60000, kDay = 24 * 60 * kMinute;
    // The quests' icons are laid out so that they don't touch (ENG 006620F0, thiscall on the layout (a box, its number, 0,
    // 0)), in boxes of 16 x 16; the title goes to the right of its box: `movsx ecx, word ptr [the box's width]`.
    struct Box
    {
        int32_t x, y;
        int16_t width, height;
    };
    using LayFn = uint32_t(__fastcall*)(void* layout, void* edx, Box* box, uint32_t number, uint32_t a, uint32_t b);
    LayFn g_lay = nullptr;
    uintptr_t g_layCall = 0, g_titleWidth = 0;

    // The region of an area (ENG 00602250), as in hero_remarks.cpp.
    Sacred::Cdecl<int16_t(uint32_t area)> g_regionOf{};

    const Sig::Entry kSigs[] = {
        {"overviewLensCall", "83 EC 18 B9 06 00 00 00 8D 74 24 68 8B FC F3 A5 55 E8 ?? ?? ?? ?? 8B 55 00 83 C4 44", 17, Sig::Take::Match,
            &g_lensCall},
        {"overviewFrameCall", "C7 84 24 FC 00 00 00 FF FF FF FF 8B 4C 24 44 55 E8 ?? ?? ?? ?? 8D 4C 24 58", 16, Sig::Take::Match,
            &g_frameCall},
        {"overviewFrame", "C7 84 24 FC 00 00 00 FF FF FF FF 8B 4C 24 44 55 E8 ?? ?? ?? ?? 8D 4C 24 58", 17, Sig::Take::Rel32, &g_frame},
        {"overviewArrowColors", "BB ?? ?? ?? ?? 03 F8 03 F0 B8 10 00 00 00", 1, Sig::Take::Match, &g_arrowColors},
        {"overviewArrowEnd", "83 C3 04 47 81 FB ?? ?? ?? ?? 0F 8C 90 FC FF FF", 6, Sig::Take::Match, &g_arrowEnd},
        {"questFoePinTime", "C7 86 1C 77 00 00 60 EA 00 00", 6, Sig::Take::Match, &g_foeTime},
        {"questIconLay", "8B 04 B2 55 55 8D 4C 24 58 50 51 8D 8C 24 18 01 00 00 E8", 18, Sig::Take::Match, &g_layCall},
        {"questTitlePlace", "0F BF 4C 24 58 66 8B AC 24 84 00 00 00", 0, Sig::Take::Match, &g_titleWidth},
        {"overviewRegionOfArea", "8B 44 24 04 25 FF FF 00 00 66 0F BE 80 ?? ?? ?? ?? C3", 0, Sig::Take::Match, &g_regionOf},
    };

    // The quests' titles and the lines at the top left, as the game writes them. The settlements' names are in the titles' font.
    constexpr uint16_t kTitleFont = 2, kLineFont = 3;
    constexpr uint32_t kNameColor = 0xFFFFFFFF, kLineColor = 0xFFFFFF80;
    // The window's inside: (162, 120), 700 x 525.
    constexpr float kLeft = 166.0f, kTop = 124.0f, kRight = 858.0f, kBottom = 641.0f;

    // The game's mark of a creature on this map (ENG 006CEFB8): this texture in the creature's color, 6 x 6.
    void dot(IDirect3DDevice7* device, float x, float y, uint32_t color)
    {
        using namespace Sacred;
        static const uint32_t s_handle = Addr::g_pTextureNames && *Addr::g_pTextureNames && Addr::cTextureNames_find
            ? Addr::cTextureNames_find(*Addr::g_pTextureNames, "WORLDMAP_WAYPOINT.TGA") : 0;
        cTextureManager* textures = s_handle ? cTextureManager::instance() : nullptr;
        cTexture* texture = textures ? textures->get(s_handle) : nullptr;
        if (texture && texture->surface)
        {
            constexpr float kHalf = 3.0f, kAll[] = {0.0f, 0.0f, 1.0f, 1.0f};
            UiDraw::quad(device, texture->surface, x - kHalf, y - kHalf, x + kHalf, y + kHalf, kAll, color);
        }
    }

    void __cdecl lens(LensCall call)
    {
        g_lens(call);
        for (const GroundItems::Valuable& item : GroundItems::valuables())
        {
            const float x = ((item.x - item.y) * 48.0f - static_cast<float>(call.x)) / 12.0f + 512.0f;
            const float y = ((item.x + item.y) * 24.0f - static_cast<float>(call.y)) / 12.0f + 384.0f;
            if (x >= kLeft && x <= kRight && y >= kTop && y <= kBottom && CaveWays::explored(static_cast<int>(item.x), static_cast<int>(item.y)))
            {
                dot(call.device, x, y, item.color);
            }
        }
        for (const Towns::Town& town : Towns::all())
        {
            const float x = ((town.x - town.y) * 48.0f - static_cast<float>(call.x)) / 12.0f + 512.0f;
            const float y = ((town.x + town.y) * 24.0f - static_cast<float>(call.y)) / 12.0f + 384.0f;
            if (x < kLeft || x > kRight || y < kTop || y > kBottom || !CaveWays::explored(town.x, town.y))
            {
                continue;
            }
            const std::wstring name = Language::text(town.key);
            const int width = UiDraw::textWidth(kTitleFont, name.c_str());
            if (!width)
            {
                continue;
            }
            const float half = static_cast<float>(width) / 2.0f;
            const int left = static_cast<int>(std::clamp(x - half, kLeft, std::max(kLeft, kRight - width)));
            UiDraw::text(call.device, kTitleFont, left, static_cast<int>(std::min(y - 10.0f, kBottom - 22.0f)), name.c_str(), kNameColor);
        }
    }

    // How many quests bring a region to peace: the number that its scripts' function `befriedet_rg<n>` compares its
    // variable with (the same in all 16 script sets).
    struct Peace
    {
        uint8_t region;
        uint8_t quests;
    };
    constexpr Peace kPeace[] = {{1, 5}, {2, 4}, {3, 3}, {4, 3}, {5, 3}, {6, 3}, {7, 3}, {8, 3}, {9, 3}, {10, 3}, {110, 3}, {111, 3},
        {13, 11}, {15, 3}, {16, 3}, {17, 3}, {18, 3}, {19, 3}, {20, 3}, {21, 3}, {22, 3}, {23, 2}, {24, 4}, {25, 4}};

    void __cdecl peaceLine(IDirect3DDevice7* device, const int32_t* lastLine)
    {
        auto* objects = Sacred::cObjectManager::instance();
        const Sacred::cCreature* hero = objects ? objects->hero() : nullptr;
        const uint8_t* sector = hero ? CaveWays::sectorAt(static_cast<int>(hero->x / kUnitsPerCell), static_cast<int>(hero->y / kUnitsPerCell))
            : nullptr;
        const uint8_t* info = sector ? *reinterpret_cast<const uint8_t* const*>(sector + 0x17C) : nullptr;
        constexpr uint32_t kAreas = 69;
        if (!info || info[0xD7] >= kAreas || ScriptState::networkGame())
        {
            return;
        }
        const auto region = static_cast<uint8_t>(g_regionOf(info[0xD7]));
        const auto peace = std::ranges::find(kPeace, region, &Peace::region);
        if (peace == std::end(kPeace))
        {
            return;
        }
        char name[32];
        std::snprintf(name, sizeof(name), "befriedet_rg%d", region);
        const int32_t* done = ScriptState::var(name);
        wchar_t line[160];
        std::swprintf(line, std::size(line), OwnText::get(OwnText::Id::regionPeace), std::clamp<int>(done ? *done : 0, 0, peace->quests),
            static_cast<int>(peace->quests));
        UiDraw::text(device, kLineFont, lastLine[0], lastLine[1] + 25, line, kLineColor);
    }

    __declspec(naked) void frameStub()
    {
        __asm
        {
            pushad
            lea eax, [esp + 0x20 + 8 + 0x1C]    // the last line's place, over the return address and the device
            push eax
            push dword ptr [esp + 0x24 + 4]     // the device
            call peaceLine
            add esp, 8
            popad
            jmp dword ptr [g_frame]
        }
    }

    uint32_t __fastcall lay(void* layout, void* edx, Box* box, uint32_t number, uint32_t a, uint32_t b)
    {
        const int width = UiDraw::textWidth(kTitleFont, QuestLog::title(number).c_str());
        if (width > 0)
        {
            box->width = static_cast<int16_t>(std::min(box->width + 12 + width, 600));
            box->height = static_cast<int16_t>(std::max<int>(box->height, 20));
        }
        return g_lay(layout, edx, box, number, a, b);
    }

    template <class F>
    bool takeCall(uintptr_t site, F& original, const void* ours)
    {
        if (!Patch::verify(site, {0xE8}))
        {
            return false;
        }
        int32_t rel;
        std::memcpy(&rel, reinterpret_cast<const void*>(site + 1), sizeof(rel));
        original = reinterpret_cast<F>(site + 5 + rel);
        return Patch::redirectCall(site, ours);
    }
}

void OverviewMap::install()
{
    if (Sig::resolve(kSigs) != 0 || !ScriptState::resolve())
    {
        LOG("Overview map: its code is not the expected one, the map stays as it was");
        return;
    }
    const bool names = takeCall(g_lensCall, g_lens, reinterpret_cast<const void*>(&lens));
    const bool peace = Patch::redirectCall(g_frameCall, reinterpret_cast<const void*>(&frameStub));
    // The end first: until the colors are ours too, the loop would run past the game's three.
    const uint32_t colors = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(g_colors));
    const bool arrows = Patch::value<uint32_t>(g_arrowEnd, colors + sizeof(g_colors)) && Patch::value<uint32_t>(g_arrowColors, colors);
    const bool foe = Patch::imm32(g_foeTime, kMinute, kDay);
    // The title stays 16 right of its icon, whatever the box: mov ecx, 16.
    const uint8_t sixteen[] = {0xB9, 0x10, 0x00, 0x00, 0x00};
    const bool titles = takeCall(g_layCall, g_lay, reinterpret_cast<const void*>(&lay)) &&
        Patch::write(g_titleWidth, sixteen, sizeof(sixteen));
    LOG("Overview map: settlements' names {}, regions' quests {}, the last foe's arrow {} and pin {}, titles apart {}", names ? "on" : "off",
        peace ? "on" : "off", arrows ? "on" : "off", foe ? "on" : "off", titles ? "on" : "off");
}

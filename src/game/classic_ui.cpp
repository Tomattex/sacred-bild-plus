#include "game/classic_ui.h"

#include "config/ui.h"
#include "game/classic_textures.h"
#include "game/sacred_addr.h"
#include "log.h"
#include "patch.h"
#include "sacred/ui.h"
#include "sig.h"

#include <windows.h>

#include <cmath>
#include <cstdint>
#include <cstring>
#include <iterator>
#include <string>

// Sacred Gold still has Sacred's own interface from before Underworld (the gold and green HUD, the old menu
// backgrounds), behind a check of the game settings that is `xor al, al; ret` there (ENG 0081F5E0, a thiscall on
// 0182EE78). The UI manager's constructor passes it to the switch of its 33 textures (GUI_main_05 or
// GUI_main_05_OLD, gui_uw_option1 or gui_option1, ...); the main menu's background and some HUD layouts ask it too.
namespace
{
    namespace Addr = Sacred::Addr;

    uintptr_t g_classicCheck = 0, g_switchCall = 0, g_switch = 0, g_firstImage = 0, g_endImage = 0;
    // The call in cUI_Manager's constructor (ENG 00756D03): `mov ecx, settings; call check; push eax; mov ecx, ebp;
    // call switchTextures; push 70.0f`. The switch walks the UI images (0x54-byte records) by their texture handle:
    // `mov ebp, first; xor esi, esi; ...` to `add ebp, 54h; cmp ebp, end; jl`.
    constexpr const char* kConstructorCalls = "B9 ?? ?? ?? ?? E8 ?? ?? ?? ?? 50 8B CD E8 ?? ?? ?? ?? 68 00 00 70 42";
    const Sig::Entry kSigs[] = {
        {"classicUiCheck", kConstructorCalls, 6, Sig::Take::Rel32, &g_classicCheck},
        {"uiTextureSwitchCall", kConstructorCalls, 13, Sig::Take::Match, &g_switchCall},
        {"uiTextureSwitch", kConstructorCalls, 14, Sig::Take::Rel32, &g_switch},
        {"uiTextureSwitchFirst", "BD ?? ?? ?? ?? 33 F6 8D 7C 24 10 8D 57 20 8D 5D E0", 1, Sig::Take::Abs32, &g_firstImage},
        {"uiTextureSwitchEnd", "83 C5 54 81 FD ?? ?? ?? ?? 7C", 5, Sig::Take::Abs32, &g_endImage},
    };
    constexpr uintptr_t kImageStride = 0x54;

    // The switch's taskbar, portrait frame and bars (GUI_main_01..03_OLD) are a draft of Underworld's (silver, red
    // buttons); Sacred's own are the _OLD2 ones, which nothing else uses. GUI_main_10 (a round frame) the switch
    // leaves out; its _OLD is Sacred's.
    constexpr const char* kSacredTextures[][2] = {
        {"GUI_main_01_OLD.TGA", "GUI_main_01_OLD2.TGA"},
        {"GUI_main_02_OLD.TGA", "GUI_main_02_OLD2.TGA"},
        {"GUI_main_03_OLD.TGA", "GUI_main_03_OLD2.TGA"},
        {"GUI_main_10.TGA", "GUI_main_10_OLD.TGA"},
    };

    // What else Underworld changed outside the switch (compared with the Spanish 1.8 exe), each optional:
    // - the character screen's two lights (ENG 006F1250, the branch that screen uses): Sacred's were warm white
    //   (1, 1, 0.9) and pale blue (0.8, 0.8, 1), Underworld's are blue (0.6, 0.9, 1) and (0.65, 0.8, 1);
    // - the save and load screen's background, 12 tiles named in a table (ENG 009E4754, read at 0071F00F): Sacred's
    //   throne room GUI_Option_2_<row><column> (still in Texture.pak) instead of Underworld's UW_option_01..12.
    // - the options screen's background: Sacred's was one picture of 1024 x 1024 from the top left (GUI_Option_bg1024,
    //   a hall with a statue, still in Texture.pak), Underworld's are 12 tiles of 256 x 256 (UW_option_1_01..12) made
    //   in a loop (ENG 00718E59) as static images with texture coordinates 0..1; each tile now shows its part of
    //   Sacred's picture.
    // And one of Gold's own that only shows with the switch on: the stats window's "Attributes" header (ENG 006A8DF0,
    // text 0x479) draws its text left-aligned in the classic layout but its shadow always centered (`push 40011h`,
    // without and with the cursor over it), so the shadow stood apart; "Skills" (006A9790) aligns both alike.
    uintptr_t g_attributesHeader = 0;
    constexpr uintptr_t kAttributesShadowPushes[] = {0xD8, 0x198};
    uintptr_t g_light0 = 0, g_light1 = 0, g_saveTiles = 0, g_optionsTileCall = 0, g_staticImage = 0;
    uintptr_t g_characterSlots = 0;
    uintptr_t g_reflectionNames[3] = {};
    constexpr const char* kOptionsTileLoop = "6A 05 8B 54 24 1C 68 ?? ?? ?? ?? 55 56 83 EC 0C 8B CC 89 64 24 30 68 00 01 00 "
                                             "00 68 00 01 00 00 52 57 E8 ?? ?? ?? ?? 68 ?? ?? ?? ?? 8B CB E8";
    const Sig::Entry kExtraSigs[] = {
        // `mov ecx, settings; mov [esp+20h], eax; setne [esp+13h]; call classicCheck`
        {"attributesHeaderClassicCheck", "B9 ?? ?? ?? ?? 89 44 24 20 0F 95 44 24 13 E8", 0, Sig::Take::Match,
            &g_attributesHeader},
        {"optionsTileCall", kOptionsTileLoop, 46, Sig::Take::Match, &g_optionsTileCall},
        {"cUI_StaticImage_ctor", kOptionsTileLoop, 47, Sig::Take::Rel32, &g_staticImage},
        {"characterScreenLight0", "C7 44 24 10 9A 99 19 3F C7 44 24 14 66 66 66 3F C7 44 24 18 00 00 80 3F", 0,
            Sig::Take::Match, &g_light0},
        {"characterScreenLight1", "C7 44 24 10 66 66 26 3F C7 44 24 14 CD CC 4C 3F C7 44 24 18 00 00 80 3F", 0,
            Sig::Take::Match, &g_light1},
        // `lea ebx, [slot * 5]; shl ebx, 4`, then pushes the slot's angle, z, y and x (cUI_Character's slot setup)
        {"characterSlots", "8D 1C 9B C1 E3 04 8B 93 ?? ?? ?? ?? 52 8B 93 ?? ?? ?? ?? 52 8B 93 ?? ?? ?? ?? 52 8B 93 ?? ?? ?? ?? "
                           "52 50 E8", 29, Sig::Take::Abs32, &g_characterSlots},
        // `push name; call textureNames; mov ecx, eax; call find; push eax; call menuWater; mov ecx, eax; call
        // setReflection`: the class choice, the network's, and the screen being shown
        {"characterReflectionClass", "68 ?? ?? ?? ?? E8 ?? ?? ?? ?? 8B C8 E8 ?? ?? ?? ?? 50 E8 ?? ?? ?? ?? 8B C8 E8 ?? ?? ?? ?? "
                                     "6A 05 8D 8E E0 01 00 00", 1, Sig::Take::Match, &g_reflectionNames[0]},
        {"characterReflectionNetwork", "68 ?? ?? ?? ?? E8 ?? ?? ?? ?? 8B C8 E8 ?? ?? ?? ?? 50 E8 ?? ?? ?? ?? 8B C8 E8 ?? ?? ?? ?? "
                                       "E9 8E 01 00 00", 1, Sig::Take::Match, &g_reflectionNames[1]},
        {"characterReflectionShown", "74 03 53 EB 12 68 ?? ?? ?? ?? E8 ?? ?? ?? ?? 8B C8 E8 ?? ?? ?? ?? 50 E8", 6,
            Sig::Take::Match, &g_reflectionNames[2]},
        {"saveScreenTiles", "C7 44 24 14 00 00 00 00 B8 ?? ?? ?? ?? 33 FF 89 44 24 10 8B 44 24 10 8B 08 51 E8", 9,
            Sig::Take::Abs32, &g_saveTiles},
    };
    constexpr const char* kSacredSaveTiles[] = {
        "GUI_Option_2_00.tga", "GUI_Option_2_01.tga", "GUI_Option_2_02.tga", "GUI_Option_2_03.tga",
        "GUI_Option_2_10.tga", "GUI_Option_2_11.tga", "GUI_Option_2_12.tga", "GUI_Option_2_13.tga",
        "GUI_Option_2_20.tga", "GUI_Option_2_21.tga", "GUI_Option_2_22.tga", "GUI_Option_2_23.tga",
    };

    // The character screens' slots (ENG 009E326C, eight records of 0x50 bytes; the class choice, the heroes of a new
    // campaign, of the network games and of the export): where the figure stands in the scene, how it is turned, and the
    // slot's rect in the 1024x768 layout, which is clicked and has the name at its bottom. Sacred had six, on the rocks
    // of its cave. Underworld made them eight, on the stones of its own background, and the switch brings back the cave
    // without the places: figures hang in the air and three crowd at the right. In the cave the eight stand on its
    // six rocks: two on the left one, three on the two in the middle, one on each of the others.
    struct CharacterSlot
    {
        float x, y, z;      // to the right, towards the viewer, up
        float angle;        // degrees; suits the class the slot shows in the class choice
        float _10[3];
        float left, top, width, height;
        uint8_t _2c[0x50 - 0x2C];
    };
    static_assert(sizeof(CharacterSlot) == 0x50);
    struct CharacterPlace
    {
        float x, y, z, left, top, width, height;
    };
    constexpr CharacterPlace kUnderworldPlaces[] = {
        {-100.0f, -82.5f, -59.0f, 35, 320, 120, 320}, {-86.67f, -120.0f, -26.0f, 170, 220, 100, 290},
        {-40.0f, -92.5f, -31.0f, 300, 230, 120, 290}, {6.67f, -110.0f, -31.3f, 465, 330, 125, 200},
        {40.0f, -150.0f, -14.3f, 605, 240, 65, 230}, {66.67f, -110.0f, -34.3f, 680, 280, 75, 260},
        {100.0f, -140.0f, -20.6f, 760, 250, 90, 220}, {93.33f, -82.5f, -57.0f, 860, 345, 90, 310},
    };
    constexpr CharacterPlace kCavePlaces[] = {
        {-120.8f, -107.0f, -45.4f, 22, 297, 110, 291}, {-95.0f, -120.0f, -44.0f, 136, 300, 108, 274},
        {-66.3f, -133.0f, -32.9f, 247, 270, 108, 258}, {-29.0f, -138.0f, -27.8f, 367, 257, 110, 252},
        {7.5f, -148.0f, -28.4f, 479, 266, 110, 242}, {44.4f, -145.0f, -29.4f, 591, 267, 110, 245},
        {79.4f, -127.0f, -37.3f, 713, 281, 118, 265}, {103.9f, -98.0f, -48.6f, 845, 303, 118, 305},
    };
    // What the class choice's water mirrors is a picture (UI_CHAR_REF) with Sacred's six classes painted in at their old
    // places. Underworld has one with everything transparent in its place (UI_UW_CHAR_REF), but the exe never asks for it.
    constexpr const char* kPaintedReflection = "UI_CHAR_REF.TGA";
    constexpr const char* kNoReflection = "UI_UW_CHAR_REF.TGA";
    static_assert(std::size(kUnderworldPlaces) == Sacred::cUI_Character::slotCount &&
                  std::size(kCavePlaces) == Sacred::cUI_Character::slotCount);

    // The loading screen (dxDriver7, ENG 006468A0) blits three GDI bitmaps: a picture of 1024 x 768 and the progress
    // bar's full and empty parts. The bar's are the exe's bitmap resources, loaded at the start (ENG 00816E23:
    // `push 70h; push 71h; push hInstance; call`): Underworld's red bar 0x71 / 0x70, Sacred's blue one 0x67 / 0x66 is
    // still in the exe. The picture is a file, "PAK\" and a name from Settings.cfg (GFXLOADING, GFXSTARTUP) or
    // PAK\LOADGAME.BMP / SAVEGAME.BMP, loaded by ENG 00646B60 (thiscall (driver, path), LoadImageA): Sacred's
    // (LOADING0.BMP, the emblem on stone) Gold doesn't have, and its Settings.cfg names LoadingUW00/01.BMP, which the
    // Steam version doesn't have either, so the screen stays black. With a Sacred 1.x install the picture comes from
    // its PAK folder.
    uintptr_t g_loadingBarPushes = 0, g_loadingPicture = 0;
    const Sig::Entry kLoadingSigs[] = {
        {"loadingBarResources", "6A 70 6A 71 50 E8", 0, Sig::Take::Match, &g_loadingBarPushes},
        {"loadingPictureLoad", "56 8B F1 8B 86 00 02 00 00 85 C0 74 07 50 FF 15", 0, Sig::Take::Match, &g_loadingPicture},
    };
    using LoadPicture = uint32_t(__fastcall*)(void* driver, void* edx, const char* path);
    LoadPicture g_origLoadPicture = nullptr;
    std::string g_sacredPak;        // the 1.x install's PAK folder, ending in a backslash (ANSI, as LoadImageA takes it)

    bool sacredLoadingBar()
    {
        HMODULE exe = GetModuleHandleW(nullptr);
        return g_loadingBarPushes && FindResourceW(exe, MAKEINTRESOURCEW(0x66), MAKEINTRESOURCEW(2)) &&
               FindResourceW(exe, MAKEINTRESOURCEW(0x67), MAKEINTRESOURCEW(2)) &&
               Patch::write(g_loadingBarPushes, "\x6A\x66\x6A\x67", 4);
    }

    // The same picture of the 1.x install, else its LOADING0.BMP; the game's own if neither loads.
    uint32_t __fastcall loadPicture(void* driver, void* edx, const char* path)
    {
        const char* slash = std::strrchr(path, '\\');
        const std::string name = slash ? slash + 1 : path;
        for (const std::string& file : {g_sacredPak + name, g_sacredPak + "LOADING0.BMP"})
        {
            if (GetFileAttributesA(file.c_str()) != INVALID_FILE_ATTRIBUTES && (g_origLoadPicture(driver, edx, file.c_str()) & 0xFF))
            {
                return 1;
            }
        }
        return g_origLoadPicture(driver, edx, path);
    }

    bool sacredLoadingPicture(const std::wstring& folder)
    {
        const int size = WideCharToMultiByte(CP_ACP, WC_NO_BEST_FIT_CHARS, folder.c_str(), -1, nullptr, 0, nullptr, nullptr);
        std::string ansi(size > 0 ? size - 1 : 0, '\0');
        BOOL lossy = FALSE;
        if (size <= 1 ||
            !WideCharToMultiByte(CP_ACP, WC_NO_BEST_FIT_CHARS, folder.c_str(), -1, ansi.data(), size, nullptr, &lossy) ||
            lossy || !g_loadingPicture)
        {
            return false;
        }
        g_sacredPak = ansi + "\\PAK\\";
        if (GetFileAttributesA((g_sacredPak + "LOADING0.BMP").c_str()) == INVALID_FILE_ATTRIBUTES)
        {
            return false;
        }
        Patch::begin();
        const bool hooked = Patch::hook(g_origLoadPicture, g_loadingPicture, &loadPicture, "loading screen picture");
        return Patch::commit() && hooked;
    }

    // A tile's part of the picture: {u0, v0, u1, v1} by row and column.
    struct TileUv
    {
        float uv[3][4][4];
    };
    constexpr TileUv kOptionsTileUv = [] {
        TileUv t{};
        for (int row = 0; row < 3; ++row)
        {
            for (int column = 0; column < 4; ++column)
            {
                t.uv[row][column][0] = column * 0.25f;
                t.uv[row][column][1] = row * 0.25f;
                t.uv[row][column][2] = (column + 1) * 0.25f;
                t.uv[row][column][3] = (row + 1) * 0.25f;
            }
        }
        return t;
    }();

    // cUI_StaticImage's constructor: thiscall (name, rect, parent, texture handle, texture coordinates, flags).
    void* __fastcall optionsTile(void* self, void* edx, const char* name, Sacred::UiRect rect, void* parent,
        uint32_t texture, const float* uv, uint32_t flags)
    {
        static const uint32_t picture = Addr::g_pTextureNames && *Addr::g_pTextureNames && Addr::cTextureNames_find
                                            ? Addr::cTextureNames_find(*Addr::g_pTextureNames, "GUI_Option_bg1024.tga")
                                            : 0;
        const int column = rect.x / 256, row = rect.y / 256;
        if (picture && rect.x >= 0 && rect.y >= 0 && column < 4 && row < 3)
        {
            texture = picture;
            uv = kOptionsTileUv.uv[row][column];
        }
        using Ctor = void*(__fastcall*)(void*, void*, const char*, Sacred::UiRect, void*, uint32_t, const float*, uint32_t);
        return reinterpret_cast<Ctor>(g_staticImage)(self, edx, name, rect, parent, texture, uv, flags);
    }

    // `mov dword [esp+N], imm32` instructions: the immediate is 4 bytes in.
    bool sacredLights()
    {
        return g_light0 && g_light1 && Patch::imm32(g_light0 + 4, 0x3F19999A, 0x3F800000) &&
               Patch::imm32(g_light0 + 12, 0x3F666666, 0x3F800000) && Patch::imm32(g_light0 + 20, 0x3F800000, 0x3F666666) &&
               Patch::imm32(g_light1 + 4, 0x3F266666, 0x3F4CCCCD);
    }

    // Before the character screens are made: they take the rects then. Another table than Underworld's stays.
    bool cavePlaces()
    {
        if (!g_characterSlots)
        {
            return false;
        }
        auto* slots = reinterpret_cast<CharacterSlot*>(g_characterSlots);
        const auto same = [](float a, float b) { return std::fabs(a - b) < 0.01f; };
        for (size_t i = 0; i < std::size(kUnderworldPlaces); ++i)
        {
            const CharacterSlot& s = slots[i];
            const CharacterPlace& p = kUnderworldPlaces[i];
            if (!same(s.x, p.x) || !same(s.y, p.y) || !same(s.z, p.z) || !same(s.left, p.left) || !same(s.top, p.top) ||
                !same(s.width, p.width) || !same(s.height, p.height))
            {
                return false;
            }
        }
        for (size_t i = 0; i < std::size(kCavePlaces); ++i)
        {
            CharacterSlot s = slots[i];
            const CharacterPlace& p = kCavePlaces[i];
            s.x = p.x;
            s.y = p.y;
            s.z = p.z;
            s.left = p.left;
            s.top = p.top;
            s.width = p.width;
            s.height = p.height;
            if (!Patch::value(g_characterSlots + i * sizeof(s), s))
            {
                return false;
            }
        }
        return true;
    }

    // With the cave's places: nobody stands above the painted figures any more.
    bool noPaintedReflection()
    {
        for (const uintptr_t name : g_reflectionNames)
        {
            if (!name || std::strcmp(*reinterpret_cast<const char* const*>(name), kPaintedReflection) != 0)
            {
                return false;
            }
        }
        for (const uintptr_t name : g_reflectionNames)
        {
            Patch::value(name, reinterpret_cast<uintptr_t>(kNoReflection));
        }
        return true;
    }

    // `mov esi, [esp+74h]; mov ebx, [esp+60h]; push 40011h; push 0A0000000h` (the shadow's flags and color): 40010h
    // leaves it left-aligned like the text.
    bool attributesShadow()
    {
        if (!g_attributesHeader)
        {
            return false;
        }
        for (uintptr_t offset : kAttributesShadowPushes)
        {
            if (!Patch::verify(g_attributesHeader + offset - 8, {0x8B, 0x74, 0x24, 0x74, 0x8B, 0x5C, 0x24, 0x60, 0x68, 0x11,
                    0x00, 0x04, 0x00, 0x68, 0x00, 0x00, 0x00, 0xA0}))
            {
                return false;
            }
        }
        for (uintptr_t offset : kAttributesShadowPushes)
        {
            Patch::imm32(g_attributesHeader + offset + 1, 0x40011, 0x40010);
        }
        return true;
    }

    bool sacredSaveScreen()
    {
        if (!g_saveTiles)
        {
            return false;
        }
        for (size_t i = 0; i < std::size(kSacredSaveTiles); ++i)
        {
            const auto* name = *reinterpret_cast<const char* const*>(g_saveTiles + i * 4);
            if (std::strncmp(name, "UW_option_", 10) != 0)
            {
                return false;
            }
        }
        for (size_t i = 0; i < std::size(kSacredSaveTiles); ++i)
        {
            Patch::value(g_saveTiles + i * 4, reinterpret_cast<uintptr_t>(kSacredSaveTiles[i]));
        }
        return true;
    }

    // The main menu as Sacred 1.x had it ([UI] ClassicMenu). Gold's (cUI_MainMenu's constructor, ENG 00713670) lists
    // "Ancaria Campaign" (key UI_MAINMENU_CAMPAIGN_SACRED) and "Underworld Campaign" (UI_MAINMENU_CAMPAIGN_ADDON) above
    // Multiplayer, in rows of 32 from y 188 with the switch on (238 without); Sacred's listed "New Campaign" (text 0x410,
    // which Gold still has in every language) and no Underworld row, from y 204. Each row is a block of the constructor
    // that adds its control and counts the row.
    uintptr_t g_menuRowBase = 0, g_menuFirstText = 0, g_menuAddonKey = 0, g_menuNextRow = 0;
    const Sig::Entry kMenuSigs[] = {
        // `mov [esp+28h], 0EEh; call classicCheck; test al, al; jz; mov [esp+28h], 0BCh`
        {"mainMenuRowBase", "C7 44 24 28 EE 00 00 00 E8 ?? ?? ?? ?? 84 C0 74 08 C7 44 24 28 BC 00 00 00", 21, Sig::Take::Match,
            &g_menuRowBase},
        // the first row: `push 80605h; push eax; push key; ...; call textOfKey`
        {"mainMenuFirstText", "68 05 06 08 00 50 68 ?? ?? ?? ?? C7 84 24 44 01 00 00 09 00 00 00 C7 44 24 40 01 00 00 00 E8", 30,
            Sig::Take::Match, &g_menuFirstText},
        // the Underworld row's `push 80605h; inc esi (the row); push eax; push key`
        {"mainMenuAddonKey", "68 05 06 08 00 46 50 68 ?? ?? ?? ?? C7 84 24 44 01 00 00 15 00 00 00", 0, Sig::Take::Match,
            &g_menuAddonKey},
    };
    constexpr uintptr_t kAddonRowBefore = 0x183, kNextRowAfter = 0x171;     // from the key's push to the rows' starts

    uint32_t __stdcall newCampaignText(const char*)
    {
        return 0x410;
    }

    // In place of the Underworld row's block: what the next row takes from it as it leaves them (the window's control list
    // in [esp+24h], its child list in ebp), then on to that row.
    __declspec(naked) void skipAddonRow()
    {
        __asm
        {
            mov ecx, dword ptr [esp + 0x20]
            add ecx, 0x158
            mov dword ptr [esp + 0x24], ecx
            mov ebp, dword ptr [esp + 0x30]
            jmp dword ptr [g_menuNextRow]
        }
    }

    bool sacredMainMenu()
    {
        if (Sig::resolve(kMenuSigs) != 0)
        {
            return false;
        }
        // Both rows start alike: the previous row's `mov edx, [ecx]; call [edx+28h]`, then `push 8Ch; call operator new`.
        const uintptr_t addonRow = g_menuAddonKey - kAddonRowBefore;
        g_menuNextRow = g_menuAddonKey + kNextRowAfter;
        for (const uintptr_t row : {addonRow, g_menuNextRow})
        {
            if (!Patch::verify(row - 5, {0x8B, 0x11, 0xFF, 0x52, 0x28, 0x68, 0x8C, 0x00, 0x00, 0x00, 0xE8}))
            {
                return false;
            }
        }
        if (!Patch::verify(g_menuFirstText, {0xE8}) || !Patch::imm32(g_menuRowBase, 0xBC, 0xCC) ||
            !Patch::redirectCall(g_menuFirstText, reinterpret_cast<const void*>(&newCampaignText)))
        {
            return false;
        }
        uint8_t jump[5] = {0xE9};
        const int32_t rel = static_cast<int32_t>(reinterpret_cast<uintptr_t>(&skipAddonRow) - (addonRow + 5));
        std::memcpy(jump + 1, &rel, sizeof(rel));
        return Patch::write(addonRow, jump, sizeof(jump));
    }

    void __fastcall switchTextures(void* ui, void* edx, uint32_t classic)
    {
        reinterpret_cast<void(__fastcall*)(void*, void*, uint32_t)>(g_switch)(ui, edx, classic);
        if (!(classic & 0xFF) || !Addr::g_pTextureNames || !*Addr::g_pTextureNames || !Addr::cTextureNames_find)
        {
            return;
        }
        int changed = 0;
        for (const auto& names : kSacredTextures)
        {
            const uint32_t draft = Addr::cTextureNames_find(*Addr::g_pTextureNames, names[0]);
            const uint32_t sacred = Addr::cTextureNames_find(*Addr::g_pTextureNames, names[1]);
            for (uintptr_t image = g_firstImage; draft && sacred && image < g_endImage; image += kImageStride)
            {
                auto* handle = reinterpret_cast<uint32_t*>(image);
                if (*handle == draft)
                {
                    *handle = sacred;
                    ++changed;
                }
            }
        }
        LOG("Classic UI: {} images of the taskbar and the portrait take Sacred's textures", changed);
    }
}

void ClassicUi::install()
{
    if (!Config::ui.classic)
    {
        return;
    }
    // xor al, al -> mov al, 1
    if (Sig::resolve(kSigs) != 0 || g_firstImage >= g_endImage || !Patch::verify(g_classicCheck, {0x32, 0xC0, 0xC3}) ||
        !Patch::redirectCall(g_switchCall, reinterpret_cast<const void*>(&switchTextures)) ||
        !Patch::write(g_classicCheck, "\xB0\x01", 2))
    {
        LOG("Classic UI: the game's switch is not there, the Underworld interface stays");
        return;
    }
    Sig::resolve(kExtraSigs);
    Sig::resolve(kLoadingSigs);
    const bool lights = sacredLights(), places = cavePlaces(), reflection = places && noPaintedReflection();
    const bool saveScreen = sacredSaveScreen();
    const bool optionsScreen = g_optionsTileCall && g_staticImage &&
                               Patch::redirectCall(g_optionsTileCall, reinterpret_cast<const void*>(&optionsTile));
    const bool shadow = attributesShadow(), loadingBar = sacredLoadingBar();
    LOG("Classic UI: on (character screen lights: {}, its places: {}, its reflection: {}, save screen background: {}, options screen background: {}, "
        "attributes header shadow: {}, loading bar: {})",
        lights ? "Sacred's" : "unchanged", places ? "the cave's" : "unchanged", reflection ? "off" : "unchanged",
        saveScreen ? "Sacred's" : "unchanged", optionsScreen ? "Sacred's" : "unchanged",
        shadow ? "aligned" : "unchanged", loadingBar ? "Sacred's" : "unchanged");
    if (Config::ui.classicMenu)
    {
        LOG("Classic UI: main menu {}", sacredMainMenu() ? "as Sacred's (New Campaign, no Underworld campaign)" : "unchanged (not found)");
    }
    if (!Config::ui.classicFolder.empty())
    {
        ClassicTextures::install(Config::ui.classicFolder);
        LOG("Classic UI: loading screen picture {}", sacredLoadingPicture(Config::ui.classicFolder)
                                                         ? "from the Sacred 1.x install"
                                                         : "unchanged (no PAK\\LOADING0.BMP there)");
    }
}

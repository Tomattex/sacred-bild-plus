#include "game/classic_ui.h"

#include "config/ui.h"
#include "game/sacred_addr.h"
#include "log.h"
#include "patch.h"
#include "sig.h"

#include <cstdint>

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
    LOG("Classic UI: on");
}

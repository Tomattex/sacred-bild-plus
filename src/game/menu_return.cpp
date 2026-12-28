#include "game/menu_return.h"

#include "game/ui_state.h"
#include "log.h"
#include "patch.h"
#include "sacred/address.h"
#include "sacred/ui.h"
#include "sig.h"

#include <windows.h>

#include <atomic>
#include <cstdint>

namespace
{
    using namespace Sacred;
    using W = cUI_Manager::Window;

    // --- The pause menu. ---

    // Two of the calls of the saves' window's commands (ENG 0071CC90, thiscall (command)), which Sacred Gear knows by its bytes: a
    // button's (0071DB9F) and the Esc key's (0071D882). The command 0Ch goes back.
    uintptr_t g_buttonCall = 0, g_escapeCall = 0;
    Thiscall<uint32_t(cUI_Window2* window, uint32_t command)> g_command{};
    constexpr const char* kButton = "6A 0C 8B CE E8 ?? ?? ?? ?? C6 44 24 18 01 33 FF";
    constexpr const char* kEscape = "6A 0C E8 ?? ?? ?? ?? B0 01 C3";

    // The pause menu's opening (ENG 006BB6C0) sounds (0067A7A0, thiscall with ten values): not where it only comes back, with the sound of
    // the window that closed.
    uintptr_t g_openSoundCall = 0, g_event = 0;
    volatile bool g_quiet = false;
    constexpr const char* kOpenSound = "6A 10 6A 02 6A 0E E8 ?? ?? ?? ?? 8B C8 E8 ?? ?? ?? ?? 38 9C 24 34 01 00 00";

    __declspec(naked) void openSoundStub()
    {
        __asm
        {
            cmp g_quiet, 0
            jne quiet
            jmp dword ptr [g_event]
        quiet:
            ret 28h
        }
    }

    bool g_back = false;            // the saves' window was left by going back, not by saving or loading

    uint32_t __fastcall command(cUI_Window2* window, void*, uint32_t what)
    {
        constexpr uint32_t kBack = 0x0C;
        g_back = what == kBack;
        return g_command(window, what);
    }

    // --- The heroes' screen. ---

    // Its change of mode (0070CD50, thiscall (mode)); the deletion of a hero's file (007F0CB0, thiscall (number)), called at 00720FEB;
    // the keyboard's focus given to a control or taken (00732630, thiscall (whether)), as the list of difficulties closes (007303BE).
    uintptr_t g_mode = 0, g_deleteCall = 0, g_listCall = 0;
    using ModeFn = uint32_t(__fastcall*)(cUI_Character* screen, void* edx, uint32_t mode);
    ModeFn g_origMode = nullptr;
    Thiscall<uint32_t(void* net, uint32_t number)> g_delete{};
    Thiscall<uint32_t(cUI_Control2* control, uint32_t has)> g_focus{};
    Thiscall<uint32_t(cUI_Control2* field, const wchar_t* text)> g_setText{};
    cUI_Character* g_screen = nullptr;

    constexpr const char* kDelete = "8B 96 FC 02 00 00 42 52 E8 ?? ?? ?? ?? 8B C8 E8";
    constexpr const char* kListCloses = "6A 00 8B CD E8 ?? ?? ?? ?? 5F 5D B0 01 5B 83 C4 18 C2 04 00";
    const Sig::Entry kSigs[] = {
        {"savesButtonCall", kButton, 4, Sig::Take::Match, &g_buttonCall},
        {"savesEscapeCall", kEscape, 2, Sig::Take::Match, &g_escapeCall},
        {"savesCommand", kEscape, 3, Sig::Take::Rel32, &g_command},
        {"pauseOpenSoundCall", kOpenSound, 13, Sig::Take::Match, &g_openSoundCall},
        {"pauseOpenSound", kOpenSound, 14, Sig::Take::Rel32, &g_event},
        {"heroScreenMode", "64 A1 00 00 00 00 6A FF 68 ?? ?? ?? ?? 50 64 89 25 00 00 00 00 81 EC F4 00 00 00 53 55 56 8B F1 8B 8C 24 10 01 00 00 57", 0,
            Sig::Take::Match, &g_mode},
        {"heroDeleteCall", kDelete, 15, Sig::Take::Match, &g_deleteCall},
        {"heroDelete", kDelete, 16, Sig::Take::Rel32, &g_delete},
        {"difficultyClosesCall", kListCloses, 4, Sig::Take::Match, &g_listCall},
        {"controlFocus", kListCloses, 5, Sig::Take::Rel32, &g_focus},
        {"heroNameText", "8D 56 04 8D 8B 44 0F 00 00 52 E8 ?? ?? ?? ?? 81 C6 04 01 00 00 8D 8B 34 14 00 00 56 E8", 29, Sig::Take::Rel32, &g_setText},
    };

    uint32_t __fastcall setMode(cUI_Character* screen, void* edx, uint32_t mode)
    {
        g_screen = screen;
        const uint32_t result = g_origMode(screen, edx, mode);
        if (mode == cUI_Character::creation)
        {
            screen->selectedSlot = -1;      // nobody is chosen in it yet
        }
        return result;
    }

    uint32_t __fastcall deleted(void* net, void*, uint32_t number)
    {
        const uint32_t result = g_delete(net, number);
        if (cUI_Character* screen = g_screen)
        {
            screen->selectedSlot = -1;
            if (screen->next)
            {
                screen->next->clearFlags(cUI_Control2::enabledFlag);
            }
            if (screen->erase)
            {
                screen->erase->clearFlags(cUI_Control2::visibleFlag);
            }
            if (screen->name)
            {
                g_setText(screen->name, L"");
            }
        }
        return result;
    }

    constexpr ULONGLONG kSettled = 50;
    std::atomic<ULONGLONG> g_nameAt{0};         // when the name gets the keyboard again

    void giveName()
    {
        const ULONGLONG at = g_nameAt.load();
        cUI_Character* screen = g_screen;
        if (at && GetTickCount64() >= at)
        {
            g_nameAt = 0;
            if (screen && UiState::mode() == UiState::Mode::Menus && screen->mode == cUI_Character::classPicked && screen->name && screen->name->visible())
            {
                g_focus(screen->name, 1);
            }
        }
    }

    uint32_t __fastcall listCloses(cUI_Control2* list, void*, uint32_t has)
    {
        const uint32_t result = g_focus(list, has);
        cUI_Character* screen = g_screen;
        // The list is a part of the screen, without a parent.
        constexpr uintptr_t kPart = 0x998;
        if (screen && reinterpret_cast<uintptr_t>(list) == reinterpret_cast<uintptr_t>(screen) + kPart && screen->mode == cUI_Character::classPicked && screen->name && screen->name->visible())
        {
            g_nameAt = GetTickCount64() + kSettled;     // the click that closed the list takes it from the name yet
        }
        return result;
    }
}

void MenuReturn::frame()
{
    // The menu hides as it opens one of these windows.
    constexpr ULONGLONG kJust = 400;
    static ULONGLONG s_menu = 0;
    static W s_open = W::count;
    static bool s_fromMenu = false;
    giveName();
    if (UiState::mode() != UiState::Mode::Game)
    {
        s_menu = 0;
        s_open = W::count;
        return;
    }
    const ULONGLONG now = GetTickCount64();
    if (UiState::escapeMenu())
    {
        s_menu = now;
    }
    const W open = UiState::exclusive();
    if (open == s_open)
    {
        return;
    }
    const W closed = std::exchange(s_open, open);
    if (open != W::count)
    {
        s_fromMenu = (open == W::options || open == W::savegame) && s_menu && now - s_menu < kJust;
        g_back = false;
        return;
    }
    if (std::exchange(s_fromMenu, false) && (closed == W::options || g_back) && !UiState::escapeMenu())
    {
        if (cUI_Window2* menu = UiState::window(W::escapeMenu))
        {
            g_quiet = true;
            menu->setFlags(cUI_Control2::visibleFlag | cUI_Control2::enabledFlag);      // runs its show
            g_quiet = false;
        }
    }
}

void MenuReturn::install()
{
    if (Sig::resolve(kSigs) != 0)
    {
        LOG("Menus: not as expected, they lead where the game has them lead");
        return;
    }
    const bool pause = Patch::redirectCall(g_buttonCall, reinterpret_cast<const void*>(&command)) &&
        Patch::redirectCall(g_escapeCall, reinterpret_cast<const void*>(&command)) &&
        Patch::redirectCall(g_openSoundCall, reinterpret_cast<const void*>(&openSoundStub));
    const bool gone = Patch::redirectCall(g_deleteCall, reinterpret_cast<const void*>(&deleted));
    const bool typing = Patch::redirectCall(g_listCall, reinterpret_cast<const void*>(&listCloses));
    Patch::begin();
    const bool hooked = Patch::hook(g_origMode, g_mode, &setMode, "heroes' screen mode");
    LOG("Menus: back to the pause menu {}, deleted heroes {}, the name after the difficulty {}", pause ? "on" : "off",
        Patch::commit() && hooked && gone ? "on" : "off", typing ? "on" : "off");
}

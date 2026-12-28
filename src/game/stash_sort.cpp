#include "game/stash_sort.h"

#include "game/containers.h"
#include "game/script_state.h"
#include "log.h"
#include "patch.h"
#include "sacred/address.h"
#include "sacred/mouse.h"
#include "sacred/ui.h"
#include "sig.h"

#include <windows.h>

#include <cstddef>
#include <cstring>

struct IDirect3DDevice7;

namespace
{
    using namespace Sacred;

    // The chest's window (ENG 006ACFC0 its events, 006ACC00 its drawing), its container at +158h, and the container's own sorting
    // (005DB6B0, thiscall (by rows or by columns), as the backpack's button calls it).
    uintptr_t g_event = 0, g_render = 0;
    using EventFn = uint32_t(__fastcall*)(cUI_Window2* window, void* edx, cEvent* event);
    using RenderFn = uint32_t(__fastcall*)(cUI_Window2* window, void* edx, IDirect3DDevice7* device);
    EventFn g_origEvent = nullptr;
    RenderFn g_origRender = nullptr;
    Thiscall<uint32_t(cContainer* container, uint32_t byColumns)> g_sort{};
    // A control's tooltip: the text's id once the cursor has rested on it, else 0 (007327B0); the manager shows it (0075B430).
    Thiscall<uint32_t(cUI_Control2* control)> g_hint{};
    Thiscall<uint32_t(cUI_Manager* manager, int x, int y, uint32_t text, uint32_t object, uint32_t flags, uint32_t show)> g_showHint{};
    constexpr const char* kHint = "8B CE E8 ?? ?? ?? ?? 8B F8 85 FF 74 33 8D 44 24 0C 8B CE 50 E8 ?? ?? ?? ?? 8B 4C 24 10 8B 44 24 0C 6A 01 6A 0B 6A 00 "
                                  "83 C1 18 83 C0 3C 57 51 50 89 44 24 24 E8 ?? ?? ?? ?? 8B C8 E8";
    const Sig::Entry kSigs[] = {
        {"chestEvent", "6A FF 68 ?? ?? ?? ?? 64 A1 00 00 00 00 50 64 89 25 00 00 00 00 81 EC 9C 00 00 00 53 55 56 57 8B BC 24 BC 00 00 00 8B F1 57 E8 "
                       "?? ?? ?? ?? 88 44 24 13 8B 07 8B CF FF 50 04 33 ED 83 F8 05", 0, Sig::Take::Match, &g_event},
        {"chestRender", "64 A1 00 00 00 00 6A FF 68 ?? ?? ?? ?? 50 64 89 25 00 00 00 00 83 EC 1C 55 56 57 8B F9 F6 47 10 01 0F 84 ?? ?? ?? ?? E8 ?? ?? ?? ?? "
                        "8B 70 04 8B 68 08", 0, Sig::Take::Match, &g_render},
        {"containerSort", "6A FF 68 ?? ?? ?? ?? 64 A1 00 00 00 00 50 64 89 25 00 00 00 00 81 EC 78 0E 00 00 53 55 8B D9", 0, Sig::Take::Match, &g_sort},
        {"controlHint", kHint, 3, Sig::Take::Rel32, &g_hint},
        {"managerShowHint", kHint, 60, Sig::Take::Rel32, &g_showHint},
    };

    // The button is a copy of the backpack's (inventory +158h), a control of the game's own: it lights up under the cursor, clicks, and
    // its arrow turns with each use (checked: down, not checked: to the right), which is the direction that it sorts in next.
    constexpr size_t kBackpackButton = 0x158;
    alignas(8) uint8_t g_memory[sizeof(cUI_Button2)] = {};
    const void *g_owner = nullptr, *g_model = nullptr;      // the chest's and the backpack's windows that it was made for

    cContainer* containerOf(const cUI_Window2* window)
    {
        cContainer* container;
        std::memcpy(&container, reinterpret_cast<const uint8_t*>(window) + 0x158, sizeof(container));
        return container;
    }

    // On the frame at the grid's lower right corner; nullptr without the backpack's.
    cUI_Button2* buttonOf(cUI_Window2* window, const cContainer* container)
    {
        cUI_Manager* manager = cUI_Manager::instance();
        const auto* inventory = manager ? reinterpret_cast<const uint8_t*>(manager->inventory()) : nullptr;
        if (!inventory)
        {
            g_owner = nullptr;      // back in the menus: the next game makes new windows
            return nullptr;
        }
        auto* button = reinterpret_cast<cUI_Button2*>(g_memory);
        if (g_owner != window || g_model != inventory)
        {
            std::memcpy(g_memory, inventory + kBackpackButton, sizeof(g_memory));
            button->parent = window;
            button->flags = (button->flags & ~cUI_Control2::checkedFlag) | cUI_Control2::visibleFlag | cUI_Control2::enabledFlag;
            g_owner = window;
            g_model = inventory;
        }
        const UiRect frame = window->absoluteRect();
        button->x = container->left + container->columns * 32 - button->width - 8 - frame.x;
        button->y = container->top + container->rows * 32 - 9 - frame.y;
        return button;
    }

    uint32_t __fastcall event(cUI_Window2* window, void* edx, cEvent* event)
    {
        cContainer* container = window->visible() ? containerOf(window) : nullptr;
        const cEventMouse* mouse = container ? cEventMouse::of(event) : nullptr;
        cUI_Button2* button = mouse ? buttonOf(window, container) : nullptr;
        if (!button || !(button->vtable->isInside(button, nullptr, mouse->x, mouse->y) & 0xFF))
        {
            return g_origEvent(window, edx, event);
        }
        const cMouse* cursor = cMouse::instance();
        if (event->kind() == 2 && cursor && !cursor->heldItem)
        {
            // In a network game each item tells the others where it goes.
            constexpr ULONGLONG kRest = 2000;
            static ULONGLONG s_last = 0;
            const ULONGLONG now = GetTickCount64();
            if (!ScriptState::networkGame() || now - s_last >= kRest)
            {
                s_last = now;
                button->vtable->receiveEvent(button, nullptr, event);
                g_sort(container, button->checked() ? 1 : 0);
            }
        }
        return 1;
    }

    uint32_t __fastcall render(cUI_Window2* window, void* edx, IDirect3DDevice7* device)
    {
        const uint32_t result = g_origRender(window, edx, device);
        const cContainer* container = window->visible() ? containerOf(window) : nullptr;
        if (cUI_Button2* button = container ? buttonOf(window, container) : nullptr)
        {
            button->vtable->render(button, nullptr, device);
            if (const uint32_t text = g_hint(button))
            {
                constexpr uint32_t kFlags = 0x0B;
                const UiRect at = button->absoluteRect();
                g_showHint(cUI_Manager::instance(), at.x + 0x3C, at.y + 0x18, text, 0, kFlags, 1);
            }
        }
        return result;
    }
}

void StashSort::install()
{
    if (Sig::resolve(kSigs) != 0)
    {
        LOG("Stash: its window is not as expected, no button to sort it");
        return;
    }
    Patch::begin();
    const bool hooked = Patch::hook(g_origEvent, g_event, &event, "chest event") && Patch::hook(g_origRender, g_render, &render, "chest render");
    LOG("Stash: a button to sort it {}", Patch::commit() && hooked ? "on" : "off");
}

#include "game/portraits.h"

#include "game/language.h"
#include "game/ui_anchor.h"
#include "game/ui_canvas.h"
#include "game/ui_state.h"
#include "log.h"
#include "patch.h"
#include "sacred/address.h"
#include "sacred/mouse.h"
#include "sacred/object.h"
#include "sacred/ui.h"
#include "sig.h"

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <string>

namespace
{
    using namespace Sacred;

    template <class T>
    T at(const void* base, size_t offset)
    {
        T value;
        std::memcpy(&value, static_cast<const uint8_t*>(base) + offset, sizeof(value));
        return value;
    }

    // The column's window (ENG 006D70F0 its drawing, 006D6C70 its events): the hero's entry at +154h, four followers' after it, 194h
    // bytes each: the creature's id, the portrait's picture (a control) at +4, and pointers to controls: the ring and its filling at +FCh
    // and +100h, the bars of the experience and the horse at +104h to +110h.
    constexpr size_t kEntries = 0x154, kEntry = 0x194, kPicture = 0x04, kControls = 0xFC;
    constexpr int kFollowers = 4, kParts = 6;
    // The hero's followers: nine bytes each, the id and at +8 whether he hired the creature.
    constexpr size_t kList = 0x39C, kFollower = 9, kHired = 8, kMost = 100;

    uintptr_t g_filled = 0;             // `xor esi, esi; add edi, 2E8h`, once the followers' entries are filled
    uintptr_t g_events = 0;
    using EventFn = uint32_t(__fastcall*)(cUI_Window2* window, void* edx, cEvent* event);
    EventFn g_origEvent = nullptr;
    uintptr_t g_signsCall = 0, g_signs = 0;
    struct String
    {
        const wchar_t *begin, *end, *room;
    };
    Thiscall<uint32_t(cUI_Manager* manager, int x, int y, const String* text, uint32_t object, uint32_t flags, uint32_t show)> g_tooltip{};

    constexpr const char* kSigns = "83 C1 38 50 8B 84 24 A4 01 00 00 83 C2 04 51 52 50 8B CF E8";
    const Sig::Entry kSigs[] = {
        {"portraitsFilled", "33 F6 81 C7 E8 02 00 00 5D 83 3F 00 74 12 8B 44 24 18", 0, Sig::Take::Match, &g_filled},
        {"portraitsEvent", "64 A1 00 00 00 00 6A FF 68 ?? ?? ?? ?? 50 64 89 25 00 00 00 00 83 EC 54 53 8B D9 55 56 8A 43 10", 0, Sig::Take::Match, &g_events},
        {"weaponSignsCall", kSigns, 19, Sig::Take::Match, &g_signsCall},
        {"weaponSigns", kSigns, 20, Sig::Take::Rel32, &g_signs},
        {"portraitsTooltip", "8B 91 28 01 00 00 66 8B 41 54 56 8B B1 24 01 00 00 2B D6 25 FF FF 00 00 C1 FA 02 3B C2 73 ?? 8B CE 8B 34 81 85 F6 74 ?? 57 6A "
                             "FF 8B CE E8 ?? ?? ?? ?? 8B 7C 24 1C 8B CE 57 E8 ?? ?? ?? ?? F7 C7 00 80 00 00 5F 74 04 6A 07 EB 02 6A 01",
            0, Sig::Take::Match, &g_tooltip},
    };

    // --- Those who weren't hired. ---

    // Calls back with each follower that has a living creature, until it answers true.
    template <class F>
    void eachFollower(const cCreature* hero, F&& take)
    {
        cObjectManager* objects = cObjectManager::instance();
        const auto begin = at<uintptr_t>(hero, kList), end = at<uintptr_t>(hero, kList + 4);
        const size_t count = objects && begin && end > begin ? std::min((end - begin) / kFollower, kMost) : 0;
        for (size_t i = 0; i < count; ++i)
        {
            const void* follower = reinterpret_cast<const void*>(begin + i * kFollower);
            const cCreature* creature = objects->creature(at<uint32_t>(follower, 0));
            if (creature && creature->health > 0 && take(creature, at<uint8_t>(follower, kHired) != 0))
            {
                return;
            }
        }
    }

    // `place`: where the next follower's id goes.
    void __cdecl fill(uint8_t* window, const cCreature* hero, uint8_t* place)
    {
        const uint8_t* end = window + kEntries + (1 + kFollowers) * kEntry;
        eachFollower(hero, [&](const cCreature* creature, bool hired)
        {
            if (place >= end)
            {
                return true;
            }
            if (!hired)
            {
                std::memcpy(place, &creature->id, sizeof(creature->id));
                place += kEntry;
            }
            return false;
        });
    }

    __declspec(naked) void filledStub()
    {
        __asm
        {
            push dword ptr [esp + 18h]      // [esp + 14h] of the drawing, over the return address
            push esi
            push edi
            call fill
            add esp, 0Ch
            xor esi, esi
            add edi, 2E8h
            ret
        }
    }

    // --- Clicks. ---

    bool inside(cUI_Control2* control, const cEventMouse* mouse)
    {
        return control && (control->vtable->isInside(control, nullptr, mouse->x, mouse->y) & 0xFF);
    }

    uint32_t __fastcall event(cUI_Window2* window, void* edx, cEvent* event)
    {
        constexpr uint32_t kPressed = 2;
        auto* bytes = reinterpret_cast<uint8_t*>(window);
        const cEventMouse* mouse = window->visible() && event->kind() == kPressed ? cEventMouse::of(event) : nullptr;
        cObjectManager* objects = mouse ? cObjectManager::instance() : nullptr;
        const cCreature* hero = objects ? objects->hero() : nullptr;
        if (!hero)
        {
            return g_origEvent(window, edx, event);
        }
        // The game takes a companion's weapon off by a click and gives them what the cursor holds: nothing for a summoned creature.
        for (int i = 1; i <= kFollowers; ++i)
        {
            uint8_t* entry = bytes + kEntries + i * kEntry;
            const uint32_t id = at<uint32_t>(entry, 0);
            if (id && inside(reinterpret_cast<cUI_Control2*>(entry + kPicture), mouse))
            {
                bool summoned = false;
                eachFollower(hero, [&](const cCreature* creature, bool hired)
                {
                    summoned = creature->id == id && !hired;
                    return creature->id == id;
                });
                if (summoned)
                {
                    return 1;
                }
            }
        }
        const uint32_t taken = g_origEvent(window, edx, event);
        if (taken & 0xFF)
        {
            return taken;
        }
        for (int i = 0; i <= kFollowers; ++i)
        {
            uint8_t* entry = bytes + kEntries + i * kEntry;
            if (!at<uint32_t>(entry, 0))
            {
                continue;
            }
            bool on = i == 0 && inside(reinterpret_cast<cUI_Control2*>(entry + kPicture), mouse);
            for (int part = 0; part < kParts && !on; ++part)
            {
                on = inside(at<cUI_Control2*>(entry, kControls + part * 4), mouse);
            }
            if (on)
            {
                return taken | 1;
            }
        }
        return taken;
    }

    // --- The signs of the kinds of damage. ---

    // Two weapons' shares of each of the four kinds (255 the whole), and what the signs' drawing gets for how solid they are: their sum,
    // which the game kept in a byte.
    void __cdecl addShares(const uint8_t (*shares)[2], uint32_t* solid)
    {
        for (int i = 0; i < 4; ++i)
        {
            solid[i] = std::min(255u, uint32_t{shares[i][0]} + shares[i][1]);
        }
    }

    __declspec(naked) void signsStub()
    {
        __asm
        {
            push ecx
            lea eax, [esp + 4 + 4 + 24h + 1Ch]      // the shares at [esp + 1Ch] of the caller, over its nine values
            lea edx, [esp + 4 + 4 + 0Ch]            // the fourth of these to the seventh
            push edx
            push eax
            call addShares
            add esp, 8
            pop ecx
            jmp dword ptr [g_signs]
        }
    }
}

void Portraits::requestTooltip(cUI_Manager* manager)
{
    cUI_Taskbar2* taskbar = g_tooltip && manager && UiState::shown(cUI_Manager::Window::taskbar) ? manager->taskbar() : nullptr;
    cObjectManager* objects = cObjectManager::instance();
    const cCreature* hero = taskbar && objects ? objects->hero() : nullptr;
    const cMouse* mouse = cMouse::instance();
    if (!hero || !mouse || !taskbar->levelUpButton.visible() || UiState::escapeMenu() ||
        UiState::shown(cUI_Manager::Window::stats))      // its place is the X then that closes the hero's window
    {
        return;
    }
    UiCanvas::Frame frame{};
    UiAnchor::frame(taskbar, frame);
    const UiRect at_ = taskbar->levelUpButton.absoluteRect();
    const float x = mouse->x - frame.x, y = mouse->y - frame.y;
    if (x < at_.x || x >= at_.x + at_.width || y < at_.y || y >= at_.y + at_.height)
    {
        return;
    }
    // The points that wait, of the hero's stats, with the names that the hero's window has for them.
    constexpr size_t kStats = 0x3A8, kAttributes = kStats + 0x23, kSkills = kStats + 0x42;
    std::wstring text;
    for (const auto& [name, points] : {std::pair{"1145", at<uint8_t>(hero, kAttributes)}, std::pair{"1096", at<uint8_t>(hero, kSkills)}})
    {
        if (points)
        {
            text += (text.empty() ? L"" : L"\n") + Language::text(name) + L": " + std::to_wstring(points);
        }
    }
    if (!text.empty())
    {
        const UiCanvas::FrameScope scope{frame};
        const String shown{text.data(), text.data() + text.size(), text.data() + text.size() + 1};
        constexpr uint32_t kFlags = 0xB;
        g_tooltip(manager, at_.x - 130, at_.y + at_.height, &shown, 0, kFlags, 1);
    }
}

void Portraits::install()
{
    if (Sig::resolve(kSigs) != 0)
    {
        g_tooltip.address = 0;
        LOG("Portraits: not as expected, they stay as the game has them");
        return;
    }
    uint8_t code[8] = {0xE8, 0, 0, 0, 0, 0x90, 0x90, 0x90};
    const auto distance = static_cast<int32_t>(reinterpret_cast<uintptr_t>(&filledStub) - (g_filled + 5));
    std::memcpy(code + 1, &distance, sizeof(distance));
    const bool summoned = Patch::write(g_filled, code, sizeof(code));
    const bool signs = Patch::redirectCall(g_signsCall, reinterpret_cast<const void*>(&signsStub));
    Patch::begin();
    const bool hooked = Patch::hook(g_origEvent, g_events, &event, "portraits' events");
    LOG("Portraits: summoned creatures {}, clicks {}, damage signs {}", summoned ? "on" : "off", Patch::commit() && hooked ? "on" : "off", signs ? "on" : "off");
}

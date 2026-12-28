#include "game/compass_tip.h"

#include "game/cave_ways.h"
#include "game/language.h"
#include "game/own_text.h"
#include "game/quest_log.h"
#include "game/script_state.h"
#include "game/ui_anchor.h"
#include "game/ui_canvas.h"
#include "game/ui_state.h"
#include "log.h"
#include "sacred/address.h"
#include "sacred/mouse.h"
#include "sacred/object.h"
#include "sacred/ui.h"
#include "sig.h"

#include <cmath>
#include <cstdint>
#include <cwchar>
#include <iterator>
#include <string>

namespace
{
    using W = Sacred::cUI_Manager::Window;
    constexpr float kUnitsPerCell = 53.66563f;

    // Where a marker lies from the hero (ENG 004A5980, thiscall on the script manager (marker, x, y, color, teleport) -> set): 0
    // the main quest's goal, 1 the newest side quest's, 2 the player's pin, 3 a quest's nearest foe; in world units, turned by
    // 45 degrees, to the way between a cave and the world where they lie apart.
    Sacred::Thiscall<uint8_t(void* scripts, uint32_t marker, int32_t* x, int32_t* y, uint32_t* color, uint32_t teleport)> g_marker{};
    struct String
    {
        const wchar_t* begin;
        const wchar_t* end;
        const wchar_t* storage;
    };
    Sacred::Thiscall<uint32_t(Sacred::cUI_Manager* manager, int x, int y, const String* text, uint32_t object, uint32_t flags,
        uint32_t show)> g_tooltip{};
    constexpr uint32_t kTooltipFlags = 0xB;

    const Sig::Entry kSigs[] = {
        {"compassMarker", "83 EC 38 8B 44 24 48 8B 54 24 40 53 8B D9 8B 4C 24 48 55 56", 0, Sig::Take::Match, &g_marker},
        {"compassTooltip", "8B 91 28 01 00 00 66 8B 41 54 56 8B B1 24 01 00 00 2B D6 25 FF FF 00 00 C1 FA 02 3B C2 73 ?? 8B CE 8B 34 81 "
            "85 F6 74 ?? 57 6A FF 8B CE E8 ?? ?? ?? ?? 8B 7C 24 1C 8B CE 57 E8 ?? ?? ?? ?? F7 C7 00 80 00 00 5F 74 04 6A 07 EB 02 "
            "6A 01", 0, Sig::Take::Match, &g_tooltip},
    };

    // The compass's place in the taskbar's layout (the game's own hidden control UI_TB_COMPASS, and its pins about it).
    constexpr float kLeft = 454.0f, kTop = 684.0f, kRight = 570.0f, kBottom = 738.0f;
}

void CompassTip::install()
{
    if (Sig::resolve(kSigs) != 0 || !ScriptState::resolve())
    {
        g_marker.address = 0;
        LOG("Compass: the markers' code is not there, the compass has no help text");
        return;
    }
    LOG("Compass: the cursor over it tells what it points at");
}

void CompassTip::requestTooltip(Sacred::cUI_Manager* manager)
{
    if (!g_marker.address || !manager || !(manager->flags & Sacred::cUI_Manager::inGame) || UiState::mode() != UiState::Mode::Game ||
        UiState::exclusiveWindow() || UiState::escapeMenu() || !UiState::shown(W::taskbar))
    {
        return;
    }
    const Sacred::cMouse* mouse = Sacred::cMouse::instance();
    auto* objects = Sacred::cObjectManager::instance();
    const Sacred::cCreature* hero = objects ? objects->hero() : nullptr;
    UiCanvas::Frame frame{};
    UiAnchor::frame(UiState::window(W::taskbar), frame);
    if (!mouse || !hero)
    {
        return;
    }
    const float mx = mouse->x - frame.x, my = mouse->y - frame.y;
    if (mx < kLeft || mx >= kRight || my < kTop || my >= kBottom)
    {
        return;
    }
    const bool cave = CaveWays::inCave(static_cast<int>(hero->x / kUnitsPerCell), static_cast<int>(hero->y / kUnitsPerCell));
    CaveWays::Way way{};
    const bool exit = cave && CaveWays::nearestExit(static_cast<int>(hero->x / kUnitsPerCell), static_cast<int>(hero->y / kUnitsPerCell), way);
    std::wstring text;
    int lines = 0;
    for (uint32_t marker : {0u, 1u, 3u, 2u})
    {
        int32_t x = 0, y = 0;
        uint32_t color = 0;
        if (!(g_marker(ScriptState::manager(), marker, &x, &y, &color, 0) & 0xFF))
        {
            continue;
        }
        const std::wstring what = marker == 2 ? OwnText::get(OwnText::Id::compassPin) : marker == 3 ? OwnText::get(OwnText::Id::compassFoe)
                                                                                                   : QuestLog::title(QuestLog::followed(marker == 1));
        if (what.empty())
        {
            continue;
        }
        const int steps = static_cast<int>(std::lround(std::hypot(static_cast<double>(x), static_cast<double>(y)) / kUnitsPerCell));
        // In a cave the marker of a goal outside is the exit's.
        const bool toExit = exit && std::abs(steps - static_cast<int>(std::lround(std::hypot(way.x - hero->x / kUnitsPerCell,
            way.y - hero->y / kUnitsPerCell)))) <= 1;
        wchar_t distance[96];
        std::swprintf(distance, std::size(distance), OwnText::get(toExit ? OwnText::Id::compassExit : OwnText::Id::compassSteps), steps);
        text += (text.empty() ? L"" : L"\n") + what + L"\n   " + distance;
        lines += 2;
    }
    if (text.empty())
    {
        return;
    }
    UiCanvas::FrameScope scope{frame};
    const String shown{text.data(), text.data() + text.size(), text.data() + text.size()};
    constexpr int kLine = 20;
    g_tooltip(manager, static_cast<int>(kLeft) - 20, static_cast<int>(kTop) - 40 - lines * kLine, &shown, 0, kTooltipFlags, 1);
}

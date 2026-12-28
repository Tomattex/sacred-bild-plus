#include "game/enemy_panel.h"

#include "config/ui.h"
#include "game/ui_anchor.h"
#include "game/ui_canvas.h"
#include "game/effects_bar.h"
#include "game/ui_draw.h"
#include "game/ui_state.h"
#include "log.h"
#include "patch.h"
#include "sacred/address.h"
#include "sacred/object.h"
#include "sacred/text.h"
#include "sacred/ui.h"
#include "sig.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <iterator>
#include <string>

struct IDirect3DDevice7;

namespace
{
    using namespace Sacred;
    using W = cUI_Manager::Window;

    // The engine's cursor over a living enemy fills the panel's record (ENG 00612440, esi the creature) and hands it to the UI
    // manager (ENG 0075C760, thiscall (record)), each frame: the panel shows for 0.1 s from there.
    uintptr_t g_fillCall = 0, g_fill = 0;
    // The manager's draw calls the panel's (ENG 0075C310, thiscall (device, seconds), whether it drew). It leaves at once while the
    // backpack or the players' list of a network game shows: `mov eax, [esi+84h]; test byte [eax+10h], 1; jne leave; mov ecx,
    // [esi+0C8h]; test byte [ecx+10h], 1; jne leave`.
    uintptr_t g_drawCall = 0, g_backpackTest = 0, g_listTest = 0;
    Thiscall<uint8_t(cUI_Manager* self, IDirect3DDevice7* device, float seconds)> g_draw{};
    // A creature's stats' attack and defense (ENG 0056AA10, 0056AA90, the difficulty's part included), as the character's window
    // takes them for its hit chances.
    Thiscall<float(const void* stats)> g_attack{}, g_defense{};

    constexpr const char* kFill = "50 D8 7C 24 14 D9 9C 24 AC 00 00 00 E8 ?? ?? ?? ?? 8B C8 E8";
    constexpr const char* kCaller = "C1 E8 0A 24 01 50 53 E8 ?? ?? ?? ?? 8B 74 24 10 8B CD 56 53 E8";
    constexpr const char* kPanel = "B8 18 10 00 00 E8 ?? ?? ?? ?? 56 8B F1 8B 86 84 00 00 00 F6 40 10 01 0F 85 ?? ?? ?? ?? 8B 8E C8 00 00 00 F6 41 10 "
                                   "01 0F 85";
    const Sig::Entry kSigs[] = {
        {"enemyPanelFillCall", kFill, 19, Sig::Take::Match, &g_fillCall},
        {"enemyPanelFill", kFill, 20, Sig::Take::Rel32, &g_fill},
        {"enemyPanelDrawCall", kCaller, 20, Sig::Take::Match, &g_drawCall},
        {"enemyPanelDraw", kCaller, 21, Sig::Take::Rel32, &g_draw},
        {"enemyPanelBackpack", kPanel, 23, Sig::Take::Match, &g_backpackTest},
        {"enemyPanelList", kPanel, 39, Sig::Take::Match, &g_listTest},
        {"creatureAttack", "D9 81 E6 00 00 00 8B 41 04 D8 49 5A 83 78 0C 10 76", 0, Sig::Take::Match, &g_attack},
        {"creatureDefense", "D9 81 EA 00 00 00 8B 41 04 D8 49 5E 83 78 0C 10 76", 0, Sig::Take::Match, &g_defense},
    };

    constexpr size_t kId = 0x0C, kClip = 0x64, kGuardArt = 0x200, kStats = 0x3A8, kResistances = 0xD6, kResistanceFactors = 0x66;
    constexpr size_t kTimeLeft = 0x108;         // cUI_Manager: the panel's seconds
    constexpr uint32_t kHeroes = 16;            // ids up to this one are the players'

    template <class T>
    T at(const void* object, size_t offset)
    {
        T value;
        std::memcpy(&value, static_cast<const uint8_t*>(object) + offset, sizeof(value));
        return value;
    }

    // What the panel adds, taken as the game fills its record.
    struct Foe
    {
        int health, most;
        int youHit, hitsYou;        // in a hundred, -1: not told
        int resistance[4];          // physical, fire, magic, poison
        uint32_t id;
    } g_foe{};

    int rounded(float value) { return static_cast<int>(std::lround(std::clamp(value, 0.0f, 1.0e6f))); }

    // The share of blows that hit (ENG 0043EEE0 with the resolution's 1 and 0.5).
    int chance(float attack, float defense) { return attack > 0.0f ? rounded(100.0f * attack / (attack + std::max(defense, 0.0f))) : 0; }

    void __cdecl note(const cCreature* creature)
    {
        const uint8_t* stats = reinterpret_cast<const uint8_t*>(creature) + kStats;
        Foe foe{creature->health, creature->maxHealth, -1, -1};
        for (size_t i = 0; i < std::size(foe.resistance); ++i)
        {
            foe.resistance[i] = rounded(at<float>(stats, kResistances + 4 * i) * at<float>(stats, kResistanceFactors + 4 * i));
        }
        cObjectManager* objects = cObjectManager::instance();
        const cCreature* hero = objects ? objects->hero() : nullptr;
        // Another player's hero keeps its secrets.
        if (hero && at<uint32_t>(creature, kId) > kHeroes)
        {
            const uint8_t* own = reinterpret_cast<const uint8_t*>(hero) + kStats;
            float defense = g_defense(own);
            // On guard (Shift held in a fight), as the strike's resolution has it (ENG 0056B96A).
            const int clip = at<int32_t>(hero, kClip);
            if (clip >= 0x35 && clip <= 0x41)
            {
                defense *= at<uint32_t>(hero, kGuardArt) & 0x40 ? 4.0f : 2.0f;
            }
            foe.youHit = chance(g_attack(own), g_defense(stats));
            foe.hitsYou = chance(g_attack(stats), defense);
        }
        foe.id = at<uint32_t>(creature, kId);
        g_foe = foe;
    }

    __declspec(naked) void fillStub()
    {
        __asm
        {
            pushad
            push esi
            call note
            add esp, 4
            popad
            jmp dword ptr [g_fill]
        }
    }

    // What the manager's record of the panel holds beside: the name's text, the level, the rank (1 a champion, 2 a boss), the share of
    // the life.
    constexpr size_t kName = 0xDC, kLevel = 0xE0, kRank = 0xE2, kShare = 0x10C;

    // The panel of our own, in the 1024x768 layout around x 512, where the game's is, which goes from y 619 to 646.
    constexpr float kMiddle = 512.0f, kTop = 598.0f, kFoot = 645.0f;
    constexpr float kBesideStats = 328.0f - kMiddle;    // to the middle of what the hero's window at x 656 leaves
    constexpr uint16_t kText = 1, kSmall = 7;
    constexpr uint32_t kWhite = 0xFFFFFFFF, kSoft = 0xFFD8CCB0, kChampion = 0xFF87CEFA, kBoss = 0xFFF2FA6C;
    constexpr uint32_t kGround = 0x9F000000, kLine = 0x6F9F9F9F;                // the game's panel's
    constexpr uint32_t kResistanceIcons = 209;

    struct Canvas
    {
        IDirect3DDevice7* device;

        void box(float left, float top, float right, float bottom, uint32_t line, uint32_t ground) const
        {
            UiDraw::fillRect(device, left, top, right, bottom, ground);
            UiDraw::fillRect(device, left - 1, top - 1, right + 1, top, line);
            UiDraw::fillRect(device, left - 1, bottom, right + 1, bottom + 1, line);
            UiDraw::fillRect(device, left - 1, top, left, bottom, line);
            UiDraw::fillRect(device, right, top, right + 1, bottom, line);
        }
        // The life in the game's reds: brighter to the right, the more so the more of it there is.
        void life(float left, float top, float right, float bottom, float share) const
        {
            const float end = left + (right - left) * share;
            const auto part = [&](float least, float more) { return static_cast<uint32_t>(least + more * share); };
            const uint32_t dark = 0xFF401010, lit = 0xFF000000 | part(64, 119) << 16 | part(16, 69) << 8 | part(16, 69);
            const UiDraw::Corner corners[] = {{left, top, 0, 1, dark}, {end, top, 0, 1, lit}, {left, bottom, 0, 1, dark}, {end, top, 0, 1, lit},
                {end, bottom, 0, 1, lit}, {left, bottom, 0, 1, dark}};
            UiDraw::triangles(device, corners, static_cast<uint32_t>(std::size(corners)));
        }
        void text(uint16_t font, float x, int y, const std::wstring& what, uint32_t color) const
        {
            UiDraw::text(device, font, static_cast<int>(x), y, what.c_str(), color);
        }
        void toTheRight(uint16_t font, float right, int y, const std::wstring& what, uint32_t color) const
        {
            text(font, right - static_cast<float>(width(font, what)), y, what, color);
        }
        static int width(uint16_t font, const std::wstring& what) { return UiDraw::textWidth(font, what.c_str()); }
    };

    // What the panel writes.
    struct Words
    {
        std::wstring name, life, chances;
        uint32_t color = kWhite;
        float share = 0.0f;
    };
    Words wordsOf(const cUI_Manager* manager, const Foe& foe)
    {
        Words words;
        cTextResources* texts = cTextResources::instance();
        const wchar_t* const* name = texts ? texts->text(at<uint32_t>(manager, kName)) : nullptr;
        words.name = L"[" + std::to_wstring(at<uint16_t>(manager, kLevel)) + L"] " + (name && *name ? *name : L"");
        const uint16_t rank = at<uint16_t>(manager, kRank);
        words.color = rank == 1 ? kChampion : rank == 2 ? kBoss : kWhite;
        words.share = std::clamp(at<float>(manager, kShare), 0.0f, 1.0f);
        words.life = std::to_wstring(std::max(foe.health, 0)) + L" / " + std::to_wstring(foe.most);
        if (foe.youHit >= 0)
        {
            words.chances = std::to_wstring(foe.youHit) + L"% / " + std::to_wstring(foe.hitsYou) + L"%";
        }
        return words;
    }

    struct Outline
    {
        float half, top, bottom;
    };
    Outline outlineOf(const Words& words)
    {
        if (!Config::ui.enemyDetails)
        {
            return {140.0f, 619.0f, 646.0f};    // the game's
        }
        const int both = Canvas::width(kText, words.name) + Canvas::width(kText, words.life) + 44;
        return {std::max(170.0f, static_cast<float>(both) / 2.0f), kTop, kFoot};
    }

    // Two rows: the life as a bar, on it the name and the life in numbers; the resistances with the game's icons and the chances
    // to hit, the hero's and then its.
    void drawRows(const Canvas& canvas, const Outline& at, const Words& words, const Foe& foe)
    {
        const float left = kMiddle - at.half, right = kMiddle + at.half;
        canvas.box(left, at.top, right, at.bottom, kLine, kGround);
        canvas.life(left, at.top, right, 621, words.share);
        UiDraw::fillRect(canvas.device, left, 621, right, 622, kLine);
        canvas.text(kText, left + 8, 599, words.name, words.color);
        canvas.toTheRight(kText, right - 8, 599, words.life, kWhite);
        canvas.toTheRight(kText, right - 8, 623, words.chances, kSoft);
        constexpr float kIconWidth = 17, kIconHeight = 16;
        float x = left + 8;
        for (uint32_t i = 0; i < std::size(foe.resistance); ++i)
        {
            if (foe.resistance[i] > 0)
            {
                UiDraw::image(canvas.device, kResistanceIcons + i, x, 625, x + kIconWidth, 625 + kIconHeight, kWhite);
                x += kIconWidth + 2;
                const std::wstring number = std::to_wstring(foe.resistance[i]);
                canvas.text(kSmall, x, 627, number, kWhite);
                x += static_cast<float>(Canvas::width(kSmall, number)) + 5;
            }
        }
    }

    // Whether a window that shows lies on the panel, moved by dx and dy.
    bool covered(const UiCanvas::Frame& frame, const Outline& at, float dx, float dy)
    {
        constexpr W kWindows[] = {W::inventory, W::equipment, W::networkInfo, W::stats, W::blacksmith, W::merchant, W::master, W::chest, W::cube,
            W::trade, W::purchase, W::horse, W::questbook, W::netPortraits};
        const float left = kMiddle + dx - at.half, right = kMiddle + dx + at.half;
        for (W w : kWindows)
        {
            cUI_Window2* window = UiState::shown(w) ? UiState::window(w) : nullptr;
            if (!window)
            {
                continue;
            }
            UiCanvas::Frame there{};
            UiAnchor::frame(window, there);
            const float x = window->x + there.x - frame.x, y = window->y + there.y - frame.y;
            if (x < right && left < x + window->width && y < at.bottom + dy && at.top + dy < y + window->height)
            {
                return true;
            }
        }
        return false;
    }

    uint8_t __fastcall draw(cUI_Manager* manager, void*, IDirect3DDevice7* device, float seconds)
    {
        const float left = at<float>(manager, kTimeLeft);
        if (left <= 0.0f)
        {
            return g_draw(manager, device, seconds);    // nothing to show
        }
        const Foe foe = g_foe;
        const Words words = wordsOf(manager, foe);
        const Outline outline = outlineOf(words);
        UiCanvas::Frame frame = UiCanvas::frame();
        if (covered(frame, outline, 0.0f, 0.0f))
        {
            // At the top of the screen, over the hero, whom the open backpack moves to the left of the hero's window.
            const float up = 6.0f - outline.top;
            if (covered(frame, outline, kBesideStats, up))
            {
                return 0;
            }
            frame.x += kBesideStats;
            frame.y += up;
            frame.confine = false;
        }
        UiCanvas::FrameScope scope{frame};
        if (!Config::ui.enemyDetails)
        {
            return g_draw(manager, device, seconds);
        }
        const float now = left - seconds;
        std::memcpy(reinterpret_cast<uint8_t*>(manager) + kTimeLeft, &now, sizeof(now));
        drawRows(Canvas{device}, outline, words, foe);
        // What works on it, over the panel, or under it at the top of the screen.
        if (cObjectManager* objects = cObjectManager::instance())
        {
            EffectsBar::drawRow(device, objects->creature(foe.id), kMiddle, frame.confine ? outline.top - 4.0f : outline.bottom + 22.0f);
        }
        return 1;
    }
}

void EnemyPanel::install()
{
    if (Sig::resolve(kSigs) != 0)
    {
        LOG("Enemy panel: the game's own is not as expected, it stays as it is");
        return;
    }
    constexpr uint8_t kNothing[] = {0x90, 0x90, 0x90, 0x90, 0x90, 0x90};
    const bool ok = Patch::verify(g_backpackTest, {0x0F, 0x85}) && Patch::verify(g_listTest, {0x0F, 0x85}) &&
        Patch::redirectCall(g_drawCall, reinterpret_cast<const void*>(&draw)) &&
        Patch::redirectCall(g_fillCall, reinterpret_cast<const void*>(&fillStub)) &&
        Patch::write(g_backpackTest, kNothing, sizeof(kNothing)) && Patch::write(g_listTest, kNothing, sizeof(kNothing));
    LOG("Enemy panel: its numbers and its place beside the backpack {}", ok ? "on" : "off");
}

#include "game/art_timers.h"
#include "config/ui.h"
#include "game/ui_draw.h"
#include "log.h"
#include "patch.h"
#include "sacred/object.h"
#include "sacred/text.h"
#include "sacred/ui.h"
#include "sig.h"

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <cwchar>
#include <iterator>

namespace
{
    using namespace Sacred;

    // The players' action bars (ENG 00AD4448, made by 005DEBC0): 32 records of 0x1180 bytes, the taskbar's `player`
    // picks one. A record has two sets of slots (bit 1 of its byte +0x1162 picks the one shown); a slot is 0x14 bytes at
    // +0xC90 + (set + 2 * slot) * 0x14: the kind (u16: 2 and 3 a combat art or spell, 4 a combo) and at +4 the id
    // (005D9420, 005D9460).
    constexpr uintptr_t kPlayerSize = 0x1180, kSetByte = 0x1162, kSlots = 0xC90, kSlotSize = 0x14, kSlotId = 4;
    constexpr uint16_t kArt = 2, kSpell = 3, kCombo = 4;
    constexpr uint32_t kComboIds = 0x200;   // a combo's id: 0x200 + its combo slot
    constexpr uint16_t kPlayers = 32;
    // The hero's stats (creature +0x3A8): the abilities it knows, a vector {begin, end} at +0x102 of 0x16-byte entries,
    // and its combos at +0x10E, 0x26 bytes each. A slot's art the taskbar first turns into the one of the hero's class
    // (ENG 00552370, thiscall (creature, id, 0)), then finds its entry (00581D40, thiscall (stats, id) -> index, the
    // count if none); 00580D90 and 00581A20 give the part of the icon drawn pale.
    // The regeneration tick (ENG 00562AD8) takes an ability's rest (+0x12, from its full time +0x0A) down by its speed
    // (+0x0E) times the hero's regeneration factor times the frame's seconds: the factor at stats +0xEE for an entry
    // whose first dword is 1 or for ability 0x3FB, else at +0xF2 (what items and the character's values make faster). A
    // combo's charge (+0x22) goes up to its total (+0x1A) by its speed (+0x1E) times the seconds.
    constexpr uintptr_t kStats = 0x3A8, kAbilities = 0x102, kCombos = 0x10E;
    constexpr uintptr_t kAbilitySize = 0x16, kAbilityId = 4, kAbilitySpeed = 0x0E, kAbilityLeft = 0x12;
    constexpr uintptr_t kRegenFactor = 0xEE, kArtRegenFactor = 0xF2;
    constexpr uint16_t kFactorRegenAbility = 0x3FB;
    constexpr uintptr_t kComboSize = 0x26, kComboTotal = 0x1A, kComboSpeed = 0x1E, kComboCharge = 0x22;

    // The combo that runs: its number and the step that comes next, both from 1 on (the hero's +2B4h, +2B3h). They are cleared as the
    // fourth step begins; the mark (+401h, the combo's number) stays until the hero is done with it.
    constexpr uintptr_t kComboRuns = 0x2B4, kComboStep = 0x2B3, kComboMark = 0x401, kComboArts = 2, kComboLevels = 0x12;
    constexpr int kComboSteps = 4;

    constexpr uint16_t kFont = 5;                   // the game's serif typeface, 25 high
    constexpr uint32_t kTextColor = 0xFFF0E6C8;
    constexpr uint32_t kOutline = 0xE0000000;

    uintptr_t g_artSlotsCall = 0, g_artSlots = 0, g_players = 0, g_resolve = 0, g_indexOf = 0;
    constexpr const char* kTaskbarRender = "57 8B CE E8 ?? ?? ?? ?? 57 8B CE E8 ?? ?? ?? ?? 8B 8E 60 01 00 00 85 C9";
    const Sig::Entry kSigs[] = {
        // In the taskbar's render (ENG 006E3D75): `push edi; mov ecx, esi; call artSlots; push edi; mov ecx, esi;
        // call ...; mov ecx, [esi+160h]; test ecx, ecx`
        {"taskbarArtSlotsCall", kTaskbarRender, 3, Sig::Take::Match, &g_artSlotsCall},
        {"taskbarArtSlots", kTaskbarRender, 4, Sig::Take::Rel32, &g_artSlots},
        {"actionBars", "A1 ?? ?? ?? ?? 85 C0 75 ?? 56 68 08 30 02 00 E8", 1, Sig::Take::Abs32, &g_players},
        {"heroClassAbility", "83 EC 08 8B 41 10 8B 54 24 0C 83 F8 09 53", 0, Sig::Take::Match, &g_resolve},
        {"abilityIndex", "8B 91 06 01 00 00 53 56 8B B1 02 01 00 00 2B D6 B8 E9 A2 8B 2E F7 EA C1 FA 02 8B C2 33 DB C1 E8 "
                         "1F 03 D0 57 0F 84", 0, Sig::Take::Match, &g_indexOf},
    };

    template <class T>
    T at(uintptr_t base, uintptr_t offset)
    {
        T value;
        std::memcpy(&value, reinterpret_cast<const void*>(base + offset), sizeof(value));
        return value;
    }

    // The rest divided by how fast it goes, 0 if it doesn't.
    float seconds(float rest, float speed)
    {
        return rest > 0.0f && speed > 0.0f ? rest / speed : 0.0f;
    }

    // The seconds the slot's art, spell or combo still regenerates, 0 if it is ready or the slot empty.
    float secondsLeft(cCreature* hero, uintptr_t player, int slot)
    {
        const uintptr_t set = (at<uint8_t>(player, kSetByte) >> 1) & 1;
        const uintptr_t entry = player + kSlots + (set + 2 * slot) * kSlotSize;
        const uint16_t kind = at<uint16_t>(entry, 0);
        const uint32_t id = at<uint32_t>(entry, kSlotId);
        const uintptr_t stats = reinterpret_cast<uintptr_t>(hero) + kStats;
        if (kind == kCombo && id >= kComboIds)
        {
            const uintptr_t begin = at<uintptr_t>(stats, kCombos), end = at<uintptr_t>(stats, kCombos + 4);
            const uintptr_t combo = begin + (id - kComboIds) * kComboSize;
            return begin && combo + kComboSize <= end
                       ? seconds(at<float>(combo, kComboTotal) - at<float>(combo, kComboCharge), at<float>(combo, kComboSpeed))
                       : 0.0f;
        }
        if ((kind != kArt && kind != kSpell) || !id)
        {
            return 0.0f;
        }
        using Resolve = uint32_t(__fastcall*)(void* creature, void* edx, uint32_t id, uint32_t a2);
        using IndexOf = uint32_t(__fastcall*)(void* stats, void* edx, uint32_t id);
        const uint32_t own = reinterpret_cast<Resolve>(g_resolve)(hero, nullptr, id, 0) & 0xFFFF;
        const uint32_t index = reinterpret_cast<IndexOf>(g_indexOf)(reinterpret_cast<void*>(stats), nullptr, own) & 0xFFFF;
        const uintptr_t begin = at<uintptr_t>(stats, kAbilities), end = at<uintptr_t>(stats, kAbilities + 4);
        const uintptr_t ability = begin + index * kAbilitySize;
        if (!begin || ability + kAbilitySize > end)
        {
            return 0.0f;
        }
        const bool regenFactor = at<uint32_t>(ability, 0) == 1 || at<uint16_t>(ability, kAbilityId) == kFactorRegenAbility;
        const float factor = at<float>(stats, regenFactor ? kRegenFactor : kArtRegenFactor);
        return seconds(at<float>(ability, kAbilityLeft), at<float>(ability, kAbilitySpeed) * factor);
    }

    // "12", "1:05".
    void timeText(float left, wchar_t (&out)[16])
    {
        const int seconds = static_cast<int>(std::ceil(left));
        if (seconds >= 60)
        {
            std::swprintf(out, std::size(out), L"%d:%02d", seconds / 60, seconds % 60);
        }
        else
        {
            std::swprintf(out, std::size(out), L"%d", seconds);
        }
    }

    // The running combo's place on the bar.
    struct Run
    {
        int slot = -1, step = 0;                // the step that he makes, from 0 on
        bool art[kComboSteps] = {};             // the steps that hold one
    };

    Run runOf(cCreature* hero, uintptr_t player)
    {
        Run run;
        const uintptr_t creature = reinterpret_cast<uintptr_t>(hero), stats = creature + kStats;
        const int runs = at<uint8_t>(creature, kComboRuns), mark = at<uint8_t>(creature, kComboMark);
        const int number = runs ? runs : mark;
        const uintptr_t begin = at<uintptr_t>(stats, kCombos), end = at<uintptr_t>(stats, kCombos + 4);
        const uintptr_t combo = begin + (number - 1) * kComboSize;
        if (!number || !begin || combo + kComboSize > end)
        {
            return run;
        }
        for (int i = 0; i < kComboSteps; ++i)
        {
            run.art[i] = at<uint16_t>(combo, kComboArts + 4 * i) && at<uint16_t>(combo, kComboLevels + 2 * i);
        }
        run.step = runs ? std::max(at<uint8_t>(creature, kComboStep) - 1, 0) : kComboSteps - 1;
        const uintptr_t set = (at<uint8_t>(player, kSetByte) >> 1) & 1;
        for (int i = 0; i < cUI_Taskbar2::slotCount; ++i)
        {
            const uintptr_t entry = player + kSlots + (set + 2 * i) * kSlotSize;
            if (at<uint16_t>(entry, 0) == kCombo && at<uint32_t>(entry, kSlotId) == kComboIds + number - 1)
            {
                run.slot = i;
            }
        }
        return run;
    }

    // Four dots on its slot: those done, the one that he makes, those that come; none for a step without an art.
    void drawRun(const Run& run, const UiRect& r, IDirect3DDevice7* device)
    {
        constexpr int kDot = 5, kApart = 9;
        const float left = r.x + (r.width - (kComboSteps - 1) * kApart - kDot) / 2.0f, top = r.y + r.height - 11.0f;
        for (int i = 0; i < kComboSteps; ++i)
        {
            const float x = left + i * kApart;
            const uint32_t color = !run.art[i] ? 0xFF2C2620 : i < run.step ? 0xFFA08850 : i == run.step ? 0xFFFFF4B0 : 0xFF6E6454;
            UiDraw::fillRect(device, x - 1, top - 1, x + kDot + 1, top + kDot + 1, 0xD0000000);
            UiDraw::fillRect(device, x, top, x + kDot, top + kDot, color);
        }
    }

    // The seconds of each slot, read under SEH: the game's thread changes the vectors while the UI draws (an art
    // learned, a combo set).
    bool readSlots(cUI_Taskbar2* taskbar, float (&left)[cUI_Taskbar2::slotCount], Run& run)
    {
        __try
        {
            cObjectManager* objects = cObjectManager::instance();
            cCreature* hero = objects ? objects->creature(taskbar->heroId) : nullptr;
            const uintptr_t players = *reinterpret_cast<const uintptr_t*>(g_players);
            if (!hero || !players || taskbar->player >= kPlayers)
            {
                return false;
            }
            const uintptr_t player = players + taskbar->player * kPlayerSize;
            for (int i = 0; i < cUI_Taskbar2::slotCount; ++i)
            {
                left[i] = secondsLeft(hero, player, i);
            }
            run = runOf(hero, player);
            return true;
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
            return false;
        }
    }

    void draw(cUI_Taskbar2* taskbar, IDirect3DDevice7* device)
    {
        cFontManager* fonts = cFontManager::instance();
        float left[cUI_Taskbar2::slotCount] = {};
        Run run;
        if (!fonts || fonts->fonts.size() <= kFont || !fonts->fonts[kFont] || !readSlots(taskbar, left, run))
        {
            return;
        }
        cFont* font = fonts->fonts[kFont];
        const int lineHeight = font->lineHeight(L'0');
        for (int i = 0; i < cUI_Taskbar2::slotCount; ++i)
        {
            cUI_Control2* slot = taskbar->artSlots[i];
            if (slot && slot->visible() && i == run.slot)
            {
                drawRun(run, slot->absoluteRect(), device);
                continue;
            }
            if (!slot || !slot->visible() || !(left[i] > 0.0f) || !std::isfinite(left[i]))
            {
                continue;
            }
            wchar_t text[16];
            timeText(left[i], text);
            const UiRect r = slot->absoluteRect();
            const int x = r.x + (r.width - font->textWidth(text)) / 2, y = r.y + (r.height - lineHeight) / 2;
            for (int dy = -1; dy <= 1; ++dy)
            {
                for (int dx = -1; dx <= 1; ++dx)
                {
                    if (dx || dy)
                    {
                        font->draw(device, UiRect{x + dx, y + dy, 64, 32}, text, kOutline, 0);
                    }
                }
            }
            font->draw(device, UiRect{x, y, 64, 32}, text, kTextColor, 0);
        }
    }

    // The taskbar's art slots (thiscall (taskbar, device)), drawn by its render: the times go over them, under what the
    // taskbar draws after (its tooltips).
    void __fastcall artSlots(cUI_Taskbar2* taskbar, void* edx, IDirect3DDevice7* device)
    {
        reinterpret_cast<void(__fastcall*)(cUI_Taskbar2*, void*, IDirect3DDevice7*)>(g_artSlots)(taskbar, edx, device);
        if (Config::ui.artTimers && device)
        {
            draw(taskbar, device);
        }
    }
}

void ArtTimers::install()
{
    if (Sig::resolve(kSigs) != 0 || !Patch::redirectCall(g_artSlotsCall, reinterpret_cast<const void*>(&artSlots)))
    {
        LOG("Art timers: the taskbar's art slots were not found, no times over them");
    }
}

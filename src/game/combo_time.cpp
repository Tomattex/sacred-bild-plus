#include "game/combo_time.h"

#include "game/ui_draw.h"
#include "log.h"
#include "patch.h"
#include "sacred/object.h"
#include "sacred/text.h"
#include "sacred/ui.h"
#include "sig.h"

#include <windows.h>

#include <cstdint>
#include <cstring>
#include <cwchar>
#include <iterator>
#include <string>

struct IDirect3DDevice7;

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

    // The combat master's page of the combos (ENG 006D2DF0, thiscall (device), its draw): the art of each step and its level.
    constexpr size_t kStepArt = 0x2CC, kStepLevel = 0x2D0, kStepSize = 0x188;
    constexpr int kSteps = 4;
    uintptr_t g_draw = 0;
    void(__fastcall* g_origDraw)(void* page, void* edx, IDirect3DDevice7* device) = nullptr;
    // Where a window stands (ENG 00732350, thiscall: where the rectangle goes).
    Thiscall<UiRect*(const void* control, UiRect* out)> g_placeOf{};
    // An art's record in the table of the arts (ENG 004D1AF0) or the spells (ENG 004D2310), and its regeneration at a level (ENG
    // 004D1C00 and 004D25C0, thiscall).
    Cdecl<const void*(uint32_t art)> g_artRecord{}, g_spellRecord{};
    Thiscall<float(const void* record, uint32_t level)> g_artTime{}, g_spellTime{};
    // The description of a combo on the hero's own page (ENG 006BFA2F: ENG 00581550, thiscall on the stats: the combo's number, the text,
    // the mode 2; 3 has the time too, as the taskbar's), and the art of a step (ENG 0056AB10, thiscall on them: the combo, the step).
    uintptr_t g_describeCall = 0;
    Thiscall<uint32_t(void* stats, uint32_t combo, void* text, uint32_t mode)> g_describe{};
    Thiscall<uint32_t(void* stats, uint32_t combo, uint32_t step)> g_stepArt{};

    uint32_t __fastcall describe(void* stats, void*, uint32_t combo, void* text, uint32_t mode)
    {
        bool any = false;
        for (uint32_t i = 0; i < 4; ++i)
        {
            any = any || (g_stepArt(stats, combo & 0xFF, i) & 0xFFFF);
        }
        return g_describe(stats, combo, text, any ? 3 : mode);
    }

    constexpr const char* kTotal = "8D 54 24 3C 8B CF 52 E8 ?? ?? ?? ?? 8B 4C 24 3C 8B 44 24 40 81 C1 AD 01 00 00";
    constexpr const char* kTimes = "52 E8 ?? ?? ?? ?? 89 44 24 28 8B 83 0E 01 00 00 66 8B 44 07 02 50 E8 ?? ?? ?? ?? 8B 4C 24 2C 83 C4 08 85 C9 74 16 8B 83 "
                                   "0E 01 00 00 89 44 24 24 66 8B 14 28 52 E8 ?? ?? ?? ?? EB 1A 85 C0 74 22 8B 8B 0E 01 00 00 89 4C 24 24 66 8B 0C 29 51 8B C8 E8";
    constexpr const char* kDescribe = "8D 44 24 44 6A 02 50 51 8B 4C 24 60 C7 84 24 2C 01 00 00 03 00 00 00 66 C7 44 24 46 40 00 E8 ?? ?? ?? ??";
    const Sig::Entry kSigs[] = {
        {"masterComboDraw", "6A FF 68 ?? ?? ?? ?? 64 A1 00 00 00 00 50 64 89 25 00 00 00 00 83 EC 74 53 8B 9C 24 88 00 00 00 55 56 57 8B F9 53 89 7C 24 28",
            0, Sig::Take::Match, &g_draw},
        {"controlPlace", kTotal, 8, Sig::Take::Rel32, &g_placeOf},
        {"artRecordOf", kTimes, 2, Sig::Take::Rel32, &g_artRecord},
        {"spellRecordOf", kTimes, 23, Sig::Take::Rel32, &g_spellRecord},
        {"artRegeneration", kTimes, 54, Sig::Take::Rel32, &g_artTime},
        {"spellRegeneration", kTimes, 82, Sig::Take::Rel32, &g_spellTime},
        {"comboPageDescribe", kDescribe, 30, Sig::Take::Match, &g_describeCall},
        {"comboDescribe", kDescribe, 31, Sig::Take::Rel32, &g_describe},
        {"comboArtOfStep", "66 0F B6 C0 33 DB 48 53 50 8D 8E A8 03 00 00 E8 ?? ?? ?? ?? 53 50 8B CE", 16, Sig::Take::Rel32, &g_stepArt},
    };

    // As the game makes it (ENG 005813D0, 00562BA1): a second and the times of the arts at their levels, over 1 and the mean of the
    // attribute that each regenerates by, in hundredths. 0 without an art.
    float regeneration(const void* page, const cCreature* hero)
    {
        constexpr size_t kStats = 0x3A8, kPhysical = 0x16, kMagic = 0x18;
        float time = 1.0f, speed = 0.0f;
        int arts = 0;
        for (int i = 0; i < kSteps; ++i)
        {
            const uint32_t art = at<uint32_t>(page, kStepArt + i * kStepSize) & 0xFFFF;
            const uint32_t level = at<uint16_t>(page, kStepLevel + i * kStepSize);
            if (!art || !level)
            {
                continue;
            }
            if (const void* record = g_artRecord(art))
            {
                time += g_artTime(record, level);
            }
            else if (const void* spell = g_spellRecord(art))
            {
                time += g_spellTime(spell, level);
            }
            speed += at<uint16_t>(hero, kStats + (art >= 1000 ? kPhysical : kMagic)) * 0.01f;
            ++arts;
        }
        return arts ? time / (1.0f + speed / arts) : 0.0f;
    }

    void __fastcall draw(void* page, void* edx, IDirect3DDevice7* device)
    {
        g_origDraw(page, edx, device);
        constexpr size_t kFlags = 0x10;
        constexpr uint32_t kRegeneration = 1107, kSeconds = 1146;       // the game's texts "Regeneration" and "s"
        cObjectManager* objects = cObjectManager::instance();
        const cCreature* hero = objects ? objects->hero() : nullptr;
        cTextResources* texts = cTextResources::instance();
        if (!device || !hero || !texts || !(at<uint8_t>(page, kFlags) & 1))
        {
            return;
        }
        const float time = regeneration(page, hero);
        const wchar_t* const* label = texts->text(kRegeneration);
        const wchar_t* const* unit = texts->text(kSeconds);
        if (time <= 0.0f || !label || !*label)
        {
            return;
        }
        wchar_t number[32];
        std::swprintf(number, std::size(number), L"%.1f", time);
        const std::wstring text = std::wstring(*label) + L": " + number + (unit && *unit ? *unit : L"");
        UiRect place{};
        g_placeOf(page, &place);
        constexpr int kRight = 493, kTop = 134;         // over the button, to its right edge
        UiDraw::text(device, 1, place.x + kRight - UiDraw::textWidth(1, text.c_str()), place.y + kTop, text.c_str(), 0xFFFFFF80);
    }
}

void ComboTime::install()
{
    if (Sig::resolve(kSigs) != 0)
    {
        LOG("Combo time: the code is not the expected one, no times on the combat master's page");
        return;
    }
    Patch::begin();
    const bool hooked = Patch::hook(g_origDraw, g_draw, &draw, "combat master's combo page");
    const bool page = Patch::commit() && hooked;
    const bool own = Patch::redirectCall(g_describeCall, reinterpret_cast<const void*>(&describe));
    LOG("Combo time: on the combat master's page {}, on the hero's {}", page ? "on" : "off", own ? "on" : "off");
}

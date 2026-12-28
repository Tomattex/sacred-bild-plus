#include "game/art_aim.h"

#include "config/ui.h"
#include "game/resolution.h"
#include "game/ui_draw.h"
#include "log.h"
#include "patch.h"
#include "sacred/engine.h"
#include "sacred/object.h"
#include "sig.h"

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <iterator>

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

    // The cursor's look, each frame that it is over the world with an art on the right button that is ready: whether the hero could
    // make it there (ENG 00612E28; ENG 0051D840, thiscall on him: the order, a flag). The order: the target's id, at +4 the place's
    // sector, x and y, at +14h its floor, at +20h the art.
    uintptr_t g_testCall = 0;
    Thiscall<uint32_t(cCreature* hero, const void* order, uint32_t a)> g_test{};
    // The texts over the world (ENG 0060E8A0): their list of places is made anew (ENG 006620B0, thiscall (width, height)) once the
    // world is drawn, edi the device.
    uintptr_t g_textsCall = 0, g_texts = 0;

    // The level of an art that the hero knows (ENG 00580A10, thiscall on his stats: the art, where the level goes, 0), its record
    // in the table of the arts (ENG 004D1AF0) or the spells (ENG 004D2310), and a value of a spell at a level (ENG 004D26B0, thiscall on
    // the record: which, the level).
    Thiscall<uint32_t(void* stats, uint32_t art, uint32_t* level, uint32_t a)> g_artOf{};
    Cdecl<const void*(uint32_t art)> g_artRecord{}, g_spellRecord{};
    Thiscall<uint32_t(const void* record, uint32_t which, uint32_t level)> g_spellValue{};
    // The teleport's tests on its way (ENG 00636A60, thiscall on the world: the place) and at its end (ENG 00636DB0: who, the place).
    struct Place
    {
        uint32_t sector;
        int32_t x, y;
        uint32_t floor;
    };
    Thiscall<uint8_t(void* world, const Place* place)> g_passes{};
    Thiscall<uint8_t(void* world, uint32_t id, const Place* place)> g_mayEnd{};

    constexpr const char* kTest = "8B 4C 24 18 8D 94 24 B0 00 00 00 51 52 8B CD E8 ?? ?? ?? ?? 88 44 24 54";
    // (Resolution has put the screen's size in it.)
    constexpr const char* kTexts = "68 ?? ?? ?? ?? 68 ?? ?? ?? ?? 8D 8C 24 58 01 00 00 E8 ?? ?? ?? ?? 89 9C 24 78 03 00 00";
    constexpr const char* kLevel = "8A D0 6A 00 81 C2 E8 03 00 00 51 52 8D 8E A8 03 00 00 E8 ?? ?? ?? ?? 33 C0 8A 43 3A";
    constexpr const char* kRecords = "52 E8 ?? ?? ?? ?? 89 44 24 28 8B 83 0E 01 00 00 66 8B 44 07 02 50 E8 ?? ?? ?? ?? 8B 4C 24 2C 83 C4 08";
    constexpr const char* kSteps = "50 6A 00 89 94 24 DC 00 00 00 E8 ?? ?? ?? ?? 8B 74 24 50 8D 4C 24 20 66 8B F8 51 8B CE 81 E7 FF FF 00 00 E8";
    const Sig::Entry kSigs[] = {
        {"cursorLaunchTest", kTest, 15, Sig::Take::Match, &g_testCall},
        {"launchTest", kTest, 16, Sig::Take::Rel32, &g_test},
        {"worldTextsList", kTexts, 17, Sig::Take::Match, &g_textsCall},
        {"worldTextsListMade", kTexts, 18, Sig::Take::Rel32, &g_texts},
        {"levelOfArt", kLevel, 19, Sig::Take::Rel32, &g_artOf},
        {"artRecord", kRecords, 2, Sig::Take::Rel32, &g_artRecord},
        {"spellRecord", kRecords, 23, Sig::Take::Rel32, &g_spellRecord},
        {"spellValue", kSteps, 11, Sig::Take::Rel32, &g_spellValue},
        {"teleportPasses", kSteps, 36, Sig::Take::Rel32, &g_passes},
        {"teleportEnds", "8B 55 0C 8D 4C 24 20 51 52 8B CE E8 ?? ?? ?? ?? 84 C0", 12, Sig::Take::Rel32, &g_mayEnd},
    };

    constexpr uint16_t kPhaseShift = 1, kMongoose = 1043, kTimeControl = 1028, kTimeControlByNight = 1029;
    // How far from the point the others strike, in world units: the sizes of their objects, with how far these are strewn.
    struct Reach
    {
        uint16_t art;
        float radius;
    };
    constexpr Reach kReaches[] = {
        {6, 50.0f},         // Pentagram
        {12, 80.0f},        // Ground Poison
        {15, 150.0f},       // Celestial Light
        {23, 50.0f},        // Purgatory
        {26, 185.0f},       // Meteor Storm
        {39, 125.0f},       // Poisoned Tendrils
        {1049, 80.0f},      // Explosive Charge
        {1050, 50.0f},      // Bottomless Pit
        {1051, 160.0f},     // Confusion
        {1052, 80.0f},      // Poison Mist
        {1053, 240.0f},     // Battle Fog
        {1086, 150.0f},     // Mortar Grenade
    };
    constexpr float kHero = 28.0f;

    struct Aim
    {
        ULONGLONG at = 0;
        uint16_t art = 0;
        bool granted = false;
        Place place{};
        uint32_t hero = 0;
    } g_aim;

    uint32_t __fastcall test(cCreature* hero, void*, const void* order, uint32_t a)
    {
        g_aim.at = GetTickCount64();
        g_aim.art = at<uint16_t>(order, 0x20);
        g_aim.place = {at<uint32_t>(order, 4), at<int32_t>(order, 8), at<int32_t>(order, 0x0C), at<uint32_t>(order, 0x14)};
        g_aim.hero = hero->id;
        const uint32_t granted = g_test(hero, order, a);
        g_aim.granted = (granted & 0xFF) != 0;
        return granted;
    }

    uint32_t levelOf(cCreature* hero, uint32_t art)
    {
        uint32_t level = 0;
        g_artOf(reinterpret_cast<uint8_t*>(hero) + 0x3A8, art, &level, 0);
        return level & 0xFFFF;
    }

    // Where an art that takes the hero along a line to the point leaves him. False for any other.
    bool endOf(cCreature* hero, cObjectManager* objects, Place& end)
    {
        const uint32_t art = g_aim.art, level = levelOf(hero, art);
        const double dx = static_cast<double>(end.x) - hero->x, dy = static_cast<double>(end.y) - hero->y;
        const double distance = std::hypot(dx, dy);
        if (art == kPhaseShift)
        {
            // Steps of ten units, as many as its first value; he stops where one does not pass, at the last that he may stand on.
            const void* record = g_spellRecord(art);
            if (!record || distance < 1.0)
            {
                return record != nullptr;
            }
            void* world = at<void*>(objects, 0);
            const uint32_t most = g_spellValue(record, 0, level) & 0xFFFF;
            const int sx = static_cast<int>(dx / distance * 10.0), sy = static_cast<int>(dy / distance * 10.0);
            Place step{0, hero->x, hero->y, at<uint8_t>(hero, 0x24)};
            end = step;
            double left = distance;
            for (uint32_t i = 0; i < std::min(most, 400u) && left > 0.0 && (g_passes(world, &step) & 0xFF); ++i, left -= 10.0)
            {
                if (g_mayEnd(world, hero->id, &step) & 0xFF)
                {
                    end = step;
                }
                step.x += sx;
                step.y += sy;
            }
            return true;
        }
        if (art != kMongoose && art != kTimeControl && art != kTimeControlByNight)
        {
            return false;
        }
        const void* record = g_artRecord(art);
        if (!record)
        {
            return false;
        }
        double share = 1.0;
        if (art == kMongoose)
        {
            const double reach = std::trunc(at<float>(record, 0x50) + at<float>(record, 0x54) * level);
            share = distance > reach ? reach / distance : 1.0;
        }
        else
        {
            // Its steps are a unit along the longer axis, and it looks each thirty whether it has passed its reach.
            const int reach = at<int32_t>(record, 0x60) + at<int32_t>(record, 0x64) * static_cast<int>(level);
            const double longer = std::max(std::abs(dx), std::abs(dy)), last = (reach / 30 + 1) * 30 + 1;
            share = longer > last ? last / longer : 1.0;
        }
        end.x = hero->x + static_cast<int32_t>(dx * share);
        end.y = hero->y + static_cast<int32_t>(dy * share);
        return true;
    }

    // A circle on the ground: a thin line that fades to both sides, and a breath of its color inside.
    void ring(IDirect3DDevice7* device, const void* view, const Place& middle, float radius, uint32_t color)
    {
        constexpr float kIsoX = 48.0f / 53.66563f, kIsoY = 24.0f / 53.66563f;
        constexpr int kParts = 56;
        const float zoom = at<float>(view, 0xB60);
        if (!(zoom > 0.0f))
        {
            return;
        }
        const float cx = Resolution::width() / 2.0f + ((middle.x - middle.y) * kIsoX - at<int32_t>(view, 0x14)) / zoom;
        const float cy = Resolution::height() / 2.0f + ((middle.x + middle.y) * kIsoY - at<int32_t>(view, 0x18)) / zoom;
        // A circle of the world is an ellipse twice as wide as high.
        const float wide = radius * kIsoX * 1.41421f / zoom;
        const float line = std::clamp(2.2f / zoom, 1.4f, 3.0f);
        const uint32_t rgb = color & 0xFFFFFF, clear = rgb, fill = rgb | 0x16000000;
        UiDraw::Corner corners[kParts * 15];
        size_t n = 0;
        const auto corner = [&](float angleX, float angleY, float r, uint32_t c)
        { corners[n++] = {cx + angleX * r, cy + angleY * r / 2.0f, 0.0f, 1.0f, c}; };
        for (int i = 0; i < kParts; ++i)
        {
            const float a = i * 6.283185f / kParts, b = (i + 1) * 6.283185f / kParts;
            const float ax = std::cos(a), ay = std::sin(a), bx = std::cos(b), by = std::sin(b);
            corners[n++] = {cx, cy, 0.0f, 1.0f, fill};
            corner(ax, ay, wide, fill);
            corner(bx, by, wide, fill);
            const auto band = [&](float in, float out, uint32_t inColor, uint32_t outColor)
            {
                corner(ax, ay, in, inColor);
                corner(ax, ay, out, outColor);
                corner(bx, by, in, inColor);
                corner(bx, by, in, inColor);
                corner(ax, ay, out, outColor);
                corner(bx, by, out, outColor);
            };
            band(std::max(wide - line, 0.0f), wide, clear, color);
            band(wide, wide + line, color, clear);
        }
        UiDraw::triangles(device, corners, static_cast<uint32_t>(n));
    }

    void __cdecl draw(IDirect3DDevice7* device)
    {
        constexpr uint32_t kGranted = 0xB0F0DCA0, kRefused = 0x90C04030;
        cObjectManager* objects = cObjectManager::instance();
        cCreature* hero = objects ? objects->hero() : nullptr;
        const cEngine* engine = cEngine::instance();
        const void* view = engine ? engine->worldView() : nullptr;
        if (!Config::ui.aimMarks || !device || !view || !hero || hero->id != g_aim.hero || GetTickCount64() - g_aim.at > 100)
        {
            return;
        }
        Place place = g_aim.place;
        const auto* reach = std::find_if(std::begin(kReaches), std::end(kReaches), [](const Reach& r) { return r.art == g_aim.art; });
        if (reach != std::end(kReaches))
        {
            ring(device, view, place, reach->radius, g_aim.granted ? kGranted : kRefused);
        }
        else if (endOf(hero, objects, place))
        {
            ring(device, view, g_aim.granted ? place : g_aim.place, kHero, g_aim.granted ? kGranted : kRefused);
        }
    }

    __declspec(naked) void textsStub()
    {
        __asm
        {
            pushad
            push edi
            call draw
            add esp, 4
            popad
            jmp dword ptr [g_texts]
        }
    }
}

void ArtAim::install()
{
    if (Sig::resolve(kSigs) != 0)
    {
        LOG("Aim marks: the code is not the expected one, no marks where an art goes");
        return;
    }
    const bool ok = Patch::redirectCall(g_testCall, reinterpret_cast<const void*>(&test)) &&
        Patch::redirectCall(g_textsCall, reinterpret_cast<const void*>(&textsStub));
    LOG("Aim marks: {}", ok ? "on" : "off");
}

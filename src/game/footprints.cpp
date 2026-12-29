#include "game/footprints.h"

#include "game/quad_batch.h"
#include "game/rain_snow.h"
#include "game/resolution.h"
#include "log.h"
#include "patch.h"
#include "sacred/address.h"
#include "sacred/object.h"
#include "sacred/render.h"
#include "sacred/world.h"
#include "sig.h"

#include <windows.h>
#include <ddraw.h>
#include <d3d.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace
{
    using namespace Sacred;

    // A slot of the game's (0CCh bytes): its flags (1 used, 10h a ripple), its picture, its place in the view's units and its direction.
    constexpr size_t kPicture = 0x04, kPlace = 0x2C, kTile = 0x34, kMade = 0x44, kDirection = 0xC8;
    constexpr uint8_t kRipple = 0x10;

    // A step (ENG 00639080, thiscall on the map (who, the place, the direction, the foot's bone)), called six times by the walk (ENG 005984BB ... 00598740):
    // twice for the bone 24h, twice for 25h, then for the hind hooves' bones 2 and 3.
    using StepFn = void(__fastcall*)(void* map, void* edx, uint32_t who, const void* place, float direction, const void* bone);
    StepFn g_step = nullptr;
    uintptr_t g_walk = 0;
    constexpr size_t kWalkSize = 0x500, kSteps = 6;
    // It fills a slot (ENG 0041EA30, thiscall (the place, the height, the picture, the direction, the flags)).
    using MakeFn = void(__fastcall*)(uint8_t* slot, void* edx, const void* place, float height, uint32_t picture, float direction, uint32_t flags);
    MakeFn g_make = nullptr;
    uintptr_t g_makeCalls[2] = {};
    // A tile draws the first of its prints (ENG 0041EC20, thiscall (device, the view's place, the zoom)).
    using DrawFn = void(__fastcall*)(uint8_t* slot, void* edx, IDirect3DDevice7* device, int x, int y, float zoom);
    DrawFn g_draw = nullptr;
    uintptr_t g_drawCall = 0;
    uintptr_t g_now = 0;        // `mov edx, [the count of 60ths]` of the drawing (frame_time.cpp points it at its own)
    // The types' records (80h bytes): how large one is at +14h, 0 for a human.
    Global<const uint8_t*> g_types{};
    constexpr uint32_t kTypes = 0x7E60, kTypeSize = 0x80;

    uintptr_t g_puddle = 0, g_drops = 0;

    const Sig::Entry kSigs[] = {
        {"walkSteps", "8B 45 10 83 F8 37 74 ?? 83 F8 38 74 ?? 8D 44 24 2C 6A 00 50 6A 25", 0, Sig::Take::Match, &g_walk},
        {"printMadeCall", "8D 2C 84 00 00 E8 ?? ?? ?? ?? E9 ?? ?? ?? ?? 8B 4C 24 28", 5, Sig::Take::Match, &g_makeCalls[0]},
        {"printMadeCall2", "95 2C 84 00 00 E8 ?? ?? ?? ?? EB 2B 8B 8C 24 B4 01 00 00", 5, Sig::Take::Match, &g_makeCalls[1]},
        {"printDrawCall", "24 18 55 50 51 52 8B CE E8 ?? ?? ?? ?? B3 01 47 81 C6 CC 00 00 00", 8, Sig::Take::Match, &g_drawCall},
        {"printNow", "8B 4B 44 8B 15 ?? ?? ?? ?? 81 C1 F4 01 00 00 3B CA", 5, Sig::Take::Match, &g_now},
        {"printTypes", "8B 4B 10 51 8B 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? 84 C0 0F 84 ?? ?? ?? ?? F7 43 14 00 00 10 00", 6, Sig::Take::Abs32, &g_types},
        {"bloodPuddleTime", "D8 1D ?? ?? ?? ?? DF E0 F6 C4 41 75 ?? C6 81 A8 20 00 00 02", 2, Sig::Take::Match, &g_puddle},
        {"bloodDropsFade", "C7 86 AC 24 00 00 00 00 A0 C1 C7 44 24 28 00 00 80 3F", 6, Sig::Take::Match, &g_drops},
    };
    bool g_ready = false;

    template <class T>
    T at(const void* object, size_t offset)
    {
        T value;
        std::memcpy(&value, static_cast<const uint8_t*>(object) + offset, sizeof(value));
        return value;
    }

    struct Print
    {
        int32_t x, y;               // in the view's units
        uint32_t picture, made;
        float direction, wide, high, aside;
        uint8_t floor;
    };
    std::array<Print, 1000> g_prints{};
    size_t g_next = 0, g_count = 0;

    // The step under way: which foot (-1 left, 1 right) and whose.
    int g_foot = 0;
    uint32_t g_who = 0;

    template <int kFoot>
    void __fastcall step(void* map, void* edx, uint32_t who, const void* place, float direction, const void* bone)
    {
        g_foot = kFoot;
        g_who = who;
        g_step(map, edx, who, place, direction, bone);
        g_foot = 0;
    }

    void __fastcall made(uint8_t* slot, void* edx, const void* place, float height, uint32_t picture, float direction, uint32_t flags)
    {
        g_make(slot, edx, place, height, picture, direction, flags);
        cObjectManager* objects = cObjectManager::instance();
        const cObject* who = objects ? objects->object(g_who) : nullptr;
        constexpr size_t kType = 0x10, kLarge = 0x14;
        const uint32_t type = who ? at<uint32_t>(who, kType) : 0;
        const uint16_t large = type < kTypes && *g_types ? at<uint16_t>(*g_types, type * kTypeSize + kLarge) : 0;
        constexpr float kHuman = 32.0f, kHalf = 17.0f, kAside = 6.0f;
        const float size = large ? std::clamp(static_cast<float>(large) / kHuman, 0.65f, 2.6f) : 1.0f;
        // The players' horses, and the black riders'.
        const bool hoof = (type >= 551 && type <= 558) || type == 261;
        Print& print = g_prints[g_next];
        g_next = (g_next + 1) % g_prints.size();
        g_count = std::min(g_count + 1, g_prints.size());
        print = {at<int32_t>(slot, kPlace), at<int32_t>(slot, kPlace + 4), picture, at<uint32_t>(slot, kMade), direction, kHalf * (hoof ? 1.15f : size),
            kHalf * (hoof ? 0.62f : size), kAside * (hoof ? 1.4f : size) * static_cast<float>(g_foot), slot[kTile + 0x0C]};
    }

    void __fastcall drawn(uint8_t* slot, void* edx, IDirect3DDevice7* device, int x, int y, float zoom)
    {
        if (slot[0] & kRipple)
        {
            g_draw(slot, edx, device, x, y, zoom);
        }
    }

    uintptr_t target(uintptr_t call)
    {
        return call + 5 + static_cast<uintptr_t>(static_cast<intptr_t>(*reinterpret_cast<const int32_t*>(call + 1)));
    }

    QuadBatch g_batch;
}

void Footprints::draw(cWorldView* view, IDirect3DDevice7* device)
{
    if (!g_ready || !g_count || !device)
    {
        return;
    }
    const uint32_t now = **reinterpret_cast<const uint32_t* const*>(g_now);
    constexpr size_t kViewPlace = 0x14, kFloor = 0x24;
    const int left = at<int32_t>(view, kViewPlace), top = at<int32_t>(view, kViewPlace + 4);
    const float width = static_cast<float>(Resolution::width()), height = static_cast<float>(Resolution::height()), zoom = std::max(view->zoom, 0.1f);
    cObjectManager* objects = cObjectManager::instance();
    const cCreature* hero = objects ? objects->hero() : nullptr;
    const uint8_t floor = hero ? at<uint8_t>(hero, kFloor) : 0;
    // One kind of picture after the other: sand and snow.
    std::array<uint32_t, 4> pictures{};
    size_t kinds = 0;
    for (size_t kind = 0; kind <= kinds && kind < pictures.size(); ++kind)
    {
        for (size_t i = 0; i < g_count; ++i)
        {
            const Print& print = g_prints[i];
            constexpr uint32_t kLife = 500, kFade = 170;
            const uint32_t age = now - print.made;
            if (age >= kLife || (print.floor && print.floor != floor))
            {
                continue;
            }
            const size_t own = static_cast<size_t>(std::find(pictures.begin(), pictures.begin() + kinds, print.picture) - pictures.begin());
            if (own == kinds && kinds < pictures.size())
            {
                pictures[kinds++] = print.picture;
            }
            const float x = static_cast<float>(print.x - left) / zoom + width / 2, y = static_cast<float>(print.y - top) / zoom + height / 2;
            constexpr float kEdge = 60.0f;
            if (own != kind || x < -kEdge || y < -kEdge || x > width + kEdge || y > height + kEdge)
            {
                continue;
            }
            const float strong = age > kLife - kFade ? static_cast<float>(kLife - age) / kFade : 1.0f;
            const uint32_t color = static_cast<uint32_t>(255.0f * strong) << 24 | RainSnow::lightAt(static_cast<int>(x), static_cast<int>(y));
            const float angle = (print.direction - 90.0f) * 0.01745329f, cosine = std::cos(angle), sine = std::sin(angle);
            const auto corner = [&](float across, float along) -> QuadBatch::Point
            {
                across += print.aside;
                return {x + (across * cosine + along * sine) / zoom, y + (along * cosine - across * sine) / (2.0f * zoom)};
            };
            g_batch.quad(corner(-print.wide, -print.high), corner(print.wide, -print.high), corner(-print.wide, print.high), corner(print.wide, print.high), color);
        }
        cTextureManager* textures = cTextureManager::instance();
        cTexture* texture = kind < kinds && textures ? textures->get(pictures[kind]) : nullptr;
        g_batch.draw(device, texture ? texture->surface : nullptr, false);
    }
}

void Footprints::install()
{
    if (Sig::resolve(kSigs) != 0 || !Patch::verify(g_makeCalls[0], {0xE8}) || !Patch::verify(g_makeCalls[1], {0xE8}) || !Patch::verify(g_drawCall, {0xE8}))
    {
        LOG("Footprints: their code is not there, left as they are");
        return;
    }
    // The walk's six calls of the step: the one that most calls of this stretch go to.
    g_make = reinterpret_cast<MakeFn>(target(g_makeCalls[0]));
    g_draw = reinterpret_cast<DrawFn>(target(g_drawCall));
    constexpr uintptr_t kBefore = 0x100, kStepBefore = 0x8FF;       // the walk's start; the step's start before the first of g_makeCalls
    const uintptr_t stepStart = g_makeCalls[0] - kStepBefore;
    std::array<uintptr_t, kSteps> calls{};
    size_t found = 0;
    for (uintptr_t a = g_walk - kBefore; a < g_walk - kBefore + kWalkSize; ++a)
    {
        if (*reinterpret_cast<const uint8_t*>(a) == 0xE8 && target(a) == stepStart)
        {
            if (found < kSteps)
            {
                calls[found] = a;
            }
            ++found;
        }
    }
    bool feet = found == kSteps;
    if (feet)
    {
        g_step = reinterpret_cast<StepFn>(stepStart);
        const void* const kFeet[kSteps] = {reinterpret_cast<const void*>(&step<1>), reinterpret_cast<const void*>(&step<1>), reinterpret_cast<const void*>(&step<-1>),
            reinterpret_cast<const void*>(&step<-1>), reinterpret_cast<const void*>(&step<1>), reinterpret_cast<const void*>(&step<-1>)};
        for (size_t i = 0; i < kSteps; ++i)
        {
            feet = Patch::redirectCall(calls[i], kFeet[i]) && feet;
        }
    }
    g_ready = Patch::redirectCall(g_makeCalls[0], reinterpret_cast<const void*>(&made)) && Patch::redirectCall(g_makeCalls[1], reinterpret_cast<const void*>(&made)) &&
        Patch::redirectCall(g_drawCall, reinterpret_cast<const void*>(&drawn));
    static const float s_puddle = 45.0f;
    constexpr float kDropsFade = -9.0f;         // of 255 a second, 20 before
    const bool blood = Patch::value<uint32_t>(g_puddle, static_cast<uint32_t>(reinterpret_cast<uintptr_t>(&s_puddle))) && Patch::value<float>(g_drops, kDropsFade);
    LOG("Footprints: SacredBild's {}, left and right {}, blood stays longer {}", g_ready ? "on" : "off", feet ? "on" : "off", blood ? "on" : "off");
}

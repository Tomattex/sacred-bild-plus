#include "game/spell_lights.h"

#include "game/model_camera.h"
#include "game/night_light.h"
#include "game/quad_batch.h"
#include "game/resolution.h"
#include "game/spark_light.h"
#include "game/world_overlay.h"
#include "config/render.h"
#include "log.h"
#include "patch.h"
#include "sacred/address.h"
#include "sig.h"

#include <windows.h>
#include <ddraw.h>
#include <d3d.h>

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <optional>

namespace
{
    using namespace Sacred;

    // The effects' lights (the light manager, made by ENG 00642880): how many slots it has (+4) and the slots (+8), 90h bytes each: a
    // D3DLIGHT7, then its number (+68h, 0 for a free one).
    Global<const uint8_t* const> g_manager{};
    const Sig::Entry kSigs[] = {
        {"lightManager", "A1 ?? ?? ?? ?? 85 C0 75 2B 68 64 01 00 00 E8 ?? ?? ?? ?? 83 C4 04 85 C0 74 13 C7 00 00 00 00 00", 1, Sig::Take::Abs32, &g_manager},
    };
    // An item's glow (ENG 005BEE90, thiscall (device, how it is drawn)): of a weapon with fire, poison or magic damage along the blade, of a light
    // saber, of the wings of a Seraphim. Called once, by the drawing of an item's model.
    uintptr_t g_glowCall = 0;
    Thiscall<void(void* item, IDirect3DDevice7* device, uint32_t how)> g_glow{};
    constexpr const char* kItem = "53 8B 5C 24 08 56 57 8B 7C 24 14 8B F1 57 53 E8 ?? ?? ?? ?? 57 53 8B CE E8 ?? ?? ?? ?? 5F 5E 5B C2 08 00";
    const Sig::Entry kGlowSigs[] = {
        {"itemGlowCall", kItem, 24, Sig::Take::Match, &g_glowCall},
        {"itemGlow", kItem, 25, Sig::Take::Rel32, &g_glow},
    };

    void __fastcall glow(void* item, void*, IDirect3DDevice7* device, uint32_t how)
    {
        constexpr float kGlow = 0.6f;
        SparkLight::itemBegins();
        g_glow(item, device, how);
        SparkLight::itemEnds(kGlow);
    }

    // The flame of a torch in a hand (ENG 00775050, thiscall (device, where the torch is)). It has a light of the game's own, which stands
    // where the flame is on the torch, not where the torch is in the world: far away from every place.
    struct Matrix
    {
        float part[16];
    };
    Thiscall<void(void* flame, IDirect3DDevice7* device, Matrix where)> g_flame{};
    decltype(g_flame)::Ptr g_origFlame = nullptr;
    const Sig::Entry kFlameSigs[] = {
        {"torchFlame", "53 8B D9 55 56 8B 83 B4 00 00 00 57 8D 4B 08 50 51 E8 ?? ?? ?? ?? 8B C8 E8 ?? ?? ?? ?? 8B 93 40 21 00 00", 0, Sig::Take::Match, &g_flame},
    };

    void __fastcall flame(void* self, void* edx, IDirect3DDevice7* device, Matrix where)
    {
        constexpr float kTorch = 1.2f;
        SparkLight::itemBegins();
        g_origFlame(self, edx, device, where);
        SparkLight::itemEnds(kTorch);
    }

    constexpr size_t kCount = 4, kSlots = 8, kSlot = 0x90, kNumber = 0x68, kMostSlots = 64;

    template <class T>
    T at(const uint8_t* object, size_t offset)
    {
        T value;
        std::memcpy(&value, object + offset, sizeof(value));
        return value;
    }

    QuadBatch g_batch;

    void look()
    {
        const uint8_t* manager = *g_manager;
        const uint8_t* slots = manager ? at<const uint8_t*>(manager, kSlots) : nullptr;
        const uint32_t count = slots ? std::min<uint32_t>(at<uint32_t>(manager, kCount), kMostSlots) : 0;
        for (uint32_t i = 0; i < count; ++i)
        {
            const uint8_t* slot = slots + i * kSlot;
            if (const auto light = at<D3DLIGHT7>(slot, 0); at<uint32_t>(slot, kNumber) && light.dltType == D3DLIGHT_POINT && light.dvRange > 0.0f)
            {
                SparkLight::lit(light);
            }
        }
    }

    float seconds()
    {
        static LARGE_INTEGER s_last{};
        LARGE_INTEGER now, second;
        QueryPerformanceCounter(&now);
        QueryPerformanceFrequency(&second);
        const float passed = static_cast<float>(now.QuadPart - s_last.QuadPart) / static_cast<float>(second.QuadPart);
        s_last = now;
        return std::clamp(passed, 0.0f, 0.1f);
    }

    // The camera of the last frame's models, and the view it was for: the ground of the next frame is drawn before its camera is set.
    struct Seen
    {
        ModelCamera camera;
        int32_t middle[2];
        float zoom;
    };
    std::optional<Seen> g_seen;

    // For the view as it is by now.
    std::optional<ModelCamera> cameraNow()
    {
        int32_t middle[2];
        float zoom = 0.0f;
        if (!g_seen || !WorldOverlay::view(middle, zoom))
        {
            return std::nullopt;
        }
        ModelCamera camera = g_seen->camera;
        const float half[2] = {Resolution::width() / 2.0f, Resolution::height() / 2.0f}, larger = g_seen->zoom / zoom;
        for (int axis = 0; axis < 2; ++axis)
        {
            for (int row = 0; row < 3; ++row)
            {
                camera.m[row][axis] *= larger;
            }
            camera.m[3][axis] = half[axis] + (camera.m[3][axis] - half[axis]) * larger + static_cast<float>(g_seen->middle[axis] - middle[axis]) / zoom;
        }
        return camera;
    }

    void shine(IDirect3DDevice7* device, const ModelCamera& camera, float share)
    {
        constexpr float kByDay = 0.35f, kInTheDark = 1.0f;
        SparkLight::add(camera, share * (kByDay + (kInTheDark - kByDay) * NightLight::darkness()), g_batch);
        g_batch.draw(device, nullptr, QuadBatch::Blend::Light);
    }

    // Once the world is drawn: a little on what stands on the ground too. Not more, or the effects themselves would turn white.
    void onAll(IDirect3DDevice7* device)
    {
        look();
        const ModelCamera camera(device);
        SparkLight::gather(camera, seconds());
        Seen seen{camera, {}, 0.0f};
        g_seen = WorldOverlay::view(seen.middle, seen.zoom) ? std::optional(seen) : std::nullopt;
        constexpr float kOnAll = 0.2f;
        shine(device, camera, kOnAll);
    }
}

void SpellLights::ground(IDirect3DDevice7* device)
{
    if (const std::optional<ModelCamera> camera = cameraNow())
    {
        constexpr float kOnTheGround = 0.8f;
        shine(device, *camera, kOnTheGround);
    }
}

void SpellLights::install()
{
    if (!Config::render.spellLights)
    {
        return;
    }
    if (Sig::resolve(kSigs) != 0)
    {
        LOG("Spell lights: the effects' lights are not there, the ground keeps its color");
        return;
    }
    SparkLight::start();
    if (Sig::resolve(kGlowSigs) != 0 || !Patch::redirectCall(g_glowCall, reinterpret_cast<const void*>(&glow)))
    {
        LOG("Spell lights: the glow of weapons is not drawn as expected and gives hardly any light");
    }
    const bool torches = Sig::resolve(kFlameSigs) == 0;
    Patch::begin();
    if (torches)
    {
        Patch::hook(g_origFlame, g_flame, &flame, "torch's flame");
    }
    if (!Patch::commit() || !torches)
    {
        LOG("Spell lights: torches in a hand give none");
    }
    WorldOverlay::add(&onAll);
    LOG("Spell lights: on the ground in their colors");
}

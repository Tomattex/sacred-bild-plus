#include "game/volume_sliders.h"

#include "log.h"
#include "patch.h"
#include "sacred/address.h"
#include "sacred/ui.h"
#include "sig.h"

#include <windows.h>

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <iterator>

namespace
{
    using namespace Sacred;

    // The options window (cUI_Options): its show (ENG 00717040, thiscall (show), ret 4) fills the controls from the
    // settings; its input (ENG 007172F0, thiscall (event), ret 4) hands each event to the four sliders first, then to
    // the other controls, and on OK calls the save (ENG 00717C20, thiscall, no arguments), which writes the settings
    // and closes the window. No input sets a volume. The draw (ENG 00716E00) sends the sliders a press at the cursor
    // every drawn frame while the left button is held (cMouse +0 bit 8, ENG 00655920, called at 00716E44), and sets
    // the volume of a slider that took it, its position over its positions (126): the effects' (ENG 00677A60), the
    // speech's (00677FB0) and the music's (00677750), each thiscall (float) on the sound system (ENG 006770E0), which
    // keeps them at +0x78, +0x74 and +0x7C.
    Thiscall<uint32_t(cUI_Options* window, uint32_t show)> g_show{};
    decltype(g_show)::Ptr g_origShow = nullptr;
    Thiscall<uint32_t(cUI_Options* window, void* event)> g_input{};
    decltype(g_input)::Ptr g_origInput = nullptr;
    Thiscall<void(cUI_Options* window)> g_save{};
    decltype(g_save)::Ptr g_origSave = nullptr;
    Thiscall<uint32_t(void* mouse)> g_leftHeld{};
    uintptr_t g_heldCall = 0;
    Cdecl<void*()> g_soundSystem{};

    using Setter = Thiscall<void(void* sound, float volume)>;
    struct Volume
    {
        cUI_Slider* cUI_Options::*slider;
        uintptr_t field;            // in the sound system
        Setter set;
    };
    Volume g_volumes[] = {
        {&cUI_Options::sfxVolume, 0x78, {}},
        {&cUI_Options::voiceVolume, 0x74, {}},
        {&cUI_Options::musicVolume, 0x7C, {}},
    };

    // A volume's `mov ecx, [esi+slider]; call value; mov ecx, [esi+slider]; ... fild; push ecx; fdivr; fstp [esp];
    // call soundSystem; mov ecx, eax; call set` in the draw.
#define SB_VOLUME_SET(slider)                                                                                         \
    "8B 8E " slider " 01 00 00 E8 ?? ?? ?? ?? 8B 8E " slider " 01 00 00 89 44 24 10 89 5C 24 14 DF 6C 24 10 D9 5C 24 50 " \
    "E8 ?? ?? ?? ?? 89 44 24 10 89 5C 24 14 DF 6C 24 10 51 D8 7C 24 54 D9 1C 24 E8 ?? ?? ?? ?? 8B C8 E8"
    // The draw's `test byte [esi+10h], 1; jz; push edi; mov ecx, esi; call; call mouse; call mouse; mov ecx, eax;
    // call leftHeld; test al, al; jz`.
    constexpr const char* kHeld =
        "F6 46 10 01 0F 84 ?? ?? ?? ?? 57 8B CE E8 ?? ?? ?? ?? E8 ?? ?? ?? ?? E8 ?? ?? ?? ?? 8B C8 E8 ?? ?? ?? ?? 84 C0 0F 84";
    const Sig::Entry kSigs[] = {
        {"cUI_Options_show",
            "64 A1 00 00 00 00 6A FF 68 ?? ?? ?? ?? 50 8B 44 24 10 64 89 25 00 00 00 00 83 EC 24 53 56 8B F1 50 E8 ?? ?? ?? ?? "
            "8A 44 24 3C 33 DB 3A C3",
            0, Sig::Take::Match, &g_show},
        {"cUI_Options_input",
            "6A FF 68 ?? ?? ?? ?? 64 A1 00 00 00 00 50 64 89 25 00 00 00 00 83 EC 7C 53 55 56 57 8B BC 24 9C 00 00 00 8B F1 57 E8",
            0, Sig::Take::Match, &g_input},
        // The input's OK: `mov ecx, [esi+15Ch]; push edi; mov eax, [ecx]; call [eax+10h]; test al, al; jz; mov ecx,
        // esi; call save`.
        {"cUI_Options_save", "8B 8E 5C 01 00 00 57 8B 01 FF 50 10 84 C0 0F 84 ?? ?? ?? ?? 8B CE E8", 23, Sig::Take::Rel32,
            &g_save},
        {"optionsHeldCall", kHeld, 30, Sig::Take::Match, &g_heldCall},
        {"cMouse_leftHeld", kHeld, 31, Sig::Take::Rel32, &g_leftHeld},
        {"soundSystem (options)", SB_VOLUME_SET("A8"), 59, Sig::Take::Rel32, &g_soundSystem},
        {"sfxVolume_set", SB_VOLUME_SET("A8"), 66, Sig::Take::Rel32, &g_volumes[0].set},
        {"voiceVolume_set", SB_VOLUME_SET("AC"), 66, Sig::Take::Rel32, &g_volumes[1].set},
        {"musicVolume_set", SB_VOLUME_SET("B0"), 66, Sig::Take::Rel32, &g_volumes[2].set},
    };
#undef SB_VOLUME_SET

    constexpr size_t kVolumes = std::size(g_volumes);

    // The window while it is open, the volumes it opened with, and the slider positions last set.
    cUI_Options* g_window = nullptr;
    bool g_saved = false;
    float g_opening[kVolumes] = {};
    uint32_t g_applied[kVolumes] = {};

    float volumeOf(void* sound, const Volume& v)
    {
        float value = 0.0f;
        std::memcpy(&value, static_cast<const uint8_t*>(sound) + v.field, sizeof(value));
        return value;
    }

    // Sets the volume of each slider whose position changed since it was last set, as the draw does on a press.
    void apply(cUI_Options* window)
    {
        void* sound = g_soundSystem();
        for (size_t i = 0; i < kVolumes && sound; ++i)
        {
            cUI_Slider* slider = window->*g_volumes[i].slider;
            if (!slider || slider->count == 0)
            {
                continue;
            }
            const uint32_t position = slider->value();
            if (position != g_applied[i])
            {
                g_applied[i] = position;
                g_volumes[i].set(sound, static_cast<float>(position) / static_cast<float>(slider->count));
            }
        }
    }

    uint32_t __fastcall show(cUI_Options* window, void* edx, uint32_t shown)
    {
        const uint32_t result = g_origShow(window, edx, shown);
        void* sound = g_soundSystem();
        if ((shown & 0xFF) && window != g_window)
        {
            g_window = window;
            g_saved = false;
            for (size_t i = 0; i < kVolumes; ++i)
            {
                cUI_Slider* slider = window->*g_volumes[i].slider;
                g_opening[i] = sound ? volumeOf(sound, g_volumes[i]) : 0.0f;
                g_applied[i] = slider ? slider->value() : 0;
            }
        }
        else if (!(shown & 0xFF) && window == g_window)
        {
            // Closed without OK (Cancel, Esc): the volumes it opened with.
            for (size_t i = 0; i < kVolumes && sound && !g_saved; ++i)
            {
                if (volumeOf(sound, g_volumes[i]) != g_opening[i])
                {
                    g_volumes[i].set(sound, g_opening[i]);
                }
            }
            g_window = nullptr;
        }
        return result;
    }

    uint32_t __fastcall input(cUI_Options* window, void* edx, void* event)
    {
        const uint32_t result = g_origInput(window, edx, event);
        if (window == g_window)
        {
            apply(window);
        }
        return result;
    }

    void __fastcall save(cUI_Options* window, void* edx)
    {
        g_saved = true;
        if (window == g_window)
        {
            apply(window);
        }
        g_origSave(window, edx);
    }

    // The draw's press while the left button is held, at most at the pace of 60 frames a second: credit for a press
    // grows with the time between draws, one press for a 60th of a second.
    double g_credit = 1.0;
    LARGE_INTEGER g_lastDraw{};

    uint32_t __fastcall leftHeld(void* mouse, void* edx)
    {
        const uint32_t held = g_leftHeld.ptr()(mouse, edx);
        LARGE_INTEGER now, frequency;
        QueryPerformanceCounter(&now);
        QueryPerformanceFrequency(&frequency);
        const double frames = g_lastDraw.QuadPart
            ? static_cast<double>(now.QuadPart - g_lastDraw.QuadPart) * 60.0 / static_cast<double>(frequency.QuadPart)
            : 1.0;
        g_lastDraw = now;
        if (!(held & 0xFF))
        {
            g_credit = 1.0;
            return held;
        }
        g_credit = std::min(g_credit + frames, 1.5);
        if (g_credit < 0.9)     // a frame of 60 a little early still presses
        {
            return 0;
        }
        g_credit -= 1.0;
        return held;
    }
}

float VolumeSliders::movieVolume()
{
    // The accessor's own pointer (`mov eax, [sound]` at +16h), so that a movie before the sound system does not make it.
    constexpr uintptr_t kLoad = 0x16, kEffects = 0x78, kSpeech = 0x74;
    const auto* code = reinterpret_cast<const uint8_t*>(g_soundSystem.address);
    if (!code || code[kLoad] != 0xA1)
    {
        return 1.0f;
    }
    uintptr_t at = 0;
    std::memcpy(&at, code + kLoad + 1, sizeof(at));
    const auto* sound = *reinterpret_cast<const uint8_t* const*>(at);
    if (!sound)
    {
        return 1.0f;
    }
    float effects = 1.0f, speech = 1.0f;
    std::memcpy(&effects, sound + kEffects, sizeof(effects));
    std::memcpy(&speech, sound + kSpeech, sizeof(speech));
    return std::clamp(std::max(effects, speech), 0.0f, 1.0f);
}

void VolumeSliders::install()
{
    if (Sig::resolve(kSigs) != 0)
    {
        LOG("Volume sliders: the options window's code is not there, the wheel and keys don't set the volume at once");
        return;
    }
    Patch::begin();
    Patch::hook(g_origShow, g_show, &show, "cUI_Options show");
    Patch::hook(g_origInput, g_input, &input, "cUI_Options input");
    Patch::hook(g_origSave, g_save, &save, "cUI_Options save");
    const bool hooked = Patch::commit();
    const bool paced = Patch::redirectCall(g_heldCall, reinterpret_cast<const void*>(&leftHeld));
    LOG("Volume sliders: set at once {}, held presses at 60 a second {}", hooked ? "on" : "off", paced ? "on" : "off");
}

#include "game/loaded_clips.h"

#include "log.h"
#include "patch.h"
#include "sig.h"

#include <windows.h>

#include <cstdint>
#include <cstring>

namespace
{
    // The model's record (ENG 0044FC50; the creatures' and every model's that keeps a clip) writes its animation
    // control's (+0x48, three dwords) speed, Granny's animation parameter 2, which the clip's start (ENG 00413610)
    // set to the rate times the clip's own factor and GameSpeed (1.25), and the creature's play (ENG 005930B0) also
    // times its own time's factor (+0x2C9). Its load plays the slot in play (+0x64) anew through the model's virtual
    // play (+0x2C; thiscall (slot, loops, rate), ret 0xC) with that speed as the rate (ENG 0045010D: `mov ecx, edi;
    // call [eax+2Ch]`, edi the model), so the factors went in twice: a wolf's dying clip played at 1.5625 instead of
    // 1.25. That call now goes through replay, which plays the slot as before and then puts the speed back.
    struct Control
    {
        uint32_t a, b, c;
    };
    constexpr uintptr_t kControl = 0x48;
    constexpr uintptr_t kPlay = 0x2C;
    constexpr int kSpeed = 2;

    using PlayFn = uint8_t(__fastcall*)(void* model, void* edx, uint32_t slot, float loops, float rate);
    using SetParameterFn = void(__stdcall*)(Control control, int parameter, double value);

    uintptr_t g_replayCall = 0;
    SetParameterFn g_setParameter = nullptr;

    const Sig::Entry kSigs[] = {
        // `fstp dword [esp]; push ecx; mov ecx, edi; call [eax+2Ch]; jmp ...`
        {"modelReplayCall", "D9 1C 24 51 8B CF FF 50 2C EB 09", 4, Sig::Take::Match, &g_replayCall},
    };

    uint8_t __fastcall replay(void* model, void* edx, uint32_t slot, float loops, float rate)
    {
        const auto play = (*static_cast<PlayFn* const*>(model))[kPlay / sizeof(PlayFn)];
        const uint8_t played = play(model, edx, slot, loops, rate);
        const Control control = *reinterpret_cast<const Control*>(static_cast<const uint8_t*>(model) + kControl);
        if (control.a || control.b || control.c)
        {
            g_setParameter(control, kSpeed, rate);
        }
        return played;
    }
    const void* g_replay = reinterpret_cast<const void*>(&replay);

    // In place of `mov ecx, edi; call [eax+2Ch]`: the model (edi there) as `this`, on to replay.
    __declspec(naked) void replayCall()
    {
        __asm
        {
            mov ecx, edi
            jmp dword ptr [g_replay]
        }
    }
}

void LoadedClips::install()
{
    const HMODULE granny = GetModuleHandleW(L"granny.dll");
    g_setParameter = reinterpret_cast<SetParameterFn>(
        granny ? GetProcAddress(granny, "_GrannySetAnimationParameter@24") : nullptr);
    if (Sig::resolve(kSigs) != 0 || !g_setParameter || !Patch::verify(g_replayCall, {0x8B, 0xCF, 0xFF, 0x50, 0x2C}))
    {
        LOG("Loaded clips: the models' load is not there, clips in play at a save may play too fast after its load");
        return;
    }
    uint8_t call[5] = {0xE8};
    const int32_t rel = static_cast<int32_t>(reinterpret_cast<uintptr_t>(&replayCall) - (g_replayCall + 5));
    std::memcpy(call + 1, &rel, sizeof(rel));
    if (Patch::write(g_replayCall, call, sizeof(call)))
    {
        LOG("Loaded clips: clips in play at a save play on at their speed after its load");
    }
}

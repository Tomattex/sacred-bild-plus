#include "game/rain_sound.h"
#include "game/sacred_addr.h"

#include "log.h"
#include "patch.h"
#include "sacred/address.h"
#include "sig.h"

#include <cstdint>

// The weather (the renderer, ENG 00417E70) keeps the rain's flag (+0x10 bit 1), its drops' count (+0x1C, moving
// toward the wanted +0x20) and the voice of its loop (+0x64, u16, 0xFFFF for none). Its update (ENG 0041A4F0,
// thiscall (dt), ret 4) starts the loop where there is none and sets its volume to count / 3000 while the count moves,
// and ends it once the count reaches a wanted 0. Its drawing (ENG 004190D0) draws nothing in a dungeon (+0x9E0C,
// ENG 004191AE) and no rain at the detail level 0 (the options' first byte, ENG 0182EE78). The dungeon's byte holds
// only from the view's weather (ENG 00626005, in the world's drawing) to the frame's end (ENG 00418FB0 clears it), so
// the update, which runs before the world is drawn, never sees it: the drawing's answer is kept for the next update.
namespace
{
    using namespace Sacred;

    Thiscall<void(void* weather, float dt)> g_update{};
    decltype(g_update)::Ptr g_origUpdate = nullptr;
    decltype(Addr::weatherRender)::Ptr g_origRender = nullptr;
    // The update's two starts of the loop: `mov ecx, eax; call startLoop; mov [esi+64h], ax` (ENG 0041A75B,
    // 0041A7D8). startLoop (ENG 006934E0) is cMSS's: thiscall, 7 arguments (the sample, ...), ret 1Ch -> the voice.
    uintptr_t g_startCalls[2] = {};
    uintptr_t g_startLoop = 0;
    // The sound system (ENG 006770E0, cdecl () -> cMSS) and its end of a voice (ENG 00697410, thiscall (voice), ret 4),
    // from the update's end of the loop.
    uintptr_t g_sound = 0;
    uintptr_t g_stopVoice = 0;

    constexpr uintptr_t kRainLoop = 0x64, kInDungeon = 0x9E0C;
    constexpr uint16_t kNoLoop = 0xFFFF;
    bool g_inDungeon = false;   // as the last drawing saw it (the update and the drawing run on the render thread)

    const Sig::Entry kSigs[] = {
        {"weatherUpdate",
            "64 A1 00 00 00 00 6A FF 68 ?? ?? ?? ?? 50 64 89 25 00 00 00 00 81 EC 90 00 00 00 53 55 56 57 8B F1", 0,
            Sig::Take::Match, &g_update},
        // ... `fild [esi+1Ch]; push ecx; mov cx, [esi+64h]` (the count rises)
        {"rainLoopStart", "8B C8 E8 ?? ?? ?? ?? 66 89 46 64 DB 46 1C 51 66 8B 4E 64", 2, Sig::Take::Match,
            &g_startCalls[0]},
        {"cMSS_startLoop", "8B C8 E8 ?? ?? ?? ?? 66 89 46 64 DB 46 1C 51 66 8B 4E 64", 3, Sig::Take::Rel32, &g_startLoop},
        // ... `fild [esi+1Ch]; mov ax, [esi+64h]; push ecx` (it falls)
        {"rainLoopStart2", "8B C8 E8 ?? ?? ?? ?? 66 89 46 64 DB 46 1C 66 8B 46 64 51", 2, Sig::Take::Match,
            &g_startCalls[1]},
        // `mov ax, [esi+64h]; cmp ax, 0FFFFh; je; push eax; call sound; mov ecx, eax; call stopVoice;
        // mov word [esi+64h], 0FFFFh`
        {"rainLoopStopSound", "66 8B 46 64 66 3D FF FF 74 13 50 E8 ?? ?? ?? ?? 8B C8 E8 ?? ?? ?? ?? 66 C7 46 64 FF FF", 12,
            Sig::Take::Rel32, &g_sound},
        {"rainLoopStopVoice", "66 8B 46 64 66 3D FF FF 74 13 50 E8 ?? ?? ?? ?? 8B C8 E8 ?? ?? ?? ?? 66 C7 46 64 FF FF", 19,
            Sig::Take::Rel32, &g_stopVoice},
    };

    // The drawing's tests: in a dungeon nothing, at the detail level 0 no rain.
    bool silent()
    {
        const bool lowestDetail = Addr::g_gameSettings.address && (*Addr::g_gameSettings)[0] == 0;
        return g_inDungeon || lowestDetail;
    }

    void __fastcall render(void* weather, void* edx, void* device, uint32_t a, uint32_t b, uint32_t c)
    {
        g_inDungeon = static_cast<const uint8_t*>(weather)[kInDungeon] != 0;
        g_origRender(weather, edx, device, a, b, c);
    }

    using StartLoop = uint32_t(__fastcall*)(void* sound, void* edx, uint32_t a1, uint32_t a2, uint32_t a3, uint32_t a4,
                                            uint32_t a5, uint32_t a6, uint32_t a7);

    // In place of the update's starts of the loop: none where the rain is not drawn.
    uint32_t __fastcall startRain(void* sound, void* edx, uint32_t a1, uint32_t a2, uint32_t a3, uint32_t a4,
                                  uint32_t a5, uint32_t a6, uint32_t a7)
    {
        if (silent())
        {
            return kNoLoop;
        }
        return reinterpret_cast<StartLoop>(g_startLoop)(sound, edx, a1, a2, a3, a4, a5, a6, a7);
    }

    // A loop that plays as the hero enters a dungeon or the detail goes to 0 ends.
    void __fastcall update(void* weather, void* edx, float dt)
    {
        g_origUpdate(weather, edx, dt);
        auto* loop = reinterpret_cast<uint16_t*>(static_cast<uint8_t*>(weather) + kRainLoop);
        if (*loop != kNoLoop && silent())
        {
            using Sound = void*(__cdecl*)();
            using StopVoice = void(__fastcall*)(void* sound, void* edx, uint32_t voice);
            reinterpret_cast<StopVoice>(g_stopVoice)(reinterpret_cast<Sound>(g_sound)(), nullptr, *loop);
            *loop = kNoLoop;
        }
    }
}

void RainSound::install()
{
    if (Sig::resolve(kSigs) != 0 || !Addr::weatherRender)
    {
        LOG("Rain sound: the weather's code is not there, the rain may still be heard in dungeons");
        return;
    }
    bool starts = true;
    for (uintptr_t call : g_startCalls)
    {
        starts = Patch::redirectCall(call, reinterpret_cast<const void*>(&startRain)) && starts;
    }
    Patch::begin();
    Patch::hook(g_origUpdate, g_update, &update, "weather update (rain loop)");
    Patch::hook(g_origRender, Addr::weatherRender, &render, "weather render (dungeon)");
    const bool stops = Patch::commit();
    LOG("Rain sound: none in dungeons and at the detail level 0 {}, a playing loop ends there {}", starts ? "on" : "off",
        stops ? "on" : "off");
}

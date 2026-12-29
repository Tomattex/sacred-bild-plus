#include "game/voice_end.h"

#include "log.h"
#include "patch.h"
#include "sacred/address.h"
#include "sig.h"

#include <atomic>
#include <cstdint>

namespace
{
    using namespace Sacred;

    // What a line's sample calls at its end (ENG 00693480, for one with a place in the world 00693460, stdcall (sample)), as they are
    // registered: `push 1.0; push 2.5; call sound; mov ecx, eax; call fade; ret 4`. The fade (ENG 006792A0, thiscall on the sound system
    // (seconds, share of the volume)) takes the sound lock (its +60h).
    constexpr uintptr_t kSoundCall = 10, kFadeCall = 17;
    uintptr_t g_ends[2] = {};
    Cdecl<void*()> g_sound{};
    Thiscall<void(void* sound, float seconds, float share)> g_fade{};
    const Sig::Entry kSigs[] = {
        {"voiceEndPlaced", "8B 0B 68 ?? ?? ?? ?? 51 FF 15 ?? ?? ?? ?? E9", 3, Sig::Take::Abs32, &g_ends[0]},
        {"voiceEnd", "8B 17 68 ?? ?? ?? ?? 52 FF 15 ?? ?? ?? ?? 8B 4C 24 2C", 3, Sig::Take::Abs32, &g_ends[1]},
    };
    bool g_ready = false;
    std::atomic<bool> g_due{false};
    std::atomic<float> g_seconds{2.5f}, g_share{1.0f};

    void __fastcall later(void* /*sound*/, void* /*edx*/, float seconds, float share)
    {
        g_seconds = seconds;
        g_share = share;
        g_due = true;
    }

    uintptr_t target(uintptr_t call)
    {
        return call + 5 + static_cast<uintptr_t>(static_cast<intptr_t>(*reinterpret_cast<const int32_t*>(call + 1)));
    }
}

void VoiceEnd::frame()
{
    if (g_ready && g_due.exchange(false))
    {
        if (void* sound = g_sound())
        {
            g_fade(sound, g_seconds.load(), g_share.load());
        }
    }
}

void VoiceEnd::install()
{
    bool found = Sig::resolve(kSigs) == 0;
    for (const uintptr_t end : g_ends)
    {
        found = found && Patch::verify(end, {0x68, 0x00, 0x00, 0x80, 0x3F, 0x68, 0x00, 0x00, 0x20, 0x40, 0xE8}) && Patch::verify(end + kFadeCall, {0xE8});
    }
    if (!found || target(g_ends[0] + kFadeCall) != target(g_ends[1] + kFadeCall))
    {
        LOG("Voice end: its code is not there, the music comes back as the game does it");
        return;
    }
    g_sound.address = target(g_ends[0] + kSoundCall);
    g_fade.address = target(g_ends[0] + kFadeCall);
    g_ready = true;
    bool ok = true;
    for (const uintptr_t end : g_ends)
    {
        ok = Patch::redirectCall(end + kFadeCall, reinterpret_cast<const void*>(&later)) && ok;
    }
    LOG("Voice end: the music comes back from the drawing thread, not inside the sound library {}", ok ? "on" : "off");
}

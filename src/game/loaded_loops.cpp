#include "game/loaded_loops.h"

#include "log.h"
#include "patch.h"
#include "sacred/address.h"
#include "sig.h"

#include <cstdint>
#include <utility>

namespace
{
    // The particle systems' manager keeps its systems in a vector of pointers (+0x18 to +0x1C); its record (ENG
    // 007CC3B0, thiscall (stream, save), ret 8) makes each system of a load anew by its type (the system's +4, the
    // factory ENG 007C7CB0) and has it read its own record. A system's loop is the sound manager's (ENG 006770E0)
    // looped play (ENG 006934E0, thiscall (sound, 0, 0.5, 0.5, 1, emitter, volume), ret 0x1C) whose handle it keeps
    // in the word +0xB0 until its destructor stops it (ENG 00761A45); the constructor sets it to none (ENG 007619CC)
    // and the classes' starts (virtual +0x10) play it, 25 places in all, the emitter the system's +0xAC each time.
    // The kinds below are those whose start plays it (the sound and the volume of each start); two do so for some of
    // their events alone, told by a value their record keeps. Not here: 815, which plays its loop elsewhere (ENG
    // 00772DE6), and 790 (FX_FIRE_CIRCLE), whose start plays it by a value of its event that the system doesn't keep.
    struct Loop
    {
        uint16_t type;
        uint16_t sound;
        float volume;
    };
    constexpr Loop kLoops[] = {
        {787, 0x0DB, 0.4f},     // a torch's flame (ENG 007753CB)
        {792, 0x806, 1.0f},
        {804, 0x7EF, 1.0f},     // FX_HOLYLIGHT
        {814, 0x7F4, 1.0f},     // FX_HOLYWALL
        {819, 0x7F8, 1.0f},
        {820, 0x7D6, 1.0f},     // FX_HELLFIRE
        {826, 0x7E1, 1.0f},     // FX_TWISTER
        {834, 0x7E6, 1.0f},
        {835, 0x7EC, 1.0f},
        {846, 0x7DA, 1.0f},
        {850, 0x80A, 1.0f},
        {857, 0x81B, 1.0f},
        {862, 0x81B, 1.0f},     // its event's +0x3C (kept at +0x20A0) 407h or 409h alone (ENG 00793D6D)
        {864, 0x805, 1.0f},
        {869, 0x814, 1.0f},
        {871, 0x813, 1.0f},
        {905, 0x80A, 1.0f},
        {1005, 0x847, 1.0f},
        {1013, 0x84B, 1.0f},    // its event's +0x38 (kept at +0x20A9) 1 alone (ENG 007B1A26)
        {1015, 0x84C, 1.0f},
        {1019, 0x7F8, 1.0f},
        {1161, 0x84B, 1.0f},
        {1162, 0x80A, 1.0f},
    };
    constexpr uintptr_t kType = 0x04, kEmitter = 0xAC, kLoopHandle = 0xB0;
    constexpr uint16_t kNone = 0xFFFF;

    struct SystemList
    {
        uint8_t** begin;
        uint8_t** end;
    };
    constexpr uintptr_t kSystems = 0x18;

    Sacred::Thiscall<uint32_t(void* manager, void* stream, uint32_t save)> g_record{};
    decltype(g_record)::Ptr g_origRecord = nullptr;
    Sacred::Cdecl<void*()> g_sounds{};
    Sacred::Thiscall<uint16_t(void* sounds, uint32_t sound, uint32_t zero, float a, float b, uint32_t loop,
        uint32_t emitter, float volume)> g_playLoop{};
    // A loop asked for during a load is refused: the load (ENG 0061B6F0) stops the sounds at its start (the sound
    // manager's event 0xC with 5, ENG 0061B87B) and lets them go again near its end (0xC with 3 and the hero's
    // place, ENG 0061CA49), and a load from the menus comes with a new engine, which mutes the effects (0xC, 6 with
    // 1, ENG 0060AC68, the flag +0x89 that the play tests) until the menus' load has run (0xC, 6 with 0, ENG
    // 0060C733). The event (ENG 0067A7A0, thiscall with 10 arguments, ret 0x28) is called at both places through
    // soundsBack, which plays the loaded systems' loops after it once the effects aren't muted.
    Sacred::Thiscall<uint32_t(void* sounds, uint32_t event, uint32_t a, uint32_t b, uint32_t c, uint32_t d,
        uint32_t e, uint32_t f, uint32_t g, uint32_t h, uint32_t i)> g_soundEvent{};
    uintptr_t g_soundsBackCall = 0, g_unmuteCall = 0;
    constexpr uintptr_t kMuted = 0x89;
    void* g_loadedBy = nullptr;     // the systems' manager, from its load until its systems' loops play

    // The start of FX_FIRE_CIRCLE's loop: `push 7E3h; call sounds; mov ecx, eax; call playLoop; mov [esi+0B0h], ax`.
    constexpr const char* kPlay = "68 E3 07 00 00 E8 ?? ?? ?? ?? 8B C8 E8 ?? ?? ?? ?? 66 89 86 B0 00 00 00";
    const Sig::Entry kSigs[] = {
        // `sub esp, 2Ch; push ebx; push ebp; push esi; mov ebx, ecx; push edi; mov [esp+1Ch], ebx; call ...`
        {"cParticleSystemManager_record", "83 EC 2C 53 55 56 8B D9 57 89 5C 24 1C E8", 0, Sig::Take::Match, &g_record},
        {"soundManager", kPlay, 6, Sig::Take::Rel32, &g_sounds},
        {"playLoop", kPlay, 13, Sig::Take::Rel32, &g_playLoop},
        // `push edx; push eax; push 3; push 0Ch; call sounds; mov ecx, eax; call event; mov edx, [esi]; push ebx;
        // push 16h`
        {"loadSoundsBackCall", "52 50 6A 03 6A 0C E8 ?? ?? ?? ?? 8B C8 E8 ?? ?? ?? ?? 8B 16 53 6A 16", 13,
            Sig::Take::Match, &g_soundsBackCall},
        {"soundEvent", "52 50 6A 03 6A 0C E8 ?? ?? ?? ?? 8B C8 E8 ?? ?? ?? ?? 8B 16 53 6A 16", 14, Sig::Take::Rel32,
            &g_soundEvent},
        // `push 6; push 0Ch; mov edi, 3; call sounds; mov ecx, eax; call event`
        {"menuLoadUnmuteCall", "6A 06 6A 0C BF 03 00 00 00 E8 ?? ?? ?? ?? 8B C8 E8", 16, Sig::Take::Match,
            &g_unmuteCall},
    };

    template <class T>
    T field(const uint8_t* object, uintptr_t offset)
    {
        return *reinterpret_cast<const T*>(object + offset);
    }

    const Loop* loopOf(const uint8_t* system)
    {
        const uint32_t type = field<uint32_t>(system, kType);
        for (const Loop& loop : kLoops)
        {
            if (loop.type != type)
            {
                continue;
            }
            if (type == 862)
            {
                const uint32_t art = field<uint32_t>(system, 0x20A0);
                return art == 0x407 || art == 0x409 ? &loop : nullptr;
            }
            if (type == 1013)
            {
                return field<uint8_t>(system, 0x20A9) == 1 ? &loop : nullptr;
            }
            return &loop;
        }
        return nullptr;
    }

    uint32_t __fastcall record(void* manager, void* edx, void* stream, uint32_t save)
    {
        const uint32_t result = g_origRecord(manager, edx, stream, save);
        if (!(save & 0xFF))
        {
            g_loadedBy = manager;
        }
        return result;
    }

    // The loops of the systems the load made, once the load lets the sounds play again.
    uint32_t __fastcall soundsBack(void* sounds, void* edx, uint32_t event, uint32_t a, uint32_t b, uint32_t c,
        uint32_t d, uint32_t e, uint32_t f, uint32_t g, uint32_t h, uint32_t i)
    {
        const uint32_t result = g_soundEvent.ptr()(sounds, edx, event, a, b, c, d, e, f, g, h, i);
        if (!g_loadedBy || field<uint8_t>(static_cast<const uint8_t*>(sounds), kMuted))
        {
            return result;
        }
        void* manager = std::exchange(g_loadedBy, nullptr);
        const SystemList& systems = *reinterpret_cast<const SystemList*>(static_cast<uint8_t*>(manager) + kSystems);
        int started = 0;
        for (uint8_t** at = systems.begin; at && at < systems.end; ++at)
        {
            uint8_t* system = *at;
            const Loop* loop = system ? loopOf(system) : nullptr;
            if (!loop || field<uint16_t>(system, kLoopHandle) != kNone)
            {
                continue;
            }
            *reinterpret_cast<uint16_t*>(system + kLoopHandle) =
                g_playLoop(g_sounds(), loop->sound, 0, 0.5f, 0.5f, 1, field<uint32_t>(system, kEmitter), loop->volume);
            ++started;
        }
        if (started)
        {
            LOG("Effect loops: {} effects of the savegame sound again", started);
        }
        return result;
    }
}

void LoadedLoops::install()
{
    if (Sig::resolve(kSigs) != 0)
    {
        LOG("Effect loops: the effects' code is not there, effects stay silent after a load");
        return;
    }
    Patch::begin();
    Patch::hook(g_origRecord, g_record, &record, "cParticleSystemManager record");
    if (Patch::commit() && Patch::redirectCall(g_soundsBackCall, reinterpret_cast<const void*>(&soundsBack)) &&
        Patch::redirectCall(g_unmuteCall, reinterpret_cast<const void*>(&soundsBack)))
    {
        LOG("Effect loops: effects that sound while they last sound again after a load");
    }
}

#include "game/portal_sound.h"

#include "log.h"
#include "patch.h"
#include "sacred/address.h"
#include "sig.h"

#include <cstdint>

// Sacred's EE_USEPORTAL handler teleported the hero and then sent the sound system event 9 / 0x47, which plays
// SOUND_FX_SPELL_TELEPORTER_ENGAGE (sound.pak slot 0x828, the same sample in Sacred Gold). Sacred Gold's handler
// (the teleport call ENG 00619723) logs "EE_USEPORTAL id=[%d] to [%d,%d]" in the event's place, so portals are
// silent; its sound system still plays the sound for the event.
namespace
{
    constexpr uint32_t kEventType = 9, kTeleporterEngage = 0x47;

    uintptr_t g_teleportCall = 0;
    // (object, x, y, 0, 1) as the handler calls it
    Sacred::Thiscall<uint32_t(void* object, int32_t x, int32_t y, uint32_t a, uint32_t b)> g_teleport{};
    // The sound system's instance, made on first use (ENG 006770E0).
    Sacred::Cdecl<void*()> g_soundSystem{};
    // cMSS::receive_event (ENG 0067A7A0): (type, sub, 8 parameters), ret 28h.
    Sacred::Thiscall<void(void* self, uint32_t type, uint32_t sub, uint32_t p0, uint32_t p1, uint32_t p2, uint32_t p3,
        uint32_t p4, uint32_t p5, uint32_t p6, uint32_t p7)> g_soundEvent{};

    // The teleport to the portal's coordinates, then the log: `push 1; push esi; push ebx; push edi; mov ecx, eax;
    // call teleport; mov ecx, [ebp+8]; push ebx; push edi; push ecx; push "EE_USEPORTAL ..."`.
    constexpr const char* kTeleportCall = "6A 01 56 53 57 8B C8 E8 ?? ?? ?? ?? 8B 4D 08 53 57 51 68";
    const Sig::Entry kSigs[] = {
        {"usePortalTeleportCall", kTeleportCall, 7, Sig::Take::Match, &g_teleportCall},
        {"usePortalTeleport", kTeleportCall, 8, Sig::Take::Rel32, &g_teleport},
        {"soundSystem", "6A FF 68 ?? ?? ?? ?? 64 A1 00 00 00 00 50 64 89 25 00 00 00 00 51 A1 ?? ?? ?? ?? 85 C0 75 48 68 A0 BD 00 00",
            0, Sig::Take::Match, &g_soundSystem},
        {"soundSystem_receiveEvent",
            "64 A1 00 00 00 00 6A FF 68 ?? ?? ?? ?? 50 A0 ?? ?? ?? ?? 64 89 25 00 00 00 00 81 EC B8 00 00 00 84 C0 53 55 56 57 8B E9",
            0, Sig::Take::Match, &g_soundEvent},
    };

    uint32_t __fastcall teleport(void* object, void* edx, int32_t x, int32_t y, uint32_t a, uint32_t b)
    {
        const uint32_t result = g_teleport.ptr()(object, edx, x, y, a, b);
        if (void* sound = g_soundSystem())
        {
            g_soundEvent(sound, kEventType, kTeleporterEngage, 0, 0, 0, 0, 0, 0, 0, 0);
        }
        return result;
    }
}

void PortalSound::install()
{
    if (Sig::resolve(kSigs) != 0 || !Patch::redirectCall(g_teleportCall, reinterpret_cast<const void*>(&teleport)))
    {
        LOG("Portal sound: the portal handler is not there, portals stay silent");
        return;
    }
    LOG("Portal sound: on");
}

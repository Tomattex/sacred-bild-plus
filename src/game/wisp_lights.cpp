#include "game/wisp_lights.h"

#include "log.h"
#include "patch.h"
#include "sacred/address.h"
#include "sig.h"

#include <cstdint>

namespace
{
    // cObjectFX's update (ENG 005A6680), for an effect with an owner but no other target: it asks the owner's body for
    // a place (ENG 0044CBB0, false without a model) into its +0xB8 and stops the effect if that fails. For the wisp's
    // it then writes the effect's own place over the answer.
    constexpr uintptr_t kType = 0x10, kPlace = 0xB8;
    constexpr uint32_t kWispLight = 0x48A;
    Sacred::Thiscall<uint8_t(void* body, float* place, uint32_t exact)> g_bodyPlace{};
    uintptr_t g_bodyPlaceCall = 0;

    // `lea edi, [esi+0B8h]; push 1; push edi; mov ecx, eax; call bodyPlace; test al, al; jz; mov eax, [esi+10h];
    // cmp eax, 48Ah`
    constexpr const char* kCall =
        "8D BE B8 00 00 00 6A 01 57 8B C8 E8 ?? ?? ?? ?? 84 C0 0F 84 ?? ?? ?? ?? 8B 46 10 3D 8A 04 00 00";
    const Sig::Entry kSigs[] = {
        {"effectBodyPlaceCall", kCall, 11, Sig::Take::Match, &g_bodyPlaceCall},
        {"creatureBodyPlace", kCall, 12, Sig::Take::Rel32, &g_bodyPlace},
    };

    uint8_t __fastcall bodyPlace(void* body, void*, float* place, uint32_t exact)
    {
        if (const uint8_t found = g_bodyPlace(body, place, exact))
        {
            return found;
        }
        const uint8_t* effect = reinterpret_cast<const uint8_t*>(place) - kPlace;
        return *reinterpret_cast<const uint32_t*>(effect + kType) == kWispLight;
    }
}

void WispLights::install()
{
    if (Sig::resolve(kSigs) != 0 || !Patch::redirectCall(g_bodyPlaceCall, reinterpret_cast<const void*>(&bodyPlace)))
    {
        LOG("Wisp lights: the effects' update is not there, Will-o'-the-Wisps out of view still go dark");
        return;
    }
    LOG("Wisp lights: Will-o'-the-Wisps keep their light out of view");
}

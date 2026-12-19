#include "game/loaded_effects.h"

#include "log.h"
#include "patch.h"
#include "sacred/address.h"
#include "sacred/object.h"
#include "sig.h"

#include <intrin.h>
#include <cstdint>


namespace
{
    // cObjectFX (vtable ENG 0089199C) keeps the id and the stamp of its caster (+0x54, +0x58), its target (+0x60, +0x64)
    // and the object it follows (+0x68, +0x6C). Its checks ask the object manager for the stamp of the id (ENG 005FE8D0)
    // and end the effect where it differs; its record (ENG 005B6A50) holds the ids alone. The load sends every object
    // the event 0x53 once all are read (ENG 006033F9), which the effect's handler (ENG 005A61A0, thiscall (event,
    // value), ret 8) ignored: it takes the stamps there now.
    struct Ref
    {
        uintptr_t id, stamp;
    };
    constexpr Ref kRefs[] = {{0x54, 0x58}, {0x60, 0x64}, {0x68, 0x6C}};
    constexpr uint32_t kLoaded = 0x53;

    Sacred::Thiscall<uint32_t(void* fx, uint32_t event, uint32_t value)> g_event{};
    decltype(g_event)::Ptr g_origEvent = nullptr;
    Sacred::Thiscall<uint8_t(Sacred::cObjectManager* objects, uint32_t id)> g_stampOf{};
    uintptr_t g_loadedReturn = 0;      // where the load's call of each object's handler returns (ENG 006033FC)

    // An effect's check of the object it follows (ENG 005B6735): `mov ecx, [objects]; push edi; mov eax, [esi+68h];
    // push eax; call stampOf; cmp [esi+6Ch], al`.
    constexpr const char* kFollowCheck = "8B 0D ?? ?? ?? ?? 57 8B 46 68 50 E8 ?? ?? ?? ?? 38 46 6C";
    const Sig::Entry kSigs[] = {
        {"objectFX_event", "8B 44 24 04 56 83 F8 1B 8B F1 74", 0, Sig::Take::Match, &g_event},
        {"objectStamp", kFollowCheck, 12, Sig::Take::Rel32, &g_stampOf},
        // The load's `mov eax, [ecx]; push 0; push 53h; call [eax+24h]` over every object.
        {"loadedEventReturn", "8B 01 6A 00 6A 53 FF 50 24 8B 4B 08", 9, Sig::Take::Match, &g_loadedReturn},
    };

    uint32_t __fastcall event(void* fx, void* edx, uint32_t event, uint32_t value)
    {
        Sacred::cObjectManager* objects = Sacred::cObjectManager::instance();
        if (event == kLoaded && objects && reinterpret_cast<uintptr_t>(_ReturnAddress()) == g_loadedReturn)
        {
            auto* self = static_cast<uint8_t*>(fx);
            for (const Ref& r : kRefs)
            {
                self[r.stamp] = g_stampOf(objects, *reinterpret_cast<const uint32_t*>(self + r.id));
            }
        }
        return g_origEvent(fx, edx, event, value);
    }
}

void LoadedEffects::install()
{
    if (Sig::resolve(kSigs) != 0)
    {
        LOG("Loaded effects: the effects' code is not there, a load may still end effects that follow a creature");
        return;
    }
    Patch::begin();
    Patch::hook(g_origEvent, g_event, &event, "cObjectFX event");
    if (Patch::commit())
    {
        LOG("Loaded effects: effects that follow a creature or a thing go on after a load");
    }
}

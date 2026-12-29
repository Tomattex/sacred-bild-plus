#include "game/cast_clips.h"

#include "log.h"
#include "patch.h"
#include "sacred/address.h"
#include "sacred/object.h"
#include "sig.h"

#include <cstdint>

namespace
{
    using namespace Sacred;

    // As a creature casts (ENG 00521C07), the movement for its spell (00522030, thiscall (the order, whom)): a number that its model may lack, and
    // then nothing plays. The models' manager (004115D0) tells whether one has it (004117B0, thiscall (model, movement)); the types' records give the
    // model of a type (00426250, thiscall (type)); a creature chooses a blow (005467A0, thiscall (which kind)).
    uintptr_t g_call = 0;
    Thiscall<uint32_t(cCreature* self, uint32_t order, uint32_t whom)> g_clip{};
    Cdecl<void*()> g_models{};
    Thiscall<uint32_t(void* models, uint32_t model, uint32_t clip)> g_has{};
    Thiscall<uint32_t(void* types, uint32_t type)> g_modelOf{};
    Global<void* const> g_types{};
    Thiscall<uint32_t(cCreature* self, int32_t kind)> g_blow{};
    constexpr const char* kCast = "68 00 00 80 3F 68 CD CC 4C 3E 52 50 E8 ?? ?? ?? ?? 50 8B CE E8 ?? ?? ?? ?? B8 01 00 00 00 8B 8C 24 74 1E 00 00";
    // The game's own fallback (ENG 0052220F).
    constexpr const char* kElse = "8B 46 10 8B 0D ?? ?? ?? ?? 68 9A 00 00 00 50 E8 ?? ?? ?? ?? 50 E8 ?? ?? ?? ?? 8B C8 E8 ?? ?? ?? ?? 85 C0 75 0E 6A 04 8B CE E8 ?? ?? ?? ??";
    const Sig::Entry kSigs[] = {
        {"castClipCall", kCast, 12, Sig::Take::Match, &g_call},
        {"castClip", kCast, 13, Sig::Take::Rel32, &g_clip},
        {"typeRecordsOfModels", kElse, 5, Sig::Take::Abs32, &g_types},
        {"modelOfType", kElse, 16, Sig::Take::Rel32, &g_modelOf},
        {"modelManager", kElse, 22, Sig::Take::Rel32, &g_models},
        {"modelHasClip", kElse, 29, Sig::Take::Rel32, &g_has},
        {"creatureBlow", kElse, 42, Sig::Take::Rel32, &g_blow},
    };

    uint32_t __fastcall clip(cCreature* self, void* /*edx*/, uint32_t order, uint32_t whom)
    {
        constexpr uint32_t kSpell = 154;            // the common one, the first of the spells'
        constexpr uint32_t kLast = 163;             // from 164 on they belong to what is held in the hands
        constexpr int32_t kNear = 4;
        const uint32_t own = g_clip(self, order, whom);
        if (own < kSpell || own > kLast || !*g_types)
        {
            return own;
        }
        void* models = g_models();
        const uint32_t model = g_modelOf(*g_types, self->type);
        if (g_has(models, model, own))
        {
            return own;
        }
        return g_has(models, model, kSpell) ? kSpell : g_blow(self, kNear);
    }
}

void CastClips::install()
{
    if (Sig::resolve(kSigs) != 0 || !Patch::verify(g_call, {0xE8}) || !Patch::redirectCall(g_call, reinterpret_cast<const void*>(&clip)))
    {
        LOG("Cast clips: the cast is not as expected, creatures without the spell's movement stand still");
        return;
    }
    LOG("Cast clips: every caster moves");
}

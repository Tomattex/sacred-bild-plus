#include "game/attack_clicks.h"

#include "log.h"
#include "patch.h"
#include "sacred/mouse.h"
#include "sacred/object.h"
#include "sig.h"

#include <cstdint>
#include <cstring>

namespace
{
    // The melee strike's handler (cCreature action 3, ENG 004E4CF0), at the end of a hero's strike without the button
    // held (004E8505): `mov [esi+0FCh], bx; mov [esi+0FEh], bx` (the AI state and its step, ebx 0). The strike began
    // with the state 0; an order taken meanwhile set another (ENG 0052FD7A): 1 for an attack, also for a combat art that
    // isn't ready yet. A walk and a combat art that is ready cut the strike short and never get here.
    constexpr uintptr_t kAiState = 0xFC, kAiStep = 0xFE;

    uintptr_t g_strikeEnd = 0;
    const Sig::Entry kSigs[] = {
        {"strikeEndState", "66 89 9E FC 00 00 00 66 89 9E FE 00 00 00 C7 86 10 02 00 00 00 00 80 3F 8B 8C 24 60 04 00 00", 0,
            Sig::Take::Match, &g_strikeEnd},
    };

    uint16_t& word(Sacred::cCreature* creature, uintptr_t offset)
    {
        return *reinterpret_cast<uint16_t*>(reinterpret_cast<uint8_t*>(creature) + offset);
    }

    void __cdecl strikeEnded(Sacred::cCreature* creature)
    {
        Sacred::cObjectManager* objects = Sacred::cObjectManager::instance();
        if (word(creature, kAiState) != 0 && objects && objects->hero() == creature)
        {
            return;
        }
        word(creature, kAiState) = 0;
        word(creature, kAiStep) = 0;
    }

    __declspec(naked) void strikeEnd()
    {
        __asm
        {
            push esi
            call strikeEnded
            add esp, 4
            ret
        }
    }
}

void AttackClicks::install()
{
    if (Sig::resolve(kSigs) != 0)
    {
        LOG("Attack clicks: the strike's end is not there, a click in the middle of a strike may be lost");
        return;
    }
    uint8_t code[14] = {0xE8, 0, 0, 0, 0, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90};
    const int32_t rel = static_cast<int32_t>(reinterpret_cast<uintptr_t>(&strikeEnd) - (g_strikeEnd + 5));
    std::memcpy(code + 1, &rel, sizeof(rel));
    if (Patch::write(g_strikeEnd, code, sizeof(code)))
    {
        LOG("Attack clicks: an order given during a strike is carried out after it");
    }
}

void AttackClicks::message(UINT message)
{
    if (message == WM_LBUTTONDBLCLK)
    {
        Sacred::cMouse::instance()->flags |= Sacred::cMouse::leftHeld;
    }
}

#include "game/message_time.h"

#include "game/script_state.h"
#include "game/ui_state.h"
#include "log.h"
#include "patch.h"
#include "sig.h"

#include <cstdint>

namespace
{
    // The lines' step (ENG 00723550, thiscall (the frame's seconds)), which the interface's drawing calls before it decides what it draws.
    using StepFn = uint32_t(__fastcall*)(void* lines, void* edx, float seconds);
    uintptr_t g_step = 0;
    StepFn g_origStep = nullptr;
    const Sig::Entry kSigs[] = {
        {"messageStep", "83 EC 10 55 8B E9 56 D9 85 54 01 00 00 D8 1D ?? ?? ?? ?? DF E0", 0, Sig::Take::Match, &g_step},
    };

    uint32_t __fastcall step(void* lines, void* edx, float seconds)
    {
        // In a network game the world, and the others' chat, go on.
        const bool hidden = UiState::mode() == UiState::Mode::Game && (UiState::exclusiveWindow() || UiState::escapeMenu()) && !ScriptState::networkGame();
        return g_origStep(lines, edx, hidden ? 0.0f : seconds);
    }
}

void MessageTime::install()
{
    if (Sig::resolve(kSigs) != 0)
    {
        LOG("Messages: their step was not found, they pass behind the maps too");
        return;
    }
    Patch::begin();
    const bool hooked = Patch::hook(g_origStep, g_step, &step, "messages' step");
    LOG("Messages: they wait while a map or a menu covers them: {}", Patch::commit() && hooked ? "on" : "off");
}

#include "game/render_waits.h"

#include "log.h"
#include "patch.h"
#include "sig.h"

#include <windows.h>
#include <cstdint>
#include <cstring>

namespace
{
    // Both loops load Sleep into a register once and call it for their pause poll (`push 64h; call edi` / `call ebx`)
    // and for other sleeps: the engine's after each loading screen (Sleep(10), ENG 0060E542), the UI manager's before
    // each frame (Sleep(20), skipped since FrameHooks) and in a wait before its frames (Sleep(1), ENG 00757173).
    // Engine: `mov eax, [net]; mov edi, [Sleep]; cmp eax, ebx; jz; cmp [netGame], bl; jz`, the head of its loop.
    // UI manager: `mov ebx, [Sleep]; test byte [edi+28h], 4; jnz poll; test [flags], 20000h; jnz poll`.
    uintptr_t g_engineLoad = 0, g_uiLoad = 0;
    uintptr_t g_sleepImport = 0;    // the import slot both read
    const Sig::Entry kSigs[] = {
        {"engineLoopSleep", "A1 ?? ?? ?? ?? 8B 3D ?? ?? ?? ?? 3B C3 74 ?? 38 1D ?? ?? ?? ?? 74", 5, Sig::Take::Match,
            &g_engineLoad},     // ENG 0060E3CD
        {"engineLoopSleepImport", "A1 ?? ?? ?? ?? 8B 3D ?? ?? ?? ?? 3B C3 74 ?? 38 1D ?? ?? ?? ?? 74", 7, Sig::Take::Abs32,
            &g_sleepImport},    // ENG 0089023C
        {"uiLoopSleep", "8B 1D ?? ?? ?? ?? F6 47 28 04 0F 85 ?? ?? ?? ?? F7 05 ?? ?? ?? ?? 00 00 02 00 0F 85", 0,
            Sig::Take::Match, &g_uiLoad},   // ENG 007570A9
    };

    // In place of Sleep in both loops: the pause poll's Sleep(100) becomes Sleep(10), the other sleeps pass as they
    // are. It jumps on to the import (with whatever hooks it: NetTrace times the loops' waits), so Sleep returns
    // straight to the loop.
    __declspec(naked) void loopSleep()
    {
        __asm
        {
            cmp dword ptr [esp + 4], 100
            jne pass
            mov dword ptr [esp + 4], 10
        pass:
            mov eax, g_sleepImport
            jmp dword ptr [eax]
        }
    }

    // `mov reg, [Sleep]` (8B modrm imm32) -> `mov reg, loopSleep` (B8+reg imm32) and a nop.
    bool loadLoopSleep(uintptr_t at, uint8_t modrm, uint8_t movImm)
    {
        if (!at || !Patch::verify(at, {0x8B, modrm}) || *reinterpret_cast<const uint32_t*>(at + 2) != g_sleepImport)
        {
            return false;
        }
        uint8_t code[6] = {movImm, 0, 0, 0, 0, 0x90};
        const uint32_t target = reinterpret_cast<uint32_t>(&loopSleep);
        memcpy(code + 1, &target, sizeof(target));
        return Patch::write(at, code, sizeof(code));
    }
}

void RenderWaits::install()
{
    Sig::resolve(kSigs);
    const bool engine = g_sleepImport && loadLoopSleep(g_engineLoad, 0x3D, 0xBF);     // edi
    const bool ui = g_sleepImport && loadLoopSleep(g_uiLoad, 0x1D, 0xBB);             // ebx
    LOG("Render waits: the paused render loops look every 10 ms (in game {}, in the menus {})",
        engine ? "yes" : "not found", ui ? "yes" : "not found");
}

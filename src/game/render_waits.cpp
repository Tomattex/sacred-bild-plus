#include "game/render_waits.h"
#include "game/frame_hooks.h"
#include "game/sacred_addr.h"

#include "log.h"
#include "patch.h"
#include "sig.h"

#include <windows.h>
#include <cstdint>
#include <cstring>
#include <iterator>

namespace
{
    // Both loops load Sleep into a register once and call it for their pause poll (`push 64h; call edi` / `call ebx`)
    // and for other sleeps: the engine's after each loading screen (Sleep(10), ENG 0060E542), the UI manager's before
    // each frame (Sleep(20), skipped since FrameHooks) and in a wait before its frames (Sleep(1), ENG 00757173).
    // Engine: `mov eax, [net]; mov edi, [Sleep]; cmp eax, ebx; jz; cmp [netGame], bl; jz`, the head of its loop.
    // UI manager: `mov ebx, [Sleep]; test byte [edi+28h], 4; jnz poll; test [flags], 20000h; jnz poll`.
    // playMovie (ENG 006A16E0): `or esi, 20000h; push 1F4h; mov [ebp], eax; mov [flags], esi; call [Sleep]`.
    uintptr_t g_engineLoad = 0, g_uiLoad = 0, g_movieSleep = 0, g_uiRun = 0;
    uintptr_t g_sleepImport = 0;    // the import slot all of them read
    const Sig::Entry kSigs[] = {
        {"engineLoopSleep", "A1 ?? ?? ?? ?? 8B 3D ?? ?? ?? ?? 3B C3 74 ?? 38 1D ?? ?? ?? ?? 74", 5, Sig::Take::Match,
            &g_engineLoad},     // ENG 0060E3CD
        {"engineLoopSleepImport", "A1 ?? ?? ?? ?? 8B 3D ?? ?? ?? ?? 3B C3 74 ?? 38 1D ?? ?? ?? ?? 74", 7, Sig::Take::Abs32,
            &g_sleepImport},    // ENG 0089023C
        {"uiLoopSleep", "8B 1D ?? ?? ?? ?? F6 47 28 04 0F 85 ?? ?? ?? ?? F7 05 ?? ?? ?? ?? 00 00 02 00 0F 85", 0,
            Sig::Take::Match, &g_uiLoad},   // ENG 007570A9
        {"cUI_Manager_runThread", "55 8B EC 83 E4 F8 83 EC 18 53 55 56 57 8B F9 8A 47 28 0C 01 88 47 28", 0,
            Sig::Take::Match, &g_uiRun},    // ENG 00757060
        {"playMovieSleep", "81 CE 00 00 02 00 68 F4 01 00 00 89 45 00 89 35 ?? ?? ?? ?? FF 15", 20, Sig::Take::Match,
            &g_movieSleep},     // ENG 006A171C
    };

    // Whoever stops the UI manager's thread clears its bit 1 of +28h and waits in a loop for the thread's answer, bit 2: `mov reg,
    // [esi+28h]; and reg, 0FEh; mov [esi+28h], reg; Sleep(10); test [esi+28h], 2`. Where the thread wrote its answer between that
    // read and that write, the answer was lost, the thread was gone, and the loop never ended: the game hung at its start or
    // on the way between the menus and the world.
    uintptr_t g_stopLoops[5] = {};
    const Sig::Entry kStopSigs[] = {
        {"uiStopLoop", "8A 4E 28 80 E1 FE 88 4E 28 6A 0A FF D7 F6 46 28 02 74 ED 5F 68 ?? ?? ?? ?? E8 ?? ?? ?? ?? 83 C4 04 5E C3", 0,
            Sig::Take::Match, &g_stopLoops[0]},     // ENG 00757039
        {"uiStopLoopEnd", "8A 4E 28 80 E1 FE 88 4E 28 6A 0A FF D7 84 5E 28", 0, Sig::Take::Match, &g_stopLoops[1]},     // 00756DD3
        {"uiStopLoopCommand", "8A 46 28 24 FE 88 46 28 6A 0A FF D7 F6 46 28 02 74 EE", 0, Sig::Take::Match, &g_stopLoops[2]},   // 007578BB
        {"uiStopLoopLeave", "8A 4E 28 80 E1 FE 88 4E 28 6A 0A FF D7 F6 46 28 02 74 ED 68", 0, Sig::Take::Match, &g_stopLoops[3]},  // 0075795D
        {"uiStopLoopWorld", "8A 4E 28 80 E1 FE 88 4E 28 6A 0A FF D7 F6 46 28 02 74 ED 5F 68 ?? ?? ?? ?? E8 ?? ?? ?? ?? 83 C4 04 8B CE", 0,
            Sig::Take::Match, &g_stopLoops[4]},     // ENG 00759A22
    };

    // The three instructions become `lock and byte ptr [esi+28h], 0FEh`; the register is not used after them.
    int guardStops()
    {
        int guarded = 0;
        for (const uintptr_t at : g_stopLoops)
        {
            const bool byAl = at && Patch::verify(at, {0x8A, 0x46, 0x28, 0x24, 0xFE, 0x88, 0x46, 0x28});
            if (byAl || (at && Patch::verify(at, {0x8A, 0x4E, 0x28, 0x80, 0xE1, 0xFE, 0x88, 0x4E, 0x28})))
            {
                constexpr uint8_t kCode[9] = {0xF0, 0x80, 0x66, 0x28, 0xFE, 0x90, 0x90, 0x90, 0x90};
                guarded += Patch::write(at, kCode, byAl ? 8 : 9);
            }
        }
        return guarded;
    }

    // How often each loop went round its pause poll: a loop counted after the pause bit was set has seen it and
    // draws nothing until it clears.
    volatile LONG g_enginePolls = 0, g_uiPolls = 0;

    // In place of Sleep in the loops: the pause poll's Sleep(100) is counted and becomes Sleep(10), the other sleeps
    // pass as they are. They jump on to the import (with whatever hooks it: NetTrace times the loops' waits), so Sleep
    // returns straight to the loop.
    __declspec(naked) void engineLoopSleep()
    {
        __asm
        {
            cmp dword ptr [esp + 4], 100
            jne pass
            lock inc dword ptr [g_enginePolls]
            mov dword ptr [esp + 4], 10
        pass:
            mov eax, g_sleepImport
            jmp dword ptr [eax]
        }
    }

    __declspec(naked) void uiLoopSleep()
    {
        __asm
        {
            cmp dword ptr [esp + 4], 100
            jne pass
            lock inc dword ptr [g_uiPolls]
            mov dword ptr [esp + 4], 10
        pass:
            mov eax, g_sleepImport
            jmp dword ptr [eax]
        }
    }

    // `mov reg, [Sleep]` (8B modrm imm32) -> `mov reg, stub` (B8+reg imm32) and a nop.
    bool loadLoopSleep(uintptr_t at, uint8_t modrm, uint8_t movImm, void (*stub)())
    {
        if (!at || !Patch::verify(at, {0x8B, modrm}) || *reinterpret_cast<const uint32_t*>(at + 2) != g_sleepImport)
        {
            return false;
        }
        uint8_t code[6] = {movImm, 0, 0, 0, 0, 0x90};
        const uint32_t target = reinterpret_cast<uint32_t>(stub);
        memcpy(code + 1, &target, sizeof(target));
        return Patch::write(at, code, sizeof(code));
    }

    // The thread in the UI manager's loop (the menus); the engine's is FrameHooks::engineThread.
    using RunFn = void(__fastcall*)(void* ui);
    RunFn g_origUiRun = nullptr;
    volatile DWORD g_uiThread = 0;

    void __fastcall uiRun(void* ui)
    {
        g_uiThread = GetCurrentThreadId();
        g_origUiRun(ui);
        g_uiThread = 0;
    }

    double nowMs()
    {
        static const double perMs = [] {
            LARGE_INTEGER f;
            QueryPerformanceFrequency(&f);
            return static_cast<double>(f.QuadPart) / 1000.0;
        }();
        LARGE_INTEGER t;
        QueryPerformanceCounter(&t);
        return static_cast<double>(t.QuadPart) / perMs;
    }

    // In place of playMovie's Sleep(500), with the pause bit set: the movie is going to draw on the screen, and a
    // render thread in the middle of a frame has to be done first. The game gave it 500 ms whether one ran or not;
    // this waits until each render thread that runs (other than this one: the engine's plays the act movies itself)
    // has gone round its pause poll, at most those 500 ms.
    void WINAPI movieWait(DWORD ms)
    {
        MemoryBarrier();
        const DWORD self = GetCurrentThreadId();
        const LONG engineBefore = g_enginePolls, uiBefore = g_uiPolls;
        auto drawing = [&] {
            const DWORD engine = FrameHooks::engineThread(), ui = g_uiThread;
            return (engine && engine != self && g_enginePolls == engineBefore) ||
                (ui && ui != self && g_uiPolls == uiBefore);
        };
        const double start = nowMs();
        bool parked;
        while (!(parked = !drawing()) && nowMs() - start < ms)
        {
            Sleep(1);
        }
        const double waited = nowMs() - start;
        LOG("Render waits: a movie waited {:.0f} ms for the render threads to pause{}", waited,
            parked ? "" : " (one was still drawing; went on as the game did)");
    }

    // `call [Sleep]` (FF 15 imm32) -> `call movieWait` (E8 rel32) and a nop.
    bool callMovieWait(uintptr_t at)
    {
        if (!at || !Patch::verify(at, {0xFF, 0x15}) || *reinterpret_cast<const uint32_t*>(at + 2) != g_sleepImport)
        {
            return false;
        }
        uint8_t code[6] = {0xE8, 0, 0, 0, 0, 0x90};
        const int32_t rel = static_cast<int32_t>(reinterpret_cast<uintptr_t>(&movieWait) - (at + 5));
        memcpy(code + 1, &rel, sizeof(rel));
        return Patch::write(at, code, sizeof(code));
    }
}

void RenderWaits::install()
{
    Sig::resolve(kSigs);
    const bool engine = g_sleepImport && loadLoopSleep(g_engineLoad, 0x3D, 0xBF, &engineLoopSleep);     // edi
    const bool ui = g_sleepImport && loadLoopSleep(g_uiLoad, 0x1D, 0xBB, &uiLoopSleep);                 // ebx
    LOG("Render waits: the paused render loops look every 10 ms (in game {}, in the menus {})",
        engine ? "yes" : "not found", ui ? "yes" : "not found");

    Sig::resolve(kStopSigs);
    LOG("Render waits: the answer of the menus' thread is not lost where it is stopped ({} of {} places)", guardStops(), std::size(g_stopLoops));

    // Without a loop's stub its count stays put and a movie waits the 500 ms while it runs, as the game did; without
    // knowing the threads it would not wait for them at all.
    bool uiHooked = false;
    if (g_uiRun && Sacred::Addr::cEngine_renderThreadRun)
    {
        Patch::begin();
        Patch::hook(g_origUiRun, g_uiRun, &uiRun, "cUI_Manager::runThread");
        uiHooked = Patch::commit();
    }
    const bool movie = uiHooked && callMovieWait(g_movieSleep);
    LOG("Render waits: {}", movie ? "a movie waits only for the render threads to pause, at most 500 ms"
        : "a movie's 500 ms pause stays (code not found)");
}

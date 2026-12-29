#include "game/sleep_time.h"

#include "log.h"
#include "patch.h"
#include "sacred/address.h"
#include "sig.h"

#include <windows.h>

#include <atomic>
#include <cstdint>

namespace
{
    // The game takes its time from the performance counter alone (the clock's tick, ENG 00641520), which counts the sleep. Windows has the
    // time since its start with the sleep (QueryInterruptTime) and without (QueryUnbiasedInterruptTime), both in 100 ns.
    using CounterFn = BOOL(WINAPI*)(LARGE_INTEGER* value);
    using InterruptFn = void(WINAPI*)(ULONGLONG* time);
    using UnbiasedFn = BOOL(WINAPI*)(ULONGLONG* time);
    CounterFn g_counter = nullptr;
    InterruptFn g_all = nullptr;
    UnbiasedFn g_awake = nullptr;
    int64_t g_perSecond = 0;
    std::atomic<int64_t> g_known{0};        // the sleep seen so far, in 100 ns
    std::atomic<int64_t> g_counted{0};      // the part of it that did pass in the game: before its start, in network games
    constexpr int64_t kSecond = 10'000'000;
    Sacred::Global<uint8_t> g_network{};

    const Sig::Entry kSigs[] = {
        {"sleepNetworkGame", "38 1D ?? ?? ?? ?? 74 0A E8 ?? ?? ?? ?? 38 58 01 74 63 8B 4E 38", 2, Sig::Take::Abs32, &g_network},
    };

    int64_t slept()
    {
        ULONGLONG all = 0, awake = 0;
        // This order: a pause between the two makes the sleep look shorter, never longer.
        g_all(&all);
        g_awake(&awake);
        return static_cast<int64_t>(all - awake);
    }

    BOOL WINAPI hookCounter(LARGE_INTEGER* value)
    {
        const BOOL done = g_counter(value);
        const int64_t sleep = slept();
        int64_t known = g_known.load();
        if (sleep - known >= kSecond && g_known.compare_exchange_strong(known, sleep))
        {
            // The others of a network game did not sleep.
            const bool leaves = !*g_network;
            if (!leaves)
            {
                g_counted += sleep - known;
            }
            LOG("Sleep: the computer slept {} s, {}", (sleep - known) / kSecond, leaves ? "no time of the game" : "in a network game, where the time goes on");
        }
        if (done && value)
        {
            const int64_t out = g_known.load() - g_counted.load();
            value->QuadPart -= out / kSecond * g_perSecond + out % kSecond * g_perSecond / kSecond;
        }
        return done;
    }
}

void SleepTime::install()
{
    const HMODULE base = GetModuleHandleW(L"kernelbase.dll");
    g_all = base ? reinterpret_cast<InterruptFn>(GetProcAddress(base, "QueryInterruptTime")) : nullptr;
    g_awake = reinterpret_cast<UnbiasedFn>(GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "QueryUnbiasedInterruptTime"));
    LARGE_INTEGER frequency{};
    if (!g_all || !g_awake || !QueryPerformanceFrequency(&frequency) || Sig::resolve(kSigs) != 0)
    {
        LOG("Sleep: this Windows does not tell how long it slept, the game's time goes on meanwhile");
        return;
    }
    g_perSecond = frequency.QuadPart;
    g_known = slept();
    g_counted = g_known.load();
    g_counter = static_cast<CounterFn>(Patch::importTarget("KERNEL32.dll", "QueryPerformanceCounter"));
    const bool on = g_counter && Patch::iat("KERNEL32.dll", "QueryPerformanceCounter", reinterpret_cast<void*>(&hookCounter));
    LOG("Sleep: the game's time {} while the computer sleeps", on ? "stands" : "goes on");
}

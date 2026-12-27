#include "game/freeze_watch.h"

#include "config/debug.h"
#include "crash_dump.h"
#include "game/focus.h"
#include "log.h"

#include <windows.h>

#include <atomic>
#include <string>
#include <thread>

namespace
{
    constexpr DWORD kNoFrameMs = 30000, kNoAnswerMs = 60000, kLookMs = 1000;
    std::atomic<DWORD> g_lastFrame{0};      // GetTickCount, 0 before the first
    std::atomic<int> g_movies{0};

    // The game asks something in a box of Windows': no frames until it is answered.
    bool asks(HWND window)
    {
        const HWND box = GetLastActivePopup(window);
        return box && box != window && IsWindowVisible(box) && IsWindowEnabled(box);
    }

    void watch()
    {
        // How long no frame and no answer came, in the time this thread ran.
        DWORD noFrame = 0, noAnswer = 0, seen = 0;
        for (;;)
        {
            const DWORD before = GetTickCount();
            Sleep(kLookMs);
            const HWND window = Focus::window();
            DWORD_PTR result = 0;
            const bool answers = !window || SendMessageTimeoutW(window, WM_NULL, 0, 0, SMTO_NORMAL, kLookMs, &result) != 0;
            const DWORD passed = GetTickCount() - before;
            const DWORD frame = g_lastFrame;
            // The PC slept or a debugger held the process: neither is the game's.
            if (!frame || g_movies > 0 || passed > 5 * kLookMs || IsDebuggerPresent() || (answers && window && asks(window)))
            {
                seen = frame;
                noFrame = noAnswer = 0;
                continue;
            }
            noFrame = frame == seen ? noFrame + passed : 0;
            noAnswer = answers ? 0 : noAnswer + passed;
            seen = frame;
            if (noFrame < kNoFrameMs && noAnswer < kNoAnswerMs)
            {
                continue;
            }
            const std::wstring path = CrashDump::writeNow(L"freeze");
            std::string name;
            for (const wchar_t c : path)
            {
                name += c < 0x80 ? static_cast<char>(c) : '?';
            }
            LOG("FREEZE: no frame for {} s, no answer from the window for {} s; {}", noFrame / 1000, noAnswer / 1000,
                name.empty() ? "no dump written" : "dump written to " + name);
            const DWORD since = GetTickCount();
            while (noFrame >= kNoFrameMs ? g_lastFrame == frame
                                         : SendMessageTimeoutW(window, WM_NULL, 0, 0, SMTO_NORMAL, kLookMs, &result) == 0)
            {
                Sleep(kLookMs);
            }
            LOG("FREEZE: the game goes on, {} s after the dump", (GetTickCount() - since) / 1000);
            return;
        }
    }
}

FreezeWatch::Movie::Movie()
{
    ++g_movies;
}

FreezeWatch::Movie::~Movie()
{
    --g_movies;
}

void FreezeWatch::install()
{
    if (Config::debug.crashDump > 0)
    {
        std::thread(watch).detach();
    }
}

void FreezeWatch::onFrame()
{
    g_lastFrame = GetTickCount() | 1;
}

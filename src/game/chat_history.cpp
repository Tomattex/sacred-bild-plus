#include "game/chat_history.h"
#include "fmt.h"
#include "game/ui_state.h"
#include "log.h"
#include "patch.h"
#include "sacred/address.h"
#include "sacred/ui.h"
#include "sacred/vector.h"
#include "sig.h"

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <string>
#include <vector>

namespace
{
    using namespace Sacred;

    // A message line (0x1C bytes): its font, its color and its text, a wide string of the game's (STLport: begin, end,
    // end of storage); the floats between are the time it has left.
    struct Entry
    {
        uint16_t font;
        uint8_t _02[0x0C - 0x02];
        uint32_t color;
        const wchar_t* begin;
        const wchar_t* end;
        const wchar_t* storage;
    };
    static_assert(sizeof(Entry) == 0x1C);

    // cUI_TextLines. add (ENG 007237D0, thiscall (kind, font, const text*, color)) puts kinds 1 to 4 into `lines`, with
    // color 0 the kind's (white, blue, red, green), and kind 0x10 into the big centered ones. render (ENG 00723020)
    // draws `shown` lines from `first` on, from (10, 10) of the layout (110 lower under a network game's portraits),
    // each over a dark band, and only reads the lines; another function drops them when their time is up.
    struct TextLines
    {
        uint8_t _000[0x158];
        uint32_t first;
        Vector<Entry> lines;
        uint8_t _168[0x174 - 0x168];
        uint32_t shown;         // CHAT_LINES
    };
    static_assert(offsetof(TextLines, first) == 0x158 && offsetof(TextLines, lines) == 0x15C);
    static_assert(offsetof(TextLines, shown) == 0x174);

    // Every line of the UI manager's lines comes through one of two calls of add (Sacred Gear hooks add itself, so its
    // first bytes stay as they are).
    uintptr_t g_addCall = 0, g_idAddCall = 0, g_render = 0;
    const Sig::Entry kSigs[] = {
        // cUI_Manager (ENG 0075A770): `...; add ecx, 14Ch; call add; retn 10h`
        {"textLinesAddCall", "8B 44 24 10 8B 54 24 0C 50 8B 44 24 0C 52 8B 54 24 0C 50 52 81 C1 4C 01 00 00 E8",
            26, Sig::Take::Match, &g_addCall},
        // cUI_Manager (ENG 0075C790), a text by id in red: `push 0FFFF0000h; push eax; push 1; push 4;
        // lea ecx, [edi+14Ch]; call add`
        {"textLinesIdAddCall", "68 00 00 FF FF 50 6A 01 6A 04 8D 8F 4C 01 00 00 E8", 16, Sig::Take::Match, &g_idAddCall},
        {"textLinesRender", "6A FF 68 ?? ?? ?? ?? 64 A1 00 00 00 00 50 64 89 25 00 00 00 00 83 EC 40 8B 44 24 50 53 55 56 "
                            "57 8B D9 50 89 5C 24 24 E8 ?? ?? ?? ?? 8A 83 78 01 00 00 BA 0A 00 00 00",
            0, Sig::Take::Match, &g_render},
    };

    Thiscall<uint32_t(TextLines* self, uint32_t kind, uint32_t font, const void* text, uint32_t color)> g_add{};
    uint32_t(__fastcall* g_origRender)(TextLines* self, void* edx, void* device) = nullptr;

    struct Line
    {
        std::wstring text;
        uint16_t font;
        uint32_t color;
    };
    constexpr size_t kHistory = 200;
    constexpr int kWheelLines = 3;      // a wheel notch goes back this many lines
    std::deque<Line> g_history;
    // add and render may run on different threads; render lends the lines the history only while it holds this.
    SRWLOCK g_lock = SRWLOCK_INIT;
    std::atomic<int> g_scroll{0};       // lines back from the newest
    std::atomic<int> g_page{8};         // the lines drawn at once, as render last saw them

    bool open()
    {
        return UiState::chatLine() || UiState::shown(UiState::Window::console);
    }

    // "17:05  "
    std::wstring timeNow()
    {
        SYSTEMTIME time;
        GetLocalTime(&time);
        return Fmt::format(L"{:02}:{:02}  ", time.wHour, time.wMinute);
    }

    uint32_t __fastcall hookAdd(TextLines* self, void*, uint32_t kind, uint32_t font, const void* text, uint32_t color)
    {
        AcquireSRWLockExclusive(&g_lock);
        const size_t before = self->lines.size();
        const uint32_t result = g_add(self, kind, font, text, color);
        const uint16_t k = static_cast<uint16_t>(kind);
        // A long message comes as several lines.
        const size_t after = self->lines.size();
        for (size_t i = after > before ? before : after; k >= 1 && k <= 4 && i < after; ++i)
        {
            const Entry& e = self->lines.begin()[i];
            if (e.begin && e.end > e.begin)
            {
                g_history.push_back({(i == before ? timeNow() : L"") + std::wstring(e.begin, e.end), e.font, e.color});
                if (g_history.size() > kHistory)
                {
                    g_history.pop_front();
                }
            }
        }
        ReleaseSRWLockExclusive(&g_lock);
        return result;
    }

    uint32_t __fastcall hookRender(TextLines* self, void* edx, void* device)
    {
        cUI_Manager* manager = cUI_Manager::instance();
        const bool mine = manager && reinterpret_cast<cUI_Window2*>(self) == manager->textLines();
        if (!mine || !open())
        {
            if (mine)
            {
                g_scroll = 0;
            }
            return g_origRender(self, edx, device);
        }
        AcquireSRWLockExclusive(&g_lock);
        std::vector<Entry> lent(g_history.size());
        for (size_t i = 0; i < lent.size(); ++i)
        {
            const Line& line = g_history[i];
            lent[i] = {line.font, {}, line.color, line.text.data(), line.text.data() + line.text.size(),
                line.text.data() + line.text.size()};
        }
        const int count = static_cast<int>(lent.size());
        const int shown = self->shown ? static_cast<int>(self->shown) : 8;
        const int scroll = std::clamp(g_scroll.load(), 0, std::max(count - shown, 0));
        g_scroll = scroll;
        g_page = shown;
        const Vector<Entry> own = self->lines;
        const uint32_t ownFirst = self->first;
        self->lines = {lent.data(), lent.data() + count, lent.data() + count};
        self->first = static_cast<uint32_t>(std::max(count - shown - scroll, 0));
        const uint32_t result = g_origRender(self, edx, device);
        self->lines = own;
        self->first = ownFirst;
        ReleaseSRWLockExclusive(&g_lock);
        return result;
    }
}

void ChatHistory::install()
{
    if (Sig::resolve(kSigs) != 0)
    {
        LOG("Chat history: the message lines' code was not found, no history");
        return;
    }
    const auto target = [](uintptr_t site) { return site + 5 + *reinterpret_cast<const int32_t*>(site + 1); };
    if (target(g_addCall) != target(g_idAddCall))
    {
        LOG("Chat history: the two calls of the message lines' add go to different functions, no history");
        return;
    }
    g_add.address = target(g_addCall);
    // The lines show the history only once it is kept.
    if (!Patch::redirectCall(g_addCall, reinterpret_cast<const void*>(&hookAdd)) ||
        !Patch::redirectCall(g_idAddCall, reinterpret_cast<const void*>(&hookAdd)) ||
        !Patch::hook(g_origRender, g_render, &hookRender, "cUI_TextLines::render"))
    {
        g_origRender = nullptr;
        LOG("Chat history: not installed");
    }
}

bool ChatHistory::message(UINT message, WPARAM wParam)
{
    if (!g_origRender || !open())
    {
        return false;
    }
    int step = 0;
    if (message == WM_MOUSEWHEEL)
    {
        step = GET_WHEEL_DELTA_WPARAM(wParam) > 0 ? kWheelLines : -kWheelLines;
    }
    else if (message == WM_KEYDOWN && (wParam == VK_PRIOR || wParam == VK_NEXT))
    {
        const int page = std::max(g_page.load() - 1, 1);
        step = wParam == VK_PRIOR ? page : -page;
    }
    if (!step)
    {
        return false;
    }
    g_scroll = std::max(g_scroll.load() + step, 0);
    return true;
}

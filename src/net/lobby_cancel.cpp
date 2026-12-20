#include "net/lobby_cancel.h"
#include "game/lobby_select.h"
#include "game/ui_state.h"
#include "log.h"
#include "patch.h"
#include "net/net_messages.h"
#include "game/ui_draw.h"
#include "sacred/ui.h"

#include <winsock2.h>

#include <algorithm>
#include <atomic>
#include <iterator>
#include <mutex>

namespace
{
    using Sacred::cUI_BusyDlg;

    using ConnectFn = int(WSAAPI*)(SOCKET, const sockaddr*, int);
    using SendFn = int(WSAAPI*)(SOCKET, const char*, int, int);
    using RecvFn = int(WSAAPI*)(SOCKET, char*, int, int);
    using CloseSocketFn = int(WSAAPI*)(SOCKET);

    ConnectFn g_connect = nullptr;
    SendFn g_send = nullptr;
    RecvFn g_recv = nullptr;
    CloseSocketFn g_closesocket = nullptr;

    // The texts' key hashes (see cUI_BusyDlg).
    constexpr uint32_t kConnecting = 0xC6290859;    // UI_BUSY_CONNECTING
    // The notices a Cancel brings: the game's own "connection aborted" (lobby message 0x3a), and the failed connect
    // of one shut down before it was up.
    constexpr uint32_t kNotices[] = {
        0x97B68FE8,     // ERROR_TINCAT_CONNECTABORT
        0xA1C7D0D6,     // ERROR_TINCAT_CONNECT_FAILED
    };
    constexpr uint64_t kNoticeWindowMs = 5000;      // how long after a Cancel its notices are expected

    // The connection the "connecting" box waits for is TinCat's latest connect: the lobby's when it went to the
    // lobby's port (joining a game it is the gameserver's, and the lobby's own stays up).
    std::mutex g_mutex;
    SOCKET g_latest = INVALID_SOCKET;
    bool g_latestLobby = false;
    SOCKET g_cancelled = INVALID_SOCKET;            // shut down by a Cancel; its sends fail until TinCat closes it
    // Set before the game handles a click or key on the "connecting" box: handling a Cancel it posts its notice,
    // which the network thread can hand the box before the click returns.
    std::atomic<uint64_t> g_cancelledAt = 0;

    // A lobby that stops answering while the "connecting" box is up (the community lobby server refuses a banned
    // player by going silent, and drops any request its handler throws on) leaves the box up for good, and the game
    // doesn't notice when its connection is shut down then. After this long without a byte from it, a note under the
    // box says so; its Cancel goes back.
    constexpr uint64_t kSilentLobbyMs = 20000;
    std::atomic<uint64_t> g_lobbyHeardAt = 0;       // the lobby connection's last receive
    std::atomic<uint64_t> g_boxSince = 0;           // the "connecting" box up for the lobby since, 0 if not
    constexpr uint16_t kFont = 1;                   // the menu entries' typeface, smaller
    constexpr int kRow = 22;
    constexpr uint32_t kNoteColor = 0xFFE6C45A;

    int WSAAPI hookConnect(SOCKET s, const sockaddr* addr, int len)
    {
        const bool lobby = addr && len >= static_cast<int>(sizeof(sockaddr_in)) && addr->sa_family == AF_INET &&
            ntohs(reinterpret_cast<const sockaddr_in*>(addr)->sin_port) == LobbySelect::lobbyPort();
        {
            std::scoped_lock lock(g_mutex);
            g_latest = s;
            g_latestLobby = lobby;
        }
        return g_connect(s, addr, len);
    }

    // A Cancel before the connection was up: shutdown had nothing to end yet, so the login's first send does.
    int WSAAPI hookSend(SOCKET s, const char* buf, int len, int flags)
    {
        bool cancelled = false;
        {
            std::scoped_lock lock(g_mutex);
            cancelled = s == g_cancelled;
        }
        if (cancelled)
        {
            shutdown(s, SD_BOTH);
            WSASetLastError(WSAECONNABORTED);
            return SOCKET_ERROR;
        }
        return g_send(s, buf, len, flags);
    }

    int WSAAPI hookRecv(SOCKET s, char* buf, int len, int flags)
    {
        const int result = g_recv(s, buf, len, flags);
        if (result > 0)
        {
            std::scoped_lock lock(g_mutex);
            if (s == g_latest && g_latestLobby)
            {
                g_lobbyHeardAt = GetTickCount64();
            }
        }
        return result;
    }

    int WSAAPI hookCloseSocket(SOCKET s)
    {
        {
            std::scoped_lock lock(g_mutex);
            if (s == g_latest)
            {
                g_latest = INVALID_SOCKET;
            }
            if (s == g_cancelled)
            {
                g_cancelled = INVALID_SOCKET;
            }
        }
        return g_closesocket(s);
    }

    // TinCat's wrapper reports the connection a Cancel shut down as lost (message 0x39 from the local sender 17). Its
    // handler (ENG 007E307A) shuts the whole network down (007F0520) on the pump's thread; a click on Log on right after
    // does the same on the window's thread (0070D87D), and the two at once hung the game. Dropped, the game stays as
    // after its own Cancel: Log on or Back shut the network down later, on the window's thread alone. (Shutting it down
    // at the Cancel instead, on the window's thread, sent the player back to the main menu.)
    constexpr uint16_t kConnectionLost = 0x39;
    constexpr uint32_t kLocalSender = 17;
    std::atomic<uint64_t> g_shutAt = 0;             // when a Cancel shut the lobby socket down

    bool dropConnectionLost(uint16_t type, uint32_t sender, uint32_t)
    {
        const uint64_t at = g_shutAt.load();
        if (type != kConnectionLost || sender != kLocalSender || !at || GetTickCount64() - at > kNoticeWindowMs)
        {
            return true;
        }
        g_shutAt = 0;
        LOG("Lobby: TinCat's 'connection lost' for the cancelled connection is dropped");
        return false;
    }

    void cancel()
    {
        std::scoped_lock lock(g_mutex);     // TinCat's closesocket (hookCloseSocket) waits: the handle stays its
        if (g_latest == INVALID_SOCKET || !g_latestLobby)
        {
            return;
        }
        g_cancelled = g_latest;
        g_shutAt = GetTickCount64();
        shutdown(g_cancelled, SD_BOTH);
        LOG("Lobby: Cancel while connecting, the lobby connection is shut down");
    }

    bool lobbyConnecting()
    {
        std::scoped_lock lock(g_mutex);
        return g_latest != INVALID_SOCKET && g_latestLobby;
    }

    bool connectingBox(cUI_BusyDlg* box)
    {
        return UiState::messageBox() == box && box->mode == cUI_BusyDlg::busy && box->text == kConnecting;
    }

    // The text of a notice the player's Cancel brought, 0 for any other event.
    uint32_t cancelNotice(Sacred::cEvent* event)
    {
        const uint64_t cancelledAt = g_cancelledAt.load();
        const Sacred::cEventUi* ui = Sacred::cEventUi::of(event);
        if (!cancelledAt || GetTickCount64() - cancelledAt > kNoticeWindowMs || !ui || ui->id != cUI_BusyDlg::messageBox)
        {
            return 0;
        }
        // Command 2 sets the mode and the text, 1 the text alone. The mode isn't checked: the game's code asks for 1
        // (0x7E3352), the box showed 7.
        const uint32_t text = ui->command == 2 ? ui->args[2] : ui->command == 1 ? ui->args[0] : 0;
        return std::find(std::begin(kNotices), std::end(kNotices), text) != std::end(kNotices) ? text : 0;
    }
}

void LobbyCancel::install()
{
    constexpr const char* kTinCat = "tincat2.dll";
    constexpr const char* kWinsock = "WSOCK32.dll";
    g_connect = reinterpret_cast<ConnectFn>(Patch::iat(kTinCat, kWinsock, "connect", reinterpret_cast<void*>(&hookConnect)));
    g_send = reinterpret_cast<SendFn>(Patch::iat(kTinCat, kWinsock, "send", reinterpret_cast<void*>(&hookSend)));
    g_closesocket = reinterpret_cast<CloseSocketFn>(
        Patch::iat(kTinCat, kWinsock, "closesocket", reinterpret_cast<void*>(&hookCloseSocket)));
    // Without dropping the "connection lost", a Cancel could hang the game (see dropConnectionLost).
    const bool messages = g_connect && g_send && g_closesocket && NetMessages::add(&dropConnectionLost);
    if (messages)
    {
        // The silent lobby's watch only needs to hear the connection; without it the box waits as in the game.
        g_recv = reinterpret_cast<RecvFn>(Patch::iat(kTinCat, kWinsock, "recv", reinterpret_cast<void*>(&hookRecv)));
        return;
    }
    // All or nothing: put back what was patched.
    const auto restore = [&](const char* name, auto& original) {
        if (original)
        {
            Patch::iat(kTinCat, kWinsock, name, reinterpret_cast<void*>(original));
            original = nullptr;
        }
    };
    restore("connect", g_connect);
    restore("send", g_send);
    restore("closesocket", g_closesocket);
    LOG("Lobby: {} not found: Cancel while connecting to the lobby stays as in the game",
        g_connect && g_send && g_closesocket ? "the pump's dispatch" : "tincat2.dll's sockets");
}

LobbyCancel::BoxEvent LobbyCancel::before(cUI_BusyDlg* box, Sacred::cEvent* event)
{
    BoxEvent state;
    if (!g_connect)
    {
        return state;
    }
    if (const uint32_t text = cancelNotice(event))
    {
        LOG("Lobby: the notice {:08x} after the Cancel is not shown", text);
        state.drop = true;
        return state;
    }
    // Only the player's input: the game closes the box itself when the connection is up.
    state.connecting = (Sacred::cEventMouse::of(event) || Sacred::cEventKey::of(event)) && connectingBox(box) &&
        lobbyConnecting();
    if (state.connecting)
    {
        g_cancelledAt = GetTickCount64();
    }
    return state;
}

void LobbyCancel::draw(Sacred::cUI_Manager*, IDirect3DDevice7* device)
{
    cUI_BusyDlg* box = UiState::messageBox();
    if (!g_recv || !device || !box || !connectingBox(box) || !lobbyConnecting())
    {
        g_boxSince = 0;
        return;
    }
    const uint64_t now = GetTickCount64();
    const uint64_t since = g_boxSince.load();
    if (!since)
    {
        g_boxSince = now;
        return;
    }
    if (now - std::max(since, g_lobbyHeardAt.load()) < kSilentLobbyMs)
    {
        return;
    }
    Sacred::cFontManager* fonts = Sacred::cFontManager::instance();
    Sacred::cFont* font = fonts && fonts->fonts.size() > kFont ? fonts->fonts[kFont] : nullptr;
    if (!font)
    {
        return;
    }
    static uint64_t noted = 0;
    if (noted != since)
    {
        noted = since;
        LOG("Lobby: no answer for {} s while connecting, a note under the box says so", kSilentLobbyMs / 1000);
    }
    const wchar_t* lines[] = {L"The lobby server has not answered for a while.",
        L"It may have refused this login. Cancel goes back."};
    // The box draws itself at a fixed place (its own rect stays empty): its frame ends 32 below the text's rect.
    const Sacred::UiRect r = box->textRect;
    int width = 0;
    for (const wchar_t* line : lines)
    {
        width = std::max<int>(width, font->textWidth(line));
    }
    const int center = r.x + r.width / 2, top = r.y + r.height + 44;
    UiDraw::panel(device, static_cast<float>(center - width / 2 - 14), static_cast<float>(top),
        static_cast<float>(center + width / 2 + 14), static_cast<float>(top + kRow * 2 + 12));
    int y = top + 6;
    for (const wchar_t* line : lines)
    {
        font->draw(device, Sacred::UiRect{center - font->textWidth(line) / 2, y, 600, kRow}, line, kNoteColor, 0);
        y += kRow;
    }
}

void LobbyCancel::after(cUI_BusyDlg* box, Sacred::cEvent*, const BoxEvent& before)
{
    if (!before.connecting)
    {
        return;
    }
    if (connectingBox(box))
    {
        g_cancelledAt = 0;      // not the Cancel
        return;
    }
    cancel();
}

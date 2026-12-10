#include "net/lobby_cancel.h"
#include "game/lobby_select.h"
#include "game/ui_state.h"
#include "log.h"
#include "patch.h"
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
    using CloseSocketFn = int(WSAAPI*)(SOCKET);

    ConnectFn g_connect = nullptr;
    SendFn g_send = nullptr;
    CloseSocketFn g_closesocket = nullptr;

    // The texts' key hashes (see cUI_BusyDlg).
    constexpr uint32_t kConnecting = 0xC6290859;    // UI_BUSY_CONNECTING
    // The notices a Cancel brings: the game's own "connection aborted" (lobby message 0x3a), and TinCat's for the
    // connection the shutdown ends (0x39).
    constexpr uint32_t kNotices[] = {
        0x97B68FE8,     // ERROR_TINCAT_CONNECTABORT
        0xEB2EDDF1,     // UI_ERROR_CONNECTIONLOST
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

    void cancel()
    {
        SOCKET s = INVALID_SOCKET;
        {
            std::scoped_lock lock(g_mutex);
            if (g_latest == INVALID_SOCKET || !g_latestLobby)
            {
                return;
            }
            s = g_cancelled = g_latest;
        }
        shutdown(s, SD_BOTH);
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
    if (g_connect && g_send && g_closesocket)
    {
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
    LOG("Lobby: tincat2.dll's sockets not found: Cancel while connecting to the lobby stays as in the game");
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

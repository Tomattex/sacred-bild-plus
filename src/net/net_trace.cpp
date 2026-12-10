#include "net/net_trace.h"
#include "config/debug.h"
#include "log.h"
#include "patch.h"

#include <winsock2.h>
#include <intrin.h>

#include <cstdint>
#include <cstring>
#include <mutex>
#include <string>
#include <type_traits>
#include <unordered_map>

namespace
{
    using ConnectFn = int(WSAAPI*)(SOCKET, const sockaddr*, int);
    using SendFn = int(WSAAPI*)(SOCKET, const char*, int, int);
    using RecvFn = int(WSAAPI*)(SOCKET, char*, int, int);
    using SelectFn = int(WSAAPI*)(int, fd_set*, fd_set*, fd_set*, const timeval*);
    using CloseSocketFn = int(WSAAPI*)(SOCKET);
    using GetHostByNameFn = hostent*(WSAAPI*)(const char*);
    using SleepFn = void(WINAPI*)(DWORD);

    ConnectFn g_connect = nullptr;
    SendFn g_send = nullptr;
    RecvFn g_recv = nullptr;
    SelectFn g_select = nullptr;
    CloseSocketFn g_closesocket = nullptr;
    GetHostByNameFn g_gethostbyname = nullptr;
    SleepFn g_sleep = nullptr;

    double nowMs()
    {
        static const double perMs = [] {
            LARGE_INTEGER f;
            QueryPerformanceFrequency(&f);
            return static_cast<double>(f.QuadPart) / 1000.0;
        }();
        LARGE_INTEGER c;
        QueryPerformanceCounter(&c);
        return static_cast<double>(c.QuadPart) / perMs;
    }

    // --- TinCat's sockets ---

    // Every send and recv of a connection is logged up to this many; the totals are logged when it closes.
    constexpr uint32_t kDetailedEvents = 600;
    constexpr int kHeaderSize = 0x1C;
    constexpr uint32_t kHeaderMagic = 0xDABAFBEF;

    struct Sock
    {
        std::string peer;
        double start = 0;
        bool connected = false;
        uint32_t events = 0;
        uint32_t sends = 0, recvs = 0;
        uint64_t sent = 0, received = 0;
    };

    std::mutex g_mutex;
    std::unordered_map<SOCKET, Sock> g_sockets;

    std::string peerName(const sockaddr* addr, int len)
    {
        if (!addr || len < static_cast<int>(sizeof(sockaddr_in)) || addr->sa_family != AF_INET)
        {
            return "?";
        }
        const auto* in = reinterpret_cast<const sockaddr_in*>(addr);
        const auto* b = reinterpret_cast<const uint8_t*>(&in->sin_addr);
        return Fmt::format("{}.{}.{}.{}:{}", b[0], b[1], b[2], b[3], ntohs(in->sin_port));
    }

    // TinCat's 0x1C-byte message header: magic, four words, payload length, checksum.
    std::string headerText(const char* buf, int len)
    {
        uint32_t w[7];
        if (!buf || len < kHeaderSize)
        {
            return {};
        }
        std::memcpy(w, buf, sizeof(w));
        if (w[0] != kHeaderMagic)
        {
            return {};
        }
        return Fmt::format(" | header {:08x} {:08x} {:08x} {:08x}, payload {}", w[1], w[2], w[3], w[4], w[5]);
    }

    // The socket's entry, made on first sight (TinCat may use one this trace didn't see connect).
    Sock& entry(SOCKET s)
    {
        auto [it, added] = g_sockets.try_emplace(s);
        if (added)
        {
            it->second.start = nowMs();
            it->second.connected = true;
        }
        return it->second;
    }

    int WSAAPI hookConnect(SOCKET s, const sockaddr* addr, int len)
    {
        const double t0 = nowMs();
        const int result = g_connect(s, addr, len);
        const int err = WSAGetLastError();
        const std::string peer = peerName(addr, len);
        {
            std::scoped_lock lock(g_mutex);
            Sock& sock = g_sockets[s];
            sock = {};
            sock.peer = peer;
            sock.start = t0;
            sock.connected = result == 0;
        }
        LOG("NetTrace: {:x} {} connect: {} after {:.0f} ms", s, peer,
            result == 0 ? std::string("connected") : err == WSAEWOULDBLOCK ? std::string("under way (non-blocking)")
                                                                               : Fmt::format("error {}", err),
            nowMs() - t0);
        WSASetLastError(err);
        return result;
    }

    // A non-blocking connect completes when select reports the socket writable (or failed).
    void noteSelected(const fd_set* set, bool failed)
    {
        if (!set)
        {
            return;
        }
        for (u_int i = 0; i < set->fd_count; ++i)
        {
            const SOCKET s = set->fd_array[i];
            std::scoped_lock lock(g_mutex);
            const auto it = g_sockets.find(s);
            if (it == g_sockets.end() || it->second.connected)
            {
                continue;
            }
            it->second.connected = !failed;
            LOG("NetTrace: {:x} {} +{:.0f} ms: {}", s, it->second.peer, nowMs() - it->second.start,
                failed ? "connect failed" : "connected");
            if (failed)
            {
                it->second.connected = true;    // logged once
            }
        }
    }

    int WSAAPI hookSelect(int n, fd_set* readfds, fd_set* writefds, fd_set* exceptfds, const timeval* timeout)
    {
        const int result = g_select(n, readfds, writefds, exceptfds, timeout);
        const int err = WSAGetLastError();
        if (result > 0)
        {
            noteSelected(writefds, false);
            noteSelected(exceptfds, true);
        }
        WSASetLastError(err);
        return result;
    }

    void noteTransfer(SOCKET s, const char* what, const char* buf, int bytes, bool sent)
    {
        std::string peer;
        double at = 0;
        bool detail = false, lastDetail = false;
        {
            std::scoped_lock lock(g_mutex);
            Sock& sock = entry(s);
            (sent ? sock.sends : sock.recvs) += 1;
            (sent ? sock.sent : sock.received) += static_cast<uint64_t>(bytes > 0 ? bytes : 0);
            detail = sock.events < kDetailedEvents;
            lastDetail = ++sock.events == kDetailedEvents;
            peer = sock.peer;
            at = nowMs() - sock.start;
        }
        if (detail)
        {
            LOG("NetTrace: {:x} {} +{:.0f} ms: {} {}{}", s, peer, at, what, bytes, headerText(buf, bytes));
        }
        if (lastDetail)
        {
            LOG("NetTrace: {:x} {}: further sends and receives only count towards the totals", s, peer);
        }
    }

    int WSAAPI hookSend(SOCKET s, const char* buf, int len, int flags)
    {
        const int result = g_send(s, buf, len, flags);
        const int err = WSAGetLastError();
        noteTransfer(s, result == SOCKET_ERROR ? "send failed," : "send", buf, result == SOCKET_ERROR ? len : result, true);
        WSASetLastError(err);
        return result;
    }

    int WSAAPI hookRecv(SOCKET s, char* buf, int len, int flags)
    {
        const int result = g_recv(s, buf, len, flags);
        const int err = WSAGetLastError();
        if (result > 0)
        {
            noteTransfer(s, "recv", buf, result, false);
        }
        else if (result == 0 || err != WSAEWOULDBLOCK)
        {
            noteTransfer(s, result == 0 ? "recv: closed by the other side," : "recv failed,", nullptr, 0, false);
        }
        WSASetLastError(err);
        return result;
    }

    int WSAAPI hookCloseSocket(SOCKET s)
    {
        Sock sock;
        bool known = false;
        {
            std::scoped_lock lock(g_mutex);
            if (const auto it = g_sockets.find(s); it != g_sockets.end())
            {
                sock = it->second;
                known = true;
                g_sockets.erase(it);
            }
        }
        if (known)
        {
            LOG("NetTrace: {:x} {} closed after {:.0f} ms: {} sends ({} bytes), {} receives ({} bytes)", s, sock.peer,
                nowMs() - sock.start, sock.sends, sock.sent, sock.recvs, sock.received);
        }
        return g_closesocket(s);
    }

    hostent* WSAAPI hookGetHostByName(const char* name)
    {
        const double t0 = nowMs();
        hostent* result = g_gethostbyname(name);
        const int err = WSAGetLastError();
        LOG("NetTrace: looked up '{}' in {:.0f} ms{}", name ? name : "", nowMs() - t0, result ? "" : " (failed)");
        WSASetLastError(err);
        return result;
    }

    // --- the game's wait loops ---

    // Consecutive Sleep calls from one place with (almost) nothing in between: a loop waiting for something.
    struct SleepRun
    {
        void* caller = nullptr;
        DWORD ms = 0;
        uint32_t count = 0;
        double start = 0, end = 0;
    };
    thread_local SleepRun t_run;
    constexpr double kLoopGapMs = 1.0;
    constexpr double kLoggedRunMs = 100.0;

    void flushRun(const SleepRun& run, double now)
    {
        if (run.count && run.end - run.start >= kLoggedRunMs)
        {
            LOG("NetTrace: waited {:.0f} ms in Sleep({}) x{} at {:08x}, ended {:.0f} ms ago", run.end - run.start, run.ms,
                run.count, reinterpret_cast<uintptr_t>(run.caller), now - run.end);
        }
    }

    void WINAPI hookSleep(DWORD ms)
    {
        void* caller = _ReturnAddress();
        const double t0 = nowMs();
        g_sleep(ms);
        const double t1 = nowMs();
        SleepRun& run = t_run;
        if (run.count && run.caller == caller && run.ms == ms && t0 - run.end < kLoopGapMs)
        {
            ++run.count;
            run.end = t1;
            return;
        }
        flushRun(run, t0);
        run = {caller, ms, 1, t0, t1};
    }
}

void NetTrace::install()
{
    if (!Config::debug.netTrace)
    {
        return;
    }
    constexpr const char* kTinCat = "tincat2.dll";
    constexpr const char* kWinsock = "WSOCK32.dll";
    auto hook = [&](const char* name, auto& original, auto* replacement) {
        original = reinterpret_cast<std::remove_reference_t<decltype(original)>>(
            Patch::iat(kTinCat, kWinsock, name, reinterpret_cast<void*>(replacement)));
        return original != nullptr;
    };
    const bool sockets = hook("connect", g_connect, &hookConnect) && hook("select", g_select, &hookSelect) &&
        hook("send", g_send, &hookSend) && hook("recv", g_recv, &hookRecv) &&
        hook("closesocket", g_closesocket, &hookCloseSocket) && hook("gethostbyname", g_gethostbyname, &hookGetHostByName);
    g_sleep = reinterpret_cast<SleepFn>(Patch::iat("KERNEL32.dll", "Sleep", reinterpret_cast<void*>(&hookSleep)));
    LOG("NetTrace: {}, {}", sockets ? "TinCat's sockets traced" : "TinCat's sockets not found",
        g_sleep ? "the game's waits too" : "not the game's waits");
}

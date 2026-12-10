#include "net/net_trace.h"
#include "config/debug.h"
#include "game/sacred_addr.h"
#include "game/ui_nav.h"
#include "game/ui_state.h"
#include "sacred/engine.h"
#include "sacred/text.h"
#include "log.h"
#include "patch.h"
#include "sig.h"

#include <winsock2.h>
#include <intrin.h>

#include <atomic>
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

    // What the game does with its messages is logged for a minute after each connect (in game there are hundreds a
    // second).
    constexpr double kActiveMs = 60000.0;
    std::atomic<double> g_activeUntil = 0.0;

    bool active() { return nowMs() < g_activeUntil.load(std::memory_order_relaxed); }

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

    // "module+offset" of a code address.
    std::string where(const void* p)
    {
        HMODULE module = nullptr;
        char path[MAX_PATH] = "?";
        if (!GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                static_cast<const char*>(p), &module) ||
            !GetModuleFileNameA(module, path, sizeof(path)))
        {
            return Fmt::format("{:08x} (no module)", reinterpret_cast<uintptr_t>(p));
        }
        const char* name = std::strrchr(path, '\\');
        return Fmt::format("{}+{:x}", name ? name + 1 : path,
            reinterpret_cast<uintptr_t>(p) - reinterpret_cast<uintptr_t>(module));
    }

    // Who answers TinCat's connect, and whether Winsock's own connect still starts as Windows ships it (mov edi, edi;
    // push ebp; mov ebp, esp) or something jumps away from it.
    std::string connectChain()
    {
        const auto* ws2 = reinterpret_cast<const uint8_t*>(GetProcAddress(GetModuleHandleA("ws2_32.dll"), "connect"));
        std::string text = "connect import -> " + where(reinterpret_cast<const void*>(g_connect));
        if (ws2)
        {
            text += Fmt::format(", ws2_32 connect at {} starts {:02x} {:02x} {:02x} {:02x} {:02x}", where(ws2), ws2[0],
                ws2[1], ws2[2], ws2[3], ws2[4]);
        }
        return text;
    }

    int WSAAPI hookConnect(SOCKET s, const sockaddr* addr, int len)
    {
        const double t0 = nowMs();
        const int result = g_connect(s, addr, len);
        int err = WSAGetLastError();
        if (result == SOCKET_ERROR && err == 0)
        {
            // Seen on the first lobby connect of a session, only with this trace on, though Winsock's connect itself
            // and the import were untouched: the connect was under way (a second one got TinCat's "already
            // connecting"), only its WSAEWOULDBLOCK was lost, and TinCat gave up ("IP: Cannot connect!" without a
            // code). Cause not found.
            LOG("NetTrace: {:x} connect failed without an error code, taken as under way; {}", s, connectChain());
            err = WSAEWOULDBLOCK;
        }
        const std::string peer = peerName(addr, len);
        {
            std::scoped_lock lock(g_mutex);
            Sock& sock = g_sockets[s];
            sock = {};
            sock.peer = peer;
            sock.start = t0;
            sock.connected = result == 0;
        }
        g_activeUntil = t0 + kActiveMs;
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

    // --- what the game makes of it: each message the pump dispatches, and the pump's state ---

    // cNet's pump (thiscall on the network object, no arguments), called every frame by the menus and the engine; the
    // dispatcher in it reads each message's type at `mov ax, [eax+0Eh]; mov ebx, esi` (eax the message, esi its first
    // word: size in bits 0-21 with the header, sender in 27-31; ecx the header size).
    uintptr_t g_pump = 0;           // ENG 007DC260
    uintptr_t g_dispatchType = 0;   // ENG 007DCF75
    const Sig::Entry kSigs[] = {
        {"netPump", "6A FF 64 A1 00 00 00 00 68 ?? ?? ?? ?? 50 B8 E4 30 00 00", 0, Sig::Take::Match, &g_pump},
        {"netDispatchType", "8B 44 24 2C 8B 30 8D 2C 01 66 8B 40 0E 8B DE 8B D0 81 E3 FF FF 3F 00", 9, Sig::Take::Match,
            &g_dispatchType},
    };

    using PumpFn = uint32_t(__fastcall*)(uint8_t* net, void* edx);
    PumpFn g_origPump = nullptr;
    uintptr_t g_dispatchBack = 0;

    void __cdecl onMessage(const uint8_t* msg, uint32_t headerSize)
    {
        if (!active())
        {
            return;
        }
        uint32_t word = 0;
        uint16_t type = 0;
        std::memcpy(&word, msg, 4);
        std::memcpy(&type, msg + 0xE, 2);
        LOG("NetTrace: message 0x{:x}, {} bytes, from {}", type, (word & 0x3FFFFF) - headerSize, word >> 27);
    }

    __declspec(naked) void dispatchStub()
    {
        __asm {
            pushad
            push ecx
            push eax
            call onMessage
            add esp, 8
            popad
            mov ax, word ptr [eax + 0x0E]
            mov ebx, esi
            jmp dword ptr [g_dispatchBack]
        }
    }

    // What the pump tests before it closes the lobby and starts a joined game (0x7DC9A1..0x7DCA0A): flags +1..+7, +0x48
    // (set by message 0x14 or 0x11), +0x49 (message 0x132, the hero from the server), a list at +0x3A54 that must
    // not be empty, and the game client's (cGCclass) +0x2B and flag word +0x40424. Logged when any of it changes.
    std::string pumpState(const uint8_t* net)
    {
        uint32_t listBegin = 0, listEnd = 0;
        std::memcpy(&listBegin, net + 0x3A54, 4);
        std::memcpy(&listEnd, net + 0x3A58, 4);
        std::string text = Fmt::format("net {:02x} {:02x} {:02x} {:02x} {:02x} {:02x} {:02x} {:02x}, +2a {:02x}, +48 {:02x}, "
            "+49 {:02x}, list {}", net[0], net[1], net[2], net[3], net[4], net[5], net[6], net[7], net[0x2A], net[0x48],
            net[0x49], listEnd != listBegin ? "filled" : "empty");
        if (const auto* client = Sacred::Addr::g_pGameClient ? reinterpret_cast<const uint8_t*>(*Sacred::Addr::g_pGameClient)
                                                             : nullptr)
        {
            uint32_t flags = 0;
            std::memcpy(&flags, client + 0x40424, 4);
            text += Fmt::format(" | client +2b {:02x}, flags {:08x}", client[0x2B], flags);
        }
        return text;
    }

    std::string g_lastPumpState;    // the pump runs on one thread at a time (it takes the network mutex)
    std::string g_lastMessageBox;

    // The message box, if one is open: its kind, text (key hash) and where its Cancel is (screen pixels, as the clicks
    // are logged).
    std::string messageBoxState()
    {
        const Sacred::cUI_BusyDlg* box = UiState::messageBox();
        if (!box)
        {
            return "none";
        }
        float x = 0, y = 0;
        return Fmt::format("{} mode {} text {:08x}, {} buttons, Cancel {}", UiNav::className(box), box->mode, box->text,
            UiNav::buttonCount(const_cast<Sacred::cUI_BusyDlg*>(box)),
            UiNav::cancelButton(x, y) ? Fmt::format("at {:.0f},{:.0f}", x, y) : std::string("none"));
    }

    uint32_t __fastcall hookPump(uint8_t* net, void* edx)
    {
        if (net && active())
        {
            std::string state = pumpState(net);
            if (state != g_lastPumpState)
            {
                LOG("NetTrace: pump state {}", state);
                g_lastPumpState = std::move(state);
            }
            std::string box = messageBoxState();
            if (box != g_lastMessageBox)
            {
                LOG("NetTrace: message box {}", box);
                g_lastMessageBox = std::move(box);
            }
        }
        return g_origPump(net, edx);
    }

    bool installMessages()
    {
        if (Sig::resolve(kSigs) != 0 || !Patch::verify(g_dispatchType, {0x66, 0x8B, 0x40, 0x0E, 0x8B, 0xDE}))
        {
            return false;
        }
        Patch::begin();
        Patch::hook(g_origPump, g_pump, &hookPump, "cNet::pump");
        if (!Patch::commit())
        {
            return false;
        }
        g_dispatchBack = g_dispatchType + 6;
        uint8_t jmp[6] = {0xE9, 0, 0, 0, 0, 0x90};
        const int32_t rel = static_cast<int32_t>(reinterpret_cast<uintptr_t>(&dispatchStub) - (g_dispatchType + 5));
        std::memcpy(jmp + 1, &rel, sizeof(rel));
        return Patch::write(g_dispatchType, jmp, sizeof(jmp));
    }

    // --- floating texts in game ---

    // The texts floating up over the world (cEngine::floatingTexts) other than damage numbers: gold, experience, an
    // item picked up. Each one the engine gets (receiveEvent's code 6, 00619093) is logged with what its text reads
    // here and where it went: a free slot, the oldest one's (FloatingTexts makes room when all are in use) or none.
    constexpr uint32_t kEngineEventKind = 6, kEngineCommands = 0x20, kFloatingText = 6;
    constexpr uint32_t kGoldText = 0x3EC;

    decltype(Sacred::Addr::cEngine_receiveEvent)::Ptr g_origEngineEvent = nullptr;

    uint32_t eventWord(const Sacred::cEvent* event, size_t offset)
    {
        uint32_t value = 0;
        std::memcpy(&value, reinterpret_cast<const uint8_t*>(event) + offset, 4);
        return value;
    }

    bool floatingTextEvent(Sacred::cEvent* event)
    {
        if (!event || event->kind() != kEngineEventKind)
        {
            return false;
        }
        const auto group = reinterpret_cast<uint32_t(__fastcall* const*)(Sacred::cEvent*, void*)>(event->vtable)[2](event, nullptr);
        return group == kEngineCommands && eventWord(event, 4) == kFloatingText;
    }

    int busyFloatingTexts(const Sacred::cEngine* engine)
    {
        int busy = 0;
        for (const Sacred::cFloatingText* text : engine->floatingTexts)
        {
            busy += text && (text->flags & Sacred::cFloatingText::inUse) ? 1 : 0;
        }
        return busy;
    }

    // Whether a slot holds the text just started (age 0).
    bool started(const Sacred::cEngine* engine, uint32_t text, uint32_t value)
    {
        for (const Sacred::cFloatingText* t : engine->floatingTexts)
        {
            if (t && (t->flags & Sacred::cFloatingText::inUse) && t->age == 0.0f && t->text == text &&
                static_cast<uint32_t>(t->value) == value)
            {
                return true;
            }
        }
        return false;
    }

    std::string textOf(uint32_t id)
    {
        Sacred::cTextResources* texts = Sacred::cTextResources::instance();
        const wchar_t* const* range = texts ? texts->text(id) : nullptr;
        if (!range || !range[0] || range[1] <= range[0])
        {
            return {};
        }
        std::string out;
        for (const wchar_t* c = range[0]; c < range[1] && *c; ++c)
        {
            out += *c < 0x80 ? static_cast<char>(*c) : '?';
        }
        return out;
    }

    uint32_t __fastcall hookEngineEvent(Sacred::cEngine* engine, void* edx, Sacred::cEvent* event)
    {
        if (!engine || !floatingTextEvent(event) || eventWord(event, 0x14) == 0)
        {
            return g_origEngineEvent(engine, edx, event);
        }
        const int busy = busyFloatingTexts(engine);
        const uint32_t result = g_origEngineEvent(engine, edx, event);
        // The engine may rewrite the text (-1 becomes 0): read it after.
        const uint32_t text = eventWord(event, 0x14), value = eventWord(event, 0x18);
        LOG("NetTrace: floating text {:x} ({}) value {} colour {:08x}, {} of {} in use: {}", text,
            text == kGoldText ? "gold" : textOf(text), value, eventWord(event, 8), busy, Sacred::cEngine::floatingTextCount,
            !started(engine, text, value) ? "NOT shown"
                : busy == Sacred::cEngine::floatingTextCount ? "shown in the oldest one's place" : "shown");
        return result;
    }

    bool installFloatingTexts()
    {
        if (!Sacred::Addr::cEngine_receiveEvent)
        {
            return false;
        }
        Patch::begin();
        Patch::hook(g_origEngineEvent, Sacred::Addr::cEngine_receiveEvent, &hookEngineEvent, "cEngine::receiveEvent (NetTrace)");
        return Patch::commit();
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
    const bool messages = installMessages();
    const bool floatingTexts = installFloatingTexts();
    LOG("NetTrace: {}, {}, {}, {}", sockets ? "TinCat's sockets traced" : "TinCat's sockets not found",
        g_sleep ? "the game's waits too" : "not the game's waits",
        messages ? "the messages the game handles" : "not the messages the game handles (pump not found)",
        floatingTexts ? "and the floating texts in game" : "not the floating texts (no cEngine::receiveEvent)");
    if (sockets)
    {
        LOG("NetTrace: {}", connectChain());
    }
}

void NetTrace::message(unsigned message, uintptr_t wParam, intptr_t lParam)
{
    if (!Config::debug.netTrace || !active())
    {
        return;
    }
    if (message == WM_LBUTTONDOWN)
    {
        LOG("NetTrace: click at {},{}", static_cast<short>(LOWORD(lParam)), static_cast<short>(HIWORD(lParam)));
    }
    else if (message == WM_KEYDOWN && (wParam == VK_ESCAPE || wParam == VK_RETURN))
    {
        LOG("NetTrace: {} pressed", wParam == VK_ESCAPE ? "Escape" : "Enter");
    }
}

void NetTrace::messageBoxEvent(uint32_t mode, Sacred::cEvent* event, uint32_t result)
{
    if (!Config::debug.netTrace || !active())
    {
        return;
    }
    if (const Sacred::cEventUi* ui = Sacred::cEventUi::of(event); ui && ui->id == Sacred::cUI_BusyDlg::messageBox)
    {
        if (mode == 4 && ui->command == 2 && ui->args[0] == 4)
        {
            return;     // hiding the hidden box: loading a world asks for it every few ms
        }
        LOG("NetTrace: message box mode {} got command {} ({} {} {:08x})", mode, ui->command, ui->args[0],
            ui->args[1], ui->args[2]);
        return;
    }
    const Sacred::cEventMouse* mouse = Sacred::cEventMouse::of(event);
    if (!mouse || mode == 4)
    {
        return;     // mode 4: the hidden box in game, which sees every click on the world
    }
    LOG("NetTrace: message box mode {} got mouse {} at {},{} (layout), returned {}", mode,
        mouse->vtable == Sacred::Addr::cEventMouseDown_vtable ? "down" : "up", mouse->x, mouse->y, result);
}

#include "net/discord_rpc.h"
#include "log.h"

#include <windows.h>

#include <chrono>
#include <condition_variable>
#include <cstring>
#include <mutex>
#include <optional>
#include <thread>

namespace
{
    using DiscordRpc::Activity;

    // Message kinds (the first word of each message's header, the second is the JSON's length).
    enum Op : uint32_t
    {
        opHandshake = 0,
        opFrame = 1,
        opClose = 2,
        opPing = 3,
        opPong = 4,
    };

    constexpr DWORD kRetryMs = 15000;           // while Discord isn't running or refused us
    constexpr DWORD kReadyMs = 5000;            // for Discord's answer to the handshake
    constexpr DWORD kMinGapMs = 4000;           // between two activities
    constexpr uint32_t kMaxMessage = 64 * 1024;
    constexpr size_t kMaxText = 128;            // bytes in a text; Discord refuses fewer than 2

    std::string g_clientId;
    std::mutex g_mutex;
    std::condition_variable g_wake;
    Activity g_wanted;
    bool g_changed = false;
    std::string g_lastProblem;                  // logged once until something else happens

    void problem(const std::string& text)
    {
        if (text != g_lastProblem)
        {
            LOG("Discord: {}", text);
            g_lastProblem = text;
        }
    }

    std::string clip(std::string text)
    {
        if (text.size() > kMaxText)
        {
            size_t n = kMaxText;
            while (n > 0 && (static_cast<unsigned char>(text[n]) & 0xC0) == 0x80)
            {
                --n;    // not inside a UTF-8 sequence
            }
            text.resize(n);
        }
        if (text.size() == 1)
        {
            text += ' ';
        }
        return text;
    }

    std::string jsonString(const std::string& text)
    {
        std::string out = "\"";
        for (const char c : clip(text))
        {
            if (c == '"' || c == '\\')
            {
                out += '\\';
                out += c;
            }
            else if (static_cast<unsigned char>(c) < 0x20)
            {
                out += Fmt::format("\\u{:04x}", static_cast<unsigned>(c));
            }
            else
            {
                out += c;
            }
        }
        return out + '"';
    }

    // A string field of a JSON answer, empty if it has none (enough for Discord's error messages).
    std::string field(const std::string& json, const char* name)
    {
        const std::string key = Fmt::format("\"{}\":\"", name);
        const size_t begin = json.find(key);
        if (begin == std::string::npos)
        {
            return {};
        }
        const size_t from = begin + key.size();
        const size_t end = json.find('"', from);
        return json.substr(from, end == std::string::npos ? std::string::npos : end - from);
    }

    std::string activityJson(const Activity& a, uint32_t nonce)
    {
        const auto add = [](std::string& out, const char* name, const std::string& value) {
            if (!value.empty())
            {
                out += Fmt::format("{}\"{}\":{}", out.empty() ? "" : ",", name, jsonString(value));
            }
        };
        std::string args = Fmt::format("\"pid\":{}", GetCurrentProcessId());
        if (a != Activity{})
        {
            std::string activity;
            add(activity, "details", a.details);
            add(activity, "state", a.state);
            if (a.start)
            {
                activity += Fmt::format("{}\"timestamps\":{{\"start\":{}}}", activity.empty() ? "" : ",", a.start);
            }
            std::string assets;
            add(assets, "large_image", a.largeImage);
            add(assets, "large_text", a.largeText);
            add(assets, "small_image", a.smallImage);
            add(assets, "small_text", a.smallText);
            if (!assets.empty())
            {
                activity += Fmt::format("{}\"assets\":{{{}}}", activity.empty() ? "" : ",", assets);
            }
            args += Fmt::format(",\"activity\":{{{}}}", activity);
        }
        return Fmt::format("{{\"cmd\":\"SET_ACTIVITY\",\"args\":{{{}}},\"nonce\":\"{}\"}}", args, nonce);
    }

    class Pipe
    {
    public:
        ~Pipe()
        {
            if (m_handle != INVALID_HANDLE_VALUE)
            {
                CloseHandle(m_handle);
            }
        }

        // Discord's first pipe that is there (one per running client: discord-ipc-0 to -9).
        bool open()
        {
            for (int i = 0; i < 10 && m_handle == INVALID_HANDLE_VALUE; ++i)
            {
                const std::wstring name = L"\\\\.\\pipe\\discord-ipc-" + std::to_wstring(i);
                m_handle = CreateFileW(name.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr);
            }
            return m_handle != INVALID_HANDLE_VALUE;
        }

        bool send(uint32_t op, const std::string& json)
        {
            std::string message(8, '\0');
            const uint32_t header[2] = {op, static_cast<uint32_t>(json.size())};
            std::memcpy(message.data(), header, sizeof(header));
            message += json;
            DWORD written = 0;
            return WriteFile(m_handle, message.data(), static_cast<DWORD>(message.size()), &written, nullptr) &&
                written == message.size();
        }

        // A message from Discord: 1 one was read, 0 none is waiting, -1 the pipe is gone.
        int receive(uint32_t& op, std::string& json)
        {
            DWORD available = 0;
            if (!PeekNamedPipe(m_handle, nullptr, 0, nullptr, &available, nullptr))
            {
                return -1;
            }
            if (available < 8)
            {
                return 0;
            }
            uint32_t header[2];
            if (!read(header, sizeof(header)) || header[1] > kMaxMessage)
            {
                return -1;
            }
            json.resize(header[1]);
            if (header[1] && !read(json.data(), header[1]))
            {
                return -1;
            }
            op = header[0];
            return 1;
        }

    private:
        bool read(void* out, DWORD size)
        {
            auto* p = static_cast<char*>(out);
            while (size)
            {
                DWORD got = 0;
                if (!ReadFile(m_handle, p, size, &got, nullptr) || !got)
                {
                    return false;
                }
                p += got;
                size -= got;
            }
            return true;
        }

        HANDLE m_handle = INVALID_HANDLE_VALUE;
    };

    // Says who we are and waits for Discord's READY.
    bool handshake(Pipe& pipe)
    {
        if (!pipe.send(opHandshake, Fmt::format("{{\"v\":1,\"client_id\":{}}}", jsonString(g_clientId))))
        {
            return false;
        }
        for (DWORD waited = 0; waited < kReadyMs; waited += 50)
        {
            uint32_t op = 0;
            std::string json;
            const int got = pipe.receive(op, json);
            if (got < 0)
            {
                problem("closed the connection on the handshake");
                return false;
            }
            if (got && op == opClose)
            {
                problem(Fmt::format("refused the connection: {}", field(json, "message")));
                return false;
            }
            if (got && op == opFrame && field(json, "evt") == "READY")
            {
                return true;
            }
            if (!got)
            {
                Sleep(50);
            }
        }
        problem("no answer to the handshake");
        return false;
    }

    // Sends the wanted activity whenever it changes, until the pipe breaks.
    void serve(Pipe& pipe)
    {
        std::optional<Activity> sent;
        DWORD sentAt = 0;
        uint32_t nonce = 0;
        for (;;)
        {
            uint32_t op = 0;
            std::string json;
            int got = 0;
            while ((got = pipe.receive(op, json)) > 0)
            {
                if (op == opPing && !pipe.send(opPong, json))
                {
                    return;
                }
                if (op == opClose)
                {
                    problem(Fmt::format("closed the connection: {}", field(json, "message")));
                    return;
                }
                if (op == opFrame && field(json, "evt") == "ERROR")
                {
                    problem(Fmt::format("refused the activity: {}", field(json, "message")));
                }
            }
            if (got < 0)
            {
                problem("connection closed");
                return;
            }
            Activity wanted;
            {
                std::scoped_lock lock(g_mutex);
                wanted = g_wanted;
            }
            const DWORD now = GetTickCount();
            if (!sent || (*sent != wanted && now - sentAt >= kMinGapMs))
            {
                if (!pipe.send(opFrame, activityJson(wanted, ++nonce)))
                {
                    problem("connection closed");
                    return;
                }
                sent = wanted;
                sentAt = now;
            }
            std::unique_lock lock(g_mutex);
            g_wake.wait_for(lock, std::chrono::seconds(1), [] { return g_changed; });
            g_changed = false;
        }
    }

    void run()
    {
        for (;;)
        {
            Pipe pipe;
            if (!pipe.open())
            {
                problem(Fmt::format("not running, trying again every {} s", kRetryMs / 1000));
            }
            else if (handshake(pipe))
            {
                LOG("Discord: connected");
                g_lastProblem.clear();
                serve(pipe);
            }
            Sleep(kRetryMs);
        }
    }
}

void DiscordRpc::start(std::string clientId)
{
    static bool started = false;
    if (started || clientId.empty())
    {
        return;
    }
    started = true;
    g_clientId = std::move(clientId);
    std::thread(run).detach();
}

void DiscordRpc::set(const Activity& activity)
{
    {
        std::scoped_lock lock(g_mutex);
        if (g_wanted == activity)
        {
            return;
        }
        g_wanted = activity;
        g_changed = true;
    }
    g_wake.notify_one();
}

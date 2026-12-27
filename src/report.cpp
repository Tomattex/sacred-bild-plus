#include "report.h"

#include "fmt.h"
#include "settings_cfg.h"
#include "version_info.h"

#include <windows.h>
#include <shellapi.h>
#include <shlobj.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string_view>

namespace fs = std::filesystem;

namespace
{
    constexpr uint64_t kMaxLog = 6 << 20, kMaxDump = 48 << 20;
    constexpr size_t kDumps = 2;

    std::string utf8(std::wstring_view s)
    {
        std::string out(static_cast<size_t>(WideCharToMultiByte(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0,
            nullptr, nullptr)), '\0');
        WideCharToMultiByte(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), out.data(), static_cast<int>(out.size()), nullptr,
            nullptr);
        return out;
    }

    char lower(char c)
    {
        return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
    }

    // A value of Settings.cfg, which is in the codepage of Windows; SettingsCfg keeps its bytes one to a character.
    std::wstring decoded(const std::wstring& value)
    {
        std::string bytes;
        for (const wchar_t c : value)
        {
            bytes += static_cast<char>(c);
        }
        std::wstring out(static_cast<size_t>(MultiByteToWideChar(CP_ACP, 0, bytes.data(), static_cast<int>(bytes.size()), nullptr, 0)),
            L'\0');
        MultiByteToWideChar(CP_ACP, 0, bytes.data(), static_cast<int>(bytes.size()), out.data(), static_cast<int>(out.size()));
        return out;
    }

    // A text as a program may hold or write it: in UTF-8, in the codepage of Windows, in UTF-16.
    std::array<std::string, 3> forms(const std::wstring& text)
    {
        std::string bytes(static_cast<size_t>(WideCharToMultiByte(CP_ACP, 0, text.data(), static_cast<int>(text.size()), nullptr, 0,
            nullptr, nullptr)), '\0');
        WideCharToMultiByte(CP_ACP, 0, text.data(), static_cast<int>(text.size()), bytes.data(), static_cast<int>(bytes.size()),
            nullptr, nullptr);
        return {utf8(text), bytes, std::string(reinterpret_cast<const char*>(text.data()), text.size() * sizeof(wchar_t))};
    }

    // Whether an ini line names the PCs of others (Hosts, Matchmaker), and where its value starts.
    bool hostLine(std::string_view line, size_t& value)
    {
        const size_t equals = line.find('=');
        const size_t from = line.find_first_not_of(" \t");
        if (equals == std::string_view::npos || from >= equals)
        {
            return false;
        }
        std::string key;
        for (const char c : line.substr(from, line.find_last_not_of(" \t", equals - 1) + 1 - from))
        {
            key += lower(c);
        }
        value = equals + 1;
        return key == "hosts" || key == "matchmaker";
    }

    // What must not leave the PC.
    struct Private
    {
        std::vector<std::string> names;     // the account, the Windows user, the PC: "<private>" in texts
        std::vector<std::wstring> secrets;  // the account, the password and the CD keys, blanked in dumps
        std::vector<std::wstring> users;    // the Windows user and their folder, which stand in the paths a dump holds

        Private(const SettingsCfg::Values& game, const std::string& ini)
        {
            for (const auto& [key, value] : game)
            {
                const bool secret = key.find(L"PASSWORD") != std::wstring::npos || key.find(L"CDKEY") != std::wstring::npos;
                const bool name = key.find(L"LOGIN") != std::wstring::npos || key == L"NETWORK_PLAYER";
                if ((secret || name) && value.size() >= 4 && value != L"Anonymous")
                {
                    secrets.push_back(decoded(value));
                    addName(secrets.back());
                }
            }
            wchar_t buffer[256];
            DWORD size = 256;
            if (GetUserNameW(buffer, &size) && size > 3)
            {
                users.push_back(buffer);
            }
            // The folder keeps its name when the user gets another one.
            wchar_t profile[MAX_PATH];
            const DWORD length = GetEnvironmentVariableW(L"USERPROFILE", profile, MAX_PATH);
            if (const std::wstring folder = length && length < MAX_PATH ? fs::path(profile).filename().wstring() : std::wstring();
                folder.size() > 2 && (users.empty() || _wcsicmp(folder.c_str(), users[0].c_str()) != 0))
            {
                users.push_back(folder);
            }
            for (const std::wstring& user : users)
            {
                addName(user);
            }
            size = 256;
            if (GetComputerNameW(buffer, &size) && size > 3)
            {
                addName(buffer);
            }
            addHosts(ini);
            // The longest first: one may be part of another.
            std::ranges::sort(names, [](const std::string& a, const std::string& b) { return a.size() > b.size(); });
        }

        // The logs are in UTF-8, but hold texts of the game and of Windows as they came.
        void addName(const std::wstring& name)
        {
            const auto [utf, bytes, wide] = forms(name);
            names.push_back(utf);
            if (bytes != utf)
            {
                names.push_back(bytes);
            }
        }

        // The PCs of others the ini names, which the logs repeat.
        void addHosts(const std::string& ini)
        {
            for (size_t at = 0; at < ini.size();)
            {
                const size_t end = std::min(ini.find_first_of("\r\n", at), ini.size());
                const std::string_view line(ini.data() + at, end - at);
                at = end + 1;
                size_t from = 0;
                if (!hostLine(line, from))
                {
                    continue;
                }
                std::string host;
                for (size_t i = from; i <= line.size(); ++i)
                {
                    const char c = i < line.size() ? line[i] : ',';
                    if (c != ',' && c != ' ' && c != ':')
                    {
                        host += c;
                        continue;
                    }
                    // Ports and the pieces of IPv6 addresses are too short; addresses() finds the latter.
                    if (host.size() >= 4 && host.find_first_not_of("0123456789") != std::string::npos)
                    {
                        names.push_back(host);
                    }
                    host.clear();
                }
            }
        }

        std::string clean(std::string text) const
        {
            for (const std::string& name : names)
            {
                const auto same = [](char a, char b) { return lower(a) == lower(b); };
                for (auto at = text.begin();;)
                {
                    at = std::search(at, text.end(), name.begin(), name.end(), same);
                    if (at == text.end())
                    {
                        break;
                    }
                    const auto offset = at - text.begin();
                    text.replace(static_cast<size_t>(offset), name.size(), "<private>");
                    at = text.begin() + offset + 9;
                }
            }
            return addresses(text);
        }

        // The length of the IPv6 address (or the network card's) at `i`, 0 = none: hexadecimal groups with three colons and
        // more, or two in a row. A time has two colons, ::1 is this PC.
        static size_t ipv6(const std::string& text, size_t i)
        {
            const auto letter = [&](size_t k) { return k < text.size() && isalnum(static_cast<unsigned char>(text[k])); };
            const auto part = [&](size_t k) { return k < text.size() && (isxdigit(static_cast<unsigned char>(text[k])) || text[k] == ':'); };
            if (!part(i) || (i > 0 && (letter(i - 1) || text[i - 1] == ':' || text[i - 1] == '_')))
            {
                return 0;
            }
            size_t end = i, colons = 0, digits = 0;
            for (; part(end); ++end)
            {
                digits = text[end] == ':' ? 0 : digits + 1;
                colons += text[end] == ':';
                if (digits > 4)
                {
                    return 0;
                }
            }
            const std::string_view found(text.data() + i, end - i);
            return !letter(end) && found.size() > 3 && (colons >= 3 || found.find("::") != std::string_view::npos) ? found.size() : 0;
        }

        // Every a.b.c.d with numbers up to 255, but this PC's own 127.0.0.1 and 0.0.0.0.
        static std::string addresses(const std::string& text)
        {
            std::string out;
            out.reserve(text.size());
            const auto digit = [&](size_t i) { return i < text.size() && text[i] >= '0' && text[i] <= '9'; };
            for (size_t i = 0; i < text.size();)
            {
                size_t at = i;
                int parts = 0;
                if (digit(i) && (i == 0 || (!digit(i - 1) && text[i - 1] != '.')))
                {
                    for (; parts < 4; ++parts)
                    {
                        int number = 0, digits = 0;
                        for (; digit(at) && digits < 4; ++at, ++digits)
                        {
                            number = number * 10 + (text[at] - '0');
                        }
                        if (!digits || number > 255 || (parts < 3 && (at >= text.size() || text[at++] != '.')))
                        {
                            break;
                        }
                    }
                }
                const std::string_view found(text.data() + i, parts == 4 ? at - i : 0);
                if (!found.empty() && !digit(at) && !(at < text.size() && text[at] == '.' && digit(at + 1)) &&
                    found != "127.0.0.1" && found != "0.0.0.0")
                {
                    out += "<ip address>";
                    i = at;
                }
                else if (const size_t length = ipv6(text, i))
                {
                    out += "<ip address>";
                    i += length;
                }
                else
                {
                    out += text[i++];
                }
            }
            return out;
        }

        // The secrets in a dump, in every form a program's memory may have them.
        void blank(std::string& data) const
        {
            for (const std::wstring& secret : secrets)
            {
                for (const std::string& form : forms(secret))
                {
                    fill(data, form, 0);
                }
            }
            // Only behind "Users\": a user may be called like something a dump needs.
            const auto folder = forms(L"Users\\");
            for (const std::wstring& user : users)
            {
                const auto path = forms(L"Users\\" + user);
                for (size_t i = 0; i < path.size(); ++i)
                {
                    fill(data, path[i], folder[i].size());
                }
            }
        }

        // Every `text` in `data` from its byte `from` on.
        static void fill(std::string& data, const std::string& text, size_t from)
        {
            for (size_t at = data.find(text); at != std::string::npos; at = data.find(text, at + text.size()))
            {
                std::fill_n(data.begin() + static_cast<ptrdiff_t>(at + from), text.size() - from, 'x');
            }
        }
    };

    // A file, its middle left out if it is longer than `limit`.
    std::string read(const fs::path& path, uint64_t limit)
    {
        std::error_code error;
        const uint64_t size = fs::file_size(path, error);
        std::ifstream file(path, std::ios::binary);
        if (error || !file)
        {
            return {};
        }
        const auto part = [&](uint64_t bytes)
        {
            std::string data(static_cast<size_t>(bytes), '\0');
            file.read(data.data(), static_cast<std::streamsize>(bytes));
            data.resize(static_cast<size_t>(file.gcount()));
            return data;
        };
        if (size <= limit)
        {
            return part(size);
        }
        std::string head = part(limit / 4);
        file.seekg(static_cast<std::streamoff>(size - limit * 3 / 4));
        return head + "\r\n... (left out) ...\r\n" + part(limit * 3 / 4);
    }

    // A zip whose files are stored as they are.
    class Zip
    {
    public:
        explicit Zip(const fs::path& path) : m_out(path, std::ios::binary | std::ios::trunc) {}

        void add(const std::string& name, const std::string& data)
        {
            const uint32_t crc = checksum(data), offset = static_cast<uint32_t>(m_out.tellp());
            const std::string common = fields(name, data, crc);
            m_out << bytes(0x04034B50, 4) << common << name << data;
            m_directory += bytes(0x02014B50, 4) + bytes(20, 2) + common + bytes(0, 2) + bytes(0, 2) + bytes(0, 2) + bytes(0, 4) +
                bytes(offset, 4) + name;
            ++m_count;
        }

        bool finish()
        {
            const auto offset = static_cast<uint32_t>(m_out.tellp());
            m_out << m_directory << bytes(0x06054B50, 4) << bytes(0, 4) << bytes(m_count, 2) << bytes(m_count, 2)
                  << bytes(static_cast<uint32_t>(m_directory.size()), 4) << bytes(offset, 4) << bytes(0, 2);
            m_out.close();
            return static_cast<bool>(m_out);
        }

    private:
        static std::string bytes(uint32_t value, int count)
        {
            std::string out;
            for (int i = 0; i < count; ++i)
            {
                out += static_cast<char>(value >> (8 * i));
            }
            return out;
        }

        // Version needed, flags (UTF-8 names), method 0, time, checksum, sizes, the lengths of the name and the extra field.
        static std::string fields(const std::string& name, const std::string& data, uint32_t crc)
        {
            const auto size = static_cast<uint32_t>(data.size());
            return bytes(20, 2) + bytes(0x800, 2) + bytes(0, 2) + bytes(0, 2) + bytes(0x21, 2) + bytes(crc, 4) + bytes(size, 4) +
                bytes(size, 4) + bytes(static_cast<uint32_t>(name.size()), 2) + bytes(0, 2);
        }

        static uint32_t checksum(const std::string& data)
        {
            static const std::array<uint32_t, 256> kTable = [] {
                std::array<uint32_t, 256> table{};
                for (uint32_t i = 0; i < 256; ++i)
                {
                    uint32_t c = i;
                    for (int bit = 0; bit < 8; ++bit)
                    {
                        c = c & 1 ? 0xEDB88320 ^ (c >> 1) : c >> 1;
                    }
                    table[i] = c;
                }
                return table;
            }();
            uint32_t crc = 0xFFFFFFFF;
            for (const char c : data)
            {
                crc = kTable[(crc ^ static_cast<uint8_t>(c)) & 0xFF] ^ (crc >> 8);
            }
            return ~crc;
        }

        std::ofstream m_out;
        std::string m_directory;
        uint32_t m_count = 0;
    };

    std::wstring windows()
    {
        using RtlGetVersionFn = LONG(WINAPI*)(OSVERSIONINFOW*);
        OSVERSIONINFOW version{sizeof version};
        if (const auto get = reinterpret_cast<RtlGetVersionFn>(GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "RtlGetVersion")))
        {
            get(&version);
        }
        const bool wine = GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "wine_get_version") != nullptr;
        return Fmt::format(L"{} {}.{} build {}", wine ? L"Wine as Windows" : L"Windows", version.dwMajorVersion, version.dwMinorVersion,
            version.dwBuildNumber);
    }

    std::wstring facts(const std::wstring& gameDir, const SettingsCfg::Values& game, const std::vector<std::wstring>& findings)
    {
        SYSTEMTIME now{};
        GetLocalTime(&now);
        SYSTEM_INFO system{};
        GetNativeSystemInfo(&system);
        MEMORYSTATUSEX memory{sizeof memory};
        GlobalMemoryStatusEx(&memory);
        std::wstring out = Fmt::format(L"SacredBild+ {}\r\n{:04}-{:02}-{:02} {:02}:{:02}\r\n{}, {} processors, {} MB of memory\r\n",
            std::wstring(SB_VER_STR, SB_VER_STR + sizeof SB_VER_STR - 1), now.wYear, now.wMonth, now.wDay, now.wHour, now.wMinute,
            windows(), system.dwNumberOfProcessors, memory.ullTotalPhys >> 20);
        DISPLAY_DEVICEW device{};
        device.cb = sizeof device;
        for (DWORD i = 0; EnumDisplayDevicesW(nullptr, i, &device, 0); ++i)
        {
            DEVMODEW mode{};
            mode.dmSize = sizeof mode;
            if ((device.StateFlags & DISPLAY_DEVICE_ATTACHED_TO_DESKTOP) &&
                EnumDisplaySettingsW(device.DeviceName, ENUM_CURRENT_SETTINGS, &mode))
            {
                out += Fmt::format(L"{}, {} x {} at {} Hz\r\n", std::wstring(device.DeviceString), mode.dmPelsWidth, mode.dmPelsHeight,
                    mode.dmDisplayFrequency);
            }
        }
        out += L"\r\nThe install\r\n";
        for (const std::wstring& finding : findings)
        {
            out += L"- " + finding + L"\r\n";
        }
        out += L"\r\nPrograms in the game's folder\r\n";
        std::error_code error;
        for (const auto& entry : fs::directory_iterator(gameDir, error))
        {
            const std::wstring extension = entry.path().extension().wstring();
            if (_wcsicmp(extension.c_str(), L".dll") == 0 || _wcsicmp(extension.c_str(), L".exe") == 0)
            {
                out += Fmt::format(L"{} {}\r\n", entry.path().filename().wstring(), entry.file_size(error));
            }
        }
        out += L"\r\nSettings.cfg, without the network's\r\n";
        for (const auto& [key, value] : game)
        {
            if (!key.starts_with(L"NETWORK") && key.find(L"LOGIN") == std::wstring::npos && key.find(L"KEY") == std::wstring::npos &&
                key.find(L"PASSWORD") == std::wstring::npos)
            {
                out += Fmt::format(L"{} : {}\r\n", key, value);
            }
        }
        return out;
    }

    // SacredBild.ini without the hosts of others.
    std::string iniWithoutHosts(const std::string& ini)
    {
        std::string out;
        for (size_t at = 0; at < ini.size();)
        {
            const size_t end = std::min(ini.find('\n', at), ini.size() - 1) + 1;
            std::string line = ini.substr(at, end - at);
            if (size_t from = 0; hostLine(line, from) && line.find_first_not_of(" \t\r\n", from) != std::string::npos)
            {
                line = line.substr(0, from) + "<private>\r\n";
            }
            out += line;
            at = end;
        }
        return out;
    }
}

std::wstring Report::write(const std::wstring& gameDir, const std::vector<std::wstring>& findings, std::wstring& error)
{
    const SettingsCfg::Values game = SettingsCfg::read(gameDir + L"\\Settings.cfg");
    const fs::path from = gameDir;
    const std::string ini = read(from / L"SacredBild.ini", kMaxLog);
    const Private secret(game, ini);
    PWSTR desktop = nullptr;
    fs::path folder = gameDir;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Desktop, 0, nullptr, &desktop)))
    {
        folder = desktop;
    }
    CoTaskMemFree(desktop);
    SYSTEMTIME now{};
    GetLocalTime(&now);
    const fs::path path = folder / Fmt::format(L"SacredBild-report-{:04}{:02}{:02}-{:02}{:02}{:02}.zip", now.wYear, now.wMonth, now.wDay,
        now.wHour, now.wMinute, now.wSecond);
    Zip zip(path);
    zip.add("report.txt", secret.clean(utf8(facts(gameDir, game, findings))));
    if (!ini.empty())
    {
        zip.add("SacredBild.ini", secret.clean(iniWithoutHosts(ini)));
    }
    for (const char* log : {"SacredBild.log", "SacredBild.prev.log", "SacredBild.prev2.log", "SacredBild-server.log", "SacredGear.log",
             "SacredGear.prev.log"})
    {
        if (const std::string text = read(from / log, kMaxLog); !text.empty())
        {
            zip.add(log, secret.clean(text));
        }
    }
    std::vector<fs::directory_entry> dumps;
    std::error_code failed;
    for (const auto& entry : fs::directory_iterator(from, failed))
    {
        if (entry.path().extension() == L".dmp" && entry.path().filename().wstring().starts_with(L"SacredBild-") &&
            entry.file_size(failed) <= kMaxDump)
        {
            dumps.push_back(entry);
        }
    }
    std::ranges::sort(dumps, [](const auto& a, const auto& b) { return a.last_write_time() > b.last_write_time(); });
    for (size_t i = 0; i < dumps.size() && i < kDumps; ++i)
    {
        std::string data = read(dumps[i].path(), kMaxDump);
        secret.blank(data);
        zip.add(utf8(dumps[i].path().filename().wstring()), data);
    }
    if (!zip.finish())
    {
        fs::remove(path, failed);
        error = path.wstring();
        return {};
    }
    return path.wstring();
}

void Report::show(const std::wstring& path)
{
    ShellExecuteW(nullptr, L"open", L"explorer.exe", Fmt::format(L"/select,\"{}\"", path).c_str(), nullptr, SW_SHOWNORMAL);
}

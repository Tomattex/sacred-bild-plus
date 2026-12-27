#include "update_check.h"

#include "fmt.h"
#include "log.h"
#include "version_info.h"

#include <windows.h>
#include <shellapi.h>
#include <winhttp.h>

#include <array>
#include <sstream>
#include <string_view>
#include <thread>

namespace
{
    constexpr const wchar_t* kHost = L"api.github.com";
    constexpr const wchar_t* kPath = L"/repos/Tomattex/sacred-bild-plus/releases/latest";
    constexpr const wchar_t* kReleases = L"https://github.com/Tomattex/sacred-bild-plus/releases";

    // The answer's body, at most 256 KB; empty if there is none.
    std::string get()
    {
        std::string body;
        const HINTERNET session = WinHttpOpen(L"SacredBild", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_NO_PROXY_NAME,
            WINHTTP_NO_PROXY_BYPASS, 0);
        if (!session)
        {
            return body;
        }
        WinHttpSetTimeouts(session, 5000, 5000, 5000, 5000);
        const HINTERNET server = WinHttpConnect(session, kHost, INTERNET_DEFAULT_HTTPS_PORT, 0);
        const HINTERNET request = server
            ? WinHttpOpenRequest(server, L"GET", kPath, nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE)
            : nullptr;
        DWORD status = 0, size = sizeof status;
        if (request && WinHttpSendRequest(request, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) &&
            WinHttpReceiveResponse(request, nullptr) &&
            WinHttpQueryHeaders(request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &status,
                &size, WINHTTP_NO_HEADER_INDEX) && status == 200)
        {
            std::array<char, 8192> part;
            DWORD read = 0;
            while (body.size() < (256u << 10) && WinHttpReadData(request, part.data(), static_cast<DWORD>(part.size()), &read) && read)
            {
                body.append(part.data(), read);
            }
        }
        for (const HINTERNET handle : {request, server, session})
        {
            if (handle)
            {
                WinHttpCloseHandle(handle);
            }
        }
        return body;
    }

    // "tag_name": "v0.6.5" -> "0.6.5"; empty for anything that is no plain version.
    std::string version(std::string_view json)
    {
        size_t at = json.find("\"tag_name\"");
        at = at == std::string_view::npos ? at : json.find('"', json.find(':', at));
        if (at == std::string_view::npos)
        {
            return {};
        }
        std::string_view tag = json.substr(at + 1, 32);
        tag = tag.substr(0, tag.find('"'));
        if (!tag.empty() && tag[0] == 'v')
        {
            tag.remove_prefix(1);
        }
        return tag.empty() || tag.find_first_not_of("0123456789.") != std::string_view::npos ? std::string() : std::string(tag);
    }

    std::array<int, 4> numbers(const std::string& version)
    {
        std::array<int, 4> out{};
        std::istringstream in(version);
        std::string part;
        for (size_t i = 0; i < out.size() && std::getline(in, part, '.'); ++i)
        {
            out[i] = std::atoi(part.c_str());
        }
        return out;
    }
}

std::shared_ptr<UpdateCheck::News> UpdateCheck::start()
{
    auto news = std::make_shared<News>();
    std::thread([news] {
        const std::string latest = version(get());
        if (!latest.empty() && numbers(latest) > numbers(SB_VER_STR))
        {
            news->version.assign(latest.begin(), latest.end());
            news->ready = true;
        }
        LOG("Update check: {}", latest.empty() ? "no answer" : "the latest version is " + latest);
    }).detach();
    return news;
}

void UpdateCheck::open(const std::wstring& version)
{
    const std::wstring page = version.empty() ? std::wstring(kReleases) : Fmt::format(L"{}/tag/v{}", std::wstring(kReleases), version);
    ShellExecuteW(nullptr, L"open", page.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
}

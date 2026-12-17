#include "settings_cfg.h"

#include <algorithm>
#include <cwctype>
#include <fstream>
#include <iterator>

namespace
{
    std::wstring widen(const std::string& s)
    {
        return {s.begin(), s.end()};
    }

    std::string narrow(const std::wstring& s)
    {
        std::string out;
        for (wchar_t c : s)
        {
            out += c < 0x80 ? static_cast<char>(c) : '?';
        }
        return out;
    }

    std::wstring upper(std::wstring s)
    {
        std::ranges::transform(s, s.begin(), [](wchar_t c) { return static_cast<wchar_t>(std::towupper(c)); });
        return s;
    }

    std::vector<std::string> lines(const std::wstring& path)
    {
        std::ifstream file(path, std::ios::binary);
        const std::string text((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
        std::vector<std::string> out;
        size_t at = 0;
        while (at < text.size())
        {
            size_t end = text.find('\n', at);
            if (end == std::string::npos)
            {
                end = text.size();
            }
            std::string line = text.substr(at, end - at);
            if (!line.empty() && line.back() == '\r')
            {
                line.pop_back();
            }
            out.push_back(std::move(line));
            at = end + 1;
        }
        return out;
    }

    // A "KEY : value" line's key in upper case and its value; false for any other line.
    bool split(const std::string& line, std::wstring& key, std::wstring& value)
    {
        const size_t colon = line.find(':');
        if (colon == std::string::npos)
        {
            return false;
        }
        std::string name = line.substr(0, colon), rest = line.substr(colon + 1);
        name.erase(name.find_last_not_of(" \t") + 1);
        name.erase(0, name.find_first_not_of(" \t"));
        rest.erase(0, rest.find_first_not_of(" \t"));
        rest.erase(rest.find_last_not_of(" \t") + 1);
        if (name.empty())
        {
            return false;
        }
        key = upper(widen(name));
        value = widen(rest);
        return true;
    }
}

SettingsCfg::Values SettingsCfg::read(const std::wstring& path)
{
    Values out;
    for (const std::string& line : lines(path))
    {
        std::wstring key, value;
        if (split(line, key, value))
        {
            out.emplace(key, value);
        }
    }
    return out;
}

bool SettingsCfg::write(const std::wstring& path, const std::vector<std::pair<std::wstring, std::wstring>>& values)
{
    std::vector<std::string> out = lines(path);
    while (!out.empty() && out.back().empty())
    {
        out.pop_back();
    }
    for (const auto& [key, value] : values)
    {
        const std::string line = narrow(key) + " : " + narrow(value);
        const auto found = std::ranges::find_if(out, [&](const std::string& l)
        {
            std::wstring k, v;
            return split(l, k, v) && k == key;
        });
        if (found != out.end())
        {
            *found = line;
        }
        else
        {
            out.push_back(line);
        }
    }
    std::string text;
    for (const std::string& line : out)
    {
        text += line + "\r\n";
    }
    std::ofstream file(path, std::ios::binary | std::ios::trunc);
    file.write(text.data(), static_cast<std::streamsize>(text.size()));
    return file.good();
}

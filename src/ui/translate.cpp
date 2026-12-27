#include "ui/translate.h"

#include <windows.h>

#include <algorithm>
#include <span>
#include <unordered_map>

namespace Ui
{
    std::span<const Translation> spanish();
}

namespace
{
    std::string g_code = "EN";
    std::span<const Ui::Translation> g_table;
    std::unordered_map<std::wstring_view, const wchar_t*> g_texts;
}

std::string_view Ui::languageFor(std::string_view code)
{
    const bool spanish = code.empty() ? PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_SPANISH : code == "ES" || code == "es";
    return spanish ? "ES" : "EN";
}

void Ui::language(std::string_view code)
{
    g_code = languageFor(code);
    g_table = g_code == "ES" ? spanish() : std::span<const Translation>();
    g_texts.clear();
    for (const Translation& t : g_table)
    {
        g_texts.emplace(t.english, t.text);
    }
}

std::string_view Ui::language()
{
    return g_code;
}

const wchar_t* Ui::tr(const wchar_t* english)
{
    const auto found = english ? g_texts.find(english) : g_texts.end();
    return found != g_texts.end() ? found->second : english;
}

std::wstring Ui::tr(const std::wstring& english)
{
    const auto found = g_texts.find(english);
    return found != g_texts.end() ? found->second : english;
}

std::wstring Ui::letters()
{
    std::wstring out;
    for (const Translation& t : g_table)
    {
        for (const wchar_t* c = t.text; *c; ++c)
        {
            if (*c > 0x7E && out.find(*c) == std::wstring::npos && (iswalpha(*c) || *c == 0xBF || *c == 0xA1))
            {
                out += *c;
            }
        }
    }
    return out;
}

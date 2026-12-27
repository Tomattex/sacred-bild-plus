#pragma once
#include "fmt.h"

#include <string>
#include <string_view>

// The settings window's language. Its texts stand in the code in English and are looked up here as they are shown; a text a
// language lacks stays English. tools/check_translations.py compares the tables with the code.
namespace Ui
{
    struct Translation
    {
        const wchar_t* english;
        const wchar_t* text;
    };

    // "ES", else English; "" = the language Windows is in.
    void language(std::string_view code);
    // What language() makes of a code, without taking it.
    std::string_view languageFor(std::string_view code);
    // The code in use: "ES" or "EN".
    std::string_view language();

    const wchar_t* tr(const wchar_t* english);
    std::wstring tr(const std::wstring& english);

    // A format whose text is looked up, for std::format.
    template <class... Args>
    std::wstring trf(const wchar_t* english, Args&&... args)
    {
        return Fmt::vformat(std::wstring_view(tr(english)), std::make_wformat_args(args...));
    }

    // All letters beyond ASCII the language's texts use, for choosing a typeface.
    std::wstring letters();
}

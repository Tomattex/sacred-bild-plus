#include "game/language_fonts.h"

#include "game/language.h"
#include "log.h"
#include "patch.h"

#include <windows.h>

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <string>
#include <vector>

namespace
{
    using CreateFontIndirectAFn = HFONT(WINAPI*)(const LOGFONTA*);
    CreateFontIndirectAFn g_origCreateFont = nullptr;

    // The language's fonts have the families of the game's (another Carolingia), which GDI could not tell apart: they are
    // added from memory under a changed name. By the family's own name.
    std::map<std::string, std::string> g_packFamilies;

    std::string utf8(const std::wstring& s)
    {
        std::string out(static_cast<size_t>(WideCharToMultiByte(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0,
            nullptr, nullptr)), '\0');
        WideCharToMultiByte(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), out.data(), static_cast<int>(out.size()), nullptr,
            nullptr);
        return out;
    }

    uint32_t big(const std::vector<uint8_t>& data, size_t offset, int bytes)
    {
        uint32_t value = 0;
        for (int i = 0; i < bytes; ++i)
        {
            value = value << 8 | (offset + i < data.size() ? data[offset + i] : 0);
        }
        return value;
    }

    // Changes the first two letters of a TrueType font's names to "Sb"; its family's name before, empty if it has none.
    std::string rename(std::vector<uint8_t>& font)
    {
        const uint32_t tables = big(font, 4, 2);
        for (uint32_t t = 0; t < tables; ++t)
        {
            const size_t entry = 12 + t * 16;
            if (entry + 16 > font.size() || std::memcmp(font.data() + entry, "name", 4) != 0)
            {
                continue;
            }
            const size_t table = big(font, entry + 8, 4);
            const uint32_t names = big(font, table + 2, 2);
            const size_t strings = table + big(font, table + 4, 2);
            std::string family;
            for (uint32_t i = 0; i < names; ++i)
            {
                const size_t record = table + 6 + i * 12;
                const uint32_t platform = big(font, record, 2), id = big(font, record + 6, 2), length = big(font, record + 8, 2);
                const size_t text = strings + big(font, record + 10, 2);
                const uint32_t width = platform == 1 ? 1 : 2;       // Macintosh, else UTF-16 with the high byte first
                if ((id != 1 && id != 3 && id != 4 && id != 6 && id != 16) || length < 2 * width || text + length > font.size())
                {
                    continue;
                }
                if (id == 1 && family.empty())
                {
                    for (uint32_t c = width - 1; c < length; c += width)
                    {
                        family += static_cast<char>(font[text + c]);
                    }
                }
                font[text + width - 1] = 'S';
                font[text + 2 * width - 1] = 'b';
            }
            return family;
        }
        return {};
    }

    void addPackFonts()
    {
        std::wstring code(Language::current().begin(), Language::current().end());
        std::error_code error;
        for (const auto& entry : std::filesystem::directory_iterator(L".\\scripts\\" + code + L"\\font", error))
        {
            if (_wcsicmp(entry.path().extension().c_str(), L".ttf") != 0)
            {
                continue;
            }
            std::ifstream file(entry.path(), std::ios::binary);
            std::vector<uint8_t> data{std::istreambuf_iterator<char>(file), {}};
            const std::string family = rename(data);
            DWORD added = 0;
            if (family.size() >= 2 && !g_packFamilies.contains(family) &&
                AddFontMemResourceEx(data.data(), static_cast<DWORD>(data.size()), nullptr, &added) && added)
            {
                g_packFamilies[family] = "Sb" + family.substr(2);
            }
            else
            {
                LOG("Language: {} is no font Windows can use", utf8(entry.path().wstring()));
            }
        }
    }

    HFONT create(LOGFONTA font, const std::string& face, LONG height)
    {
        strncpy_s(font.lfFaceName, face.c_str(), _TRUNCATE);
        font.lfHeight = height;
        return g_origCreateFont(&font);
    }

    struct Fit
    {
        std::wstring missing;
        LONG height = 0;            // of a line
        bool real = false;          // Windows has the typeface and did not take another one for it
    };

    // The letters a font lacks: without a glyph, or with an empty one, as Gold's Carolingia has for some.
    Fit measure(HDC dc, HFONT font, const std::string& face, const std::wstring& letters)
    {
        Fit fit;
        const HGDIOBJ old = SelectObject(dc, font);
        char used[LF_FACESIZE] = {};
        GetTextFaceA(dc, LF_FACESIZE, used);
        fit.real = _stricmp(used, face.c_str()) == 0;
        TEXTMETRICW metrics{};
        GetTextMetricsW(dc, &metrics);
        fit.height = metrics.tmHeight;
        constexpr MAT2 kIdentity = {{0, 1}, {0, 0}, {0, 0}, {0, 1}};
        for (const wchar_t letter : letters)
        {
            WORD index = 0xFFFF;
            GetGlyphIndicesW(dc, &letter, 1, &index, GGI_MARK_NONEXISTING_GLYPHS);
            GLYPHMETRICS glyph{};
            if (index == 0xFFFF || GetGlyphOutlineW(dc, letter, GGO_NATIVE, &glyph, 0, nullptr, &kIdentity) == 0)
            {
                fit.missing += letter;
            }
        }
        SelectObject(dc, old);
        return fit;
    }

    HFONT WINAPI hookCreateFont(const LOGFONTA* asked)
    {
        if (!asked || (_stricmp(asked->lfFaceName, "Carolingia") != 0 && _stricmp(asked->lfFaceName, "AntiquaSSK") != 0))
        {
            return g_origCreateFont(asked);
        }
        static const std::wstring letters = [] {
            // Japanese and Vietnamese have their own ways in the game.
            const std::string_view code = Language::current();
            return code == "JP" || code == "VC" ? std::wstring() : Language::letters();
        }();
        const HFONT own = g_origCreateFont(asked);
        if (letters.empty() || !own)
        {
            return own;
        }
        static const bool added = (addPackFonts(), true);
        static_cast<void>(added);
        const std::string face = asked->lfFaceName;
        const HDC dc = CreateCompatibleDC(nullptr);
        const Fit ownFit = measure(dc, own, face, letters);
        HFONT best = own;
        std::string bestFace = face;
        size_t missing = ownFit.missing.size();
        std::vector<std::string> others;
        if (const auto pack = g_packFamilies.find(face); pack != g_packFamilies.end())
        {
            others.push_back(pack->second);
        }
        if (face == "Carolingia")
        {
            others.push_back("CyrillicChancellor");
        }
        others.insert(others.end(), {"Palatino Linotype", "Georgia", "Times New Roman"});
        for (const std::string& other : others)
        {
            if (missing == 0)
            {
                break;
            }
            HFONT font = create(*asked, other, asked->lfHeight);
            const Fit fit = measure(dc, font, other, letters);
            if (fit.real && fit.height > 0 && fit.height != ownFit.height)
            {
                DeleteObject(font);
                font = create(*asked, other, MulDiv(asked->lfHeight, ownFit.height, fit.height));
            }
            if (fit.real && fit.missing.size() < missing)
            {
                std::swap(best, font);
                bestFace = other;
                missing = fit.missing.size();
            }
            if (font)
            {
                DeleteObject(font);
            }
        }
        DeleteDC(dc);
        static std::map<std::string, bool> logged;
        if (!std::exchange(logged[face], true) && !ownFit.missing.empty())
        {
            LOG("Language: {} has no {}; {} instead{}", face, utf8(ownFit.missing), bestFace,
                missing ? Fmt::format(", which lacks {} letters too", missing) : std::string());
        }
        return best;
    }
}

void LanguageFonts::install()
{
    g_origCreateFont = static_cast<CreateFontIndirectAFn>(
        Patch::iat("GDI32.dll", "CreateFontIndirectA", reinterpret_cast<void*>(&hookCreateFont)));
    if (!g_origCreateFont)
    {
        LOG("Language: the game makes its fonts another way, letters they lack stay blank");
    }
}

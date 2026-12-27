#include "font_letters.h"

std::wstring missingLetters(HDC dc, const std::wstring& letters)
{
    constexpr MAT2 kIdentity = {{0, 1}, {0, 0}, {0, 0}, {0, 1}};
    std::wstring missing;
    for (const wchar_t letter : letters)
    {
        WORD index = 0xFFFF;
        GetGlyphIndicesW(dc, &letter, 1, &index, GGI_MARK_NONEXISTING_GLYPHS);
        GLYPHMETRICS glyph{};
        if (index == 0xFFFF || GetGlyphOutlineW(dc, letter, GGO_NATIVE, &glyph, 0, nullptr, &kIdentity) == 0)
        {
            missing += letter;
        }
    }
    return missing;
}

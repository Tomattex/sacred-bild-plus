#pragma once
#include <windows.h>

#include <string>

// Of `letters`, those the font selected into `dc` lacks: without a glyph, or with an empty one, as the Carolingia of Sacred
// Gold has for some accents.
std::wstring missingLetters(HDC dc, const std::wstring& letters);

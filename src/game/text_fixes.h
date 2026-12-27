#pragma once
#include <cstdint>
#include <vector>

// Slips in the game's English texts (also in the original game), corrected as they are loaded: places and people whose
// names change from one line to another (Normad-Nur on the map, Nomad-Nur in the dialogues), and misspelt words. Texts of
// other languages, and mods' own versions of these lines, stay as they are.
namespace TextFixes
{
    // `texts` is a whole global.res in English; returns how many texts it corrected.
    uint32_t apply(std::vector<uint8_t>& texts);
}

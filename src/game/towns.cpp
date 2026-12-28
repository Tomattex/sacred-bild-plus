#include "game/towns.h"

#include <cstdint>

namespace
{
    constexpr Towns::Town kTowns[] = {
        {"CITY_SCHOENBLICK_1", 3425, 2565, false},      // Bellevue
        {"CITY_SILBERBACH_2", 3186, 2790, false},       // Silver Creek
        {"CITY_VALLUM_3", 2645, 3120, true},            // Porto Vallum
        {"CITY_ZWINGFESTE_3", 2926, 3378, true},        // Urkenburgh
        {"CITY_FLORENTINA_4", 2180, 3212, false},       // Florentina
        {"CITY_DRACO_5", 2088, 3505, true},             // Porto Draco
        {"CITY_MASCARELL_6", 1845, 3532, true},         // Mascarell
        {"CITY_FEENBACH_7", 1830, 3050, false},         // Faeries Crossing
        {"CITY_BIBERINGEN_8", 1362, 2780, false},       // Timberton
        {"CITY_SCHIEFERSAL_9", 1502, 2250, false},      // Slater's Grave
        {"CITY_KRAEHENFELS_10", 1765, 2440, true},      // Crow's Rock Castle
        {"CITY_WOLVENTAL_111", 1715, 2030, false},      // Wolfdale
        {"CITY_HOHENMUT_12_13_14", 2470, 2045, true},   // Braverock Castle
        {"CITY_RECKENDORF_15", 2755, 2575, false},      // Bravesbury
        {"CITY_HECKENHEIM_16", 3095, 2262, false},      // Hedgenton
        {"CITY_HOHENWALL_18", 2792, 1811, false},       // Bravewall
        {"CITY_TORFFINGEN_19", 3415, 1556, false},      // Highmarsh
        {"CITY_FINSTERWINKEL_20", 3870, 1625, false},   // Gloomoor
        {"CITY_DRAKENSCHANZE_21", 3757, 2222, false},   // Drakenden
        {"CITY_MOORBRUCH_22", 4258, 2068, false},       // Moorbrook
        {"CITY_STERNENTAL_23", 4125, 2600, true},       // Mystdale Castle
        {"CITY_OASE_24", 3418, 3300, false},            // Oasis of Ahil-Tar
        {"CITY_NORMADNUR_24", 3270, 4105, false},       // Nomad-Nur
        {"CITY_KHORADNUR_24", 3490, 3625, true},        // Khorad-Nur
        {"CITY_KAHARI_24", 3760, 3045, false},          // Kahari
        {"CITY_TYRFASUL", 1320, 3372, false},           // Tyr-Fasul
        {"CITY_PUR", 1104, 924, true},                  // Purgatori
        {"LOC_PIRAT", 3192, 4525, false},               // Pirate Island
        {"LOC_ZWERGENRUINE", 1778, 1463, false},        // Dwarven Ruins
    };
    constexpr int64_t kNear = 170;
}

std::span<const Towns::Town> Towns::all()
{
    return kTowns;
}

const Towns::Town* Towns::at(int cellX, int cellY)
{
    const Town* nearest = nullptr;
    int64_t best = kNear * kNear;
    for (const Town& town : kTowns)
    {
        const int64_t dx = town.x - cellX, dy = town.y - cellY;
        if (dx * dx + dy * dy < best)
        {
            best = dx * dx + dy * dy;
            nearest = &town;
        }
    }
    return nearest;
}

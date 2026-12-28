#include "game/cave_ways.h"

#include "game/script_state.h"
#include "log.h"
#include "patch.h"
#include "sacred/address.h"
#include "sacred/object.h"
#include "sig.h"

#include <windows.h>

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstring>
#include <string>
#include <unordered_map>
#include <vector>

namespace
{
    constexpr float kUnitsPerCell = 53.66563f;
    constexpr int kSectorCells = 64, kGridColumns = 128;
    // From the mouths of 305 of the 308 caves' entrances the nearest exit is their own; the other three, at the Seraphim's
    // start, are over 220 cells from any.
    constexpr int kFarthest = 200;

    // The world (the object manager's first field): the sectors by number, the grid of their numbers (128 columns, a word
    // each; 0 none).
    struct World
    {
        uint8_t _000[0x240];
        uint8_t** sectors;
        uint8_t _244[0x284 - 0x244];
        uint16_t grid[kGridColumns * kGridColumns];
    };
    static_assert(offsetof(World, sectors) == 0x240 && offsetof(World, grid) == 0x284);
    constexpr size_t kSectorCount = 0x8284;     // World's
    // A sector: +2Eh bit 2 a cave's, +204h its triggers.
    constexpr size_t kSectorFlags = 0x2E, kSectorTriggers = 0x204;
    struct Trigger
    {
        uint16_t x, y;          // its lower corner's cell
        uint8_t _04[8];
        char name[0x40];
    };
    static_assert(sizeof(Trigger) == 0x4C);

    template <class T>
    struct Vector
    {
        T* begin;
        T* end;
        size_t size() const { return begin && end > begin ? static_cast<size_t>(end - begin) : 0; }
    };

    // The scripts' functions (as in script_edits.cpp) and named places (the script manager's +334h).
    struct Function
    {
        char name[0x40];
        int32_t offset;
        int32_t size;
        uint8_t _48[0x54 - 0x48];
    };
    static_assert(sizeof(Function) == 0x54);
    struct Place
    {
        uint32_t _00;
        char name[0x40];
        int32_t x, y;
        uint8_t _4c[100 - 0x4C];
    };
    static_assert(sizeof(Place) == 100);
    constexpr size_t kPlaces = 0x334;
    Sacred::Global<Vector<Function>> g_functions{};

    // The way out of the hero's cave (ENG 004A4E20, thiscall on the script manager (the hero's place, the target's, 16 bytes
    // each by value) -> x in the low word, y in the high one), asked by the markers' resolver (ENG 004A6063) alone.
    struct PlaceValue
    {
        uint32_t sector;
        int32_t x, y;
        uint32_t layer;
    };
    Sacred::Thiscall<uint32_t(void* scripts, PlaceValue hero, PlaceValue target)> g_wayOut{};
    uintptr_t g_wayOutCall = 0;

    const Sig::Entry kSigs[] = {
        {"compassWayOutCall", "8B 56 0C 89 48 08 8B CB 89 50 0C E8 ?? ?? ?? ?? 8B F0 25 FF FF 00 00 33 FF", 0, Sig::Take::Match,
            &g_wayOutCall},
        {"caveWayFunctions", "33 FF 8B 0D ?? ?? ?? ?? 8B 35 ?? ?? ?? ?? 2B CE B8 31 0C C3 30 F7 E9 C1 FA 04 8B C2 C1 E8 1F 03 D0 3B DA "
            "73 11", 10, Sig::Take::Abs32, &g_functions},
    };

    const World* world()
    {
        auto* manager = Sacred::cObjectManager::instance();
        return manager ? *reinterpret_cast<const World* const*>(manager) : nullptr;
    }

    // As the game tells (ENG 006238C0): but for two blocks, which the world map shows.
    bool caveSector(const uint8_t* sector, int column, int row)
    {
        return (sector[kSectorFlags] & 4) && !(column >= 2 && column <= 11 && row >= 26 && row <= 33) &&
            !(column >= 40 && column <= 47 && row >= 1 && row <= 8);
    }

    std::string lower(const char* text, size_t most)
    {
        std::string out(text, strnlen(text, most));
        std::transform(out.begin(), out.end(), out.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        return out;
    }

    // The running script set's code (its functions' offsets are in this file): read by itself, as the game's own handle is
    // busy on another thread.
    std::string runningCode()
    {
        std::string code;
        HANDLE file = CreateFileA("bin\\sgf.bin", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING,
            FILE_ATTRIBUTE_NORMAL, nullptr);
        if (file == INVALID_HANDLE_VALUE)
        {
            return code;
        }
        LARGE_INTEGER size{};
        constexpr LONGLONG kMost = 64 << 20;
        if (GetFileSizeEx(file, &size) && size.QuadPart > 0 && size.QuadPart < kMost)
        {
            code.resize(static_cast<size_t>(size.QuadPart));
            DWORD read = 0;
            if (!ReadFile(file, code.data(), static_cast<DWORD>(code.size()), &read, nullptr) || read != code.size())
            {
                code.clear();
            }
        }
        CloseHandle(file);
        return code;
    }

    struct Cell
    {
        int x, y;
    };

    // Where the functions that begin with `Teleport` (46) of the hero send it, by the trigger's name: a trigger "x" runs
    // "OMO<quest>x". Read anew when the script set changes.
    const std::unordered_map<std::string, Cell>& destinations()
    {
        static std::unordered_map<std::string, Cell> s_cells;
        static const Function* s_begin = nullptr;
        static size_t s_count = 0;
        static int32_t s_last = 0;
        const Vector<Function>& list = *g_functions;
        const size_t count = list.size();
        const int32_t last = count ? list.begin[count - 1].offset : 0;
        if (list.begin == s_begin && count == s_count && last == s_last)
        {
            return s_cells;
        }
        s_begin = list.begin, s_count = count, s_last = last;
        s_cells.clear();
        const std::string code = runningCode();
        const uint8_t* scripts = ScriptState::manager();
        std::unordered_map<std::string, Cell> places;
        const auto& named = *reinterpret_cast<const Vector<Place>*>(scripts + kPlaces);
        for (size_t i = 0; i < named.size(); ++i)
        {
            places.emplace(lower(named.begin[i].name, sizeof(Place::name)), Cell{named.begin[i].x, named.begin[i].y});
        }
        constexpr uint16_t kTeleport = 46;
        constexpr char kCell = 0x04;
        constexpr uint32_t kByName = 0xFFFFFFFE;
        for (size_t i = 0; i < count; ++i)
        {
            const Function& f = list.begin[i];
            if (_strnicmp(f.name, "OMO", 3) != 0 || f.offset < 0 || f.size < 17 ||
                static_cast<size_t>(f.offset) + static_cast<size_t>(f.size) > code.size())
            {
                continue;
            }
            // The record: the operation, its size, then for the hero the cell alone (the name of another comes first).
            const char* record = code.data() + f.offset;
            uint16_t op, size;
            uint32_t first;
            std::memcpy(&op, record, 2), std::memcpy(&size, record + 2, 2), std::memcpy(&first, record + 5, 4);
            if (op != kTeleport || size < 9 || size > f.size || record[4] != kCell)
            {
                continue;
            }
            Cell to{};
            if (first == kByName)
            {
                const auto place = places.find(lower(record + 9, size - 9u));
                if (place == places.end())
                {
                    continue;
                }
                to = place->second;
            }
            else if (size >= 17)
            {
                std::memcpy(&to, record + 5, sizeof(to));
            }
            const char* name = f.name + 3;
            name += *name == '-' ? 1 : 0;
            while (std::isdigit(static_cast<unsigned char>(*name)))
            {
                ++name;
            }
            s_cells.emplace(lower(name, sizeof(f.name) - static_cast<size_t>(name - f.name)), to);
        }
        LOG("Cave ways: {} of the scripts' triggers lead elsewhere", s_cells.size());
        return s_cells;
    }

    // The exits of all caves, from the sectors' triggers: scripts add and remove some, so they are gathered again now and then.
    const std::vector<CaveWays::Way>& exits()
    {
        static std::vector<CaveWays::Way> s_exits;
        static ULONGLONG s_next = 0;
        const ULONGLONG now = GetTickCount64();
        const World* w = world();
        if (now < s_next || !w || !w->sectors || !ScriptState::manager())
        {
            return s_exits;
        }
        s_next = now + 5000;
        s_exits.clear();
        const auto& cells = destinations();
        const uint32_t count = *reinterpret_cast<const uint32_t*>(reinterpret_cast<const uint8_t*>(w) + kSectorCount);
        for (uint32_t i = 1; i < count; ++i)
        {
            const uint8_t* sector = w->sectors[i];
            if (!sector || !(sector[kSectorFlags] & 4))
            {
                continue;
            }
            const auto& triggers = *reinterpret_cast<const Vector<Trigger>*>(sector + kSectorTriggers);
            for (size_t t = 0; t < triggers.size(); ++t)
            {
                const Trigger& trigger = triggers.begin[t];
                const auto to = cells.find(lower(trigger.name, sizeof(trigger.name)));
                if (to != cells.end() && CaveWays::inCave(trigger.x, trigger.y) && !CaveWays::inCave(to->second.x, to->second.y))
                {
                    s_exits.push_back({trigger.x, trigger.y, to->second.x, to->second.y});
                }
            }
        }
        return s_exits;
    }

    uint32_t __fastcall wayOut(void* scripts, void* edx, PlaceValue hero, PlaceValue target)
    {
        CaveWays::Way way{};
        if (CaveWays::nearestExit(static_cast<int>(hero.x / kUnitsPerCell), static_cast<int>(hero.y / kUnitsPerCell), way))
        {
            return static_cast<uint32_t>(way.x) | static_cast<uint32_t>(way.y) << 16;
        }
        return g_wayOut.ptr()(scripts, edx, hero, target);
    }
}

const unsigned char* CaveWays::sectorAt(int cellX, int cellY)
{
    const World* w = world();
    const int column = cellX / kSectorCells, row = cellY / kSectorCells;
    if (!w || !w->sectors || cellX < 0 || cellY < 0 || column >= kGridColumns || row >= kGridColumns)
    {
        return nullptr;
    }
    const uint32_t number = w->grid[row * kGridColumns + column];
    const uint32_t count = *reinterpret_cast<const uint32_t*>(reinterpret_cast<const uint8_t*>(w) + kSectorCount);
    return number && number < count ? w->sectors[number] : nullptr;
}

bool CaveWays::explored(int cellX, int cellY)
{
    // The sector's bitmap (+180h, 32 rows of 4 bytes): a bit for 2 x 2 cells.
    const uint8_t* sector = sectorAt(cellX, cellY);
    const int dx = cellX % kSectorCells, dy = cellY % kSectorCells;
    return sector && (sector[0x180 + (dy >> 1) * 4 + (dx >> 4)] >> (dx >> 1 & 7) & 1) != 0;
}

bool CaveWays::inCave(int cellX, int cellY)
{
    const uint8_t* sector = sectorAt(cellX, cellY);
    return sector && caveSector(sector, cellX / kSectorCells, cellY / kSectorCells);
}

bool CaveWays::nearestExit(int cellX, int cellY, Way& way)
{
    if (!g_functions.address || !inCave(cellX, cellY))
    {
        return false;
    }
    int64_t best = int64_t{kFarthest} * kFarthest;
    bool found = false;
    for (const Way& exit : exits())
    {
        const int64_t dx = exit.x - cellX, dy = exit.y - cellY;
        if (dx * dx + dy * dy < best)
        {
            best = dx * dx + dy * dy;
            way = exit;
            found = true;
        }
    }
    return found;
}

void CaveWays::install()
{
    if (Sig::resolve(kSigs) != 0 || !ScriptState::resolve())
    {
        g_functions.address = 0;
        LOG("Cave ways: the compass's code is not there, in a cave it still points straight at places outside");
        return;
    }
    constexpr size_t kCall = 11;
    int32_t rel;
    std::memcpy(&rel, reinterpret_cast<const void*>(g_wayOutCall + kCall + 1), sizeof(rel));
    g_wayOut.address = g_wayOutCall + kCall + 5 + static_cast<uint32_t>(rel);
    if (Patch::redirectCall(g_wayOutCall + kCall, reinterpret_cast<const void*>(&wayOut)))
    {
        LOG("Cave ways: in a cave the compass points at its nearest exit");
    }
}

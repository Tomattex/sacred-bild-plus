#include "game/region_kills.h"

#include "game/fight_fixes.h"
#include "game/world_map.h"
#include "game/save_check.h"
#include "game/save_list.h"
#include "game/ui_state.h"
#include "log.h"
#include "patch.h"
#include "sacred/address.h"
#include "sig.h"

#include <windows.h>

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>

namespace
{
    // The region table (ENG 00AAAD28), filled from Balance's "regionkill" lines at the start (ENG 00425330): 32 rows of
    // 0x40 bytes, row 0 unused, a row without kills needed not set up. A kill in a world region counts down the row
    // that lists it (ENG 00424250 -> 00423CB0), which below 1000 left and not yet announced announces it (+0x34) and
    // posts the event that gives the boss's quest. cStatsManager::instance (ENG 00425290, cdecl) sets every row back to
    // its total, not announced, as it makes the manager: on the first use after the engine was made (a new game or a
    // load from the main menu); the engine's destructor (ENG 0060D605) frees the manager. Nothing else writes them.
    struct Row
    {
        uint8_t regions[0x10];
        char name[0x20];
        uint32_t total;         // +0x30
        uint8_t announced;      // +0x34
        uint8_t _35[3];
        uint32_t left;          // +0x38
        uint8_t index;          // +0x3C
        uint8_t _3d[3];
    };
    static_assert(sizeof(Row) == 0x40);
    constexpr uint32_t kRows = 32;

    Sacred::Global<Row> g_table{};
    Sacred::Cdecl<void*()> g_stats{};
    Sacred::Global<uint8_t> g_network{};
    // The savegame's writer (ENG 00619BF0, thiscall (engine, "SAVE/GAME%.2d.PAK") -> written, ret 4) and loader (ENG
    // 0061B6F0, thiscall (engine, "./SAVE/GAME%.2d.PAK", a) -> loaded, ret 8; it makes the stats manager). Both run on
    // the engine's thread (ENG 0060E2A0).
    Sacred::Thiscall<uint8_t(void* engine, const char* path)> g_save{};
    decltype(g_save)::Ptr g_origSave = nullptr;
    Sacred::Thiscall<uint8_t(void* engine, const char* path, uint32_t a)> g_load{};
    decltype(g_load)::Ptr g_origLoad = nullptr;

    const Sig::Entry kSigs[] = {
        {"regionTable", "B9 ?? ?? ?? ?? 33 C0 38 1C 01 74 16 40 83 F8 20", 1, Sig::Take::Abs32, &g_table},
        {"cStatsManager_instance", "A1 ?? ?? ?? ?? 53 33 DB 3B C3 75 46 6A 01 E8", 0, Sig::Take::Match, &g_stats},
        {"networkGame", "38 1D ?? ?? ?? ?? 74 0A E8 ?? ?? ?? ?? 38 58 01 74 63 8B 4E 38", 2, Sig::Take::Abs32, &g_network},
        // Both through the render thread's calls to them (as in spell_zones.cpp): another module that hooks them first
        // changes their first bytes. `lea edx, [esp+4]; mov ecx, esi; push edx; call save; mov eax, [esi+54h]` and
        // `lea eax, [esp+4]; push 0; push eax; mov ecx, esi; call load; mov ecx, [esi+54h]`.
        {"savegameWrite", "8D 54 24 04 8B CE 52 E8 ?? ?? ?? ?? 8B 46 54 24 3F", 8, Sig::Take::Rel32, &g_save},
        {"savegameLoad", "8D 44 24 04 6A 00 50 8B CE E8 ?? ?? ?? ?? 8B 4E 54 80 E5 FD", 10, Sig::Take::Rel32, &g_load},
    };

    // What tells a savegame file from another of the same name: the local time it was saved, to the millisecond (the
    // header's +0x5C, 8 int32; header "AMS"), and its size.
    struct Stamp
    {
        uint8_t time[32];
        uint64_t size;
    };
    constexpr size_t kHeader = 0x100, kHeaderTime = 0x5C;
    constexpr const char* kMagic = "SacredBild region kills 1";

    // "...\GAMEnn.PAK" (any case) -> "...\GAMEnn.kills"; empty for other files (SAVE02.PAK, hero files).
    std::string sidecarOf(const char* path)
    {
        const std::string p = path ? path : "";
        const size_t slash = p.find_last_of("\\/");
        const std::string name = p.substr(slash == std::string::npos ? 0 : slash + 1);
        if (name.size() < 9 || _strnicmp(name.c_str(), "GAME", 4) != 0 ||
            _stricmp(name.c_str() + name.size() - 4, ".PAK") != 0)
        {
            return {};
        }
        return p.substr(0, p.size() - 4) + ".kills";
    }

    bool stampOf(const char* path, Stamp& out)
    {
        HANDLE file = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING,
            FILE_ATTRIBUTE_NORMAL, nullptr);
        if (file == INVALID_HANDLE_VALUE)
        {
            return false;
        }
        uint8_t header[kHeader] = {};
        DWORD read = 0;
        LARGE_INTEGER size{};
        const bool ok = ReadFile(file, header, sizeof(header), &read, nullptr) && read == sizeof(header) &&
            std::memcmp(header, "AMS", 3) == 0 && GetFileSizeEx(file, &size);
        CloseHandle(file);
        if (!ok)
        {
            return false;
        }
        std::memcpy(out.time, header + kHeaderTime, sizeof(out.time));
        out.size = static_cast<uint64_t>(size.QuadPart);
        return true;
    }

    std::string hex(const uint8_t* bytes, size_t count)
    {
        std::string out;
        char digits[3];
        for (size_t i = 0; i < count; ++i)
        {
            std::snprintf(digits, sizeof(digits), "%02x", bytes[i]);
            out += digits;
        }
        return out;
    }

    std::string stampText(const Stamp& stamp)
    {
        return hex(stamp.time, sizeof(stamp.time)) + " " + std::to_string(stamp.size);
    }

    bool writeText(const std::string& path, const std::string& text)
    {
        HANDLE file = CreateFileA(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (file == INVALID_HANDLE_VALUE)
        {
            return false;
        }
        DWORD written = 0;
        const bool ok = WriteFile(file, text.data(), static_cast<DWORD>(text.size()), &written, nullptr) &&
            written == text.size();
        CloseHandle(file);
        return ok;
    }

    bool readText(const std::string& path, std::string& text)
    {
        HANDLE file = CreateFileA(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
            FILE_ATTRIBUTE_NORMAL, nullptr);
        if (file == INVALID_HANDLE_VALUE)
        {
            return false;
        }
        char buffer[4096];
        DWORD read = 0;
        const bool ok = ReadFile(file, buffer, sizeof(buffer), &read, nullptr) != 0;
        CloseHandle(file);
        text.assign(buffer, ok ? read : 0);
        return ok;
    }

    // The file: the magic line, "save <time hex> <size>", then a line "<row> <total> <left> <announced>" per row set up, and
    // "pin <x> <y>" if there is one.
    void store(const char* path)
    {
        const std::string sidecar = sidecarOf(path);
        Stamp stamp{};
        if (sidecar.empty() || !stampOf(path, stamp))
        {
            return;
        }
        std::string text = std::string(kMagic) + "\nsave " + stampText(stamp) + "\n";
        const Row* rows = g_table.get();
        uint32_t count = 0;
        for (uint32_t i = 1; i < kRows; ++i)
        {
            if (rows[i].total)
            {
                text += std::to_string(i) + " " + std::to_string(rows[i].total) + " " + std::to_string(rows[i].left) +
                    " " + (rows[i].announced ? "1" : "0") + "\n";
                ++count;
            }
        }
        // The player's pin on the world map, which the savegame has no place for. Older versions stop reading here.
        int32_t pinX, pinY;
        if (WorldMap::pin(pinX, pinY))
        {
            text += "pin " + std::to_string(pinX) + " " + std::to_string(pinY) + "\n";
        }
        if (!writeText(sidecar, text))
        {
            LOG("Region kills: {} could not be written", sidecar);
            return;
        }
        LOG("Region kills: {} regions' counts written to {}", count, sidecar);
    }

    void restore(const char* path)
    {
        const std::string sidecar = sidecarOf(path);
        std::string text;
        if (sidecar.empty() || !readText(sidecar, text))
        {
            return;     // no counts kept: as the game left them
        }
        Stamp stamp{};
        char time[80] = {};
        unsigned long long size = 0;
        int used = 0;
        if (!stampOf(path, stamp) || text.compare(0, std::strlen(kMagic), kMagic) != 0 ||
            std::sscanf(text.c_str() + std::strlen(kMagic), "\nsave %79s %llu\n%n", time, &size, &used) != 2)
        {
            LOG("Region kills: {} is not readable, the counts stay as they were", sidecar);
            return;
        }
        if (stampText(stamp) != std::string(time) + " " + std::to_string(size))
        {
            LOG("Region kills: {} belongs to another save of that name, the counts stay as they were", sidecar);
            return;
        }
        // The manager made now if it is not: made later, it would set every count back.
        g_stats();
        Row* rows = g_table.get();
        const char* p = text.c_str() + std::strlen(kMagic) + used;
        uint32_t index = 0, total = 0, left = 0, announced = 0, count = 0;
        int n = 0;
        while (std::sscanf(p, "%u %u %u %u\n%n", &index, &total, &left, &announced, &n) == 4)
        {
            p += n;
            if (index > 0 && index < kRows && rows[index].total == total && total)
            {
                rows[index].left = std::min(left, total);
                rows[index].announced = announced ? 1 : 0;
                ++count;
            }
        }
        int32_t pinX = 0, pinY = 0;
        if (std::sscanf(p, "pin %d %d", &pinX, &pinY) == 2)
        {
            WorldMap::setPin(pinX, pinY);
        }
        LOG("Region kills: {} regions' counts read from {}", count, sidecar);
    }

    uint8_t __fastcall save(void* engine, void* edx, const char* path)
    {
        const uint8_t written = g_origSave(engine, edx, path);
        if ((written & 0xFF) && !*g_network && !SaveCheck::failed())
        {
            store(path);
            SaveList::saved(path);
        }
        return written;
    }

    uint8_t __fastcall load(void* engine, void* edx, const char* path, uint32_t a)
    {
        // In a game it goes on without the save. The menu's window asks before (save_list.cpp).
        if (UiState::mode() == UiState::Mode::Game && !*g_network && path && SaveCheck::damaged(path))
        {
            SaveCheck::tellDamaged();
            return 0;
        }
        const uint8_t loaded = g_origLoad(engine, edx, path, a);
        if ((loaded & 0xFF) && !*g_network)
        {
            FightFixes::forget();
            WorldMap::setPin(0, 0);     // the game would keep the one of the game played before
            restore(path);
        }
        return loaded;
    }
}

void RegionKills::install()
{
    if (Sig::resolve(kSigs) != 0)
    {
        LOG("Region kills: the savegame's or the regions' code is not there, the region counts still start over");
        return;
    }
    Patch::begin();
    Patch::hook(g_origSave, g_save, &save, "savegame write");
    Patch::hook(g_origLoad, g_load, &load, "savegame load");
    if (Patch::commit())
    {
        LOG("Region kills: the regions' kill counts are kept with each savegame (Save\\GAMEnn.kills)");
    }
}

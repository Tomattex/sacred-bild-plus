#include "game/spell_zones.h"

#include "log.h"
#include "patch.h"
#include "sacred/address.h"
#include "sig.h"

#include <windows.h>

#include <cstdint>
#include <string>
#include <vector>

namespace
{
    // The zones (a std::vector at ENG 00AD2530 of 24-byte records: the cell's x and y, the reach of 5 cells, the
    // spell's level, the kind (2 banishing circle, 3 ring of frost, 4 the fog) and the seconds left as a float). Their
    // makers (ENG 005230D7, 00525883, 005B2C47) add one at the end, through the vector's growth (ENG 00529780,
    // STLport's insert overflow: thiscall (where, value, tag, count, at end), ret 0x14) when it is full. The local
    // hero's record (ENG 0054B3D0) empties the list at its load (0054BB87..0054BBE4) and nothing writes it to the
    // savegame. The engine writes a savegame by ENG 00619BF0 (thiscall (path), ret 4) and loads one by ENG 0061B6F0
    // (thiscall (path, flag), ret 8); both run on the render thread, as the zones' countdown and makers.
    struct Zone
    {
        int32_t x, y, reach, level, kind;
        float seconds;
    };
    static_assert(sizeof(Zone) == 24);
    struct ZoneList
    {
        Zone* begin;
        Zone* end;
        Zone* capacity;
    };

    // Save\GAMEnn.PAK.zones: the savegame's size and time of its last write (a file that is not the savegame's is
    // left alone), then the zones.
    constexpr uint32_t kMagic = 0x315A4253;     // "SBZ1"
    struct Header
    {
        uint32_t magic;
        uint32_t count;
        uint64_t size;
        FILETIME written;
    };

    Sacred::Global<ZoneList> g_zones{};
    Sacred::Thiscall<void(ZoneList* list, Zone* where, const Zone* zone, const void* tag, uint32_t count,
        uint32_t atEnd)> g_grow{};
    Sacred::Thiscall<uint32_t(void* engine, const char* path)> g_save{};
    decltype(g_save)::Ptr g_origSave = nullptr;
    Sacred::Thiscall<uint32_t(void* engine, const char* path, uint32_t flag)> g_load{};
    decltype(g_load)::Ptr g_origLoad = nullptr;

    // The countdown in the local hero's update: `mov ecx, [end]; mov edi, [begin]; sub ecx, edi; ...` (a division by
    // 24), `jz` past it.
    constexpr const char* kCountdown =
        "8B 0D ?? ?? ?? ?? 8B 3D ?? ?? ?? ?? 2B CF B8 AB AA AA 2A F7 E9 C1 FA 02 8B CA C1 E9 1F 03 D1 0F 84";
    const Sig::Entry kSigs[] = {
        {"spellZones", kCountdown, 8, Sig::Take::Abs32, &g_zones},
        // The banishing circle's maker: its kind 2, then the copy to the end or `push 1; ...; push 1; ...; mov ecx,
        // zones; call grow`.
        {"spellZonesGrow",
            "C7 84 24 FC 00 00 00 02 00 00 00 74 1E 85 C0 74 10 B9 06 00 00 00 8D B4 24 EC 00 00 00 8B F8 F3 A5 83 C0 18 "
            "A3 ?? ?? ?? ?? EB 21 6A 01 8D 54 24 47 6A 01 8D 8C 24 F4 00 00 00 52 51 50 B9 ?? ?? ?? ?? E8",
            0x43, Sig::Take::Rel32, &g_grow},
        // The render thread's save: `lea edx, [esp+4]; mov ecx, esi; push edx; call save; mov eax, [esi+54h]; and al, 3Fh`.
        {"cEngine_save", "8D 54 24 04 8B CE 52 E8 ?? ?? ?? ?? 8B 46 54 24 3F", 8, Sig::Take::Rel32, &g_save},
        // Its load: `lea eax, [esp+4]; push 0; push eax; mov ecx, esi; call load; mov ecx, [esi+54h]; and ch, 0FDh`.
        {"cEngine_load", "8D 44 24 04 6A 00 50 8B CE E8 ?? ?? ?? ?? 8B 4E 54 80 E5 FD", 10, Sig::Take::Rel32, &g_load},
    };

    std::string zonesFile(const char* savegame)
    {
        return std::string(savegame) + ".zones";
    }

    bool savegameFile(const char* savegame, uint64_t& size, FILETIME& written)
    {
        WIN32_FILE_ATTRIBUTE_DATA data{};
        if (!GetFileAttributesExA(savegame, GetFileExInfoStandard, &data))
        {
            return false;
        }
        size = (static_cast<uint64_t>(data.nFileSizeHigh) << 32) | data.nFileSizeLow;
        written = data.ftLastWriteTime;
        return true;
    }

    void writeZones(const char* savegame)
    {
        const std::string file = zonesFile(savegame);
        const ZoneList& list = *g_zones;
        const uint32_t count = list.begin ? static_cast<uint32_t>(list.end - list.begin) : 0;
        Header header{kMagic, count, 0, {}};
        if (!count || !savegameFile(savegame, header.size, header.written))
        {
            DeleteFileA(file.c_str());
            return;
        }
        const HANDLE h = CreateFileA(file.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (h == INVALID_HANDLE_VALUE)
        {
            LOG("Spell zones: {} could not be written ({})", file, GetLastError());
            return;
        }
        DWORD written = 0;
        const bool ok = WriteFile(h, &header, sizeof(header), &written, nullptr) && written == sizeof(header) &&
            WriteFile(h, list.begin, count * sizeof(Zone), &written, nullptr) && written == count * sizeof(Zone);
        CloseHandle(h);
        if (!ok)
        {
            DeleteFileA(file.c_str());
        }
    }

    std::vector<Zone> readZones(const char* savegame)
    {
        std::vector<Zone> zones;
        const std::string file = zonesFile(savegame);
        const HANDLE h = CreateFileA(file.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
        if (h == INVALID_HANDLE_VALUE)
        {
            return zones;
        }
        Header header{};
        DWORD read = 0;
        uint64_t size = 0;
        FILETIME written{};
        if (ReadFile(h, &header, sizeof(header), &read, nullptr) && read == sizeof(header) && header.magic == kMagic &&
            header.count <= 4096 && savegameFile(savegame, size, written) && size == header.size &&
            CompareFileTime(&written, &header.written) == 0)
        {
            zones.resize(header.count);
            if (!ReadFile(h, zones.data(), header.count * sizeof(Zone), &read, nullptr) ||
                read != header.count * sizeof(Zone))
            {
                zones.clear();
            }
        }
        CloseHandle(h);
        return zones;
    }

    // As the makers add one.
    void addZone(const Zone& zone)
    {
        ZoneList& list = *g_zones;
        if (list.end != list.capacity)
        {
            *list.end++ = zone;
            return;
        }
        uint8_t tag = 0;
        g_grow(&list, list.end, &zone, &tag, 1, 1);
    }

    uint32_t __fastcall save(void* engine, void* edx, const char* path)
    {
        const uint32_t result = g_origSave(engine, edx, path);
        if (path)
        {
            writeZones(path);
        }
        return result;
    }

    uint32_t __fastcall load(void* engine, void* edx, const char* path, uint32_t flag)
    {
        const std::vector<Zone> zones = path ? readZones(path) : std::vector<Zone>{};
        const uint32_t result = g_origLoad(engine, edx, path, flag);
        if (!zones.empty())
        {
            ZoneList& list = *g_zones;
            list.end = list.begin;
            for (const Zone& zone : zones)
            {
                addZone(zone);
            }
            LOG("Spell zones: {} zones of the savegame back", zones.size());
        }
        return result;
    }
}

void SpellZones::install()
{
    if (Sig::resolve(kSigs) != 0)
    {
        LOG("Spell zones: the zones' code is not there, a load still ends the spells' zones on the ground");
        return;
    }
    Patch::begin();
    Patch::hook(g_origSave, g_save, &save, "cEngine save");
    Patch::hook(g_origLoad, g_load, &load, "cEngine load");
    if (Patch::commit())
    {
        LOG("Spell zones: the spells' zones on the ground are kept with the savegame");
    }
}

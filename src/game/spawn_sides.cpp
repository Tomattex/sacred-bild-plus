#include "game/spawn_sides.h"

#include "log.h"
#include "patch.h"
#include "sig.h"

#include <cstdint>
#include <cstring>

namespace
{
    // FillSector (ENG 0047C610) reads a group's lines into an array on its stack, 12 bytes each: the creature type, its
    // weight, hostile or not; how many at [esp+54h], the first at [esp+2C8h]. The group's own side is at [esp+4Ch] (1, 0
    // or -1 for none) and its flags at [esp+88h]. It then goes through the scripts' ReplaceSpawn entries (3Ch bytes, edi +
    // ecx), changes each line whose type an entry names (edx: the line) and takes the entry's side (+38h) and flags (+34h)
    // for the group (`mov eax, [edi+ecx+38h]; mov ebp, [esp+6Ch]; mov [esp+4Ch], eax; ...`, ENG 0047D096 .. 0047D0AD). After
    // that a side of 0 or 1 goes to all lines (ENG 0047D137).
    struct Line
    {
        uint32_t type;
        uint32_t weight;
        int32_t hostile;
    };
    struct Entry
    {
        uint16_t sectorX, sectorY;
        uint16_t area;
        uint16_t _06;
        uint32_t from[4];
        uint32_t to[4];
        uint8_t _28[0x34 - 0x28];
        uint32_t flags;
        int32_t side;       // 0 for the good side, and also when the script names none
    };
    static_assert(sizeof(Entry) == 0x3C);

    // The scripts' two entries that name no side (quests 50 and 61); every other names one. Their new creatures are as
    // hostile as the ones they stand for.
    struct Sideless
    {
        uint16_t area;
        uint32_t from, to;
    };
    constexpr Sideless kSideless[] = {{8, 35, 48}, {9, 257, 32}};
    constexpr uintptr_t kSide = 0x4C, kLines = 0x54, kFlags = 0x88, kFirstLine = 0x2C8;
    constexpr uint32_t kTakeSize = 0x17;

    uintptr_t g_take = 0;
    uintptr_t g_next = 0;

    const Sig::Entry kSigs[] = {
        {"fillTakesEntrysSide", "8B 44 0F 38 8B 6C 24 6C 89 44 24 4C 8B 44 0F 34 89 84 24 88 00 00 00 8B 44 24 74 83 C2 0C 48", 0,
            Sig::Take::Match, &g_take},
    };

    void __cdecl take(uint8_t* stack, const Entry* entry, Line* line)
    {
        int32_t& side = *reinterpret_cast<int32_t*>(stack + kSide);
        if (entry->side == 0 && entry->flags == 0)
        {
            for (const Sideless& s : kSideless)
            {
                if (entry->area == s.area && entry->from[0] == s.from && entry->to[0] == s.to)
                {
                    return;
                }
            }
        }
        *reinterpret_cast<uint32_t*>(stack + kFlags) = entry->flags;
        if (entry->side != 0)
        {
            side = entry->side;
            return;
        }
        // What the group had until now goes to its lines first: its own side, or an earlier entry's.
        if (side >= 0)
        {
            Line* lines = reinterpret_cast<Line*>(stack + kFirstLine);
            const int32_t count = *reinterpret_cast<const int32_t*>(stack + kLines);
            for (int32_t i = 0; i < count; ++i)
            {
                lines[i].hostile = side;
            }
            side = -1;
        }
        line->hostile = 0;
    }

    __declspec(naked) void takeStub()
    {
        __asm
        {
            mov ebp, [esp + 0x6C]
            mov eax, esp
            push ecx
            push edx
            lea ecx, [edi + ecx]
            push edx
            push ecx
            push eax
            call take
            add esp, 12
            pop edx
            pop ecx
            jmp dword ptr [g_next]
        }
    }
}

void SpawnSides::install()
{
    if (Sig::resolve(kSigs) != 0)
    {
        LOG("Spawn sides: the sectors' fill is not the expected one, enemies beside exchanged soldiers can still turn friendly");
        return;
    }
    g_next = g_take + kTakeSize;
    uint8_t jump[kTakeSize] = {0xE9};
    const int32_t rel = static_cast<int32_t>(reinterpret_cast<uintptr_t>(&takeStub) - (g_take + 5));
    std::memcpy(jump + 1, &rel, sizeof(rel));
    std::memset(jump + 5, 0x90, sizeof(jump) - 5);
    if (Patch::write(g_take, jump, sizeof(jump)))
    {
        LOG("Spawn sides: only the creatures the scripts exchange turn peaceful, not the whole group");
    }
}

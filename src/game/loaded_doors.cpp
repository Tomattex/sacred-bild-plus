#include "game/loaded_doors.h"

#include "log.h"
#include "patch.h"
#include "sacred/address.h"
#include "sig.h"

#include <windows.h>

#include <cmath>
#include <cstdint>
#include <cstring>

namespace
{
    // cObject3D's record (virtual +0x1C, ENG 0044FC50; thiscall (stream, save, version), ret 0xC). A load puts the
    // exact position (view coordinates, three floats) into +0x98 and sets bit 2 of +0xB0; the object's first placing
    // (ENG 0044D520) takes it if it is near the object's own position (+0x1C, +0x20, the middle of its tile), else a
    // door or a chest goes to its own position. A save asks Granny for the model's (+0x40) and writes the answer, 12
    // bytes on the stack (ENG 0044FE73: `mov edx, [esi]; lea eax, [esp+54h]; push 0Ch; push eax`), which without a
    // model is never written. The record for network games (ENG 00450140) writes +0x98 then.
    struct Vec3
    {
        float x, y, z;
    };
    constexpr uintptr_t kType = 0x10, kFlags = 0x14, kX = 0x1C, kY = 0x20, kModel = 0x40, kState = 0xB0;
    constexpr uint32_t kNotInWorld = 0x2;       // of the flags: carried
    constexpr uint32_t kPlace = 0x200;          // of the flags: to be placed when drawn next
    constexpr uint32_t kUnplaced = 0x800000;    // of the flags: never placed yet, goes to the script's position
    constexpr uint32_t kHasExact = 0x4;         // of the state: +0x98 waits for the first placing
    // The position the script made the object at (world coordinates), kept by the record: an unplaced object's first
    // drawing converts it and goes there (ENG 0044B309). A throw overwrites it; doors and chests aren't thrown.
    constexpr uintptr_t kScripted = 0xCC;
    constexpr float kNear = 200.0f;             // the placing's own limit for a door or a chest

    // The type records: 0x80 bytes each, the kind at +0x2E (the tests ENG 00428130 and 00428440).
    constexpr uint32_t kTypes = 0x7E60, kTypeSize = 0x80, kKind = 0x2E;
    constexpr uint8_t kChest = 4, kDoor = 10;

    Sacred::Thiscall<uint32_t(void* object, void* stream, uint32_t save, uint32_t version)> g_record{};
    decltype(g_record)::Ptr g_origRecord = nullptr;
    Sacred::Global<const uint8_t* const> g_types{};
    uintptr_t g_writeExact = 0;

    const Sig::Entry kSigs[] = {
        // `push ebp; mov ebp, esp; and esp, -8; sub esp, 104h; ...; mov esi, [ebp+8]; ...; call [eax+14h]`
        {"cObject3D_record", "55 8B EC 83 E4 F8 81 EC 04 01 00 00 53 56 8B 75 08 57 8B F9 8B 06 8B CE FF 50 14", 0,
            Sig::Take::Match, &g_record},
        {"cObject3D_writeExact", "8B 16 8D 44 24 54 6A 0C 50 8B CE FF 52 08 8B 16 8D 44 24 60 6A 24 50 8B CE FF 52 08", 0,
            Sig::Take::Match, &g_writeExact},
        // The placing's door and chest tests (ENG 0044D619).
        {"typeRecords", "8B 56 10 8B 0D ?? ?? ?? ?? 52 E8 ?? ?? ?? ?? 84 C0 75 ?? 8B 46 10 8B 0D ?? ?? ?? ?? 50 E8 ?? ?? "
            "?? ?? 84 C0 75 ?? D9 44 24 08 D8 1D", 5, Sig::Take::Abs32, &g_types},
    };

    template <class T>
    T& field(void* object, uintptr_t offset)
    {
        return *reinterpret_cast<T*>(static_cast<uint8_t*>(object) + offset);
    }

    // Far from anything on the map: the placing takes the object's own position.
    const Vec3 g_nowhere{};
    const void* g_nowherePtr = &g_nowhere;

    // In place of `mov edx, [esi]; lea eax, [esp+54h]` (edi the object, esi the stream).
    __declspec(naked) void exactPosition()
    {
        __asm
        {
            mov edx, [esi]
            lea eax, [esp + 58h]
            cmp dword ptr [edi + 40h], 0        // kModel
            jne done
            mov eax, g_nowherePtr
            test byte ptr [edi + 14h], 2        // kNotInWorld: it will lie wherever it is dropped
            jne done
            test byte ptr [edi + 0B0h], 4       // kHasExact
            je done
            lea eax, [edi + 98h]
        done:
            ret
        }
    }

    bool doorOrChest(void* object)
    {
        const uint32_t type = field<uint32_t>(object, kType);
        if (type >= kTypes || !*g_types)
        {
            return false;
        }
        const uint8_t kind = (*g_types)[type * kTypeSize + kKind];
        return kind == kDoor || kind == kChest;
    }

    // Back to unplaced, as the record's load leaves an object that was saved so. The conversion to view coordinates is
    // left to the game: it isn't set up yet when the first savegame is loaded.
    void takeScripted(void* object)
    {
        uint32_t& flags = field<uint32_t>(object, kFlags);
        if ((flags & (kNotInWorld | kUnplaced)) || !doorOrChest(object))
        {
            return;
        }
        const Vec3 scripted = field<Vec3>(object, kScripted);
        const float dx = std::fabs(scripted.x - static_cast<float>(field<int32_t>(object, kX)));
        const float dy = std::fabs(scripted.y - static_cast<float>(field<int32_t>(object, kY)));
        if (!(dx < kNear && dy < kNear))
        {
            return;     // none kept
        }
        field<uint32_t>(object, kState) &= ~kHasExact;
        flags |= kUnplaced;
        if (!field<void*>(object, kModel))
        {
            flags &= ~kPlace;   // its model's loading sets it
        }
    }

    uint32_t __fastcall record(void* object, void* edx, void* stream, uint32_t save, uint32_t version)
    {
        const uint32_t result = g_origRecord(object, edx, stream, save, version);
        if (!(save & 0xFF))
        {
            takeScripted(object);
        }
        return result;
    }
}

void LoadedDoors::install()
{
    if (Sig::resolve(kSigs) != 0 || !Patch::verify(g_writeExact, {0x8B, 0x16, 0x8D, 0x44, 0x24, 0x54}))
    {
        LOG("Loaded doors: the models' record is not there, doors may stand beside their doorways after a load");
        return;
    }
    uint8_t call[6] = {0xE8, 0, 0, 0, 0, 0x90};
    const int32_t rel = static_cast<int32_t>(reinterpret_cast<uintptr_t>(&exactPosition) - (g_writeExact + 5));
    std::memcpy(call + 1, &rel, sizeof(rel));
    const bool saved = Patch::write(g_writeExact, call, sizeof(call));
    Patch::begin();
    Patch::hook(g_origRecord, g_record, &record, "cObject3D record");
    const bool loaded = Patch::commit();
    LOG("Loaded doors: a save keeps the exact position of what isn't near the hero {}, doors and chests stand where their "
        "script put them after a load {}", saved ? "on" : "off", loaded ? "on" : "off");
}

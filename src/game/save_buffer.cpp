#include "game/save_buffer.h"

#include "log.h"
#include "patch.h"
#include "sacred/address.h"
#include "sig.h"

#include <windows.h>

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstring>

namespace
{
    // cFile_ram (vtable ENG 00890C1C): a file in memory, used for savegames, hero files and network messages.
    struct RamFile
    {
        void* vtable;
        uint32_t size;      // where the data ends
        uint32_t capacity;
        uint32_t position;
        uint8_t* buffer;    // from the game's operator new
        uint8_t flags;      // 1: grows when written past its end, 2: by steps of 1 MB (else 4 KB)
    };

    // The addresses set aside for the savegame: four times the 8 MB it starts with (the saves of a long game are 3 to
    // 5 MB on disk). Only reserved; a save commits the pages it uses and gives them back when it ends.
    constexpr uint32_t kPoolSize = 32u << 20;
    uint8_t* g_pool = nullptr;
    std::atomic<bool> g_poolInUse{false};
    bool g_heapLogged = false;

    // cFile_ram::reserve (ENG 0065B1F0): (size, only if larger), ret 8. The write functions call it when a write goes
    // past the capacity, and then copy into the buffer whatever it did.
    Sacred::Thiscall<bool(RamFile* file, uint32_t size, uint32_t onlyGrow)> g_reserve{};
    decltype(g_reserve)::Ptr g_origReserve = nullptr;
    // cFile_ram::create (ENG 0065AFF0): (size, flags), ret 8; frees the buffer it had and takes a new one.
    Sacred::Thiscall<bool(RamFile* file, uint32_t size, uint32_t flags)> g_create{};
    // The game's operator new (ENG 00849842) and free (ENG 00849410).
    Sacred::Cdecl<void*(size_t size)> g_new{};
    Sacred::Cdecl<void(void* block)> g_free{};
    // cEngine::save's `push 3; push 800000h; lea ecx, [esp+20h]; call create`.
    uintptr_t g_saveCreateCall = 0;
    // The class's frees of its buffer (`push eax; call free` after `mov eax, [esi+10h]`): the destructor (ENG
    // 0065AE60), assign (0065AF80), create (0065AFF0), clear (0065B040) and the load from a file (0065AEA1).
    uintptr_t g_freeCalls[5] = {};

    constexpr const char* kCreate =
        "53 56 8B F1 33 DB 57 8B 46 10 3B C3 74 15 50 E8 ?? ?? ?? ?? 83 C4 04 89 5E 10 89 5E 08 89 5E 04 89 5E 0C 8B 7C 24 10 57 E8";
    constexpr const char* kSaveCreate = "6A 03 68 00 00 80 00 8D 4C 24 20 E8";
    const Sig::Entry kSigs[] = {
        {"cFile_ram_reserve", "53 8B 5C 24 08 55 8B E9 85 DB 74 6B 8A 44 24 10 84 C0 74 0C 3B 5D 08 73 07 5D B0 01", 0,
            Sig::Take::Match, &g_reserve},
        {"saveCreateCall", kSaveCreate, 11, Sig::Take::Match, &g_saveCreateCall},
        {"cFile_ram_create", kSaveCreate, 12, Sig::Take::Rel32, &g_create},
        {"operatorNew", kCreate, 0x29, Sig::Take::Rel32, &g_new},
        {"free", kCreate, 0x10, Sig::Take::Rel32, &g_free},
        {"cFile_ram_destructorFree", "56 8B F1 57 33 FF 8B 46 10 C7 06 ?? ?? ?? ?? 3B C7 74 15 50 E8", 20, Sig::Take::Match,
            &g_freeCalls[0]},
        {"cFile_ram_assignFree",
            "53 56 8B F1 33 DB 57 8B 46 10 3B C3 74 15 50 E8 ?? ?? ?? ?? 83 C4 04 89 5E 10 89 5E 08 89 5E 04 89 5E 0C 8B 7C 24 14 57 E8",
            15, Sig::Take::Match, &g_freeCalls[1]},
        {"cFile_ram_createFree", kCreate, 15, Sig::Take::Match, &g_freeCalls[2]},
        {"cFile_ram_clearFree",
            "56 8B F1 57 33 FF 8B 46 10 3B C7 74 15 50 E8 ?? ?? ?? ?? 83 C4 04 89 7E 10 89 7E 08 89 7E 04 89 7E 0C 5F B0 01 5E C3",
            14, Sig::Take::Match, &g_freeCalls[3]},
        {"cFile_ram_loadFree",
            "56 8B F1 57 33 FF 8B 46 10 3B C7 74 15 50 E8 ?? ?? ?? ?? 83 C4 04 89 7E 10 89 7E 08 89 7E 04 89 7E 0C 8B 44 24 10 68",
            14, Sig::Take::Match, &g_freeCalls[4]},
    };

    bool inPool(const void* block)
    {
        return g_pool && block >= g_pool && block < g_pool + kPoolSize;
    }

    bool commit(uint32_t size)
    {
        return VirtualAlloc(g_pool, size, MEM_COMMIT, PAGE_READWRITE) != nullptr;
    }

    void __cdecl freeBuffer(void* block)
    {
        if (inPool(block))
        {
            VirtualFree(g_pool, kPoolSize, MEM_DECOMMIT);
            g_poolInUse = false;
            return;
        }
        g_free(block);
    }

    // The savegame's file: its buffer is the set-aside addresses, unless another save holds them.
    bool __fastcall createSave(RamFile* file, void* edx, uint32_t size, uint32_t flags)
    {
        bool expected = false;
        if (file->buffer || size == 0 || size > kPoolSize || !g_poolInUse.compare_exchange_strong(expected, true))
        {
            return g_create.ptr()(file, edx, size, flags);
        }
        if (!commit(size))
        {
            g_poolInUse = false;
            return g_create.ptr()(file, edx, size, flags);
        }
        file->buffer = g_pool;
        file->size = size;
        file->capacity = size;
        file->flags = static_cast<uint8_t>(flags);
        return true;
    }

    bool __fastcall reserve(RamFile* file, void* edx, uint32_t size, uint32_t onlyGrow)
    {
        if (!inPool(file->buffer))
        {
            return g_origReserve(file, edx, size, onlyGrow);
        }
        if (size == 0)
        {
            return false;
        }
        if ((onlyGrow & 0xFF) && size < file->capacity)
        {
            return true;
        }
        if (size <= kPoolSize && commit(size))
        {
            file->capacity = size;
            file->size = std::min(file->size, size);
            return true;
        }
        // Larger than the set-aside addresses: to the game's heap, as the game did.
        auto* block = static_cast<uint8_t*>(g_new(size));
        if (!block)
        {
            LOG("Save buffer: no memory for a savegame of {} MB", size >> 20);
            return false;
        }
        std::memcpy(block, file->buffer, std::min(file->size, size));
        freeBuffer(file->buffer);
        file->buffer = block;
        file->capacity = size;
        file->size = std::min(file->size, size);
        if (!g_heapLogged)
        {
            g_heapLogged = true;
            LOG("Save buffer: a savegame of more than {} MB, on the game's heap", kPoolSize >> 20);
        }
        return true;
    }
}

void SaveBuffer::install()
{
    if (Sig::resolve(kSigs) != 0)
    {
        LOG("Save buffer: the savegame's file is not there, saves still take new memory as they grow");
        return;
    }
    g_pool = static_cast<uint8_t*>(VirtualAlloc(nullptr, kPoolSize, MEM_RESERVE, PAGE_READWRITE));
    if (!g_pool)
    {
        LOG("Save buffer: {} MB of addresses could not be set aside", kPoolSize >> 20);
        return;
    }
    Patch::begin();
    Patch::hook(g_origReserve, g_reserve, &reserve, "cFile_ram::reserve");
    if (!Patch::commit())
    {
        VirtualFree(g_pool, 0, MEM_RELEASE);
        g_pool = nullptr;
        return;
    }
    // The frees first: a buffer from the set-aside addresses must never reach the game's free.
    bool ok = true;
    for (uintptr_t call : g_freeCalls)
    {
        ok = Patch::redirectCall(call, reinterpret_cast<const void*>(&freeBuffer)) && ok;
    }
    if (!ok || !Patch::redirectCall(g_saveCreateCall, reinterpret_cast<const void*>(&createSave)))
    {
        LOG("Save buffer: a call could not be patched, saves still take new memory as they grow");
        return;
    }
    LOG("Save buffer: {} MB of addresses set aside for savegames", kPoolSize >> 20);
}

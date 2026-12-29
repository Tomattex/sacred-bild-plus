#include "game/save_check.h"

#include "game/notices.h"
#include "game/own_text.h"
#include "log.h"
#include "patch.h"
#include "sacred/address.h"
#include "sig.h"

#include <windows.h>

#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <vector>

namespace
{
    // The end of the game's save (ENG 0061B3D3): opens the file (0065B270, thiscall (path, writes, new) -> opened), writes it whole
    // (0065B380, thiscall (data, size) -> 1) and closes it (0065B330, thiscall). It looks at the first only, and then says nothing.
    constexpr const char* kSave = "C6 84 24 80 0C 00 00 24 E8 ?? ?? ?? ?? 84 C0 74 27 8B 74 24 28 8D 4C 24 18 E8 ?? ?? ?? ?? 50 56 8D 8C 24 C8 00 00 00 E8 ?? ?? ?? ?? "
                                  "8D 8C 24 C0 00 00 00 E8";
    uintptr_t g_openCall = 0, g_writeCall = 0, g_closeCall = 0;
    Sacred::Thiscall<uint32_t(void* file, const char* path, uint32_t writes, uint32_t fresh)> g_open{};
    Sacred::Thiscall<uint32_t(void* file, const void* data, uint32_t size)> g_write{};
    Sacred::Thiscall<uint32_t(void* file)> g_close{};
    const Sig::Entry kSigs[] = {
        {"saveOpenCall", kSave, 8, Sig::Take::Match, &g_openCall},
        {"saveOpen", kSave, 9, Sig::Take::Rel32, &g_open},
        {"saveWriteCall", kSave, 39, Sig::Take::Match, &g_writeCall},
        {"saveWrite", kSave, 40, Sig::Take::Rel32, &g_write},
        {"saveCloseCall", kSave, 51, Sig::Take::Match, &g_closeCall},
        {"saveClose", kSave, 52, Sig::Take::Rel32, &g_close},
    };

    // The save being written (the engine's thread alone).
    std::string g_path;
    uint32_t g_size = 0;
    DWORD g_error = 0;
    bool g_failed = false;
    std::atomic<DWORD> g_tell{0};           // the reason to show; kUnknown without one
    constexpr DWORD kUnknown = 0xFFFFFFFF;
    std::atomic<bool> g_tellDamaged{false};

    void fail(DWORD error)
    {
        g_failed = true;
        g_tell = error ? error : kUnknown;
        LOG("Saves: {} could not be written (error {})", g_path, error);
    }

    uint32_t __fastcall open(void* file, void*, const char* path, uint32_t writes, uint32_t fresh)
    {
        g_path = path ? path : "";
        g_size = 0;
        g_error = 0;
        g_failed = false;
        SetLastError(0);
        const uint32_t opened = g_open(file, path, writes, fresh);
        if (!(opened & 0xFF))
        {
            fail(GetLastError());
        }
        return opened;
    }

    uint32_t __fastcall write(void* file, void*, const void* data, uint32_t size)
    {
        g_size = size;
        SetLastError(0);
        const uint32_t written = g_write(file, data, size);
        g_error = written == 1 ? 0 : GetLastError();
        return written;
    }

    // What counts is the file as it lies there: the last bytes are written as it closes.
    uint32_t __fastcall close(void* file, void*)
    {
        SetLastError(0);
        const uint32_t closed = g_close(file);
        const DWORD error = g_error ? g_error : GetLastError();
        WIN32_FILE_ATTRIBUTE_DATA data{};
        const bool there = GetFileAttributesExA(g_path.c_str(), GetFileExInfoStandard, &data) != 0;
        if (!there || data.nFileSizeHigh != 0 || data.nFileSizeLow != g_size)
        {
            fail(error);
        }
        return closed;
    }

    // Windows' words for an error, in its language, without the full stop.
    std::wstring reason(DWORD error)
    {
        wchar_t text[256] = {};
        const DWORD length = error == kUnknown ? 0 : FormatMessageW(FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS | FORMAT_MESSAGE_MAX_WIDTH_MASK, nullptr,
            error, 0, text, static_cast<DWORD>(std::size(text)), nullptr);
        std::wstring all(text, length);
        while (!all.empty() && (all.back() == L' ' || all.back() == L'.'))
        {
            all.pop_back();
        }
        return all;
    }
}

bool SaveCheck::failed()
{
    return g_failed;
}

bool SaveCheck::damaged(const std::string& path)
{
    // The header, 256 bytes: "AMS" and the version, how many parts follow, and at ECh the exclusive or and the sum of all bytes after it.
    constexpr size_t kHeader = 0x100, kParts = 4, kXor = 0xEC, kSum = 0xF0;
    constexpr uint32_t kMostParts = 64, kSumStart = 0x1234ABCD;
    FILE* file = std::fopen(path.c_str(), "rb");
    if (!file)
    {
        return false;
    }
    std::vector<uint8_t> bytes;
    if (std::fseek(file, 0, SEEK_END) == 0)
    {
        const long size = std::ftell(file);
        std::rewind(file);
        bytes.resize(size > 0 ? static_cast<size_t>(size) : 0);
        bytes.resize(bytes.empty() ? 0 : std::fread(bytes.data(), 1, bytes.size(), file));
    }
    std::fclose(file);
    if (bytes.size() < kHeader || std::memcmp(bytes.data(), "AMS", 3) != 0)
    {
        LOG("Saves: {} is no save ({} bytes)", path, bytes.size());
        return true;
    }
    uint32_t parts = 0, storedXor = 0, storedSum = 0;
    std::memcpy(&parts, bytes.data() + kParts, sizeof(parts));
    std::memcpy(&storedXor, bytes.data() + kXor, sizeof(storedXor));
    std::memcpy(&storedSum, bytes.data() + kSum, sizeof(storedSum));
    uint32_t all = 0, sum = kSumStart;
    if (storedXor || storedSum)
    {
        for (size_t i = kHeader; i < bytes.size(); ++i)
        {
            all ^= bytes[i];
            sum += bytes[i];
        }
    }
    const bool wrong = parts > kMostParts || ((storedXor || storedSum) && (all != storedXor || sum != storedSum));
    if (wrong)
    {
        LOG("Saves: {} is damaged ({} parts, sums {:x} {:x}, written {:x} {:x})", path, parts, all, sum, storedXor, storedSum);
    }
    return wrong;
}

void SaveCheck::tellDamaged()
{
    g_tellDamaged = true;
}

void SaveCheck::frame()
{
    if (g_tellDamaged.exchange(false))
    {
        Notices::show(OwnText::get(OwnText::Id::saveDamaged));
    }
    if (const DWORD error = g_tell.exchange(0))
    {
        const std::wstring why = reason(error);
        wchar_t text[512] = {};
        std::swprintf(text, std::size(text), OwnText::get(why.empty() ? OwnText::Id::saveFailed : OwnText::Id::saveFailedWhy), why.c_str());
        Notices::show(text);
    }
}

void SaveCheck::install()
{
    if (Sig::resolve(kSigs) != 0)
    {
        LOG("Saves: the game's writing is not as expected, a save that fails is not told");
        return;
    }
    const bool on = Patch::redirectCall(g_openCall, reinterpret_cast<const void*>(&open)) && Patch::redirectCall(g_writeCall, reinterpret_cast<const void*>(&write)) &&
        Patch::redirectCall(g_closeCall, reinterpret_cast<const void*>(&close));
    LOG("Saves: one that could not be written is told {}", on ? "on" : "off");
}

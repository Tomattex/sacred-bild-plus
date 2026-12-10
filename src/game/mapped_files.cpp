#include "game/mapped_files.h"
#include "config/render.h"
#include "log.h"
#include "patch.h"

#include <windows.h>
#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstring>
#include <unordered_map>

namespace
{
    using CreateFileAFn = HANDLE(WINAPI*)(LPCSTR, DWORD, DWORD, LPSECURITY_ATTRIBUTES, DWORD, DWORD, HANDLE);
    using ReadFileFn = BOOL(WINAPI*)(HANDLE, LPVOID, DWORD, LPDWORD, LPOVERLAPPED);
    using SetFilePointerFn = DWORD(WINAPI*)(HANDLE, LONG, PLONG, DWORD);
    using CloseHandleFn = BOOL(WINAPI*)(HANDLE);

    CreateFileAFn g_createFile = nullptr;
    ReadFileFn g_readFile = nullptr;
    SetFilePointerFn g_setFilePointer = nullptr;
    CloseHandleFn g_closeHandle = nullptr;

    // The texture, model and sound paks (hundreds of MB, read in large pieces) keep going to Windows: the address space
    // is 32-bit.
    constexpr LONGLONG kMaxSize = 64ll << 20;

    struct File
    {
        const uint8_t* data;
        uint64_t size;
        uint64_t pos = 0;
        SRWLOCK lock = SRWLOCK_INIT;    // pos
    };

    SRWLOCK g_filesLock = SRWLOCK_INIT;     // g_files; held shared while a call uses an entry
    std::unordered_map<HANDLE, File*> g_files;
    std::atomic<uint32_t> g_logged{0};

    // The open file's contents, mapped read-only; nullptr if it doesn't qualify.
    const uint8_t* mapFile(HANDLE file, uint64_t& size)
    {
        LARGE_INTEGER s;
        if (GetFileType(file) != FILE_TYPE_DISK || !GetFileSizeEx(file, &s) || s.QuadPart <= 0 || s.QuadPart > kMaxSize)
        {
            return nullptr;
        }
        HANDLE mapping = CreateFileMappingA(file, nullptr, PAGE_READONLY, 0, 0, nullptr);
        if (!mapping)
        {
            return nullptr;
        }
        const void* view = MapViewOfFile(mapping, FILE_MAP_READ, 0, 0, 0);
        CloseHandle(mapping);   // the view keeps it
        size = static_cast<uint64_t>(s.QuadPart);
        return static_cast<const uint8_t*>(view);
    }

    // A copy out of the view that fails instead of crashing (a bad buffer, a file cut short behind the game's back).
    bool copyOut(void* to, const void* from, size_t bytes)
    {
        __try
        {
            std::memcpy(to, from, bytes);
            return true;
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
            return false;
        }
    }

    HANDLE WINAPI hookCreateFileA(LPCSTR name, DWORD access, DWORD share, LPSECURITY_ATTRIBUTES security, DWORD disposition,
        DWORD flags, HANDLE templ)
    {
        HANDLE file = g_createFile(name, access, share, security, disposition, flags, templ);
        constexpr DWORD kWrite = GENERIC_WRITE | GENERIC_ALL | FILE_WRITE_DATA | FILE_APPEND_DATA;
        if (file == INVALID_HANDLE_VALUE || disposition != OPEN_EXISTING || (access & kWrite) ||
            !(access & (GENERIC_READ | FILE_READ_DATA)) || (flags & FILE_FLAG_OVERLAPPED))
        {
            return file;
        }
        const DWORD err = GetLastError();
        uint64_t size = 0;
        if (const uint8_t* data = mapFile(file, size))
        {
            File* old = nullptr;
            AcquireSRWLockExclusive(&g_filesLock);
            File*& slot = g_files[file];
            old = slot;     // a handle closed past CloseHandle (none known)
            slot = new File{data, size};
            ReleaseSRWLockExclusive(&g_filesLock);
            if (old)
            {
                UnmapViewOfFile(old->data);
                delete old;
            }
            if (g_logged.fetch_add(1) < 12)
            {
                LOG("Mapped files: {} ({} KB)", name ? name : "?", size / 1024);
            }
        }
        SetLastError(err);
        return file;
    }

    BOOL WINAPI hookReadFile(HANDLE file, LPVOID buffer, DWORD count, LPDWORD read, LPOVERLAPPED overlapped)
    {
        if (!overlapped)
        {
            AcquireSRWLockShared(&g_filesLock);
            if (const auto it = g_files.find(file); it != g_files.end())
            {
                File& f = *it->second;
                AcquireSRWLockExclusive(&f.lock);
                const uint64_t n = f.pos < f.size ? std::min<uint64_t>(count, f.size - f.pos) : 0;
                bool done = copyOut(buffer, f.data + f.pos, static_cast<size_t>(n));
                DWORD got = static_cast<DWORD>(n);
                BOOL ok = TRUE;
                if (!done)
                {
                    // Windows' own read at the same position, so the call fails or succeeds as it would have.
                    LARGE_INTEGER to;
                    to.QuadPart = static_cast<LONGLONG>(f.pos);
                    ok = SetFilePointerEx(file, to, nullptr, FILE_BEGIN) ? g_readFile(file, buffer, count, &got, nullptr) : FALSE;
                    if (!ok)
                    {
                        got = 0;
                    }
                }
                f.pos += got;
                ReleaseSRWLockExclusive(&f.lock);
                ReleaseSRWLockShared(&g_filesLock);
                if (read)
                {
                    *read = got;
                }
                return ok;
            }
            ReleaseSRWLockShared(&g_filesLock);
        }
        return g_readFile(file, buffer, count, read, overlapped);
    }

    DWORD WINAPI hookSetFilePointer(HANDLE file, LONG distance, PLONG distanceHigh, DWORD method)
    {
        AcquireSRWLockShared(&g_filesLock);
        const auto it = g_files.find(file);
        if (it == g_files.end())
        {
            ReleaseSRWLockShared(&g_filesLock);
            return g_setFilePointer(file, distance, distanceHigh, method);
        }
        File& f = *it->second;
        // Without the high part the distance is a signed 32-bit value, with it the low part is unsigned.
        const int64_t move = distanceHigh
            ? static_cast<int64_t>((static_cast<uint64_t>(static_cast<uint32_t>(*distanceHigh)) << 32) | static_cast<uint32_t>(distance))
            : distance;
        AcquireSRWLockExclusive(&f.lock);
        const int64_t base = method == FILE_BEGIN ? 0 : method == FILE_CURRENT ? static_cast<int64_t>(f.pos)
            : method == FILE_END ? static_cast<int64_t>(f.size) : -1;
        const int64_t to = base + move;
        DWORD result = INVALID_SET_FILE_POINTER;
        DWORD err = NO_ERROR;
        if (base < 0 || (!distanceHigh && to > 0xFFFFFFFEll))
        {
            err = ERROR_INVALID_PARAMETER;
        }
        else if (to < 0)
        {
            err = ERROR_NEGATIVE_SEEK;
        }
        else
        {
            f.pos = static_cast<uint64_t>(to);
            result = static_cast<DWORD>(to);
            if (distanceHigh)
            {
                *distanceHigh = static_cast<LONG>(to >> 32);
            }
        }
        ReleaseSRWLockExclusive(&f.lock);
        ReleaseSRWLockShared(&g_filesLock);
        SetLastError(err);
        return result;
    }

    BOOL WINAPI hookCloseHandle(HANDLE handle)
    {
        File* f = nullptr;
        AcquireSRWLockExclusive(&g_filesLock);
        if (const auto it = g_files.find(handle); it != g_files.end())
        {
            f = it->second;
            g_files.erase(it);
        }
        ReleaseSRWLockExclusive(&g_filesLock);
        if (f)
        {
            UnmapViewOfFile(f->data);
            delete f;
        }
        return g_closeHandle(handle);
    }

    template <class Fn>
    bool hookImport(const char* name, Fn& original, Fn replacement)
    {
        original = reinterpret_cast<Fn>(Patch::iat("KERNEL32.dll", name, reinterpret_cast<void*>(replacement)));
        return original != nullptr;
    }

    template <class Fn>
    void unhookImport(const char* name, Fn original)
    {
        if (original)
        {
            Patch::iat("KERNEL32.dll", name, reinterpret_cast<void*>(original));
        }
    }
}

void MappedFiles::install()
{
    if (!Config::render.mappedFiles)
    {
        return;
    }
    // All or nothing: a mapped handle's reads and seeks must both be answered here. CreateFileA, which starts it, last.
    if (!hookImport("ReadFile", g_readFile, &hookReadFile) || !hookImport("SetFilePointer", g_setFilePointer, &hookSetFilePointer) ||
        !hookImport("CloseHandle", g_closeHandle, &hookCloseHandle) || !hookImport("CreateFileA", g_createFile, &hookCreateFileA))
    {
        unhookImport("ReadFile", g_readFile);
        unhookImport("SetFilePointer", g_setFilePointer);
        unhookImport("CloseHandle", g_closeHandle);
        LOG("Mapped files: the game's file imports not found, its reads keep going to Windows");
        return;
    }
    LOG("Mapped files: files up to {} MB the game opens to read are read from memory", kMaxSize >> 20);
}

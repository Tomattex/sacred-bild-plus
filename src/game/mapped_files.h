#pragma once

// [Render] MappedFiles: the game reads several of its smaller paks through the C runtime with a seek before nearly
// every read, which throws away the stream's 512-byte buffer: entering a world read tiles.pak (6.8 MB) and mixed.pak
// (14 MB) 512 bytes at a time, ~210 MB in ~1.2 million ReadFile and SetFilePointer calls, ~2 s of system calls with
// the files in Windows' cache. A file sacred.exe opens to read (existing, not for writing, up to 64 MB) is mapped
// into memory instead, and its handle's ReadFile and SetFilePointer calls are answered from the mapping with a file
// position of its own; the C runtime and the game see the same bytes and positions as before.
namespace MappedFiles
{
    // Import patches of sacred.exe; outside a Patch transaction.
    void install();
}

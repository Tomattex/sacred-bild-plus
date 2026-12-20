#pragma once

// Saving held the game still about a second longer than it needs to (also in the original game): the savegame's parts
// (and a hero file's) are compressed with zlib at its slowest level, 9 (`push 9` at ENG 006075C3 in the chunk writer
// ENG 00607520, from cEngine::save and the hero file's writer). They are compressed at zlib's default level 6 now:
// about a fifth of the time for files 2 to 3 % larger. Any level reads back the same, in the original game too.
namespace SaveCompression
{
    void install();
}

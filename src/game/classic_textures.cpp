#include "game/classic_textures.h"

#include "log.h"
#include "patch.h"
#include "sig.h"

#include <windows.h>

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

// stb_image's zlib decoder inflates the packed textures. Its warnings are not ours.
#ifdef _MSC_VER
#pragma warning(push, 0)
#endif
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_NO_STDIO
#include <stb_image.h>
#ifdef _MSC_VER
#pragma warning(pop)
#endif

// The texture loader (ENG 00656DD0) looks for a file of the texture's name in .\PAK before it reads Texture.pak:
// it reads its TGA header (00656F17), then opens it with the CRT's fopen (00657006). For the textures here both are
// pointed at a file SacredBild writes: Sacred 1.x's texture with the pieces Gold added where Sacred's has none.
namespace
{
    struct Image
    {
        int width = 0, height = 0;
        std::vector<uint32_t> argb;     // 0xAARRGGBB, top row first

        uint32_t alpha(int x, int y) const { return argb[static_cast<size_t>(y) * width + x] >> 24; }
    };

    // PAK\Texture.TMP: 0x118 bytes of header, then 0x50-byte records: name char[0x20], u16 width and height, u8
    // type, u32 size, u8 pak (0: texture.pak, n: texture<n-1>.pak, two digits), u32 offset, unaligned. At the
    // offset the record again, then `size` bytes, zlib for type 4. 2 bytes a pixel are A4R4G4B4, 4 are A8R8G8B8.
    bool readTexture(const std::wstring& pakDir, const char* name, Image& out)
    {
        std::ifstream index(pakDir + L"\\Texture.TMP", std::ios::binary);
        const std::vector<char> tmp((std::istreambuf_iterator<char>(index)), std::istreambuf_iterator<char>());
        for (size_t at = 0x118; at + 0x50 <= tmp.size(); at += 0x50)
        {
            const char* record = tmp.data() + at;
            if (_strnicmp(record, name, 0x20) != 0)
            {
                continue;
            }
            uint16_t width = 0, height = 0;
            uint32_t size = 0, offset = 0;
            std::memcpy(&width, record + 0x20, 2);
            std::memcpy(&height, record + 0x22, 2);
            const uint8_t type = static_cast<uint8_t>(record[0x24]);
            std::memcpy(&size, record + 0x25, 4);
            const uint8_t pak = static_cast<uint8_t>(record[0x29]);
            std::memcpy(&offset, record + 0x2A, 4);
            wchar_t file[16] = L"texture.pak";
            if (pak > 0)
            {
                swprintf_s(file, L"texture%02u.pak", pak - 1u);
            }
            std::ifstream data(pakDir + L"\\" + file, std::ios::binary);
            std::vector<char> packed(size);
            data.seekg(static_cast<std::streamoff>(offset) + 0x50);
            if (!width || !height || !data.read(packed.data(), size))
            {
                return false;
            }
            std::vector<uint8_t> pixels;
            if (type == 4)
            {
                int length = 0;
                char* inflated = stbi_zlib_decode_malloc(packed.data(), static_cast<int>(size), &length);
                if (!inflated)
                {
                    return false;
                }
                pixels.assign(inflated, inflated + length);
                std::free(inflated);
            }
            else
            {
                pixels.assign(packed.begin(), packed.end());
            }
            const size_t count = static_cast<size_t>(width) * height;
            out.width = width;
            out.height = height;
            out.argb.resize(count);
            if (pixels.size() == count * 2)
            {
                for (size_t i = 0; i < count; ++i)
                {
                    const uint32_t p = pixels[i * 2] | pixels[i * 2 + 1] << 8;
                    out.argb[i] = ((p >> 12 & 15) * 17) << 24 | ((p >> 8 & 15) * 17) << 16 | ((p >> 4 & 15) * 17) << 8 |
                                  (p & 15) * 17;
                }
                return true;
            }
            if (pixels.size() == count * 4)
            {
                std::memcpy(out.argb.data(), pixels.data(), count * 4);
                return true;
            }
            return false;
        }
        return false;
    }

    // Sacred's texture with what Gold added where Sacred's has nothing. Above `supersetRows` Gold only adds (each
    // pixel Sacred's has is the same in Gold's), so Gold's fill Sacred's empty ones. Below, a group of Gold's pixels
    // (8 neighbours, without those within 2 pixels of Sacred's picture) is added when it has 64 pixels or more and
    // 85 % of them lie more than 6 pixels away from Sacred's: a new piece, not Underworld's reshaped ornament around
    // one of Sacred's.
    Image merge(const Image& sacred, const Image& gold, int supersetRows)
    {
        Image out = sacred;
        const int w = sacred.width, h = sacred.height;
        if (gold.width != w || gold.height != h)
        {
            return out;
        }
        constexpr uint8_t kNear = 2, kFar = 6, kUnset = 255;
        std::vector<uint8_t> dist(static_cast<size_t>(w) * h, kUnset);
        std::deque<int> queue;
        for (int i = 0; i < w * h; ++i)
        {
            if (sacred.argb[i] >> 24)
            {
                dist[i] = 0;
                queue.push_back(i);
            }
        }
        while (!queue.empty())
        {
            const int i = queue.front();
            queue.pop_front();
            const int x = i % w, y = i / w;
            for (int dy = -1; dy <= 1; ++dy)
            {
                for (int dx = -1; dx <= 1; ++dx)
                {
                    const int nx = x + dx, ny = y + dy, n = ny * w + nx;
                    if (nx >= 0 && nx < w && ny >= 0 && ny < h && dist[n] == kUnset && dist[i] < kFar + 1)
                    {
                        dist[n] = static_cast<uint8_t>(dist[i] + 1);
                        queue.push_back(n);
                    }
                }
            }
        }
        for (int y = 0; y < std::min(supersetRows, h); ++y)
        {
            for (int x = 0; x < w; ++x)
            {
                const int i = y * w + x;
                if (!(sacred.argb[i] >> 24))
                {
                    out.argb[i] = gold.argb[i];
                }
            }
        }
        std::vector<bool> seen(static_cast<size_t>(w) * h);
        const auto candidate = [&](int i) { return i / w >= supersetRows && (gold.argb[i] >> 24) && dist[i] > kNear; };
        std::vector<int> piece;
        for (int start = 0; start < w * h; ++start)
        {
            if (seen[start] || !candidate(start))
            {
                continue;
            }
            piece.clear();
            seen[start] = true;
            queue.push_back(start);
            while (!queue.empty())
            {
                const int i = queue.front();
                queue.pop_front();
                piece.push_back(i);
                const int x = i % w, y = i / w;
                for (int dy = -1; dy <= 1; ++dy)
                {
                    for (int dx = -1; dx <= 1; ++dx)
                    {
                        const int nx = x + dx, ny = y + dy, n = ny * w + nx;
                        if (nx >= 0 && nx < w && ny >= 0 && ny < h && !seen[n] && candidate(n))
                        {
                            seen[n] = true;
                            queue.push_back(n);
                        }
                    }
                }
            }
            const auto distant = std::count_if(piece.begin(), piece.end(), [&](int i) { return dist[i] > kFar; });
            if (piece.size() >= 64 && distant * 100 >= static_cast<ptrdiff_t>(piece.size()) * 85)
            {
                for (int i : piece)
                {
                    out.argb[i] = gold.argb[i];
                }
            }
        }
        return out;
    }

    // An uncompressed 32-bit TGA with 8 alpha bits, bottom row first: what the loader takes from .\PAK.
    bool writeTga(const std::wstring& path, const Image& image)
    {
        std::ofstream file(path, std::ios::binary | std::ios::trunc);
        uint8_t header[18] = {};
        header[2] = 2;
        header[12] = static_cast<uint8_t>(image.width);
        header[13] = static_cast<uint8_t>(image.width >> 8);
        header[14] = static_cast<uint8_t>(image.height);
        header[15] = static_cast<uint8_t>(image.height >> 8);
        header[16] = 32;
        header[17] = 8;
        file.write(reinterpret_cast<const char*>(header), sizeof header);
        for (int y = image.height - 1; y >= 0; --y)
        {
            file.write(reinterpret_cast<const char*>(image.argb.data() + static_cast<size_t>(y) * image.width),
                static_cast<std::streamsize>(image.width) * 4);
        }
        return static_cast<bool>(file);
    }

    struct Texture
    {
        const char* name;
        int supersetRows;
        const char* file;   // relative to the game folder, which the game's paths start from
    };
    // GUI_MAIN_ICONS: the rows of small icons end at row 51 (Gold's third row, 35..50, is all new), Sacred's skulls
    // start at 55 and differ from Gold's.
    constexpr Texture kTextures[] = {
        {"GUI_MAIN_15.TGA", 0, ".\\SacredBild\\Classic\\GUI_MAIN_15.TGA"},
        {"GUI_MAIN_ICONS.TGA", 54, ".\\SacredBild\\Classic\\GUI_MAIN_ICONS.TGA"},
    };
    bool g_served[std::size(kTextures)] = {};

    uintptr_t g_probeCall = 0, g_probe = 0, g_openCall = 0, g_open = 0;
    const Sig::Entry kSigs[] = {
        // `lea ecx, [esp+120h]; push ecx; call probe; add esp, 0Ch; test eax, eax; jz` (path, header out, 0)
        {"textureFileProbeCall", "8D 8C 24 20 01 00 00 51 E8 ?? ?? ?? ?? 83 C4 0C 85 C0 74", 8, Sig::Take::Match,
            &g_probeCall},
        {"textureFileProbe", "8D 8C 24 20 01 00 00 51 E8 ?? ?? ?? ?? 83 C4 0C 85 C0 74", 9, Sig::Take::Rel32, &g_probe},
        // `lea edx, [esp+118h]; push "rb"; push edx; call fopen; mov edi, eax; add esp, 8; test edi, edi`
        {"textureFileOpenCall", "8D 94 24 18 01 00 00 68 ?? ?? ?? ?? 52 E8 ?? ?? ?? ?? 8B F8 83 C4 08 85 FF", 13,
            Sig::Take::Match, &g_openCall},
        {"textureFileOpen", "8D 94 24 18 01 00 00 68 ?? ?? ?? ?? 52 E8 ?? ?? ?? ?? 8B F8 83 C4 08 85 FF", 14,
            Sig::Take::Rel32, &g_open},
    };

    std::string utf8(const std::wstring& text)
    {
        std::string out(WideCharToMultiByte(CP_UTF8, 0, text.c_str(), -1, nullptr, 0, nullptr, nullptr), ' ');
        WideCharToMultiByte(CP_UTF8, 0, text.c_str(), -1, out.data(), static_cast<int>(out.size()), nullptr, nullptr);
        out.resize(out.size() ? out.size() - 1 : 0);
        return out;
    }

    // The loader's path is ".\PAK\" and the texture's name.
    const char* served(const char* path)
    {
        const char* slash = std::strrchr(path, '\\');
        const char* name = slash ? slash + 1 : path;
        for (size_t i = 0; i < std::size(kTextures); ++i)
        {
            if (g_served[i] && _stricmp(name, kTextures[i].name) == 0)
            {
                return kTextures[i].file;
            }
        }
        return path;
    }

    int __cdecl probe(const char* path, void* header, int flags)
    {
        return reinterpret_cast<int(__cdecl*)(const char*, void*, int)>(g_probe)(served(path), header, flags);
    }

    void* __cdecl open(const char* path, const char* mode)
    {
        return reinterpret_cast<void*(__cdecl*)(const char*, const char*)>(g_open)(served(path), mode);
    }
}

bool ClassicTextures::install(const std::wstring& sacredFolder)
{
    // The folder the game's own paths (".\PAK\...") start from.
    wchar_t current[MAX_PATH] = {};
    GetCurrentDirectoryW(MAX_PATH, current);
    const std::wstring gameDir = current;
    const std::wstring outDir = gameDir + L"\\SacredBild\\Classic";
    CreateDirectoryW((gameDir + L"\\SacredBild").c_str(), nullptr);
    CreateDirectoryW(outDir.c_str(), nullptr);
    int made = 0;
    for (size_t i = 0; i < std::size(kTextures); ++i)
    {
        Image sacred, gold;
        if (!readTexture(sacredFolder + L"\\PAK", kTextures[i].name, sacred))
        {
            LOG("Classic UI: {} is not in {}\\PAK", kTextures[i].name, utf8(sacredFolder));
            continue;
        }
        if (!readTexture(gameDir + L"\\PAK", kTextures[i].name, gold))
        {
            gold = {};
        }
        const std::wstring file = outDir + L"\\" + std::wstring(kTextures[i].name, kTextures[i].name + std::strlen(kTextures[i].name));
        g_served[i] = writeTga(file, merge(sacred, gold, kTextures[i].supersetRows));
        made += g_served[i];
    }
    if (made == 0)
    {
        return false;
    }
    if (Sig::resolve(kSigs) != 0 || !Patch::redirectCall(g_probeCall, reinterpret_cast<const void*>(&probe)) ||
        !Patch::redirectCall(g_openCall, reinterpret_cast<const void*>(&open)))
    {
        LOG("Classic UI: the texture loader is not there, Sacred 1.x's textures are not used");
        return false;
    }
    LOG("Classic UI: {} of Sacred 1.x's textures from {}", made, utf8(sacredFolder));
    return true;
}

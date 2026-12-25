#include "game/log_portraits.h"

#include "log.h"
#include "patch.h"
#include "sacred/address.h"
#include "sig.h"

#include <windows.h>
#include <ddraw.h>

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <string>

namespace
{
    // The loader (ENG 00656DD0, thiscall (texture), one caller) fills a texture's surface (+0x14) from the record of
    // its number (+0x10): the manager's +0x88 holds the records, 0x50 bytes each, the name first.
    struct Texture
    {
        uint8_t head[0x10];
        uint32_t record;
        IDirectDrawSurface7* surface;
    };
    static_assert(offsetof(Texture, surface) == 0x14);
    constexpr uintptr_t kRecords = 0x88, kRecordSize = 0x50, kNameSize = 0x20;
    constexpr const char* kPortraits[] = {"GUI_QBP_DWA.TGA", "GUI_QBP_DAE.TGA"};
    constexpr float kFade = 32.0f;      // texels from the edge to the portrait's own opacity

    Sacred::Thiscall<uint8_t(void* manager, Texture* texture)> g_load{};
    uintptr_t g_loadCall = 0;

    // `push ecx; call manager; mov ecx, eax; call load; ret`, then the texture's release
    constexpr const char* kCall = "51 E8 ?? ?? ?? ?? 8B C8 E8 ?? ?? ?? ?? C3 90 90 8B 41 14 85 C0 74 0D C7 41 14 00 00 00 00";
    const Sig::Entry kSigs[] = {
        {"textureLoadCall", kCall, 8, Sig::Take::Match, &g_loadCall},
        {"textureLoad", kCall, 9, Sig::Take::Rel32, &g_load},
    };

    // 0 at the edge, 1 from kFade texels on.
    float opacity(int x, int y, int width, int height)
    {
        const int edge = std::min({x, y, width - 1 - x, height - 1 - y});
        const float t = std::min((static_cast<float>(edge) + 0.5f) / kFade, 1.0f);
        return t * t * (3.0f - 2.0f * t);
    }

    template <class Texel>
    void fade(const DDSURFACEDESC2& desc)
    {
        const uint32_t mask = desc.ddpfPixelFormat.dwRGBAlphaBitMask;
        const uint32_t unit = mask & (0u - mask);   // the mask's lowest bit
        const int width = static_cast<int>(desc.dwWidth), height = static_cast<int>(desc.dwHeight);
        for (int y = 0; y < height; ++y)
        {
            auto* row = reinterpret_cast<Texel*>(static_cast<uint8_t*>(desc.lpSurface) + static_cast<ptrdiff_t>(y) * desc.lPitch);
            for (int x = 0; x < width; ++x)
            {
                const uint32_t alpha = (row[x] & mask) / unit;
                const auto faded = static_cast<uint32_t>(static_cast<float>(alpha) * opacity(x, y, width, height) + 0.5f);
                row[x] = static_cast<Texel>((row[x] & ~mask) | (faded * unit));
            }
        }
    }

    bool fadeEdges(IDirectDrawSurface7* surface)
    {
        DDSURFACEDESC2 desc{};
        desc.dwSize = sizeof desc;
        if (FAILED(surface->Lock(nullptr, &desc, DDLOCK_WAIT, nullptr)))
        {
            return false;
        }
        const DDPIXELFORMAT& format = desc.ddpfPixelFormat;
        const bool known = (format.dwFlags & DDPF_ALPHAPIXELS) && format.dwRGBAlphaBitMask != 0 &&
                           (format.dwRGBBitCount == 16 || format.dwRGBBitCount == 32);
        if (known && format.dwRGBBitCount == 16)
        {
            fade<uint16_t>(desc);
        }
        else if (known)
        {
            fade<uint32_t>(desc);
        }
        surface->Unlock(nullptr);
        return known;
    }

    uint8_t __fastcall load(void* manager, void*, Texture* texture)
    {
        const uint8_t loaded = g_load(manager, texture);
        if (!loaded || !texture->surface)
        {
            return loaded;
        }
        const char* record = *reinterpret_cast<const char* const*>(static_cast<const uint8_t*>(manager) + kRecords) +
                             texture->record * kRecordSize;
        for (const char* name : kPortraits)
        {
            if (_strnicmp(record, name, kNameSize) == 0)
            {
                const bool replaced = GetFileAttributesA((std::string(".\\PAK\\") + name).c_str()) != INVALID_FILE_ATTRIBUTES;
                LOG("Log portraits: {} {}", name, replaced                       ? "comes from a file in PAK, left as it is"
                                                  : fadeEdges(texture->surface) ? "fades out at its edges"
                                                                                : "has an unknown format, left as it is");
                break;
            }
        }
        return loaded;
    }
}

void LogPortraits::install()
{
    if (Sig::resolve(kSigs) != 0 || !Patch::redirectCall(g_loadCall, reinterpret_cast<const void*>(&load)))
    {
        LOG("Log portraits: the texture loader is not there, the Dwarf's and the Daemon's keep their hard edges");
    }
}

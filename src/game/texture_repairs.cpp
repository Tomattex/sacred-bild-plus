#include "game/texture_repairs.h"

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
#include <vector>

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

    Sacred::Thiscall<uint8_t(void* manager, Texture* texture)> g_load{};
    uintptr_t g_loadCall = 0;

    // `push ecx; call manager; mov ecx, eax; call load; ret`, then the texture's release
    constexpr const char* kCall = "51 E8 ?? ?? ?? ?? 8B C8 E8 ?? ?? ?? ?? C3 90 90 8B 41 14 85 C0 74 0D C7 41 14 00 00 00 00";
    const Sig::Entry kSigs[] = {
        {"textureLoadCall", kCall, 8, Sig::Take::Match, &g_loadCall},
        {"textureLoad", kCall, 9, Sig::Take::Rel32, &g_load},
    };

    // A locked surface of 16 or 32 bits a texel with an alpha channel.
    class Texels
    {
    public:
        explicit Texels(const DDSURFACEDESC2& desc)
            : width(static_cast<int>(desc.dwWidth)), height(static_cast<int>(desc.dwHeight)),
              m_bits(static_cast<uint8_t*>(desc.lpSurface)), m_pitch(desc.lPitch),
              m_bytes(desc.ddpfPixelFormat.dwRGBBitCount / 8), m_mask(desc.ddpfPixelFormat.dwRGBAlphaBitMask),
              m_unit(m_mask & (0u - m_mask))
        {
        }

        uint32_t get(int x, int y) const
        {
            uint32_t texel = 0;
            std::memcpy(&texel, at(x, y), m_bytes);
            return texel;
        }
        void set(int x, int y, uint32_t texel) { std::memcpy(at(x, y), &texel, m_bytes); }

        // 0 to 1
        float alpha(int x, int y) const
        {
            return static_cast<float>((get(x, y) & m_mask) / m_unit) / static_cast<float>(m_mask / m_unit);
        }
        void setAlpha(int x, int y, float alpha)
        {
            const auto value = static_cast<uint32_t>(std::min(alpha, 1.0f) * static_cast<float>(m_mask / m_unit) + 0.5f);
            set(x, y, (get(x, y) & ~m_mask) | (value * m_unit));
        }

        const int width, height;

    private:
        uint8_t* at(int x, int y) const
        {
            return m_bits + static_cast<ptrdiff_t>(y) * m_pitch + static_cast<ptrdiff_t>(x) * m_bytes;
        }

        uint8_t* m_bits;
        long m_pitch;
        uint32_t m_bytes, m_mask, m_unit;
    };

    // The portrait: 0 at the edge, its own opacity from 32 texels on.
    void fadeEdges(Texels& texels)
    {
        constexpr float kFade = 32.0f;
        for (int y = 0; y < texels.height; ++y)
        {
            for (int x = 0; x < texels.width; ++x)
            {
                const int edge = std::min({x, y, texels.width - 1 - x, texels.height - 1 - y});
                const float t = std::min((static_cast<float>(edge) + 0.5f) / kFade, 1.0f);
                texels.setAlpha(x, y, texels.alpha(x, y) * t * t * (3.0f - 2.0f * t));
            }
        }
    }

    // The menu's piece: its middle has the alpha 195 of 255.
    void makeOpaque(Texels& texels)
    {
        for (int y = 0; y < texels.height; ++y)
        {
            for (int x = 0; x < texels.width; ++x)
            {
                texels.setAlpha(x, y, texels.alpha(x, y) * (255.0f / 195.0f));
            }
        }
    }

    // The lava: opaque but for the texels nobody wrote.
    void fillHoles(Texels& texels)
    {
        constexpr float kOpaque = 250.0f / 255.0f;
        std::vector<uint8_t> hole(static_cast<size_t>(texels.height));
        for (int x = 0; x < texels.width; ++x)
        {
            for (int y = 0; y < texels.height; ++y)
            {
                hole[static_cast<size_t>(y)] = texels.alpha(x, y) < kOpaque;
            }
            const auto good = [&](int y) { return y >= 0 && y < texels.height && !hole[static_cast<size_t>(y)]; };
            for (int y = 0; y < texels.height; ++y)
            {
                for (int d = 1; hole[static_cast<size_t>(y)] && d < texels.height; ++d)
                {
                    if (good(y - d) || good(y + d))
                    {
                        texels.set(x, y, texels.get(x, good(y - d) ? y - d : y + d));
                        break;
                    }
                }
            }
        }
    }

    struct Repair
    {
        const char* name;       // '#' = a digit
        void (*repair)(Texels& texels);
        const char* done;
        bool logged;
    };
    Repair g_repairs[] = {
        {"GUI_QBP_DWA.TGA", &fadeEdges, "fades out at its edges", false},
        {"GUI_QBP_DAE.TGA", &fadeEdges, "fades out at its edges", false},
        {"GUI_UW_OPTION12.TGA", &makeOpaque, "is as opaque as the pieces beside it", false},
        {"BLACKSMITH_BELT.TGA", &makeOpaque, "has no holes", false},
        {"A_LAVA##.TGA", &fillHoles, "has no streaks", false},
        {"D_LAVA##.TGA", &fillHoles, "has no streaks", false},
        {"E_LAVA##.TGA", &fillHoles, "has no streaks", false},
    };

    bool matches(const char* pattern, const std::string& name)
    {
        const size_t length = std::strlen(pattern);
        if (length != name.size())
        {
            return false;
        }
        for (size_t i = 0; i < length; ++i)
        {
            const char c = name[i];
            const bool digit = c >= '0' && c <= '9';
            const char upper = c >= 'a' && c <= 'z' ? static_cast<char>(c - 'a' + 'A') : c;
            if (pattern[i] == '#' ? !digit : pattern[i] != upper)
            {
                return false;
            }
        }
        return true;
    }

    bool apply(const Repair& repair, IDirectDrawSurface7* surface)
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
        if (known)
        {
            Texels texels{desc};
            repair.repair(texels);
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
        const std::string name(record, strnlen(record, kNameSize));
        for (Repair& repair : g_repairs)
        {
            if (matches(repair.name, name))
            {
                const bool replaced = GetFileAttributesA((".\\PAK\\" + name).c_str()) != INVALID_FILE_ATTRIBUTES;
                const char* result = replaced                          ? "comes from a file in PAK, left as it is"
                                     : apply(repair, texture->surface) ? repair.done
                                                                       : "has an unknown format, left as it is";
                if (!repair.logged)
                {
                    repair.logged = true;
                    LOG("Texture repairs: {} {}", name, result);
                }
                break;
            }
        }
        return loaded;
    }
}

void TextureRepairs::install()
{
    if (Sig::resolve(kSigs) != 0 || !Patch::redirectCall(g_loadCall, reinterpret_cast<const void*>(&load)))
    {
        LOG("Texture repairs: the texture loader is not there, two portraits keep their hard edges and the lava its streaks");
    }
}

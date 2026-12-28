#include "game/save_picture.h"

#include "game/screenshot.h"
#include "game/ui_draw.h"
#include "log.h"

#include <windows.h>
#include <ddraw.h>
#include <d3d.h>
#include <wincodec.h>
#include <wrl/client.h>

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <iterator>
#include <mutex>
#include <vector>

using Microsoft::WRL::ComPtr;

namespace
{
    constexpr uint32_t kWidth = 512, kHeight = 384;

    // Taken on the game's thread or the drawing one, written by the one that saves.
    std::mutex g_lock;
    std::vector<uint8_t> g_taken;           // 24 bits a point, blue first
    ULONGLONG g_takenAt = 0;

    std::wstring wide(const std::string& path) { return {path.begin(), path.end()}; }

    // The file's points, blue first, 32 bits each; empty if it is none of ours.
    std::vector<uint8_t> decode(const std::string& path)
    {
        constexpr GUID kFactory = {0xcacaf262, 0x9370, 0x4615, {0xa1, 0x3b, 0x9f, 0x55, 0x39, 0xda, 0x4c, 0x0a}};
        constexpr GUID kBgr32 = {0x6fddc324, 0x4e03, 0x4bfe, {0xb1, 0x85, 0x3d, 0x77, 0x76, 0x8d, 0xc9, 0x0e}};
        const HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        std::vector<uint8_t> points;
        {
            ComPtr<IWICImagingFactory> wic;
            ComPtr<IWICBitmapDecoder> decoder;
            ComPtr<IWICBitmapFrameDecode> frame;
            ComPtr<IWICFormatConverter> converter;
            UINT width = 0, height = 0;
            if (SUCCEEDED(CoCreateInstance(kFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic))) &&
                SUCCEEDED(wic->CreateDecoderFromFilename(wide(path).c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnDemand, &decoder)) &&
                SUCCEEDED(decoder->GetFrame(0, &frame)) && SUCCEEDED(frame->GetSize(&width, &height)) && width == kWidth && height == kHeight &&
                SUCCEEDED(wic->CreateFormatConverter(&converter)) &&
                SUCCEEDED(converter->Initialize(frame.Get(), kBgr32, WICBitmapDitherTypeNone, nullptr, 0.0, WICBitmapPaletteTypeCustom)))
            {
                points.resize(static_cast<size_t>(kWidth) * kHeight * 4);
                if (FAILED(converter->CopyPixels(nullptr, kWidth * 4, static_cast<UINT>(points.size()), points.data())))
                {
                    points.clear();
                }
            }
        }
        if (SUCCEEDED(com))
        {
            CoUninitialize();
        }
        return points;
    }

    ComPtr<IDirectDrawSurface7> texture(IDirect3DDevice7* device, const std::vector<uint8_t>& points)
    {
        constexpr DWORD kSize = 512;
        ComPtr<IDirectDrawSurface7> target, made;
        void* draw = nullptr;
        if (points.empty() || FAILED(device->GetRenderTarget(&target)) || !target || FAILED(target->GetDDInterface(&draw)) || !draw)
        {
            return nullptr;
        }
        ComPtr<IDirectDraw7> ddraw;
        ddraw.Attach(static_cast<IDirectDraw7*>(draw));
        DDSURFACEDESC2 desc = {};
        desc.dwSize = sizeof(desc);
        desc.dwFlags = DDSD_CAPS | DDSD_WIDTH | DDSD_HEIGHT | DDSD_PIXELFORMAT;
        desc.dwWidth = kSize;
        desc.dwHeight = kSize;
        desc.ddsCaps.dwCaps = DDSCAPS_TEXTURE;
        desc.ddsCaps.dwCaps2 = DDSCAPS2_TEXTUREMANAGE;
        desc.ddpfPixelFormat = {sizeof(DDPIXELFORMAT), DDPF_RGB | DDPF_ALPHAPIXELS, 0, {32}, {0xFF0000}, {0xFF00}, {0xFF}, {0xFF000000}};
        DDSURFACEDESC2 locked = {};
        locked.dwSize = sizeof(locked);
        if (FAILED(ddraw->CreateSurface(&desc, &made, nullptr)) || FAILED(made->Lock(nullptr, &locked, DDLOCK_WAIT | DDLOCK_WRITEONLY, nullptr)))
        {
            return nullptr;
        }
        for (uint32_t y = 0; y < kSize; ++y)
        {
            const uint8_t* from = points.data() + static_cast<size_t>(std::min(y, kHeight - 1)) * kWidth * 4;
            auto* to = reinterpret_cast<uint32_t*>(static_cast<uint8_t*>(locked.lpSurface) + static_cast<ptrdiff_t>(y) * locked.lPitch);
            for (uint32_t x = 0; x < kWidth; ++x, from += 4)
            {
                to[x] = 0xFF000000u | static_cast<uint32_t>(from[2]) << 16 | static_cast<uint32_t>(from[1]) << 8 | from[0];
            }
        }
        made->Unlock(nullptr);
        return made;
    }

    struct Shown
    {
        std::string path;
        FILETIME written{};
        ComPtr<IDirectDrawSurface7> surface;
        ULONGLONG used = 0;
    };
}

void SavePicture::take(const void* surface)
{
    const auto& desc = *static_cast<const DDSURFACEDESC2*>(surface);
    const DDPIXELFORMAT& format = desc.ddpfPixelFormat;
    const bool bgr = format.dwRBitMask == 0xFF0000 && format.dwBBitMask == 0xFF, rgb = format.dwRBitMask == 0xFF && format.dwBBitMask == 0xFF0000;
    if (!desc.lpSurface || format.dwRGBBitCount != 32 || !(bgr || rgb) || desc.dwWidth < 1 || desc.dwHeight < 1)
    {
        return;
    }
    // The largest 4:3 part about the middle, each point the mean of those that fall into it.
    const uint32_t width = std::min<uint32_t>(desc.dwWidth, desc.dwHeight * 4 / 3), height = std::min<uint32_t>(desc.dwHeight, width * 3 / 4);
    const uint32_t left = (desc.dwWidth - width) / 2, top = (desc.dwHeight - height) / 2;
    if (width < kWidth || height < kHeight)
    {
        return;
    }
    const int blue = bgr ? 0 : 2;
    std::vector<uint8_t> points(static_cast<size_t>(kWidth) * kHeight * 3);
    uint8_t* out = points.data();
    for (uint32_t y = 0; y < kHeight; ++y)
    {
        const uint32_t y0 = top + y * height / kHeight, y1 = top + (y + 1) * height / kHeight;
        for (uint32_t x = 0; x < kWidth; ++x, out += 3)
        {
            const uint32_t x0 = left + x * width / kWidth, x1 = left + (x + 1) * width / kWidth;
            uint32_t sum[3] = {};
            for (uint32_t v = y0; v < y1; ++v)
            {
                const uint8_t* in = static_cast<const uint8_t*>(desc.lpSurface) + static_cast<ptrdiff_t>(v) * desc.lPitch + x0 * 4;
                for (uint32_t u = x0; u < x1; ++u, in += 4)
                {
                    sum[0] += in[blue];
                    sum[1] += in[1];
                    sum[2] += in[2 - blue];
                }
            }
            const uint32_t count = (y1 - y0) * (x1 - x0);
            for (int c = 0; c < 3; ++c)
            {
                out[c] = static_cast<uint8_t>((sum[c] + count / 2) / count);
            }
        }
    }
    const std::lock_guard lock{g_lock};
    g_taken = std::move(points);
    g_takenAt = GetTickCount64();
}

void SavePicture::write(const std::string& path)
{
    constexpr ULONGLONG kFresh = 30000;
    std::vector<uint8_t> points;
    {
        const std::lock_guard lock{g_lock};
        if (GetTickCount64() - g_takenAt < kFresh)
        {
            points = std::move(g_taken);
        }
        g_taken.clear();
    }
    // Without one of this save, not that of another either.
    if (points.empty() || !Screenshot::write(wide(path), kWidth, kHeight, std::move(points), true))
    {
        DeleteFileA(path.c_str());
    }
}

bool SavePicture::draw(IDirect3DDevice7* device, const std::string& path, float left, float top, float right, float bottom)
{
    static Shown s_shown[8];
    WIN32_FILE_ATTRIBUTE_DATA data{};
    if (!device || !GetFileAttributesExA(path.c_str(), GetFileExInfoStandard, &data))
    {
        return false;
    }
    Shown* shown = std::find_if(std::begin(s_shown), std::end(s_shown), [&](const Shown& s) { return s.path == path; });
    if (shown == std::end(s_shown) || CompareFileTime(&shown->written, &data.ftLastWriteTime) != 0)
    {
        if (shown == std::end(s_shown))
        {
            shown = std::min_element(std::begin(s_shown), std::end(s_shown), [](const Shown& a, const Shown& b) { return a.used < b.used; });
        }
        *shown = {path, data.ftLastWriteTime, texture(device, decode(path)), 0};
    }
    shown->used = GetTickCount64();
    if (!shown->surface || shown->surface->IsLost() != DD_OK)
    {
        shown->written = {};        // made anew the next time
        return false;
    }
    constexpr float kPart[] = {0.0f, 0.0f, 1.0f, static_cast<float>(kHeight) / 512.0f};
    UiDraw::quad(device, shown->surface.Get(), left, top, right, bottom, kPart, 0xFFFFFFFF);
    return true;
}

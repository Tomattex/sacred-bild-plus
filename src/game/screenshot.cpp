#include "game/screenshot.h"
#include "game/own_text.h"
#include "game/sacred_addr.h"
#include "game/ui_draw.h"
#include "config/screenshot.h"
#include "log.h"
#include "patch.h"
#include "sacred/render.h"

#include <windows.h>
#include <ddraw.h>
#include <oleauto.h>
#include <wincodec.h>
#include <wrl/client.h>

#include <atomic>
#include <chrono>
#include <cstdint>
#include <string>
#include <thread>
#include <utility>
#include <vector>

using Microsoft::WRL::ComPtr;

namespace
{
    using namespace Sacred;

    decltype(Addr::dxDriver7_startCapture)::Ptr g_origStartCapture = nullptr;

    // Print Screen / Ctrl+B pressed (the window thread); taken by the next flip (the presenting thread).
    std::atomic<bool> g_requested{false};
    bool g_due = false;                     // the frame being drawn is the one to take, without the cursor (the presenting thread)
    // What the last one's worker reports: its number, kFailed, or none.
    constexpr int kNone = -1, kFailed = -2;
    std::atomic<int> g_saved{kNone};
    std::atomic<bool> g_savedJpeg{false};

    // Not exported by every SDK library this links against.
    constexpr GUID kClsidWicImagingFactory = {0xcacaf262, 0x9370, 0x4615, {0xa1, 0x3b, 0x9f, 0x55, 0x39, 0xda, 0x4c, 0x0a}};
    constexpr GUID kWicPixelFormat24bppBGR = {0x6fddc324, 0x4e03, 0x4bfe, {0xb1, 0x85, 0x3d, 0x77, 0x76, 0x8d, 0xc9, 0x0c}};
    constexpr GUID kContainerFormatPng = {0x1b7cfaf4, 0x713f, 0x473c, {0xbb, 0xcd, 0x61, 0x37, 0x42, 0x5f, 0xae, 0xaf}};
    constexpr GUID kContainerFormatJpeg = {0x19e4a5aa, 0x5662, 0x4fc5, {0xa0, 0xc0, 0x17, 0x58, 0x02, 0x8e, 0x10, 0x57}};

    struct Image
    {
        UINT width = 0, height = 0;
        std::vector<uint8_t> bgr;   // 24 bits per pixel, rows of width * 3 bytes
    };

    // The number of the next free Capture\shotNNNN: none of the game's .tga/.jpg and SacredBild's .png/.jpg may
    // exist. -1 if all are taken.
    int reserveNumber()
    {
        static int next = 0;
        CreateDirectoryW(L"Capture", nullptr);
        for (int i = next; i < 10000; ++i)
        {
            bool taken = false;
            for (const wchar_t* used : {L"tga", L"jpg", L"png"})
            {
                taken = taken || GetFileAttributesW(Fmt::format(L"Capture\\shot{:04}.{}", i, used).c_str()) != INVALID_FILE_ATTRIBUTES;
            }
            if (!taken)
            {
                next = i + 1;
                return i;
            }
        }
        return -1;
    }

    HRESULT encode(const Image& image, const std::wstring& path, bool jpeg)
    {
        ComPtr<IWICImagingFactory> wic;
        HRESULT hr = CoCreateInstance(kClsidWicImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic));
        ComPtr<IWICStream> stream;
        if (SUCCEEDED(hr))
        {
            hr = wic->CreateStream(&stream);
        }
        if (SUCCEEDED(hr))
        {
            hr = stream->InitializeFromFilename(path.c_str(), GENERIC_WRITE);
        }
        ComPtr<IWICBitmapEncoder> encoder;
        if (SUCCEEDED(hr))
        {
            hr = wic->CreateEncoder(jpeg ? kContainerFormatJpeg : kContainerFormatPng, nullptr, &encoder);
        }
        if (SUCCEEDED(hr))
        {
            hr = encoder->Initialize(stream.Get(), WICBitmapEncoderNoCache);
        }
        ComPtr<IWICBitmapFrameEncode> frame;
        ComPtr<IPropertyBag2> options;
        if (SUCCEEDED(hr))
        {
            hr = encoder->CreateNewFrame(&frame, &options);
        }
        if (SUCCEEDED(hr) && jpeg)
        {
            PROPBAG2 option = {};
            option.pstrName = const_cast<LPOLESTR>(L"ImageQuality");
            VARIANT quality;
            VariantInit(&quality);
            quality.vt = VT_R4;
            quality.fltVal = 0.95f;
            hr = options->Write(1, &option, &quality);
        }
        if (SUCCEEDED(hr))
        {
            hr = frame->Initialize(options.Get());
        }
        if (SUCCEEDED(hr))
        {
            hr = frame->SetSize(image.width, image.height);
        }
        WICPixelFormatGUID format = kWicPixelFormat24bppBGR;
        if (SUCCEEDED(hr))
        {
            hr = frame->SetPixelFormat(&format);
        }
        if (SUCCEEDED(hr) && format != kWicPixelFormat24bppBGR)
        {
            hr = WINCODEC_ERR_UNSUPPORTEDPIXELFORMAT;
        }
        if (SUCCEEDED(hr))
        {
            hr = frame->WritePixels(image.height, image.width * 3, static_cast<UINT>(image.bgr.size()),
                const_cast<BYTE*>(image.bgr.data()));
        }
        if (SUCCEEDED(hr))
        {
            hr = frame->Commit();
        }
        if (SUCCEEDED(hr))
        {
            hr = encoder->Commit();
        }
        return hr;
    }

    void save(Image image, int number, bool jpeg)
    {
        const char* extension = jpeg ? "jpg" : "png";
        const std::string name = Fmt::format("Capture\\shot{:04}.{}", number, extension);
        const std::wstring path(name.begin(), name.end());
        const auto start = std::chrono::steady_clock::now();
        const HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        const HRESULT hr = encode(image, path, jpeg);
        if (SUCCEEDED(com))
        {
            CoUninitialize();
        }
        if (FAILED(hr))
        {
            DeleteFileW(path.c_str());
            LOG("Screenshot: writing {} failed ({:08x})", name, static_cast<uint32_t>(hr));
            g_saved = kFailed;
            return;
        }
        g_savedJpeg = jpeg;
        g_saved = number;
        LOG("Screenshot: {} ({}x{}, {} ms)", name, image.width, image.height,
            std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count());
    }

    // Copies the whole back buffer and saves it on a worker thread. False if its format is not one this handles
    // (the game's own capture runs then).
    bool screenshot(IDirectDrawSurface7* back)
    {
        DDSURFACEDESC2 desc = {};
        desc.dwSize = sizeof(desc);
        if (!back || FAILED(back->Lock(nullptr, &desc, DDLOCK_WAIT | DDLOCK_READONLY, nullptr)))
        {
            LOG("Screenshot: the back buffer could not be read: left to the game");
            return false;
        }
        const DDPIXELFORMAT& pf = desc.ddpfPixelFormat;
        const bool bgrx = pf.dwRBitMask == 0xFF0000 && pf.dwGBitMask == 0xFF00 && pf.dwBBitMask == 0xFF;
        const bool rgbx = pf.dwRBitMask == 0xFF && pf.dwGBitMask == 0xFF00 && pf.dwBBitMask == 0xFF0000;
        if (pf.dwRGBBitCount != 32 || !(bgrx || rgbx))
        {
            back->Unlock(nullptr);
            LOG("Screenshot: back buffer format {} bits, masks {:x} {:x} {:x}: left to the game", pf.dwRGBBitCount,
                pf.dwRBitMask, pf.dwGBitMask, pf.dwBBitMask);
            return false;
        }
        const int number = reserveNumber();
        if (number < 0)
        {
            back->Unlock(nullptr);
            LOG("Screenshot: Capture\\shot0000 .. shot9999 are all taken");
            return true;
        }
        Image image;
        image.width = desc.dwWidth;
        image.height = desc.dwHeight;
        image.bgr.resize(static_cast<size_t>(image.width) * 3 * image.height);
        const int blue = bgrx ? 0 : 2, red = 2 - blue;
        const auto* bits = static_cast<const uint8_t*>(desc.lpSurface);
        uint8_t* out = image.bgr.data();
        for (UINT y = 0; y < image.height; ++y)
        {
            const uint8_t* in = bits + static_cast<ptrdiff_t>(y) * desc.lPitch;
            for (UINT x = 0; x < image.width; ++x, in += 4, out += 3)
            {
                out[0] = in[blue];
                out[1] = in[1];
                out[2] = in[red];
            }
        }
        back->Unlock(nullptr);
        std::thread(save, std::move(image), number, Config::screenshot.jpeg).detach();
        return true;
    }

    // One frame is a screenshot: taken by the next flip without the game's capture, which would put its clocks in
    // video capture mode for that flip. More frames are the game's video capture, which nothing in the game starts.
    void __fastcall hookStartCapture(dxDriver7* self, void* edx, int frames)
    {
        if (frames == 1)
        {
            g_requested.store(true, std::memory_order_relaxed);
            return;
        }
        g_origStartCapture(self, edx, frames);
    }
}

bool Screenshot::write(const std::wstring& path, unsigned width, unsigned height, std::vector<uint8_t> bgr, bool jpeg)
{
    Image image;
    image.width = width;
    image.height = height;
    image.bgr = std::move(bgr);
    const HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    const HRESULT hr = encode(image, path, jpeg);
    if (SUCCEEDED(com))
    {
        CoUninitialize();
    }
    return SUCCEEDED(hr);
}

void Screenshot::beforeFlip(dxDriver7* driver)
{
    if (std::exchange(g_due, false) && !screenshot(driver->back))
    {
        g_origStartCapture(driver, nullptr, 1);     // this flip takes it
    }
    // The frame drawn next is taken, not this one: it has the cursor.
    g_due = g_requested.exchange(false, std::memory_order_relaxed);
}

bool Screenshot::hidesCursor() { return g_due; }

void Screenshot::draw(IDirect3DDevice7* device)
{
    static std::wstring s_line;
    static ULONGLONG s_until = 0;
    const ULONGLONG now = GetTickCount64();
    if (const int saved = g_saved.exchange(kNone); saved != kNone)
    {
        wchar_t file[32] = {}, line[128] = {};
        swprintf_s(file, L"shot%04d.%s", saved, g_savedJpeg ? L"jpg" : L"png");
        swprintf_s(line, OwnText::get(OwnText::Id::shotSaved), file);
        s_line = saved == kFailed ? OwnText::get(OwnText::Id::shotFailed) : line;
        constexpr ULONGLONG kShown = 2500;
        s_until = now + kShown;
    }
    if (now < s_until && !g_due && !s_line.empty())
    {
        constexpr uint16_t kFont = 1;
        constexpr int kLeft = 14, kTop = 12;
        UiDraw::text(device, kFont, kLeft + 1, kTop + 1, s_line.c_str(), 0xFF000000);
        UiDraw::text(device, kFont, kLeft, kTop, s_line.c_str(), 0xFFFFFFFF);
    }
}

void Screenshot::install()
{
    Patch::hook(g_origStartCapture, Addr::dxDriver7_startCapture, &hookStartCapture, "dxDriver7::startCapture");
}

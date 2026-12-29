#include "ddraw9/model_texture.h"

#include "log.h"

#include <windows.h>

#include <algorithm>
#include <condition_variable>
#include <cstring>
#include <deque>
#include <mutex>
#include <thread>

namespace DDraw9
{
    namespace
    {
        struct Queue
        {
            std::mutex mutex;
            std::condition_variable wake;
            std::deque<std::shared_ptr<ModelTexture::Job>> jobs;
            bool running = false;
        };
        // Never destroyed: the thread runs until the process ends.
        Queue& queue()
        {
            static Queue* s_queue = new Queue;
            return *s_queue;
        }

        void work()
        {
            SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
            Queue& q = queue();
            for (;;)
            {
                std::shared_ptr<ModelTexture::Job> job;
                {
                    std::unique_lock lock(q.mutex);
                    q.wake.wait(lock, [&] { return !q.jobs.empty(); });
                    job = std::move(q.jobs.front());
                    q.jobs.pop_front();
                }
                // Only the queue had it: its texture is gone.
                if (job.use_count() > 1)
                {
                    ModelTexture::make(*job);
                    job->done.store(true, std::memory_order_release);
                }
            }
        }

        constexpr int kChannels = 4;
        int part(uint32_t pixel, int channel) { return static_cast<int>(pixel >> (8 * channel) & 0xFF); }

        // Each pixel with its eight neighbors, those that differ by one step at most.
        void even(const std::vector<uint32_t>& in, ModelTexture::Level& out, const int (&step)[kChannels])
        {
            const int width = static_cast<int>(out.width), height = static_cast<int>(out.height);
            for (int y = 0; y < height; ++y)
            {
                for (int x = 0; x < width; ++x)
                {
                    const uint32_t own = in[static_cast<size_t>(y) * width + x];
                    if (own >> 24 == 0)
                    {
                        out.pixels[static_cast<size_t>(y) * width + x] = own;
                        continue;
                    }
                    constexpr int kOwn = 2;
                    int sums[3] = {part(own, 0) * kOwn, part(own, 1) * kOwn, part(own, 2) * kOwn}, count = kOwn;
                    for (int v = std::max(y - 1, 0); v <= std::min(y + 1, height - 1); ++v)
                    {
                        for (int u = std::max(x - 1, 0); u <= std::min(x + 1, width - 1); ++u)
                        {
                            const uint32_t other = in[static_cast<size_t>(v) * width + u];
                            if ((u == x && v == y) || other >> 24 == 0 || std::abs(part(other, 0) - part(own, 0)) > step[0] ||
                                std::abs(part(other, 1) - part(own, 1)) > step[1] || std::abs(part(other, 2) - part(own, 2)) > step[2])
                            {
                                continue;
                            }
                            for (int c = 0; c < 3; ++c)
                            {
                                sums[c] += part(other, c);
                            }
                            ++count;
                        }
                    }
                    uint32_t made = own & 0xFF000000;
                    for (int c = 0; c < 3; ++c)
                    {
                        made |= static_cast<uint32_t>((sums[c] + count / 2) / count) << (8 * c);
                    }
                    out.pixels[static_cast<size_t>(y) * width + x] = made;
                }
            }
        }

        // Half the size. What is see-through has no color of its own to give.
        ModelTexture::Level half(const ModelTexture::Level& in)
        {
            ModelTexture::Level out{std::max(in.width / 2, 1u), std::max(in.height / 2, 1u), {}};
            out.pixels.resize(static_cast<size_t>(out.width) * out.height);
            for (uint32_t y = 0; y < out.height; ++y)
            {
                const uint32_t* rows[2] = {&in.pixels[static_cast<size_t>(std::min(2 * y, in.height - 1)) * in.width],
                    &in.pixels[static_cast<size_t>(std::min(2 * y + 1, in.height - 1)) * in.width]};
                for (uint32_t x = 0; x < out.width; ++x)
                {
                    const uint32_t left = std::min(2 * x, in.width - 1), right = std::min(2 * x + 1, in.width - 1);
                    const uint32_t four[4] = {rows[0][left], rows[0][right], rows[1][left], rows[1][right]};
                    uint32_t alpha = 0, sums[3] = {}, plain[3] = {};
                    for (const uint32_t pixel : four)
                    {
                        const uint32_t a = pixel >> 24;
                        alpha += a;
                        for (int c = 0; c < 3; ++c)
                        {
                            sums[c] += static_cast<uint32_t>(part(pixel, c)) * a;
                            plain[c] += static_cast<uint32_t>(part(pixel, c));
                        }
                    }
                    uint32_t made = (alpha + 2) / 4 << 24;
                    for (int c = 0; c < 3; ++c)
                    {
                        made |= (alpha ? (sums[c] + alpha / 2) / alpha : plain[c] / 4) << (8 * c);
                    }
                    out.pixels[static_cast<size_t>(y) * out.width + x] = made;
                }
            }
            return out;
        }

        // One step of a channel with these bits, in 0 to 255.
        int stepOf(DWORD mask)
        {
            int bits = 0;
            for (; mask; mask &= mask - 1)
            {
                ++bits;
            }
            return bits == 0 || bits >= 8 ? 0 : (255 + ((1 << bits) - 2)) / ((1 << bits) - 1);
        }
    }

    bool ModelTexture::suits(d9::D3DFORMAT format, uint32_t width, uint32_t height)
    {
        constexpr uint32_t kLeast = 16, kMost = 1024;
        const auto power = [](uint32_t size) { return size >= kLeast && size <= kMost && (size & (size - 1)) == 0; };
        return power(width) && power(height) && (format == d9::D3DFMT_A4R4G4B4 || format == d9::D3DFMT_X4R4G4B4 || format == d9::D3DFMT_R5G6B5 ||
            format == d9::D3DFMT_A1R5G5B5 || format == d9::D3DFMT_X1R5G5B5 || format == d9::D3DFMT_A8R8G8B8 || format == d9::D3DFMT_X8R8G8B8);
    }

    void ModelTexture::make(Job& job)
    {
        const Format::Rgb rgb(job.format);
        const size_t count = static_cast<size_t>(job.width) * job.height;
        std::vector<uint32_t> own(count);
        for (size_t i = 0; i < count; ++i)
        {
            own[i] = rgb.toArgb(rgb.read(job.source.data() + i * rgb.bytes()));
        }
        job.source = {};
        const int step[kChannels] = {stepOf(job.format.dwBBitMask), stepOf(job.format.dwGBitMask), stepOf(job.format.dwRBitMask), 0};
        Level first{job.width, job.height, {}};
        if (step[0] || step[1] || step[2])
        {
            first.pixels.resize(count);
            even(own, first, step);
        }
        else
        {
            first.pixels = std::move(own);
        }
        job.levels.push_back(std::move(first));
        // Down to an eighth: smaller ones would mix the parts of a body that lie side by side in its picture.
        constexpr size_t kLevels = 4;
        constexpr uint32_t kLeast = 8;
        while (job.levels.size() < kLevels && job.levels.back().width > kLeast && job.levels.back().height > kLeast)
        {
            job.levels.push_back(half(job.levels.back()));
        }
    }

    std::shared_ptr<ModelTexture::Job> ModelTexture::start(const uint8_t* bits, int pitch, uint32_t width, uint32_t height, d9::D3DFORMAT format)
    {
        auto job = std::make_shared<Job>();
        job->width = width;
        job->height = height;
        job->format = Format::toPixelFormat(format);
        const size_t row = Format::pitch(format, width);
        job->source.resize(row * height);
        for (uint32_t y = 0; y < height; ++y)
        {
            std::memcpy(job->source.data() + y * row, bits + static_cast<ptrdiff_t>(y) * pitch, row);
        }
        Queue& q = queue();
        {
            std::scoped_lock lock(q.mutex);
            q.jobs.push_back(job);
            if (!q.running)
            {
                q.running = true;
                std::thread(work).detach();
                LOG("Direct3D 9: textures of 3D models in 32 bits with smaller sizes: on");
            }
        }
        q.wake.notify_one();
        return job;
    }

    d9::IDirect3DTexture9* ModelTexture::upload(d9::IDirect3DDevice9Ex* device, const Job& job)
    {
        const UINT levels = static_cast<UINT>(job.levels.size());
        d9::IDirect3DTexture9* sys = nullptr;
        d9::IDirect3DTexture9* gpu = nullptr;
        HRESULT hr = device->CreateTexture(job.width, job.height, levels, 0, d9::D3DFMT_A8R8G8B8, d9::D3DPOOL_SYSTEMMEM, &sys, nullptr);
        for (UINT i = 0; i < levels && SUCCEEDED(hr); ++i)
        {
            const Level& level = job.levels[i];
            d9::D3DLOCKED_RECT locked = {};
            hr = sys->LockRect(i, &locked, nullptr, 0);
            for (uint32_t y = 0; y < level.height && SUCCEEDED(hr); ++y)
            {
                std::memcpy(static_cast<uint8_t*>(locked.pBits) + static_cast<ptrdiff_t>(y) * locked.Pitch, &level.pixels[static_cast<size_t>(y) * level.width],
                    level.width * sizeof(uint32_t));
            }
            if (SUCCEEDED(hr))
            {
                sys->UnlockRect(i);
            }
        }
        if (SUCCEEDED(hr))
        {
            hr = device->CreateTexture(job.width, job.height, levels, 0, d9::D3DFMT_A8R8G8B8, d9::D3DPOOL_DEFAULT, &gpu, nullptr);
        }
        if (SUCCEEDED(hr) && FAILED(hr = device->UpdateTexture(sys, gpu)))
        {
            gpu->Release();
            gpu = nullptr;
        }
        if (sys)
        {
            sys->Release();
        }
        if (FAILED(hr))
        {
            static bool s_told = false;
            if (!s_told)
            {
                s_told = true;
                LOG("Direct3D 9: a {}x{} model texture failed ({:08x}), the game's own is drawn", job.width, job.height, static_cast<uint32_t>(hr));
            }
        }
        return SUCCEEDED(hr) ? gpu : nullptr;
    }
}

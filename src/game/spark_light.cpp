#include "game/spark_light.h"

#include "game/resolution.h"

#include <windows.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <optional>
#include <unordered_map>
#include <vector>

namespace
{
    struct Color
    {
        float part[3] = {};

        void add(const Color& other, float times)
        {
            for (int c = 0; c < 3; ++c)
            {
                part[c] += other.part[c] * times;
            }
        }
        float most() const { return std::max({part[0], part[1], part[2]}); }
    };
    // Where it is over the ground, and what it gives.
    struct Spark
    {
        float x, y;
        Color color;
    };
    bool g_on = false;
    std::vector<Spark> g_sparks;
    // The glow of the item being drawn: its parts so far, each as much as it weighs.
    struct Glow
    {
        Spark sum{};
        float weight = 0.0f;
    };
    std::optional<Glow> g_glow;

    // --- A texture's color, all in all, looked at again every some seconds: the game uses its surfaces again for other pictures. ---

    struct Mean
    {
        Color plain, byAlpha;
        DWORD seen = 0;
    };
    std::unordered_map<IDirectDrawSurface7*, Mean> g_means;

    void look(IDirectDrawSurface7* texture, Mean& mean)
    {
        mean.plain = mean.byAlpha = {};
        DDSURFACEDESC2 desc{};
        desc.dwSize = sizeof(desc);
        if (FAILED(texture->Lock(nullptr, &desc, DDLOCK_READONLY | DDLOCK_WAIT, nullptr)))
        {
            return;
        }
        const DDPIXELFORMAT& format = desc.ddpfPixelFormat;
        const DWORD bytes = format.dwRGBBitCount / 8;
        if ((format.dwFlags & DDPF_RGB) && (bytes == 2 || bytes == 4))
        {
            const DWORD masks[3] = {format.dwRBitMask, format.dwGBitMask, format.dwBBitMask}, alphaMask = format.dwRGBAlphaBitMask;
            constexpr DWORD kEach = 4;
            uint32_t count = 0;
            for (DWORD y = kEach / 2; y < desc.dwHeight; y += kEach)
            {
                const auto* row = static_cast<const uint8_t*>(desc.lpSurface) + static_cast<ptrdiff_t>(y) * desc.lPitch;
                for (DWORD x = kEach / 2; x < desc.dwWidth; x += kEach, ++count)
                {
                    uint32_t pixel = 0;
                    std::memcpy(&pixel, row + x * bytes, bytes);
                    Color color;
                    for (int c = 0; c < 3; ++c)
                    {
                        color.part[c] = masks[c] ? static_cast<float>(pixel & masks[c]) / static_cast<float>(masks[c]) : 0.0f;
                    }
                    mean.plain.add(color, 1.0f);
                    mean.byAlpha.add(color, alphaMask ? static_cast<float>(pixel & alphaMask) / static_cast<float>(alphaMask) : 1.0f);
                }
            }
            for (Color* sum : {&mean.plain, &mean.byAlpha})
            {
                for (float& part : sum->part)
                {
                    part /= static_cast<float>(std::max(count, 1u));
                }
            }
        }
        texture->Unlock(nullptr);
    }

    Color meanOf(IDirectDrawSurface7* texture, bool byAlpha)
    {
        constexpr DWORD kAgain = 3000;
        constexpr size_t kMost = 2000;
        if (!texture)
        {
            return {{1.0f, 1.0f, 1.0f}};
        }
        if (g_means.size() > kMost)
        {
            g_means.clear();
        }
        Mean& mean = g_means[texture];
        const DWORD now = GetTickCount();
        if (mean.seen == 0 || now - mean.seen > kAgain)
        {
            mean.seen = now | 1;
            look(texture, mean);
        }
        return byAlpha ? mean.byAlpha : mean.plain;
    }

    // --- The light on the ground: squares of the models' plane, each as bright as it is by now. ---

    constexpr float kCell = 40.0f;
    constexpr int kReach = 5;                   // cells a spark shines
    constexpr float kLeast = 1.0f / 255.0f;     // the faintest that shows
    struct Window
    {
        int left = 0, top = 0, wide = 0, high = 0;

        bool operator==(const Window&) const = default;
        bool has(int x, int y) const { return x >= left && y >= top && x < left + wide && y < top + high; }
        size_t at(int x, int y) const { return static_cast<size_t>(y - top) * wide + (x - left); }
        size_t size() const { return static_cast<size_t>(wide) * high; }
    };
    Window g_window;
    std::vector<Color> g_light;
    bool g_dark = true;

    // The part of the plane on the screen, and what can shine into it.
    Window windowOf(const ModelCamera& camera)
    {
        const float x0 = -camera.m[3][0] / camera.m[0][0], x1 = (Resolution::width() - camera.m[3][0]) / camera.m[0][0];
        const float y0 = -camera.m[3][1] / camera.m[1][1], y1 = (Resolution::height() - camera.m[3][1]) / camera.m[1][1];
        const auto cell = [](float place) { return static_cast<int>(std::floor(place / kCell)); };
        Window window;
        window.left = cell(std::min(x0, x1)) - kReach - 1;
        window.top = cell(std::min(y0, y1)) - kReach - 1;
        window.wide = cell(std::max(x0, x1)) + kReach + 2 - window.left;
        window.high = cell(std::max(y0, y1)) + kReach + 2 - window.top;
        return window;
    }

    void moveTo(const Window& window)
    {
        if (window == g_window)
        {
            return;
        }
        std::vector<Color> moved(window.size());
        const int left = std::max(window.left, g_window.left), right = std::min(window.left + window.wide, g_window.left + g_window.wide);
        const int bottom = std::min(window.top + window.high, g_window.top + g_window.high);
        for (int y = std::max(window.top, g_window.top); y < bottom && left < right; ++y)
        {
            std::copy_n(&g_light[g_window.at(left, y)], right - left, &moved[window.at(left, y)]);
        }
        g_light = std::move(moved);
        g_window = window;
    }

    // Each spark's color in the four cells around it, then spread over the cells it reaches, along x and along y.
    const std::vector<Color>& gathered()
    {
        static std::vector<Color> s_cells, s_across;
        s_cells.assign(g_window.size(), {});
        int left = g_window.left + g_window.wide, right = g_window.left - 1, top = g_window.top + g_window.high, bottom = g_window.top - 1;
        for (const Spark& spark : g_sparks)
        {
            const float x = spark.x / kCell - 0.5f, y = spark.y / kCell - 0.5f;
            const int cx = static_cast<int>(std::floor(x)), cy = static_cast<int>(std::floor(y));
            const float px = x - static_cast<float>(cx), py = y - static_cast<float>(cy);
            if (!g_window.has(cx, cy) || !g_window.has(cx + 1, cy + 1))
            {
                continue;
            }
            s_cells[g_window.at(cx, cy)].add(spark.color, (1 - px) * (1 - py));
            s_cells[g_window.at(cx + 1, cy)].add(spark.color, px * (1 - py));
            s_cells[g_window.at(cx, cy + 1)].add(spark.color, (1 - px) * py);
            s_cells[g_window.at(cx + 1, cy + 1)].add(spark.color, px * py);
            left = std::min(left, cx), right = std::max(right, cx + 1), top = std::min(top, cy), bottom = std::max(bottom, cy + 1);
        }
        if (left > right)
        {
            return s_cells;
        }
        constexpr std::array<float, kReach + 1> kShare = {1.0f, 0.88f, 0.61f, 0.32f, 0.135f, 0.03f};
        const int x0 = std::max(left - kReach, g_window.left), x1 = std::min(right + kReach, g_window.left + g_window.wide - 1);
        const int y0 = std::max(top - kReach, g_window.top), y1 = std::min(bottom + kReach, g_window.top + g_window.high - 1);
        s_across.assign(g_window.size(), {});
        for (int y = top; y <= bottom; ++y)
        {
            for (int x = left; x <= right; ++x)
            {
                const Color& from = s_cells[g_window.at(x, y)];
                if (from.most() <= 0.0f)
                {
                    continue;
                }
                for (int to = std::max(x - kReach, x0); to <= std::min(x + kReach, x1); ++to)
                {
                    s_across[g_window.at(to, y)].add(from, kShare[std::abs(to - x)]);
                }
            }
        }
        s_cells.assign(g_window.size(), {});
        for (int y = top; y <= bottom; ++y)
        {
            for (int to = std::max(y - kReach, y0); to <= std::min(y + kReach, y1); ++to)
            {
                const float share = kShare[std::abs(to - y)];
                for (int x = x0; x <= x1; ++x)
                {
                    s_cells[g_window.at(x, to)].add(s_across[g_window.at(x, y)], share);
                }
            }
        }
        return s_cells;
    }
}

void SparkLight::start()
{
    g_on = true;
}

void SparkLight::drawn(IDirect3DDevice7* device, const void* vertices, uint32_t count)
{
    constexpr size_t kMost = 20000;
    if (!g_on || !vertices || g_sparks.size() > kMost)
    {
        return;
    }
    // What is added to the picture shines. Smoke, blood and signs are laid over it and do not; poison is as well, and does: it is the green one.
    DWORD blended = 0, from = 0, to = 0;
    device->GetRenderState(D3DRENDERSTATE_ALPHABLENDENABLE, &blended);
    device->GetRenderState(D3DRENDERSTATE_SRCBLEND, &from);
    device->GetRenderState(D3DRENDERSTATE_DESTBLEND, &to);
    const bool byAlpha = from == D3DBLEND_SRCALPHA, over = to == D3DBLEND_INVSRCALPHA;
    if (!blended || !(over ? byAlpha : to == D3DBLEND_ONE && (byAlpha || from == D3DBLEND_ONE)))
    {
        return;
    }
    IDirectDrawSurface7* texture = nullptr;
    device->GetTexture(0, &texture);
    const Color mean = meanOf(texture, byAlpha);
    if (texture)
    {
        texture->Release();
    }
    D3DMATRIX world;
    if (mean.most() <= 0.0f || FAILED(device->GetTransform(D3DTRANSFORMSTATE_WORLD, &world)))
    {
        return;
    }
    const auto* corners = static_cast<const D3DLVERTEX*>(vertices);
    for (uint32_t i = 0; i + 4 <= count; i += 4)
    {
        D3DVECTOR place[4];
        float color[3] = {};
        for (int k = 0; k < 4; ++k)
        {
            const D3DLVERTEX& corner = corners[i + k];
            place[k] = {corner.x * world._11 + corner.y * world._21 + corner.z * world._31 + world._41,
                corner.x * world._12 + corner.y * world._22 + corner.z * world._32 + world._42,
                corner.x * world._13 + corner.y * world._23 + corner.z * world._33 + world._43};
            const float alpha = byAlpha ? static_cast<float>(corner.color >> 24) / 255.0f : 1.0f;
            for (int c = 0; c < 3; ++c)
            {
                color[c] += static_cast<float>(corner.color >> (16 - 8 * c) & 0xFF) / (4.0f * 255.0f) * alpha;
            }
        }
        for (int c = 0; c < 3; ++c)
        {
            color[c] *= mean.part[c];
        }
        if (over)
        {
            constexpr float kGreener = 1.15f, kGray = 0.65f, kFumes = 0.35f;
            const float gray = std::min(color[0], color[2]);
            if (color[1] < color[0] * kGreener || color[1] < color[2] * kGreener || gray > color[1] * kGray)
            {
                continue;
            }
            for (float& part : color)
            {
                part = (part - gray) * kFumes;
            }
        }
        // Half the diagonals' cross product; as a strip or as a fan, of which the wrong one has none.
        const auto area = [&](int a, int b, int c, int d)
        {
            const float x1 = place[b].x - place[a].x, y1 = place[b].y - place[a].y, z1 = place[b].z - place[a].z;
            const float x2 = place[d].x - place[c].x, y2 = place[d].y - place[c].y, z2 = place[d].z - place[c].z;
            const float x = y1 * z2 - z1 * y2, y = z1 * x2 - x1 * z2, z = x1 * y2 - y1 * x2;
            return std::sqrt(x * x + y * y + z * z) / 2.0f;
        };
        constexpr float kLargest = 150.0f * 150.0f, kFull = 3200.0f, kHalfAt = 110.0f;
        const float size = std::min(std::max(area(0, 3, 1, 2), area(0, 2, 1, 3)), kLargest);
        const float up = std::max((place[0].z + place[1].z + place[2].z + place[3].z) / 4.0f, 0.0f) / kHalfAt;
        const float gives = size / kFull / (1.0f + up * up);
        Spark spark{(place[0].x + place[1].x + place[2].x + place[3].x) / 4.0f, (place[0].y + place[1].y + place[2].y + place[3].y) / 4.0f, {}};
        if (g_glow)
        {
            const float weight = size * std::max({color[0], color[1], color[2]});
            g_glow->sum.x += spark.x * weight;
            g_glow->sum.y += spark.y * weight;
            g_glow->sum.color.add({{color[0], color[1], color[2]}}, size);
            g_glow->weight += weight;
            continue;
        }
        for (int c = 0; c < 3; ++c)
        {
            spark.color.part[c] = color[c] * gives;
        }
        if (spark.color.most() > 0.0f)
        {
            g_sparks.push_back(spark);
        }
    }
}

void SparkLight::itemBegins()
{
    g_glow.emplace();
}

void SparkLight::itemEnds(float strong)
{
    constexpr float kWhole = 1.0f;       // a fire blade's glow weighs 3
    if (const Glow glow = g_glow.value_or(Glow{}); glow.weight > 0.0f)
    {
        // Blue and violet look darker than red and green: more of them.
        const auto& [red, green, blue] = glow.sum.color.part;
        const float most = glow.sum.color.most(), seems = (0.3f * red + 0.59f * green + 0.11f * blue) / most;
        Spark spark{glow.sum.x / glow.weight, glow.sum.y / glow.weight, {}};
        spark.color.add(glow.sum.color, strong * std::min(glow.weight / kWhole, 1.0f) * (2.0f - seems) / most);
        g_sparks.push_back(spark);
    }
    g_glow.reset();
}

void SparkLight::lit(const D3DLIGHT7& light)
{
    constexpr float kRange = 200.0f, kGives = 2.0f, kMostTimes = 2.0f;      // most have this range
    const float times = kGives * std::min(light.dvRange / kRange, kMostTimes);
    g_sparks.push_back({light.dvPosition.x, light.dvPosition.y, {{light.dcvDiffuse.r * times, light.dcvDiffuse.g * times, light.dcvDiffuse.b * times}}});
}

void SparkLight::gather(const ModelCamera& camera, float passed)
{
    if ((g_sparks.empty() && g_dark) || camera.m[0][0] == 0.0f || camera.m[1][1] == 0.0f)
    {
        g_sparks.clear();
        return;
    }
    moveTo(windowOf(camera));
    const std::vector<Color>& target = gathered();
    g_sparks.clear();
    // It comes fast and goes slowly, so sparks that flicker give a steady light.
    constexpr float kComes = 14.0f, kGoes = 5.0f;
    const float comes = 1.0f - std::exp(-kComes * passed), goes = 1.0f - std::exp(-kGoes * passed);
    g_dark = true;
    for (size_t i = 0; i < g_light.size(); ++i)
    {
        Color& now = g_light[i];
        for (int c = 0; c < 3; ++c)
        {
            now.part[c] += (target[i].part[c] - now.part[c]) * (target[i].part[c] > now.part[c] ? comes : goes);
        }
        if (now.most() < kLeast)
        {
            now = {};
            continue;
        }
        g_dark = false;
    }
}

void SparkLight::add(const ModelCamera& camera, float strong, QuadBatch& batch)
{
    if (g_dark)
    {
        return;
    }
    static std::vector<uint32_t> s_colors;
    s_colors.assign(g_light.size(), 0);
    for (size_t i = 0; i < g_light.size(); ++i)
    {
        const Color& now = g_light[i];
        const float most = now.most();
        if (most < kLeast)
        {
            continue;
        }
        // Many sparks in one place: never much brighter, and in the same color, a little stronger than theirs (most are nearly white).
        constexpr float kVivid = 1.6f;
        const float held = strong * (1.0f - std::exp(-most)) / most, gray = (now.part[0] + now.part[1] + now.part[2]) / 3.0f;
        for (int c = 0; c < 3; ++c)
        {
            const float part = gray + (now.part[c] - gray) * kVivid;
            s_colors[i] |= static_cast<uint32_t>(std::clamp(part * held, 0.0f, 1.0f) * 255.0f) << (16 - 8 * c);
        }
    }
    const auto corner = [&](int x, int y)
    {
        const QuadBatch::Point p = camera((static_cast<float>(x) + 0.5f) * kCell, (static_cast<float>(y) + 0.5f) * kCell, 0.0f);
        return QuadBatch::Vertex{p.x, p.y, 0.0f, 1.0f, 0xFF000000 | s_colors[g_window.at(x, y)], 0.0f, 0.0f};
    };
    for (int y = g_window.top; y + 1 < g_window.top + g_window.high; ++y)
    {
        for (int x = g_window.left; x + 1 < g_window.left + g_window.wide; ++x)
        {
            const size_t at = g_window.at(x, y);
            if (s_colors[at] || s_colors[at + 1] || s_colors[at + g_window.wide] || s_colors[at + g_window.wide + 1])
            {
                batch.add(corner(x, y), corner(x + 1, y), corner(x, y + 1), corner(x + 1, y + 1));
            }
        }
    }
}

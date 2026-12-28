#include "game/save_hero.h"

#include "game/language.h"
#include "game/ui_draw.h"
#include "config/ui.h"
#include "log.h"
#include "patch.h"
#include "sacred/address.h"
#include "sacred/ui.h"
#include "sig.h"

#include <windows.h>
#include <ddraw.h>
#include <d3d.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <mutex>
#include <string>
#include <type_traits>

namespace
{
    using namespace Sacred;

    // The figure (cUI_NetGranny, 634h bytes): made by 006F0A30 (thiscall (its place)), dressed by 006F4E60 (thiscall (the record, a place and
    // an angle for the heroes' screen)); its table's 13th function takes the time that has passed, the 18th draws it (device, whether it is
    // lit, whether with its name). With +53Dh 0 it stands in the interface's plane, as large as +630h says,
    // and with +53Fh in its own light.
    constexpr size_t kSize = 0x634, kInScreen = 0x53D, kLit = 0x53F, kSizeAt = 0x630, kStep = 12, kDraw = 17, kRecord = 0x22C;
    constexpr size_t kNameLength = 64;
    constexpr uint32_t kRecordPart = 0xC3;          // of a save's file, and of a hero's
    Thiscall<void*(void* figure, UiRect place)> g_make{};
    Thiscall<uint32_t(void* figure, const void* record, float x, float y, float z, float angle)> g_dress{};
    // The animations: the scene of all models (00401660: its handle at +8), moved on by GrannyAdvanceTime, which the game does not call while its
    // clock stands, as it does while this window is open.
    Cdecl<const uint8_t*()> g_models{};
    // The figure's own animation (12 bytes at +2ECh, as Granny's functions take it; they answer 0 when all is well), and the number of its
    // start time.
    struct Animation
    {
        uint32_t part[3];
    };
    constexpr size_t kAnimation = 0x2EC;
    constexpr uint32_t kStart = 0;
    int(__stdcall* g_advance)(void* scene, double seconds) = nullptr;
    int(__stdcall* g_get)(Animation animation, uint32_t what, double* value) = nullptr;
    int(__stdcall* g_set)(Animation animation, uint32_t what, double value) = nullptr;
    const Sig::Entry kSigs[] = {
        {"heroFigureModels", "53 E8 ?? ?? ?? ?? 8B F8 E8 ?? ?? ?? ?? 89 44 24 74 E8 ?? ?? ?? ?? 8B D8", 2, Sig::Take::Rel32, &g_models},
        {"heroFigure", "6A FF 68 ?? ?? ?? ?? 64 A1 00 00 00 00 50 64 89 25 00 00 00 00 83 EC 08 53 55 56 57 33 DB 6A 05 53 8B F1 83 EC 0C 8D 44 24 3C 8B CC "
                       "89 64 24 28", 0, Sig::Take::Match, &g_make},
        {"heroFigureDress", "53 8B D9 55 B9 ?? ?? ?? ?? E8 ?? ?? ?? ?? 8B 6C 24 0C 85 ED 0F 84 ?? ?? ?? ?? 56 57 8D BB FC 02 00 00", 0, Sig::Take::Match,
            &g_dress},
    };
    bool g_ready = false;

    // --- What stands around it, over the window's buttons (x 776 to 958): the list's own frame, of the game's pieces, which the two skins
    // share by number. ---

    constexpr float kMiddle = 867.0f, kLeft = 745.0f, kTop = 22.0f, kRight = 989.0f, kBottom = 284.0f;
    constexpr float kFeet = 230.0f, kScale = 2.45f;             // where the hero stands, and how large (2.5 as the game makes it)
    constexpr D3DRECT kInside = {760, 38, 974, 270};            // what the frame leaves open
    constexpr uint32_t kWhite = 0xFFFFFFFF;
    constexpr uint16_t kText = 1, kSmall = 7;

    struct Around
    {
        IDirect3DDevice7* device;

        void image(uint32_t number, float left, float top, float right, float bottom) const
        {
            UiDraw::image(device, number, left, top, right, bottom, kWhite);
        }
        // A piece again and again, each about as wide as it is.
        void row(uint32_t number, float left, float top, float right, float height, float width = 31.0f) const
        {
            const int count = std::max(1, static_cast<int>(std::lround((right - left) / width)));
            const float each = (right - left) / static_cast<float>(count);
            for (int i = 0; i < count; ++i)
            {
                image(number, left + each * static_cast<float>(i), top, left + each * static_cast<float>(i + 1), top + height);
            }
        }
        // With the crests in the middle of its upper and lower edge.
        void frame() const
        {
            constexpr float kWide = 40.0f, kHigh = 43.0f, kCrest = 31.0f, kRightSide = 25.0f, kLower = 31.0f, kSide = 31.0f;
            row(311, kLeft + kWide, kTop, kMiddle - kCrest, kHigh);
            row(311, kMiddle + kCrest, kTop, kRight - kWide, kHigh);
            row(313, kLeft + kWide, kBottom - kLower, kMiddle - kCrest, kLower);
            row(313, kMiddle + kCrest, kBottom - kLower, kRight - kWide, kLower);
            image(314, kMiddle - kCrest, kTop, kMiddle, kTop + kHigh);
            image(315, kMiddle, kTop, kMiddle + kCrest, kTop + kHigh);
            image(316, kMiddle - kCrest, kBottom - kHigh, kMiddle, kBottom);
            image(317, kMiddle, kBottom - kHigh, kMiddle + kCrest, kBottom);
            const int count = static_cast<int>(std::lround((kBottom - kTop - 2 * kHigh) / kSide));
            const float each = (kBottom - kTop - 2 * kHigh) / static_cast<float>(count);
            for (int i = 0; i < count; ++i)
            {
                const float y = kTop + kHigh + each * static_cast<float>(i);
                image(310, kLeft, y, kLeft + kWide, y + each);
                image(312, kRight - kRightSide, y, kRight, y + each);
            }
            image(318, kLeft, kTop, kLeft + kWide, kTop + kHigh);
            image(319, kRight - kWide, kTop, kRight, kTop + kHigh);
            image(320, kLeft, kBottom - kHigh, kLeft + kWide, kBottom);
            image(321, kRight - kWide, kBottom - kHigh, kRight, kBottom);
        }
        // The frame's tab and a line of the list, around the middle.
        void tab(float half, float top) const
        {
            image(290, kMiddle - half, top, kMiddle - half + 31, top + 16);
            row(291, kMiddle - half + 31, top, kMiddle + half - 31, 16);
            image(292, kMiddle + half - 31, top, kMiddle + half, top + 16);
        }
        void line(float half, float top) const
        {
            image(332, kMiddle - half, top, kMiddle - half + 31, top + 25);
            row(333, kMiddle - half + 31, top, kMiddle + half - 31, 25, 30.0f);
            image(334, kMiddle + half - 31, top, kMiddle + half, top + 25);
        }
        void text(uint16_t font, int y, const std::wstring& what) const
        {
            UiDraw::text(device, font, static_cast<int>(kMiddle) - UiDraw::textWidth(font, what.c_str()) / 2, y, what.c_str(), kWhite);
        }
        // A patch of light or shade that fades to its rim.
        void glow(float y, float wide, float high, uint32_t color) const
        {
            constexpr int kParts = 40;
            UiDraw::Corner corners[3 * kParts];
            const auto at = [&](int i)
            {
                const float angle = 6.2831853f * static_cast<float>(i) / kParts;
                return UiDraw::Corner{kMiddle + wide * std::cos(angle), y + high * std::sin(angle), 0.0f, 1.0f, color & 0xFFFFFF};
            };
            for (int i = 0; i < kParts; ++i)
            {
                corners[3 * i] = {kMiddle, y, 0.0f, 1.0f, color};
                corners[3 * i + 1] = at(i);
                corners[3 * i + 2] = at(i + 1);
            }
            UiDraw::triangles(device, corners, static_cast<uint32_t>(std::size(corners)));
        }
        void ground() const
        {
            constexpr uint32_t kAbove = 0x98000000, kBelow = 0xC8000000;
            constexpr auto l = static_cast<float>(kInside.x1), t = static_cast<float>(kInside.y1), r = static_cast<float>(kInside.x2), b = static_cast<float>(kInside.y2);
            const UiDraw::Corner corners[] = {{l, t, 0, 1, kAbove}, {r, t, 0, 1, kAbove}, {l, b, 0, 1, kBelow}, {r, t, 0, 1, kAbove}, {r, b, 0, 1, kBelow},
                {l, b, 0, 1, kBelow}};
            UiDraw::triangles(device, corners, static_cast<uint32_t>(std::size(corners)));
        }
        void lightAndShadow() const
        {
            glow(kFeet - 100, 88, 112, Config::ui.classic ? 0x40FFE2A8 : 0x409CC8FF);
            glow(kFeet, 66, 15, 0xC0000000);
        }
        void nameAndLevel(const std::wstring& name, const std::wstring& level) const
        {
            constexpr float kLeast = 62.0f, kMost = 104.0f, kBeside = 16.0f;
            tab(std::clamp(static_cast<float>(UiDraw::textWidth(kSmall, name.c_str())) / 2 + kBeside, kLeast, kMost), 30);
            text(kSmall, 31, name);
            line(kLeast, 237);
            text(kText, 238, Language::text("1070") + L" " + level);        // "Level"
        }
    };

    std::mutex g_lock;                      // the window is drawn by one thread and closed by another
    alignas(16) uint8_t g_memory[kSize];
    bool g_made = false, g_shown = false;
    std::string g_path;
    FILETIME g_written{};
    LARGE_INTEGER g_last{};
    std::wstring g_name, g_level;

    void* entry(size_t index) { return const_cast<void*>((*reinterpret_cast<void* const* const*>(g_memory))[index]); }

    // While it stands, one light as a running game's world leaves it behind, beside the figure's own two: in the main menu there was none, and
    // the hero stood in the dark.
    class Light
    {
    public:
        explicit Light(IDirect3DDevice7* device) : m_device(device)
        {
            for (DWORD i = 0; i < kOurs; ++i)
            {
                BOOL on = FALSE;
                m_on[i] = SUCCEEDED(device->GetLightEnable(i, &on)) && on;
                if (m_on[i])
                {
                    device->LightEnable(i, FALSE);
                }
            }
            D3DLIGHT7 light{};
            light.dltType = D3DLIGHT_DIRECTIONAL;
            light.dcvDiffuse = {1.0f, 1.0f, 1.0f, 1.0f};
            light.dcvAmbient = {0.3f, 0.3f, 0.3f, 1.0f};
            light.dvDirection = {0.3f, -0.3f, -0.9f};
            device->SetLight(kOurs, &light);
            device->LightEnable(kOurs, TRUE);
        }
        ~Light()
        {
            m_device->LightEnable(kOurs, FALSE);
            for (DWORD i = 0; i < kOurs; ++i)
            {
                if (m_on[i])
                {
                    m_device->LightEnable(i, TRUE);
                }
            }
        }
        Light(const Light&) = delete;
        Light& operator=(const Light&) = delete;

    private:
        static constexpr DWORD kOurs = 40;      // past the game's
        IDirect3DDevice7* m_device;
        bool m_on[kOurs]{};
    };

    // What the figure's drawing leaves changed. The game sets its world's view and projection once, not every frame: with the figure's left in
    // their place, everybody and all else in 3D was gone from the world after the window closed.
    class Kept
    {
    public:
        explicit Kept(IDirect3DDevice7* device) : m_device(device)
        {
            for (size_t i = 0; i < std::size(kMatrices); ++i)
            {
                m_hasMatrix[i] = SUCCEEDED(device->GetTransform(kMatrices[i], &m_matrices[i]));
            }
            for (size_t i = 0; i < std::size(kStates); ++i)
            {
                device->GetRenderState(kStates[i], &m_states[i]);
            }
            for (DWORD stage = 0; stage < kStages; ++stage)
            {
                for (size_t i = 0; i < std::size(kFilters); ++i)
                {
                    device->GetTextureStageState(stage, kFilters[i], &m_filters[stage][i]);
                }
            }
        }
        ~Kept()
        {
            for (size_t i = 0; i < std::size(kMatrices); ++i)
            {
                if (m_hasMatrix[i])
                {
                    m_device->SetTransform(kMatrices[i], &m_matrices[i]);
                }
            }
            for (size_t i = 0; i < std::size(kStates); ++i)
            {
                m_device->SetRenderState(kStates[i], m_states[i]);
            }
            for (DWORD stage = 0; stage < kStages; ++stage)
            {
                for (size_t i = 0; i < std::size(kFilters); ++i)
                {
                    m_device->SetTextureStageState(stage, kFilters[i], m_filters[stage][i]);
                }
            }
        }
        Kept(const Kept&) = delete;
        Kept& operator=(const Kept&) = delete;

    private:
        static constexpr D3DTRANSFORMSTATETYPE kMatrices[] = {D3DTRANSFORMSTATE_WORLD, D3DTRANSFORMSTATE_VIEW, D3DTRANSFORMSTATE_PROJECTION};
        static constexpr D3DRENDERSTATETYPE kStates[] = {D3DRENDERSTATE_ZENABLE, D3DRENDERSTATE_ZWRITEENABLE, D3DRENDERSTATE_CULLMODE};
        static constexpr D3DTEXTURESTAGESTATETYPE kFilters[] = {D3DTSS_MAGFILTER, D3DTSS_MINFILTER};
        static constexpr DWORD kStages = 2;
        IDirect3DDevice7* m_device;
        D3DMATRIX m_matrices[std::size(kMatrices)]{};
        bool m_hasMatrix[std::size(kMatrices)]{};
        DWORD m_states[std::size(kStates)]{};
        DWORD m_filters[kStages][std::size(kFilters)]{};
    };

    // The part of a save that tells what its hero looks like: the file's parts are listed from 100h on (what, where, how many bytes).
    bool readRecord(const std::string& path, uint8_t (&record)[kRecord])
    {
        FILE* file = std::fopen(path.c_str(), "rb");
        if (!file)
        {
            return false;
        }
        constexpr long kParts = 0x100;
        constexpr int kMost = 64;
        uint32_t parts[kMost][3] = {};
        bool found = false;
        if (std::fseek(file, kParts, SEEK_SET) == 0 && std::fread(parts, sizeof(parts), 1, file) == 1)
        {
            for (const auto& part : parts)
            {
                if (part[0] == kRecordPart && part[2] == kRecord)
                {
                    found = std::fseek(file, static_cast<long>(part[1]), SEEK_SET) == 0 && std::fread(record, sizeof(record), 1, file) == 1;
                    break;
                }
            }
        }
        std::fclose(file);
        constexpr uint32_t kClasses = 10;
        uint32_t heroClass;
        std::memcpy(&heroClass, record + 4, sizeof(heroClass));
        return found && heroClass > 0 && heroClass < kClasses;
    }

    // The game stands still, and its creatures in the middle of what they do. No time passes for them: the figure's animation began that much
    // earlier instead.
    void move(float seconds)
    {
        const uint8_t* models = g_models();
        void* scene = nullptr;
        if (models)
        {
            std::memcpy(&scene, models + 8, sizeof(scene));
        }
        if (!scene)
        {
            return;
        }
        Animation animation;
        std::memcpy(&animation, g_memory + kAnimation, sizeof(animation));
        double start = 0.0;
        if (animation.part[2] && g_get(animation, kStart, &start) == 0)
        {
            g_set(animation, kStart, start - seconds);
        }
        g_advance(scene, 0.0);
    }

    void unmake()
    {
        if (g_made)
        {
            // Its destructor, without freeing the memory.
            reinterpret_cast<uint32_t(__fastcall*)(void*, void*, uint32_t)>(entry(0))(g_memory, nullptr, 0);
            g_made = false;
        }
        g_shown = false;
        g_path.clear();
    }
}

void SaveHero::install()
{
    const auto import = [](auto& to, const char* name)
    {
        to = reinterpret_cast<std::remove_reference_t<decltype(to)>>(Patch::importTarget("granny.dll", name));
        return to != nullptr;
    };
    g_ready = Sig::resolve(kSigs) == 0 && import(g_advance, "_GrannyAdvanceTime@12") && import(g_get, "_GrannyGetAnimationParameter@20") &&
        import(g_set, "_GrannySetAnimationParameter@24");
    LOG("Saves: their heroes in 3D {}", g_ready ? "on" : "off");
}

void SaveHero::drop()
{
    const std::lock_guard lock{g_lock};
    unmake();
}

void SaveHero::draw(IDirect3DDevice7* device, const std::string& path)
{
    WIN32_FILE_ATTRIBUTE_DATA data{};
    if (!g_ready || !device)
    {
        return;
    }
    const Around around{device};
    around.ground();
    if (path.empty() || !GetFileAttributesExA(path.c_str(), GetFileExInfoStandard, &data))
    {
        around.frame();
        return;
    }
    const std::lock_guard lock{g_lock};
    if (path != g_path || CompareFileTime(&data.ftLastWriteTime, &g_written) != 0)
    {
        unmake();
        g_path = path;
        g_written = data.ftLastWriteTime;
        uint8_t record[kRecord] = {};
        if (readRecord(path, record))
        {
            std::memset(g_memory, 0, sizeof(g_memory));
            // Its middle, and its feet five sixths down.
            g_make(g_memory, UiRect{static_cast<int>(kMiddle) - 100, static_cast<int>(kFeet) - 200, 200, 240});
            g_made = true;
            g_memory[kInScreen] = 0;
            g_memory[kLit] = 1;
            std::memcpy(g_memory + kSizeAt, &kScale, sizeof(kScale));
            uint16_t level;
            wchar_t name[kNameLength + 1] = {};
            std::memcpy(&level, record, sizeof(level));
            std::memcpy(name, record + 8, kNameLength * sizeof(wchar_t));
            g_level = std::to_wstring(level);
            g_name = name;
            g_dress(g_memory, record, 0.0f, 0.0f, 0.0f, 0.0f);
            g_shown = true;
            QueryPerformanceCounter(&g_last);
        }
    }
    if (!g_shown)
    {
        around.frame();
        return;
    }
    LARGE_INTEGER now, frequency;
    QueryPerformanceCounter(&now);
    QueryPerformanceFrequency(&frequency);
    const float seconds = std::min(0.1f, static_cast<float>(now.QuadPart - g_last.QuadPart) / static_cast<float>(frequency.QuadPart));
    g_last = now;
    move(seconds);
    around.lightAndShadow();
    // Nothing of the hero passes the depth 0, which stands everywhere but where the hero may be.
    D3DRECT inside = kInside;
    device->Clear(0, nullptr, D3DCLEAR_ZBUFFER, 0, 0.0f, 0);
    device->Clear(1, &inside, D3DCLEAR_ZBUFFER, 0, 1.0f, 0);
    reinterpret_cast<uint32_t(__fastcall*)(void*, void*, float)>(entry(kStep))(g_memory, nullptr, seconds);
    {
        const Kept kept{device};
        const Light light{device};
        reinterpret_cast<uint32_t(__fastcall*)(void*, void*, IDirect3DDevice7*, uint32_t, uint32_t)>(entry(kDraw))(g_memory, nullptr, device, 1, 0);
    }
    around.frame();
    around.nameAndLevel(g_name, g_level);
}

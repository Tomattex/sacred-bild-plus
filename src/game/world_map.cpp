#include "game/world_map.h"

#include "config/ui.h"
#include "game/cave_ways.h"
#include "game/focus.h"
#include "game/language.h"
#include "game/own_text.h"
#include "game/script_state.h"
#include "game/sound_events.h"
#include "game/ui_draw.h"
#include "log.h"
#include "patch.h"
#include "sacred/address.h"
#include "sacred/mouse.h"
#include "sacred/object.h"
#include "sacred/ui.h"
#include "sig.h"

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

struct IDirect3DDevice7;

namespace
{
    constexpr float kUnitsPerCell = 53.66563f;

    // cUI_Megamap's fields: what it shows, its size, the hero's cross, its scroll and the pin, in the map's pixels.
    constexpr size_t kLensAlpha = 0xC06C8, kScrollX = 0xC016C, kScrollY = 0xC0170, kPinX = 0xC06C0, kPinY = 0xC06C4;

    template <class T>
    T& field(void* map, size_t offset)
    {
        return *reinterpret_cast<T*>(static_cast<uint8_t*>(map) + offset);
    }

    struct Vec3
    {
        float x, y, z;
    };

    // A cell's place on the whole map (ENG 006CB3B0 for the cell's world point).
    Vec3 mapPixel(float cellX, float cellY)
    {
        return {(cellX - cellY) * 0.35741f + 1018.75f, (cellX + cellY) * 0.35794f - 186.95f, 0.0f};
    }

    template <class T>
    struct Vector
    {
        T* begin;
        T* end;
        size_t size() const { return begin && end > begin ? static_cast<size_t>(end - begin) : 0; }
    };

    // The script manager's lists for the maps: +430h what SetMapIcon made (a name with a text, else a kind), +388h the
    // merchants of bin\merc.bin and those that quests make.
    struct Icon
    {
        uint16_t sector;
        uint16_t _02;
        int32_t x, y;
        uint32_t _0c;
        uint16_t kind;          // 1 a portal, 2 a cave's mouth, 3 and 4 marks
        uint16_t _12;
        uint32_t text;
    };
    static_assert(sizeof(Icon) == 0x18);
    struct Merchant
    {
        uint32_t area;
        int32_t x, y;
        uint32_t kind;          // 0 a merchant, 1 a blacksmith, 2 a combo master, 3 a horse dealer
    };
    static_assert(sizeof(Merchant) == 0x10);
    constexpr size_t kIcons = 0x430, kMerchants = 0x388;
    // The player's pin, marker 2 of the compass (ENG 004A63B0): a sector, x and y in world units, a layer.
    constexpr size_t kPin = 0x7674;

    // The portals by their numbers: the hero knows those whose bit is set in +578h (ENG 0055D0C0).
    struct Portal
    {
        const char* name;       // of its text
        int x, y;
    };
    constexpr Portal kPortals[] = {
        {"UI_PORTAL_SCHOENBLICK", 3357, 2459}, {"UI_PORTAL_KERNLAND", 2642, 3057}, {"UI_PORTAL_NGRENZEN", 1343, 2239},
        {"UI_PORTAL_LINDWURM", 2383, 4160}, {"UI_PORTAL_WWALDER", 1393, 2832}, {"UI_PORTAL_WKERNLAND", 1860, 3496},
        {"UI_PORTAL_CAPITAL_ORC", 3500, 3590}, {"UI_PORTAL_CAPITAL_KING", 2455, 2010}, {"UI_PORTAL_SERAKLOSTER", 1395, 1508},
        {"UI_PORTAL_OKERNLAND", 3132, 2220}, {"UI_PORTAL_OMOOR", 3291, 1397}, {"UI_PORTAL_MAGIERENKLAVE", 4062, 2508},
        {"UI_PORTAL_SHADDARNUR", 4625, 2489}, {nullptr, 0, 0}, {"UI_PORTAL_UW_01", 1778, 1463}, {"UI_PORTAL_UW_02", 1027, 996},
        {"UI_PORTAL_UW_03", 578, 904}, {"UI_PORTAL_UW_04", 3188, 4537}, {"UI_PORTAL_UW_05", 2098, 552},
        {"UI_PORTAL_UW_06", 1234, 263}, {"UI_PORTAL_UW_07", 142, 2257},
    };
    constexpr size_t kPortalsKnown = 0x578;
    constexpr uint32_t kSectorSeen = 0x400, kSectorVisited = 0x1000, kSectorEntered = 0x20000;
    constexpr uint32_t kMerchantTexts[] = {0x44078F2, 0x44078F4, 0x44078F3, 0x44078F1};
    constexpr uint32_t kCaveImage = 126;

    // The render (ENG 006C9F60) and what it calls, all thiscall on the map: the pictures, the names with the merchants and
    // the portals, the hero's cross, all (device) but the projection of the cross.
    using PartFn = void(__fastcall*)(void* map, void* edx, IDirect3DDevice7* device);
    using ProjectFn = Vec3*(__fastcall*)(void* map, void* edx, Vec3* out, const Vec3* world);
    PartFn g_pictures = nullptr, g_places = nullptr, g_hero = nullptr;
    ProjectFn g_project = nullptr;
    // The cell of a log entry's compass as a world place (ENG 00497540, thiscall on the script manager (index, out)).
    struct WorldPlace
    {
        uint16_t sector;
        uint16_t _02;
        int32_t x, y;
        uint32_t layer;
    };
    using EntryPlaceFn = uint8_t(__fastcall*)(void* scripts, void* edx, uint32_t index, WorldPlace* out);
    EntryPlaceFn g_entryPlace = nullptr;
    uintptr_t g_render = 0, g_projectCall = 0, g_entryPlaceCall = 0;
    uintptr_t g_centreCall = 0;     // the same projection as the map shows, for its scroll
    // `test si, si; mov eax, -4; ...` to the clamping: the edge's scroll by its direction in esi (0 to 8, but 3 to 5 the
    // sides), 4 pixels a frame.
    uintptr_t g_scroll = 0, g_scrolled = 0;
    // The portal's quad (ENG 006C91E9): `push -1; call ftol`, the color and the first corner; its number is at [esp+20h].
    uintptr_t g_portalCall = 0, g_ftol = 0;
    // Where no pin is placed, the render and a right press took marker 3's direction from the hero (a quest's last foe) for
    // the pin's place.
    uintptr_t g_noPinCalls[2] = {};
    // The names and the portals ask for the sector they lie in (ENG 00634710, thiscall on the map (the place)), to see in its flags whether
    // the hero knows it. That loads the sector from the disk and unpacks it, and only 96 stay in memory: with some 70 places the map threw
    // out and loaded dozens of sectors in every frame (24 frames a second here). The flags are there without that.
    uintptr_t g_sectorCalls[2] = {};
    // A creature made a merchant (ENG 004622C5): its x over a cell's size, stored as both of the icon's cell.
    uintptr_t g_merchantCell = 0;

    // The game's wide string, and its tooltip for one (ENG 0075B390, thiscall on the UI manager (x, y, text, object, flags,
    // show)), as effects_bar.cpp asks for a text by its number.
    struct String
    {
        const wchar_t* begin;
        const wchar_t* end;
        const wchar_t* storage;
    };
    Sacred::Thiscall<uint32_t(Sacred::cUI_Manager* manager, int x, int y, const String* text, uint32_t object, uint32_t flags,
        uint32_t show)> g_tooltip{};
    constexpr uint32_t kTooltipFlags = 0xB;

    const Sig::Entry kSigs[] = {
        // `push ebx; mov ecx, ebp; call` five times, then `mov eax, [ebp+0C06C0h]`
        {"worldMapParts", "53 8B CD E8 ?? ?? ?? ?? 53 8B CD E8 ?? ?? ?? ?? 53 8B CD E8 ?? ?? ?? ?? 53 8B CD E8 ?? ?? ?? ?? 53 8B CD E8 "
            "?? ?? ?? ?? 8B 85 C0 06 0C 00", 0, Sig::Take::Match, &g_render},
        {"worldMapNameSector", "8D 44 24 6C 50 E8 ?? ?? ?? ?? 85 C0 0F 84 ?? ?? ?? ?? 8B 48 30 C1 E9 0A F6 C1 01", 5, Sig::Take::Match, &g_sectorCalls[0]},
        {"worldMapPortalSector", "8D 44 24 44 8B CB 50 E8 ?? ?? ?? ?? 8B D8 85 DB 0F 84", 7, Sig::Take::Match, &g_sectorCalls[1]},
        {"worldMapHeroPlace", "8B CD 89 5C 24 48 D9 5C 24 44 E8 ?? ?? ?? ?? D9 44 24 24 E8", 10, Sig::Take::Match, &g_projectCall},
        {"worldMapCentre", "50 8D 84 24 B0 00 00 00 50 8B CE E8 ?? ?? ?? ?? D9 84 24 AC 00 00 00", 11, Sig::Take::Match, &g_centreCall},
        {"worldMapEntryPlace", "66 89 44 24 54 89 44 24 58 89 44 24 5C 88 44 24 60 E8 ?? ?? ?? ?? 84 C0 0F 84", 17, Sig::Take::Match,
            &g_entryPlaceCall},
        {"worldMapScroll", "66 85 F6 B8 FC FF FF FF 74 0C 66 83 FE 03 74 06 66 83 FE 06 75 06 01 85 6C 01 0C 00", 0, Sig::Take::Match,
            &g_scroll},
        {"worldMapScrolled", "8B 4C 24 14 8B 85 6C 01 0C 00 89 0D ?? ?? ?? ?? 33 C9 3B C1", 0, Sig::Take::Match, &g_scrolled},
        {"worldMapPortalColor", "51 52 50 6A 00 D8 E1 6A FF E8 ?? ?? ?? ?? D9 44 24 40 D8 05", 9, Sig::Take::Match, &g_portalCall},
        {"worldMapFtol", "51 52 50 6A 00 D8 E1 6A FF E8 ?? ?? ?? ?? D9 44 24 40 D8 05", 10, Sig::Take::Rel32, &g_ftol},
        {"worldMapNoPin", "8D 44 24 14 52 8D 4C 24 30 50 51 6A 03 B9 ?? ?? ?? ?? E8 ?? ?? ?? ?? 84 C0 0F 84", 18, Sig::Take::Match,
            &g_noPinCalls[0]},
        {"worldMapNoPinPress", "53 8D 44 24 18 52 8D 4C 24 20 50 51 6A 03 B9 ?? ?? ?? ?? E8 ?? ?? ?? ?? 84 C0 0F 84", 19,
            Sig::Take::Match, &g_noPinCalls[1]},
        {"questMerchantCell", "DB 45 1C D8 35 ?? ?? ?? ?? E8 ?? ?? ?? ?? 89 44 24 28 89 44 24 2C A1 ?? ?? ?? ?? 8B 08 8D 45 18", 14,
            Sig::Take::Match, &g_merchantCell},
        {"showTooltipString", "8B 91 28 01 00 00 66 8B 41 54 56 8B B1 24 01 00 00 2B D6 25 FF FF 00 00 C1 FA 02 3B C2 73 ?? 8B CE 8B 34 81 "
            "85 F6 74 ?? 57 6A FF 8B CE E8 ?? ?? ?? ?? 8B 7C 24 1C 8B CE 57 E8 ?? ?? ?? ?? F7 C7 00 80 00 00 5F 74 04 6A 07 EB 02 "
            "6A 01", 0, Sig::Take::Match, &g_tooltip},
    };

    const Sacred::cCreature* hero()
    {
        auto* objects = Sacred::cObjectManager::instance();
        return objects ? objects->hero() : nullptr;
    }

    uint32_t sectorFlags(int cellX, int cellY)
    {
        const uint8_t* sector = CaveWays::sectorAt(cellX, cellY);
        return sector ? *reinterpret_cast<const uint32_t*>(sector + 0x30) : 0;
    }

    bool portalKnown(uint32_t number)
    {
        const Sacred::cCreature* h = hero();
        return !h || number >= 32 ||
            (*reinterpret_cast<const uint32_t*>(reinterpret_cast<const uint8_t*>(h) + kPortalsKnown) >> number & 1) != 0;
    }

    // Where the hero of a cave, or a quest's goal in one, shows on the map: at the cave's exit.
    bool outside(float& x, float& y)
    {
        CaveWays::Way way{};
        if (!CaveWays::nearestExit(static_cast<int>(x / kUnitsPerCell), static_cast<int>(y / kUnitsPerCell), way))
        {
            return false;
        }
        x = (way.outX + 0.5f) * kUnitsPerCell;
        y = (way.outY + 0.5f) * kUnitsPerCell;
        return true;
    }

    // The game's place of a cell: the sector (0: by the cell), the cell, the floor.
    struct CellPlace
    {
        uint16_t sector;
        uint16_t _02;
        int32_t x, y;
        uint32_t layer;
    };
    const uint8_t* __fastcall sectorOf(void* /*map*/, void* /*edx*/, const CellPlace* place) { return CaveWays::sectorAt(place->x, place->y); }

    // --- The scroll ---

    constexpr float kPixelsPerSecond = 240.0f;      // 4 a frame at 60
    float g_restX = 0.0f, g_restY = 0.0f;           // what is less than a pixel, for the next frame

    float frameSeconds()
    {
        static LARGE_INTEGER s_frequency{}, s_last{};
        LARGE_INTEGER now;
        QueryPerformanceCounter(&now);
        if (!s_frequency.QuadPart)
        {
            QueryPerformanceFrequency(&s_frequency);
        }
        const double seconds = static_cast<double>(now.QuadPart - s_last.QuadPart) / static_cast<double>(s_frequency.QuadPart);
        s_last = now;
        if (seconds > 0.3)
        {
            SoundEvents::mapOpened();       // it was not drawn a moment ago
        }
        return static_cast<float>(std::clamp(seconds, 0.0, 0.1));
    }
    float g_seconds = 0.0f;                         // of the frame being drawn

    void scrollBy(void* map, float dx, float dy)
    {
        g_restX += dx * kPixelsPerSecond * g_seconds;
        g_restY += dy * kPixelsPerSecond * g_seconds;
        const int x = static_cast<int>(g_restX), y = static_cast<int>(g_restY);
        g_restX -= static_cast<float>(x);
        g_restY -= static_cast<float>(y);
        field<int32_t>(map, kScrollX) += x;
        field<int32_t>(map, kScrollY) += y;
    }

    // The edges: 0 up left, 1 up, 2 up right, 3 left, 5 right, 6 down left, 7 down, 8 down right.
    void __cdecl edge(void* map, uint32_t direction)
    {
        const int d = static_cast<int>(direction & 0xFFFF);
        const float dx = d == 0 || d == 3 || d == 6 ? -1.0f : d == 2 || d == 5 || d == 8 ? 1.0f : 0.0f;
        scrollBy(map, dx, d <= 2 ? -1.0f : d >= 6 ? 1.0f : 0.0f);
    }

    __declspec(naked) void edgeStub()
    {
        __asm
        {
            pushad
            push esi
            push ebp
            call edge
            add esp, 8
            popad
            jmp dword ptr [g_scrolled]
        }
    }

    // Each frame, before the scroll is held within the map.
    void __cdecl keys(void* map)
    {
        g_seconds = frameSeconds();
        const auto held = [](int vk) { return Focus::keyDown(vk) ? 1.0f : 0.0f; };
        const float dx = held(VK_RIGHT) - held(VK_LEFT), dy = held(VK_DOWN) - held(VK_UP);
        if (dx != 0.0f || dy != 0.0f)
        {
            constexpr float kFaster = 3.0f;         // a held key goes further than the edge
            scrollBy(map, dx * kFaster, dy * kFaster);
        }
        const Sacred::cCreature* h = held(VK_HOME) != 0.0f ? hero() : nullptr;
        if (h)
        {
            float x = static_cast<float>(h->x), y = static_cast<float>(h->y);
            outside(x, y);
            const Vec3 at = mapPixel(x / kUnitsPerCell, y / kUnitsPerCell);
            field<int32_t>(map, kScrollX) = static_cast<int>(at.x) - 512;
            field<int32_t>(map, kScrollY) = static_cast<int>(at.y) - 384;
        }
    }

    // In place of `mov ecx, [esp+14h]; mov eax, [ebp+0C016Ch]` after the edges' scroll.
    uintptr_t g_keysBack = 0;
    __declspec(naked) void keysStub()
    {
        __asm
        {
            pushad
            push ebp
            call keys
            add esp, 4
            popad
            mov ecx, dword ptr [esp + 0x14]
            mov eax, dword ptr [ebp + 0xC016C]
            jmp dword ptr [g_keysBack]
        }
    }

    // --- Its layers ---

    // The world's sectors as the map's diamonds: each grid corner is as dark as the sectors around it are unknown.
    void drawUnexplored(void* map, IDirect3DDevice7* device)
    {
        constexpr int kSectors = 100;
        constexpr int kCells = 64;
        constexpr uint32_t kDarkest = 0x68;
        static uint8_t s_known[kSectors + 2][kSectors + 2];     // with a border
        static std::vector<UiDraw::Corner> s_corners;
        std::memset(s_known, 0, sizeof(s_known));
        for (int row = 0; row < kSectors; ++row)
        {
            for (int column = 0; column < kSectors; ++column)
            {
                if (sectorFlags(column * kCells, row * kCells) & (kSectorSeen | kSectorVisited | kSectorEntered))
                {
                    s_known[row + 1][column + 1] = 1;
                }
            }
        }
        const float scrollX = static_cast<float>(field<int32_t>(map, kScrollX)), scrollY = static_cast<float>(field<int32_t>(map, kScrollY));
        // The corner at the top of a sector (its first cell) lies between four of them.
        const auto corner = [&](int row, int column) {
            const int known = s_known[row][column] + s_known[row][column + 1] + s_known[row + 1][column] + s_known[row + 1][column + 1];
            const Vec3 at = mapPixel(static_cast<float>(column * kCells), static_cast<float>(row * kCells));
            const uint32_t alpha = kDarkest * static_cast<uint32_t>(4 - known) / 4;
            return UiDraw::Corner{at.x - scrollX, at.y - scrollY, 0.0f, 1.0f, alpha << 24};
        };
        s_corners.clear();
        // Wider than the world: the map's picture goes on around it.
        for (int row = -24; row < kSectors + 24; ++row)
        {
            for (int column = -24; column < kSectors + 24; ++column)
            {
                const auto at = [&](int r, int c) {
                    if (r >= 0 && r <= kSectors && c >= 0 && c <= kSectors)
                    {
                        return corner(r, c);
                    }
                    const Vec3 p = mapPixel(static_cast<float>(c * kCells), static_cast<float>(r * kCells));
                    return UiDraw::Corner{p.x - scrollX, p.y - scrollY, 0.0f, 1.0f, kDarkest << 24};
                };
                const UiDraw::Corner top = at(row, column), right = at(row, column + 1), left = at(row + 1, column),
                    bottom = at(row + 1, column + 1);
                if (right.x < 0.0f || left.x > 1024.0f || bottom.y < 0.0f || top.y > 768.0f ||
                    !(top.color | right.color | left.color | bottom.color))
                {
                    continue;
                }
                for (const UiDraw::Corner& c : {top, right, left, right, bottom, left})
                {
                    s_corners.push_back(c);
                }
            }
        }
        if (!s_corners.empty())
        {
            UiDraw::triangles(device, s_corners.data(), static_cast<uint32_t>(s_corners.size()));
        }
    }

    const Vector<Icon>& icons()
    {
        return *reinterpret_cast<const Vector<Icon>*>(ScriptState::manager() + kIcons);
    }

    template <class F>
    void eachCave(void* map, F&& f)
    {
        const Vector<Icon>& list = icons();
        for (size_t i = 0; i < list.size(); ++i)
        {
            const Icon& icon = list.begin[i];
            const Vec3 at = mapPixel(icon.x + 0.5f, icon.y + 0.5f);
            const float x = at.x - field<int32_t>(map, kScrollX), y = at.y - field<int32_t>(map, kScrollY);
            if (icon.kind == 2 && (icon.text == 0 || icon.text == 0xFFFFFFFF) && x > -16.0f && x < 1040.0f && y > -16.0f &&
                y < 784.0f && CaveWays::explored(icon.x, icon.y))
            {
                f(x, y);
            }
        }
    }
    constexpr float kCaveHalf = 7.0f;

    // The tooltip of what the cursor is on; the game's window draws its own (its buttons', the quests') as before.
    void explain(void* map)
    {
        const Sacred::cMouse* mouse = Sacred::cMouse::instance();
        auto* manager = Sacred::cUI_Manager::instance();
        if (!mouse || !manager || field<float>(map, kLensAlpha) > 0.0f)
        {
            return;
        }
        const float mx = static_cast<float>(mouse->x), my = static_cast<float>(mouse->y);
        const auto over = [&](float cellX, float cellY, float half) {
            const Vec3 at = mapPixel(cellX, cellY);
            return std::fabs(at.x - field<int32_t>(map, kScrollX) - mx) <= half && std::fabs(at.y - field<int32_t>(map, kScrollY) - my) <= half;
        };
        std::wstring text;
        for (uint32_t i = 0; i < std::size(kPortals) && text.empty(); ++i)
        {
            const Portal& p = kPortals[i];
            if (p.name && over(p.x + 0.5f, p.y + 0.5f, 13.0f) && (sectorFlags(p.x, p.y) & kSectorVisited))
            {
                text = Language::text(p.name);
                if (!portalKnown(i))
                {
                    text += std::wstring(L"\n") + OwnText::get(OwnText::Id::portalNotUsed);
                }
            }
        }
        if (text.empty())
        {
            const auto& merchants = *reinterpret_cast<const Vector<Merchant>*>(ScriptState::manager() + kMerchants);
            for (size_t i = 0; i < merchants.size() && text.empty(); ++i)
            {
                const Merchant& m = merchants.begin[i];
                if (m.kind < std::size(kMerchantTexts) && over(m.x + 0.5f, m.y + 0.5f, 12.0f) && (sectorFlags(m.x, m.y) & kSectorSeen))
                {
                    text = Language::text(kMerchantTexts[m.kind]);
                }
            }
        }
        if (text.empty() && Config::ui.mapCaves)
        {
            eachCave(map, [&](float x, float y) {
                if (std::fabs(x - mx) <= kCaveHalf && std::fabs(y - my) <= kCaveHalf)
                {
                    text = OwnText::get(OwnText::Id::caveMouth);
                }
            });
        }
        if (!text.empty())
        {
            const String shown{text.data(), text.data() + text.size(), text.data() + text.size()};
            g_tooltip(manager, static_cast<int>(mx) + 34, static_cast<int>(my) + 26, &shown, 0, kTooltipFlags, 1);
        }
    }

    void __fastcall pictures(void* map, void* edx, IDirect3DDevice7* device)
    {
        g_pictures(map, edx, device);
        // The map's own copy of the pin's place goes with its window at each load.
        int32_t x, y;
        if (field<int32_t>(map, kPinX) == 0 && field<int32_t>(map, kPinY) == 0 && WorldMap::pin(x, y))
        {
            const Vec3 at = mapPixel(x / kUnitsPerCell, y / kUnitsPerCell);
            field<int32_t>(map, kPinX) = static_cast<int>(at.x);
            field<int32_t>(map, kPinY) = static_cast<int>(at.y);
        }
        if (Config::ui.mapUnexplored)
        {
            drawUnexplored(map, device);
        }
        if (Config::ui.mapCaves)
        {
            eachCave(map, [&](float px, float py) {
                UiDraw::image(device, kCaveImage, px - kCaveHalf, py - kCaveHalf, px + kCaveHalf, py + kCaveHalf, 0xE0FFFFFF);
            });
        }
    }

    void __fastcall heroPart(void* map, void* edx, IDirect3DDevice7* device)
    {
        g_hero(map, edx, device);
        explain(map);
    }

    Vec3* __fastcall projectHero(void* map, void* edx, Vec3* out, const Vec3* world)
    {
        Vec3 at = *world;
        outside(at.x, at.y);
        return g_project(map, edx, out, &at);
    }

    uint8_t __fastcall entryPlace(void* scripts, void* edx, uint32_t index, WorldPlace* out)
    {
        const uint8_t ok = g_entryPlace(scripts, edx, index, out);
        float x = static_cast<float>(out->x), y = static_cast<float>(out->y);
        if ((ok & 0xFF) && outside(x, y))
        {
            out->x = static_cast<int32_t>(x);
            out->y = static_cast<int32_t>(y);
        }
        return ok;
    }

    uint32_t __cdecl portalColor(uint32_t number)
    {
        return portalKnown(number) ? 0xFFFFFFFF : 0xC0707070;
    }

    // At the call after `push -1` (the color): the portal's number is 20h into the frame below six pushes.
    __declspec(naked) void portalStub()
    {
        __asm
        {
            pushad
            push dword ptr [esp + 0x20 + 4 + 0x18 + 0x20]
            call portalColor
            add esp, 4
            mov dword ptr [esp + 0x20 + 4], eax
            popad
            jmp dword ptr [g_ftol]
        }
    }

    // In place of asking for marker 3: there is no pin.
    uint8_t __fastcall noPin(void*, void*, uint32_t, void*, void*, void*, uint32_t)
    {
        return 0;
    }

    // The merchant's second cell, from its y (ebp the creature; x's in eax).
    uint32_t __cdecl cellOf(int32_t worldUnits)
    {
        return static_cast<uint32_t>(static_cast<int32_t>(worldUnits / kUnitsPerCell));
    }
    uintptr_t g_merchantBack = 0;
    __declspec(naked) void merchantStub()
    {
        __asm
        {
            mov dword ptr [esp + 0x28], eax
            push dword ptr [ebp + 0x20]
            call cellOf
            add esp, 4
            mov dword ptr [esp + 0x2C], eax
            jmp dword ptr [g_merchantBack]
        }
    }

    bool jumpTo(uintptr_t site, size_t size, const void* target)
    {
        uint8_t code[16];
        std::memset(code, 0x90, sizeof(code));
        code[0] = 0xE9;
        const auto rel = static_cast<int32_t>(reinterpret_cast<uintptr_t>(target) - (site + 5));
        std::memcpy(code + 1, &rel, sizeof(rel));
        return Patch::write(site, code, size);
    }

    template <class F>
    bool takeCall(uintptr_t site, F& original, const void* ours)
    {
        if (!Patch::verify(site, {0xE8}))
        {
            return false;
        }
        int32_t rel;
        std::memcpy(&rel, reinterpret_cast<const void*>(site + 1), sizeof(rel));
        original = reinterpret_cast<F>(site + 5 + rel);
        return Patch::redirectCall(site, ours);
    }
}

bool WorldMap::pin(int32_t& x, int32_t& y)
{
    const uint8_t* scripts = ScriptState::manager();
    if (!scripts)
    {
        return false;
    }
    std::memcpy(&x, scripts + kPin + 4, sizeof(x));
    std::memcpy(&y, scripts + kPin + 8, sizeof(y));
    return x != 0 || y != 0;
}

void WorldMap::setPin(int32_t x, int32_t y)
{
    uint8_t* scripts = ScriptState::manager();
    if (scripts)
    {
        std::memset(scripts + kPin, 0, 4);
        std::memcpy(scripts + kPin + 4, &x, sizeof(x));
        std::memcpy(scripts + kPin + 8, &y, sizeof(y));
        scripts[kPin + 12] = 0;
    }
}

void WorldMap::install()
{
    if (Sig::resolve(kSigs) != 0 || !ScriptState::resolve())
    {
        LOG("World map: its code is not the expected one, the map stays as it was");
        return;
    }
    constexpr size_t kPart = 8, kCall = 3;      // `push ebx; mov ecx, ebp; call`, its call
    const bool layers = takeCall(g_render + kCall, g_pictures, reinterpret_cast<const void*>(&pictures)) &&
        takeCall(g_render + 4 * kPart + kCall, g_hero, reinterpret_cast<const void*>(&heroPart));
    const bool cross = takeCall(g_projectCall, g_project, reinterpret_cast<const void*>(&projectHero)) &&
        Patch::redirectCall(g_centreCall, reinterpret_cast<const void*>(&projectHero));
    const bool books = takeCall(g_entryPlaceCall, g_entryPlace, reinterpret_cast<const void*>(&entryPlace));
    const bool portals = Patch::redirectCall(g_portalCall, reinterpret_cast<const void*>(&portalStub));
    constexpr size_t kScrolledSize = 10, kScrollSize = 8, kCellSize = 8;
    g_keysBack = g_scrolled + kScrolledSize;
    const bool keysOn = jumpTo(g_scrolled, kScrolledSize, reinterpret_cast<const void*>(&keysStub));
    const bool scroll = keysOn && jumpTo(g_scroll, kScrollSize, reinterpret_cast<const void*>(&edgeStub));
    bool pins = true;
    for (uintptr_t call : g_noPinCalls)
    {
        pins = Patch::redirectCall(call, reinterpret_cast<const void*>(&noPin)) && pins;
    }
    g_merchantBack = g_merchantCell + kCellSize;
    const bool merchants = jumpTo(g_merchantCell, kCellSize, reinterpret_cast<const void*>(&merchantStub));
    bool sectors = true;
    for (uintptr_t call : g_sectorCalls)
    {
        sectors = Patch::redirectCall(call, reinterpret_cast<const void*>(&sectorOf)) && sectors;
    }
    LOG("World map: sectors looked up without loading them {}", sectors ? "on" : "off");
    LOG("World map: layers {}, the hero's cross in caves {}, quests in caves {}, portals not used {}, scroll {}, pins {}, "
        "quests' merchants {}", layers ? "on" : "off", cross ? "on" : "off", books ? "on" : "off", portals ? "on" : "off",
        scroll ? "on" : "off", pins ? "on" : "off", merchants ? "on" : "off");
}

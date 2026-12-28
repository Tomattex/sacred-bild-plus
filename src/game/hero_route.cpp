#include "game/hero_route.h"

#include "config/debug.h"
#include "game/hero_step.h"
#include "log.h"
#include "patch.h"
#include "sacred/engine.h"
#include "sacred/object.h"
#include "sig.h"

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <iterator>
#include <vector>

namespace
{
    using namespace Sacred;

    constexpr double kTileSize = 53.66563;      // world units per tile

    template <class T>
    T at(const void* object, size_t offset)
    {
        T value;
        std::memcpy(&value, static_cast<const uint8_t*>(object) + offset, sizeof(value));
        return value;
    }

    // The game's place of a tile: the sector (0: the game fills it in), the tile, the floor.
    struct Tile
    {
        uint32_t sector;
        int32_t x, y;
        uint32_t floor;
    };
    struct Place
    {
        uint32_t words[4];
    };
    // Whether a creature may step onto a tile of a floor, 0 the ground (ENG 004F7DD0, thiscall).
    Thiscall<uint8_t(const cCreature* walker, Tile* tile, int32_t floor)> g_mayStep{};
    // Whether a tile of a floor is a stair, an entrance or an exit (ENG 004F87C0, thiscall): the tile is moved to where it leads,
    // the floor there written, -1 for none.
    Thiscall<uint8_t(const cCreature* walker, Tile* tile, int32_t floor, int32_t* x, int32_t* y, int32_t* to)> g_changeOfFloor{};
    // Whether the straight way between two places is clear, but for single tiles to go round (ENG 004FCC80, thiscall): whom not to
    // mind, 1 for a line of flight.
    Thiscall<uint8_t(const cCreature* walker, Place from, Place to, uint32_t id, uint32_t flight)> g_lineClear{};
    // The search of a way (ENG 004FABE0, thiscall on the walker: the place, which it moves to where the way found ends; 1 to search
    // the tiles at once), called by the one that keeps the way in the creature (ENG 004F7710): 0 none, 1 the tiles in its list, the last
    // first, 2 a straight line. That one takes up to twelve of them as the walk's points, the middles of the tiles (a direction of 0),
    // the place itself for its own tile. The walk asks again each half second, past its first point and at its last.
    uintptr_t g_searchCall = 0;
    Thiscall<uint8_t(cCreature* walker, Place* to, uint32_t again)> g_searchWay{};
    // The ways that a creature asks for as it walks, setting off (ENG 004F5399) and on its way (ENG 004F6426), apart from those that the
    // cursor and the minds ask for: ENG 004F7710, thiscall (the place, 1 to search the tiles at once).
    uintptr_t g_setOffCall = 0, g_walkingCall = 0;
    Thiscall<int32_t(cCreature* walker, Place to, uint32_t again)> g_keepWay{};
    const cCreature* g_walking = nullptr;
    Global<uint16_t> g_listLength{};
    uintptr_t g_list = 0;                   // 4 bytes on: the operand of the first one's direction
    struct ListTile
    {
        uint16_t x, y;
        uint32_t direction;
    };
    // The world that these ask, which the search of a way writes before it asks (*g_pObjectManager's first field).
    Global<void*> g_world{};
    // The test of a tile at a trigger's (a door's, a gate's, a chest's; ENG 004EBCA0), eax its record: `test byte [eax+0Ah], 1; je
    // shut; mov byte [esp+13h], 1`, open.
    uintptr_t g_trigger = 0, g_open = 0, g_shut = 0;
    // The world's table of triggers by their number (ENG 00634150, thiscall on the world), and whether an object's type is a door's
    // (ENG 00428130, thiscall on the types).
    Thiscall<const uint8_t*(void* world, uint32_t number)> g_triggerOf{};
    Thiscall<uint8_t(void* types, uint32_t type)> g_isDoor{};
    Global<void*> g_types{};

    constexpr const char* kTriggerTest = "F6 40 0A 01 74 07 C6 44 24 13 01 EB 39 F7 85 F4 01 00 00 00 00 20 00";
    constexpr const char* kSearch = "8B 54 24 3C 8D 44 24 2C 52 50 8B CE E8 ?? ?? ?? ?? 0F BE C0 3B C3 75 1E";
    constexpr const char* kSetOff = "8B CD E8 ?? ?? ?? ?? 85 C0 75 7B 66 8B 85 FC 00 00 00 66 C7 85 52 01 00 00 02";
    constexpr const char* kWalking = "8B CD E8 ?? ?? ?? ?? 85 C0 75 31 8B 55 10 8B 0D ?? ?? ?? ?? 52 88 85 75 01 00";
    constexpr const char* kList = "33 ED 66 8B 2D ?? ?? ?? ?? 89 94 CE F1 02 00 00 8B 8E 71 03 00 00 41 83 ED 02 89 8E 71 03 00 00 0F 88 ?? ?? ?? ?? 8D "
                                  "3C ED";
    constexpr const char* kStep = "8B 44 24 08 56 85 C0 8B F1 75 0F 50 8B 44 24 0C 50 E8 ?? ?? ?? ?? 5E C2 08 00 8B 0D ?? ?? ?? ?? 57 8B 7C 24 0C";
    constexpr const char* kChange = "8B 0D ?? ?? ?? ?? 53 8B 5C 24 0C 55 8B 6C 24 0C 56 57 53 55 E8";
    constexpr const char* kLine = "8B 49 0C 89 4A 0C 8B CE E8 ?? ?? ?? ?? 84 C0 74 0E 39 BE 4D 02 00 00 7C";
    constexpr const char* kDoor = "8B 4E 10 51 8B 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? 84 C0 0F 84 A7 00 00 00 8B 46 34 3B C3 0F 84 9C 00 00 00 8B 15 ?? ?? ?? ?? "
                                  "50 8B 0A E8";
    const Sig::Entry kSigs[] = {
        {"tileTrigger", kTriggerTest, 0, Sig::Take::Match, &g_trigger},
        {"waySearchCall", kSearch, 12, Sig::Take::Match, &g_searchCall},
        {"waySearch", kSearch, 13, Sig::Take::Rel32, &g_searchWay},
        {"waySetOffCall", kSetOff, 2, Sig::Take::Match, &g_setOffCall},
        {"wayWalkingCall", kWalking, 2, Sig::Take::Match, &g_walkingCall},
        {"wayKept", kSetOff, 3, Sig::Take::Rel32, &g_keepWay},
        {"wayLength", kList, 5, Sig::Take::Abs32, &g_listLength},
        {"wayTiles", kList, 41, Sig::Take::Abs32, &g_list},
        {"mayStep", kStep, 0, Sig::Take::Match, &g_mayStep},
        {"stepWorld", kStep, 28, Sig::Take::Abs32, &g_world},
        {"changeOfFloor", kChange, 0, Sig::Take::Match, &g_changeOfFloor},
        {"straightWay", kLine, 9, Sig::Take::Rel32, &g_lineClear},
        {"doorTypes", kDoor, 6, Sig::Take::Abs32, &g_types},
        {"doorIs", kDoor, 11, Sig::Take::Rel32, &g_isDoor},
        {"triggerOf", kDoor, 44, Sig::Take::Rel32, &g_triggerOf},
    };

    constexpr size_t kState = 0x14, kPlace = 0x18, kFloor = 0x24, kTriggerNumber = 0x34, kTask = 0xFC, kAction = 0x150, kTarget = 0x158, kLinked = 0x1EC;
    constexpr size_t kTargetFloor = 0x160, kMindStep = 0xFE;
    // kTask: up to somebody or something to deal with it, a fight, one from afar, a spell, a combat art; and whom each is after.
    constexpr uint16_t kToObject = 1, kFight = 4, kCast = 6, kShoot = 8, kStrike = 11;
    constexpr size_t kAfter = 0x104, kAfterByArt = 0x100;
    constexpr uint32_t kArt = 0x105;                        // an order's type: make an art or a spell
    constexpr uint32_t kRiding = 0x2;                       // in kState
    constexpr size_t kTriggerState = 0x0A, kTriggerKey = 0x0C;
    constexpr uint16_t kIsOpen = 0x01, kBarred = 0x8000;
    constexpr uint16_t kLastWalk = 2;                       // kTask: 1 on the way to an object, 2 as a walk begins; more is a fight, an art, ...
    constexpr uint32_t kUse = 7;                            // an order's type: go to an object and use it
    constexpr size_t kOrderFloor = 0x24;                    // of an order: its place's floor, once the game has found the tile clicked

    // The doors near the hero that he could open.
    struct Door
    {
        uint32_t id;
        const uint8_t* trigger;
        int32_t x, y;
    };
    Door g_doors[48];
    const uint8_t* g_shutForGood = nullptr;     // the trigger of one that did not open to him
    uint32_t g_doorCount = 0;
    uint8_t g_throughDoors = 0;             // a way is being sought through them
    int32_t g_doorMet = -1;                 // the one whose tile was tested last

    uint32_t __cdecl passes(const uint8_t* trigger)
    {
        for (uint32_t i = 0; i < g_doorCount; ++i)
        {
            if (g_doors[i].trigger == trigger && trigger != g_shutForGood)
            {
                g_doorMet = static_cast<int32_t>(i);
                return 1;
            }
        }
        return 0;
    }

    __declspec(naked) void triggerStub()
    {
        __asm
        {
            test byte ptr [eax + 0x0A], 1
            jnz open
            cmp byte ptr [g_throughDoors], 0
            je shut
            pushad
            push eax
            call passes
            add esp, 4
            test eax, eax
            popad
            jnz open
        shut:
            jmp dword ptr [g_shut]
        open:
            jmp dword ptr [g_open]
        }
    }

    bool isShut(const Door& door) { return !(at<uint16_t>(door.trigger, kTriggerState) & kIsOpen); }

    void gatherDoors(cObjectManager* objects, const cCreature* walker)
    {
        constexpr double kReach = 62.0;
        g_doorCount = 0;
        const auto* first = at<cObject* const*>(objects, 4);
        const auto* last = at<cObject* const*>(objects, 8);
        void* world = at<void*>(objects, 0);
        void* types = *g_types;
        for (auto p = first; p != last && g_doorCount < std::size(g_doors); ++p)
        {
            const cObject* o = *p;
            const uint32_t number = o ? at<uint32_t>(o, kTriggerNumber) : 0;
            if (!number || !(g_isDoor(types, o->type) & 0xFF))
            {
                continue;
            }
            const int32_t x = at<int32_t>(o, 0x1C), y = at<int32_t>(o, 0x20);
            if (std::max(std::abs(static_cast<double>(x) - walker->x), std::abs(static_cast<double>(y) - walker->y)) > kReach * kTileSize)
            {
                continue;
            }
            const uint8_t* trigger = g_triggerOf(world, number);
            if (trigger && !(at<uint16_t>(trigger, kTriggerState) & (kIsOpen | kBarred)) && !at<uint32_t>(trigger, kTriggerKey))
            {
                g_doors[g_doorCount++] = {o->id, trigger, x, y};
            }
        }
    }

    // The search: A* over the tiles within kRadius of the hero, on up to eight floors.
    constexpr int kRadius = 60, kSide = 2 * kRadius + 1, kFloors = 8;
    constexpr int kStraight = 10, kDiagonal = 14, kDoorCost = 60;

    struct Node
    {
        uint32_t search;            // the search that wrote it
        uint32_t cost;
        uint32_t from;              // the node before
        uint8_t state;              // kUnknown, ...
        int8_t door;                // a shut door's tile: its number in g_doors
    };
    constexpr uint8_t kUnknown = 0, kFree = 1, kBlocked = 2, kDone = 3;
    std::vector<Node> g_nodes;
    uint32_t g_search = 0;

    struct Step
    {
        int32_t x, y;
        int8_t floor, door;
    };
    struct Found
    {
        std::vector<Step> steps;    // from the hero's own tile on
        bool whole = false;         // to the place itself
    };

    int distance(int ax, int ay, int bx, int by)
    {
        const int dx = std::abs(ax - bx), dy = std::abs(ay - by);
        return kStraight * std::max(dx, dy) + (kDiagonal - kStraight) * std::min(dx, dy);
    }

    Found find(cObjectManager* objects, const cCreature* walker, int gx, int gy, int gf)
    {
        const LARGE_INTEGER frequency = [] { LARGE_INTEGER f; QueryPerformanceFrequency(&f); return f; }();
        LARGE_INTEGER begin;
        QueryPerformanceCounter(&begin);
        const int64_t deadline = begin.QuadPart + frequency.QuadPart * 12 / 1000;

        Found found;
        if (g_nodes.empty())
        {
            g_nodes.resize(static_cast<size_t>(kSide) * kSide * kFloors);
        }
        ++g_search;
        *g_world = at<void*>(objects, 0);
        const int sx = static_cast<int>(walker->x / kTileSize), sy = static_cast<int>(walker->y / kTileSize);
        const int sf = std::min<int>(at<uint8_t>(walker, kFloor), kFloors - 1);
        const auto index = [&](int x, int y, int f)
        { return static_cast<uint32_t>((f * kSide + (y - sy + kRadius)) * kSide + (x - sx + kRadius)); };
        const auto inside = [&](int x, int y) { return std::abs(x - sx) <= kRadius && std::abs(y - sy) <= kRadius && x >= 0 && y >= 0; };
        uint32_t tests = 0;
        const auto node = [&](int x, int y, int f) -> Node&
        {
            Node& n = g_nodes[index(x, y, f)];
            if (n.search != g_search)
            {
                n = Node{g_search, UINT32_MAX, UINT32_MAX, kUnknown, -1};
            }
            return n;
        };
        const auto free = [&](int x, int y, int f)
        {
            if (!inside(x, y))
            {
                return false;
            }
            Node& n = node(x, y, f);
            if (n.state == kUnknown)
            {
                Tile tile{0, x, y, static_cast<uint32_t>(f)};
                g_doorMet = -1;
                ++tests;
                n.state = g_mayStep(walker, &tile, f) & 0xFF ? kFree : kBlocked;
                n.door = static_cast<int8_t>(n.state == kFree ? g_doorMet : -1);
            }
            return n.state != kBlocked;
        };

        struct Open
        {
            uint32_t score, cost, at;
        };
        const auto later = [](const Open& a, const Open& b) { return a.score > b.score; };
        std::vector<Open> open;
        open.reserve(2048);
        const uint32_t start = index(sx, sy, sf);
        {
            Node& n = node(sx, sy, sf);
            n.cost = 0;
            n.state = kFree;        // wherever he stands
        }
        open.push_back({static_cast<uint32_t>(distance(sx, sy, gx, gy)), 0, start});
        uint32_t best = start, goal = UINT32_MAX;
        int bestScore = 4 * distance(sx, sy, gx, gy);
        uint32_t expanded = 0;
        g_throughDoors = 1;
        while (!open.empty())
        {
            std::pop_heap(open.begin(), open.end(), later);
            const Open o = open.back();
            open.pop_back();
            Node& n = g_nodes[o.at];
            if (n.state == kDone || o.cost != n.cost)
            {
                continue;
            }
            n.state = kDone;
            const int x = static_cast<int>(o.at % kSide) + sx - kRadius, y = static_cast<int>(o.at / kSide % kSide) + sy - kRadius;
            const int f = static_cast<int>(o.at / (kSide * kSide));
            const int left = distance(x, y, gx, gy);
            if (f == gf && std::max(std::abs(x - gx), std::abs(y - gy)) <= 1 && (left == 0 || !free(gx, gy, gf)))
            {
                goal = o.at;
                break;
            }
            // Of the places he can get to, the nearest to the one he can't, a little for a shorter way.
            if (const int score = 4 * left + static_cast<int>(n.cost) + (f == gf ? 0 : 40); score < bestScore)
            {
                bestScore = score;
                best = o.at;
            }
            if ((++expanded & 63) == 0)
            {
                LARGE_INTEGER now;
                QueryPerformanceCounter(&now);
                if (now.QuadPart > deadline)
                {
                    break;
                }
            }
            const auto reach = [&](int tx, int ty, int tf, uint32_t cost)
            {
                Node& t = node(tx, ty, tf);
                if (t.state == kDone)
                {
                    return;
                }
                const uint32_t total = n.cost + cost + (t.door >= 0 ? kDoorCost : 0);
                if (total < t.cost)
                {
                    t.cost = total;
                    t.from = o.at;
                    open.push_back({total + static_cast<uint32_t>(distance(tx, ty, gx, gy)), total, index(tx, ty, tf)});
                    std::push_heap(open.begin(), open.end(), later);
                }
            };
            static constexpr int kSides[4][2] = {{0, -1}, {1, 0}, {0, 1}, {-1, 0}};
            bool side[4];
            for (int i = 0; i < 4; ++i)
            {
                side[i] = free(x + kSides[i][0], y + kSides[i][1], f);
                if (side[i])
                {
                    reach(x + kSides[i][0], y + kSides[i][1], f, kStraight);
                }
            }
            for (int i = 0; i < 4; ++i)
            {
                const int k = (i + 1) & 3, dx = kSides[i][0] + kSides[k][0], dy = kSides[i][1] + kSides[k][1];
                if (side[i] && side[k] && free(x + dx, y + dy, f))
                {
                    reach(x + dx, y + dy, f, kDiagonal);
                }
            }
            Tile tile{0, x, y, static_cast<uint32_t>(f)};
            int32_t tx = x, ty = y, tf = -1;
            if ((g_changeOfFloor(walker, &tile, f, &tx, &ty, &tf) & 0xFF) && tf >= 0 && tf < kFloors && tf != f && free(tx, ty, tf))
            {
                reach(tx, ty, tf, kStraight);
            }
        }
        g_throughDoors = 0;
        found.whole = goal != UINT32_MAX;
        for (uint32_t i = found.whole ? goal : best; i != UINT32_MAX; i = g_nodes[i].from)
        {
            const Node& n = g_nodes[i];
            found.steps.push_back({static_cast<int32_t>(i % kSide) + sx - kRadius, static_cast<int32_t>(i / kSide % kSide) + sy - kRadius,
                static_cast<int8_t>(i / (kSide * kSide)), n.door});
        }
        std::reverse(found.steps.begin(), found.steps.end());
        if (Config::debug.uiTrace)
        {
            LARGE_INTEGER end;
            QueryPerformanceCounter(&end);
            LOG("Route: {} tiles from {},{},{} to {},{},{}{}, {} looked at, {} tested, {:.2f} ms", found.steps.size(), sx, sy, sf, gx, gy, gf,
                found.whole ? "" : " (as near as it gets)", expanded, tests,
                (end.QuadPart - begin.QuadPart) * 1000.0 / static_cast<double>(frequency.QuadPart));
        }
        return found;
    }

    // Where the player sends him.
    struct Walk
    {
        bool on = false;
        uint32_t walker = 0;
        uint32_t after = 0;         // no place but this creature or thing: he is after it, and the order is the one for that
        std::vector<Step> way;      // to it, for a moment
        ULONGLONG sought = 0;
        cOrder order;               // the player's, its place as the game found it
        bool ours = false;          // the game finds no way there: ours is the one he walks
        bool held = false;
        bool nearest = false;       // no way leads to the place itself: the order is to the nearest one now
        int32_t askedX = 0, askedY = 0;     // the place itself
        int door = -1;              // the shut door that comes next, in g_doors
        size_t doorSteps = 0;       // how many steps to it
        bool opening = false;       // he is off to open it
        int still = 0;              // steps he has stood
        ULONGLONG since = 0, given = 0;
    } g_walk;

    cOrder g_lastDeal;              // the player's last order for somebody or something

    int tileOf(int32_t place) { return static_cast<int>(place / kTileSize); }

    int tilesApart(int ax, int ay, int bx, int by) { return std::max(std::abs(ax - bx), std::abs(ay - by)); }

    template <class T>
    void put(void* object, size_t offset, T value)
    {
        std::memcpy(static_cast<uint8_t*>(object) + offset, &value, sizeof(value));
    }

    // Where an order for somebody or something has the id; its place follows, x and y.
    size_t targetIn(const cOrder& order) { return order.type == kArt ? 0x10 : 0x18; }
    bool isDeal(const cOrder& order) { return order.type == kUse || order.type == kArt; }
    uint32_t targetOf(const cOrder& order) { return isDeal(order) ? at<uint32_t>(&order, targetIn(order)) : 0; }

    void aimAt(cOrder& order, uint32_t id, int32_t x, int32_t y)
    {
        const size_t place = order.type == kArt ? 0x18 : 0x1C;      // an art's has the sector before them
        put(&order, targetIn(order), id);
        put(&order, place, x);
        put(&order, place + 4, y);
    }

    // The order of a click on somebody or something.
    cOrder useOf(uint32_t id, int32_t x, int32_t y)
    {
        cOrder use;
        use.type = kUse;
        aimAt(use, id, x, y);
        return use;
    }

    bool isDealing(uint16_t task) { return task == kFight || task == kShoot || task == kCast || task == kStrike; }

    uint32_t afterWhom(const cCreature* walker)
    {
        const uint16_t task = at<uint16_t>(walker, kTask);
        return at<uint32_t>(walker, task == kCast || task == kStrike ? kAfterByArt : kAfter);
    }

    void give(cCreature* walker, const cOrder& order)
    {
        // The creature's handler (vtable +18h) itself: cEngine::sendOrder would take the place for a click's and look for the tile
        // under it on the screen.
        using Handler = uint32_t(__fastcall*)(cCreature*, void*, cOrder*);
        cOrder copy = order;
        (*reinterpret_cast<Handler* const*>(walker))[6](walker, nullptr, &copy);
    }

    // Whether he can go straight from one step of the way to another: every tile that the line touches is free, no door among them.
    template <class Free>
    bool straight(const Step& a, const Step& b, Free&& free)
    {
        int x = a.x, y = a.y;
        const int dx = std::abs(b.x - a.x), dy = std::abs(b.y - a.y), sx = b.x > a.x ? 1 : -1, sy = b.y > a.y ? 1 : -1;
        int error = dx - dy;
        while (x != b.x || y != b.y)
        {
            const int twice = 2 * error;
            const bool alongX = twice > -dy, alongY = twice < dx;
            if (alongX && alongY && (!free(x + sx, y, a.floor) || !free(x, y + sy, a.floor)))
            {
                return false;
            }
            if (alongX)
            {
                error -= dy;
                x += sx;
            }
            if (alongY)
            {
                error += dx;
                y += sy;
            }
            if (!free(x, y, a.floor))
            {
                return false;
            }
        }
        return true;
    }

    // Our way in the game's list, as few points as it takes. False if there is no step to take.
    bool listWay(const cCreature* walker, const Found& found)
    {
        constexpr size_t kMost = 12;
        const std::vector<Step>& steps = found.steps;
        // Up to a door, and to a stair: it puts him elsewhere, and he asks again from there.
        size_t end = 0;
        for (size_t i = 1; i < steps.size(); ++i)
        {
            if (steps[i].door >= 0)
            {
                break;
            }
            end = i;
            if (steps[i].floor != steps[i - 1].floor && (steps[i].x != steps[i - 1].x || steps[i].y != steps[i - 1].y))
            {
                end = i - 1;
                break;
            }
        }
        if (end == 0)
        {
            return false;
        }
        const auto free = [&](int x, int y, int f)
        {
            const int cx = x - tileOf(walker->x) + kRadius, cy = y - tileOf(walker->y) + kRadius;
            if (cx < 0 || cy < 0 || cx >= kSide || cy >= kSide)
            {
                return false;
            }
            const Node& n = g_nodes[(f * kSide + cy) * kSide + cx];
            if (n.search == g_search && n.state != kUnknown)
            {
                return n.state != kBlocked && n.door < 0;
            }
            Tile tile{0, x, y, static_cast<uint32_t>(f)};
            return (g_mayStep(walker, &tile, f) & 0xFF) != 0;
        };
        std::vector<size_t> points;
        for (size_t i = 0; i < end && points.size() < kMost;)
        {
            size_t next = i + 1;
            for (size_t j = i + 2; j <= end && j <= i + 24 && steps[j].floor == steps[i].floor && steps[j - 1].floor == steps[i].floor; ++j)
            {
                if (straight(steps[i], steps[j], free))
                {
                    next = j;
                }
            }
            points.push_back(next);
            i = next;
        }
        auto* list = reinterpret_cast<ListTile*>(g_list - 4);
        const size_t count = points.size() + 1;
        for (size_t k = 0; k < points.size(); ++k)
        {
            const Step& step = steps[points[k]];
            list[count - 2 - k] = {static_cast<uint16_t>(step.x), static_cast<uint16_t>(step.y), 0};
        }
        list[count - 1] = {static_cast<uint16_t>(steps[0].x), static_cast<uint16_t>(steps[0].y), 0};
        *g_listLength = static_cast<uint16_t>(count);
        return true;
    }

    int32_t __fastcall keepWay(cCreature* walker, void*, Place to, uint32_t again)
    {
        g_walking = walker;
        const int32_t kept = g_keepWay(walker, to, again);
        g_walking = nullptr;
        return kept;
    }

    // The first shut door on a way, for step().
    void nextDoor(const Found& way)
    {
        g_walk.door = -1;
        for (size_t i = 1; i < way.steps.size(); ++i)
        {
            if (way.steps[i].door >= 0)
            {
                g_walk.door = way.steps[i].door;
                g_walk.doorSteps = i;
                break;
            }
        }
    }

    // Whom or what the hero is walking up to, on foot, `to` its place: nullptr for none.
    const cObject* chased(cObjectManager* objects, const cCreature* walker, const Place& to)
    {
        const uint16_t task = at<uint16_t>(walker, kTask);
        if (g_walking != walker || walker != objects->hero() || (at<uint32_t>(walker, kState) & kRiding) ||
            (task != kToObject && !isDealing(task)))
        {
            return nullptr;
        }
        const cObject* object = objects->object(afterWhom(walker));
        if (!object || object == walker ||
            tilesApart(tileOf(at<int32_t>(object, kPlace + 4)), tileOf(at<int32_t>(object, kPlace + 8)), tileOf(static_cast<int32_t>(to.words[1])),
                tileOf(static_cast<int32_t>(to.words[2]))) > 1)
        {
            return nullptr;
        }
        return object;
    }

    // The way to somebody. Where none leads to them the game's search ends at the place nearest to them, which is this side of the
    // wall, and says so by moving `to` there.
    uint8_t chase(cObjectManager* objects, cCreature* walker, const cObject* object, Place* to, uint32_t again)
    {
        constexpr ULONGLONG kKept = 400, kNoneKept = 1000;      // ms
        static struct
        {
            int x = 0, y = 0;
            ULONGLONG at = 0;
        } s_none;                       // where no way led a moment ago: all of it was searched for that
        Walk& walk = g_walk;
        const Place asked = *to;
        uint32_t target[3];
        std::memcpy(target, reinterpret_cast<const uint8_t*>(walker) + kTarget, sizeof(target));
        const uint8_t found = g_searchWay(walker, to, again);
        const int gx = tileOf(static_cast<int32_t>(asked.words[1])), gy = tileOf(static_cast<int32_t>(asked.words[2]));
        const int ex = tileOf(static_cast<int32_t>(to->words[1])), ey = tileOf(static_cast<int32_t>(to->words[2]));
        const int x = tileOf(walker->x), y = tileOf(walker->y), floor = at<uint8_t>(walker, kFloor);
        const ULONGLONG now = GetTickCount64();
        const bool beside = found && tilesApart(ex, ey, gx, gy) <= 1 && (to->words[3] & 0xFF) == (asked.words[3] & 0xFF);
        if (beside || tilesApart(x, y, gx, gy) >= kRadius ||
            (now - s_none.at < kNoneKept && tilesApart(s_none.x, s_none.y, gx, gy) <= 2))
        {
            walk.on = false;
            return found;
        }
        Found way;
        if (walk.on && walk.after == object->id && now - walk.sought < kKept && !walk.way.empty() &&
            tilesApart(walk.way.back().x, walk.way.back().y, gx, gy) <= 1)
        {
            // The way sought a moment ago, from the tile he has come to.
            const auto here = std::find_if(walk.way.begin(), walk.way.end(), [&](const Step& s) { return s.x == x && s.y == y && s.floor == floor; });
            way.steps.assign(here, walk.way.end());
        }
        if (way.steps.empty())
        {
            gatherDoors(objects, walker);
            way = find(objects, walker, gx, gy, static_cast<int>(std::min<uint32_t>(asked.words[3] & 0xFF, kFloors - 1)));
            if (!way.whole)
            {
                s_none = {gx, gy, now};
                walk.on = false;
                return found;
            }
            if (!walk.on || walk.after != object->id)
            {
                walk = Walk{};
                walk.on = true;
                walk.walker = walker->id;
                walk.after = object->id;
                walk.since = now;
            }
            walk.way = way.steps;
            walk.sought = now;
        }
        *to = asked;
        std::memcpy(reinterpret_cast<uint8_t*>(walker) + kTarget, target, sizeof(target));
        nextDoor(way);
        return listWay(walker, way) ? 1 : 0;
    }

    uint8_t __fastcall searchWay(cCreature* walker, void*, Place* to, uint32_t again)
    {
        Walk& walk = g_walk;
        cObjectManager* objects = cObjectManager::instance();
        const Place asked = *to;
        const int32_t x = static_cast<int32_t>(asked.words[1]), y = static_cast<int32_t>(asked.words[2]);
        if (objects && !(walk.on && walk.opening))
        {
            if (const cObject* object = chased(objects, walker, asked))
            {
                return chase(objects, walker, object, to, again);
            }
        }
        if (!walk.on || walk.after || walk.opening || walker->id != walk.walker || !objects || x != walk.order.x || y != walk.order.y)
        {
            return g_searchWay(walker, to, again);
        }
        uint8_t* fields = reinterpret_cast<uint8_t*>(walker);
        if (std::max(std::abs(tileOf(x) - tileOf(walker->x)), std::abs(tileOf(y) - tileOf(walker->y))) >= kRadius)
        {
            walk.on = false;                // a portal or a cave's mouth took him elsewhere
            return g_searchWay(walker, to, again);
        }
        if (!walk.ours)
        {
            uint32_t target[2];
            std::memcpy(target, fields + kTarget, sizeof(target));
            const uint8_t found = g_searchWay(walker, to, again);
            if (found && tileOf(static_cast<int32_t>(to->words[1])) == tileOf(x) && tileOf(static_cast<int32_t>(to->words[2])) == tileOf(y))
            {
                return found;               // the game does well by itself
            }
            *to = asked;
            std::memcpy(fields + kTarget, target, sizeof(target));
            walk.ours = true;
        }
        gatherDoors(objects, walker);
        if (at<uint32_t>(walker, kState) & kRiding || walker != objects->hero())
        {
            g_doorCount = 0;                // a door's order gets a rider off his horse
        }
        const Found way = find(objects, walker, tileOf(x), tileOf(y), static_cast<int>(std::min<uint32_t>(asked.words[3] & 0xFF, kFloors - 1)));
        nextDoor(way);
        if (!way.whole && way.steps.size() > 1)
        {
            // Once and for all to the nearest place there is, in the order, the search's place and the walk's target, as the game's
            // search does where it ends short of it.
            const Step& last = way.steps.back();
            const uint32_t floor = static_cast<uint32_t>(last.floor);
            walk.order.x = static_cast<int32_t>((last.x + 0.5) * kTileSize);
            walk.order.y = static_cast<int32_t>((last.y + 0.5) * kTileSize);
            std::memcpy(reinterpret_cast<uint8_t*>(&walk.order) + kOrderFloor, &floor, sizeof(floor));
            to->words[1] = static_cast<uint32_t>(walk.order.x);
            to->words[2] = static_cast<uint32_t>(walk.order.y);
            to->words[3] = floor;
            std::memcpy(fields + kTarget, &walk.order.x, sizeof(int32_t));
            std::memcpy(fields + kTarget + 4, &walk.order.y, sizeof(int32_t));
            std::memcpy(fields + kTargetFloor, &floor, sizeof(floor));
            walk.nearest = true;
        }
        return listWay(walker, way) ? 1 : 0;
    }

    void step(cCreature* hero)
    {
        constexpr size_t kDoorNear = 7;     // steps: a click on a door works from 300 units on
        constexpr ULONGLONG kLongest = 120000;
        Walk& walk = g_walk;
        if (!walk.on)
        {
            return;
        }
        cObjectManager* objects = cObjectManager::instance();
        cCreature* walker = !objects ? nullptr : walk.walker == hero->id ? hero : objects->creature(walk.walker);
        const ULONGLONG now = GetTickCount64();
        const uint16_t task = walker ? at<uint16_t>(walker, kTask) : 0;
        const bool fights = isDealing(task);
        if (!walker || hero->health <= 0 || now - walk.since > kLongest || (task > kLastWalk && !(walk.after && fights)))
        {
            walk.on = false;                // a fight, an art, ...
            return;
        }
        if (walk.after && !walk.opening && afterWhom(walker) != walk.after)
        {
            walk.on = false;                // after somebody else
            return;
        }
        const bool stands = !at<uint16_t>(walker, kTask) && !at<uint16_t>(walker, kAction);
        walk.still = stands ? walk.still + 1 : 0;
        if (walk.opening)
        {
            // As he stands again; or the button held on his foe has sent him there anew.
            if (walk.still >= 2 || fights)
            {
                walk.opening = false;
                walk.still = 0;
                if (Config::debug.uiTrace)
                {
                    LOG("Hero's way: the door {}", isShut(g_doors[walk.door]) ? "stays shut" : "is open");
                }
                if (isShut(g_doors[walk.door]))
                {
                    g_shutForGood = g_doors[walk.door].trigger;
                }
                walk.door = -1;
                if (!walk.after)
                {
                    give(walker, walk.order);
                    return;
                }
                walk.on = false;
                const cObject* object = objects->object(walk.after);
                cCreature* creature = objects->creature(walk.after);
                if (object && !fights && !(creature && creature->health <= 0))
                {
                    const int32_t x = at<int32_t>(object, kPlace + 4), y = at<int32_t>(object, kPlace + 8);
                    cOrder order = targetOf(g_lastDeal) == walk.after ? g_lastDeal : useOf(walk.after, x, y);
                    aimAt(order, walk.after, x, y);
                    give(walker, order);
                }
            }
            return;
        }
        if (walk.door >= 0 && isShut(g_doors[walk.door]) && (walk.doorSteps <= kDoorNear || stands))
        {
            const Door& door = g_doors[walk.door];
            const cOrder use = useOf(door.id, door.x, door.y);
            if (walk.after)
            {
                put<uint16_t>(walker, kTask, 0);        // in a fight he would take the door for his foe, and drop both
                put<uint16_t>(walker, kMindStep, 0);
            }
            walk.opening = true;
            walk.still = 0;
            if (Config::debug.uiTrace)
            {
                LOG("Hero's way: opening door {}, {} steps on", door.id, walk.doorSteps);
            }
            give(walker, use);
            return;
        }
        if (walk.still >= 10)
        {
            walk.on = false;                // there, or as near as it gets
        }
    }
}

void HeroRoute::ordered(cCreature* walker, const cOrder& order, bool held)
{
    cObjectManager* objects = cObjectManager::instance();
    if (!g_mayStep.address || !objects)
    {
        return;
    }
    if (held)
    {
        // Straight at the cursor, as the game has it, while nothing is in between.
        *g_world = at<void*>(objects, 0);
        Place to{};
        to.words[1] = static_cast<uint32_t>(order.x);
        to.words[2] = static_cast<uint32_t>(order.y);
        to.words[3] = at<uint32_t>(&order, kOrderFloor) & 0xFF;
        if (to.words[3] == at<uint8_t>(walker, kFloor) && (g_lineClear(walker, at<Place>(walker, kPlace), to, walker->id, 0) & 0xFF))
        {
            g_walk.on = false;
            return;
        }
    }
    g_walk = Walk{};
    g_walk.on = true;
    g_walk.held = held;
    g_walk.walker = walker->id;
    g_walk.order = order;
    g_walk.order.follow = 0;
    g_walk.askedX = order.x;
    g_walk.askedY = order.y;
    g_walk.since = g_walk.given = GetTickCount64();
    g_shutForGood = nullptr;
    if (held)
    {
        give(walker, g_walk.order);         // by a way instead
    }
}

bool HeroRoute::onTheWayTo(cCreature* walker, const cOrder& order)
{
    constexpr ULONGLONG kAnew = 250;        // ms between two orders while the button is held
    if (!g_walk.on || !g_walk.held || g_walk.walker != walker->id)
    {
        return false;
    }
    if (g_walk.opening || GetTickCount64() - g_walk.given < kAnew)
    {
        return true;
    }
    // No way leads there, and all of it was searched for that: not again for the same place.
    return g_walk.nearest && !g_walk.still && std::abs(tileOf(order.x) - tileOf(g_walk.askedX)) <= 2 &&
        std::abs(tileOf(order.y) - tileOf(g_walk.askedY)) <= 2;
}

bool HeroRoute::opensFor(const cOrder& order)
{
    return g_walk.on && g_walk.opening && g_walk.after && targetOf(order) == g_walk.after;
}

void HeroRoute::dropped(const cOrder& order)
{
    g_walk.on = false;
    if (isDeal(order))
    {
        g_lastDeal = order;                  // what it is for, to give it again once a door is open
        g_shutForGood = nullptr;
    }
}

bool HeroRoute::leadsTo(const cCreature* walker, int x, int y, int floor)
{
    cObjectManager* objects = cObjectManager::instance();
    if (!g_mayStep.address || !objects || std::max(std::abs(tileOf(x) - tileOf(walker->x)), std::abs(tileOf(y) - tileOf(walker->y))) >= kRadius)
    {
        return true;                        // not known
    }
    // The doors of the walk he is on are known by their numbers.
    Door kept[std::size(g_doors)];
    std::copy(std::begin(g_doors), std::end(g_doors), kept);
    const uint32_t count = g_doorCount;
    gatherDoors(objects, walker);
    const bool whole = find(objects, walker, tileOf(x), tileOf(y), std::clamp(floor, 0, kFloors - 1)).whole;
    std::copy(std::begin(kept), std::end(kept), g_doors);
    g_doorCount = count;
    return whole;
}

bool HeroRoute::install()
{
    if (Sig::resolve(kSigs) != 0)
    {
        g_mayStep.address = 0;
        LOG("Hero's way: the game's tests of a step are not as expected, he walks as the game has him");
        return false;
    }
    constexpr size_t kSize = 6;
    g_open = g_trigger + kSize;
    g_shut = g_trigger + kSize + 7;
    uint8_t jump[kSize] = {0xE9, 0, 0, 0, 0, 0x90};
    const auto rel = static_cast<int32_t>(reinterpret_cast<uintptr_t>(&triggerStub) - (g_trigger + 5));
    std::memcpy(jump + 1, &rel, sizeof(rel));
    if (!Patch::write(g_trigger, jump, sizeof(jump)))
    {
        g_mayStep.address = 0;
        return false;
    }
    if (!Patch::redirectCall(g_searchCall, reinterpret_cast<const void*>(&searchWay)) ||
        !Patch::redirectCall(g_setOffCall, reinterpret_cast<const void*>(&keepWay)) ||
        !Patch::redirectCall(g_walkingCall, reinterpret_cast<const void*>(&keepWay)))
    {
        g_mayStep.address = 0;
        return false;
    }
    HeroStep::after(&step);
    LOG("Hero's way: sought whole, through closed doors too");
    return true;
}

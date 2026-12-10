#include "game/discord_presence.h"
#include "config/discord.h"
#include "game/frame_hooks.h"
#include "game/language.h"
#include "game/text_edit.h"
#include "game/ui_state.h"
#include "net/discord_rpc.h"
#include "sacred/engine.h"
#include "sacred/net.h"
#include "sacred/object.h"
#include "sacred/text.h"
#include "log.h"
#include "sig.h"

#include <windows.h>

#include <algorithm>
#include <cstring>
#include <ctime>
#include <iterator>
#include <string>

namespace
{
    using namespace Sacred;

    // The Discord application (discord.com/developers) whose name Discord shows as the game; empty = no presence.
    constexpr const char* kApplicationId = "1580695685358166209";
    constexpr uint64_t kSampleMs = 1000;
    constexpr int kCharacterMenu = 1, kNetworkMenu = 4;    // UiState::menu (docs/UI_SYSTEM.md)

    // By a hero's type (cCreature): the class and the application's art asset for it.
    struct HeroClass
    {
        const char* name;
        const char* asset;
    };
    constexpr HeroClass kClasses[cCreature::heroClasses] = {
        {}, {"Seraphim", "seraphim"}, {"Gladiator", "gladiator"}, {"Battle Mage", "battlemage"},
        {"Dark Elf", "darkelf"}, {"Wood Elf", "woodelf"}, {"Vampiress", "vampiress"}, {"Vampiress", "vampiress"},
        {"Dwarf", "dwarf"}, {"Daemon", "daemon"},
    };
    constexpr const char* kDifficulties[] = {"Bronze", "Silver", "Gold", "Platinum", "Niobium"};

    // Not among the signatures every build needs (sacred_sigs.inc): found here, a miss only leaves its part out. The
    // patterns are Sacred Gear's (gear_sigs.inc).
    Global<int32_t> g_difficulty{};     // ENG 0182EE44: of the running game, 0 Bronze .. 4 Niobium
    // ENG 00AAAD28: the region kill table, filled by the quest scripts (initRegionKill, ENG 00425330). Each record
    // starts with the region codes it covers; the game's lookup (00425400) searches its first 32 bytes, which
    // overlap the name at +0x10: the key of the region's text (UI_REGION_WUSTE).
    uintptr_t g_regionTable = 0;
    constexpr size_t kRegionCount = 32, kRegionStride = 0x40, kRegionName = 0x10, kRegionNameLength = 32;
    // A sector's region code: the object manager's +0 (the sector manager) holds the sectors at +0x240 (a vector
    // by sector word), a sector's +0x17C its record, the record's +0xD7 the code (as the HUD, ENG 006C6C50).
    constexpr uintptr_t kSectors = 0x240, kSectorRecord = 0x17C, kRecordRegion = 0xD7;

    enum class Net : uint8_t
    {
        single,
        lan,
        closed,
        open,
    };

    // The game's state for the presence, copied out under SEH (no C++ objects): the engine thread's world.
    struct GameState
    {
        uint32_t type;
        uint16_t level;
        wchar_t name[64];
        int32_t difficulty;             // -1 unknown
        Net net;
        uint32_t players;
        char region[kRegionNameLength + 1];
    };

    bool g_started = false;
    uint64_t g_sampledAt = 0;
    bool g_inGame = false;              // the time shown counts from entering the menus or the game
    int64_t g_since = 0;
    std::string g_logged;

    std::string utf8(const std::wstring& text)
    {
        std::string out;
        if (const int n = WideCharToMultiByte(CP_UTF8, 0, text.c_str(), static_cast<int>(text.size()), nullptr, 0,
                nullptr, nullptr); n > 0)
        {
            out.resize(n);
            WideCharToMultiByte(CP_UTF8, 0, text.c_str(), static_cast<int>(text.size()), out.data(), n, nullptr, nullptr);
        }
        return out;
    }

    // The region's name, left empty if it has none (inside readGame's __try).
    void readRegion(uint16_t sector, char (&out)[kRegionNameLength + 1])
    {
        const auto manager = reinterpret_cast<uintptr_t>(cObjectManager::instance());
        const uintptr_t sectorManager = manager ? *reinterpret_cast<const uintptr_t*>(manager) : 0;
        if (!g_regionTable || !sector || !sectorManager)
        {
            return;
        }
        const auto* sectors = reinterpret_cast<const uintptr_t* const*>(sectorManager + kSectors);
        const uintptr_t* begin = sectors[0];
        const uintptr_t* end = sectors[1];
        if (!begin || end <= begin || sector >= end - begin || !begin[sector])
        {
            return;
        }
        const uintptr_t record = *reinterpret_cast<const uintptr_t*>(begin[sector] + kSectorRecord);
        const uint8_t code = record ? *reinterpret_cast<const uint8_t*>(record + kRecordRegion) : 0;
        if (!code)
        {
            return;
        }
        for (size_t i = 1; i < kRegionCount; ++i)       // record 0 is unused
        {
            const auto* r = reinterpret_cast<const char*>(g_regionTable + i * kRegionStride);
            if (std::memchr(r, code, 32))
            {
                std::memcpy(out, r + kRegionName, kRegionNameLength);
                out[kRegionNameLength] = 0;
                return;
            }
        }
    }

    bool readGame(GameState& out)
    {
        __try
        {
            cObjectManager* objects = cObjectManager::instance();
            cCreature* hero = objects ? objects->hero() : nullptr;
            if (!hero)
            {
                return false;
            }
            out.type = hero->type == 7 ? 6 : hero->type;    // a Vampiress in her vampire form
            out.level = hero->level;
            cTextResources* texts = cTextResources::instance();
            const wchar_t* const* name = texts ? texts->text(hero->nameText) : nullptr;
            if (name && name[0] && name[1] > name[0])
            {
                const size_t n = std::min<size_t>(name[1] - name[0], std::size(out.name) - 1);
                std::memcpy(out.name, name[0], n * sizeof(wchar_t));
                out.name[n] = 0;
            }
            out.difficulty = g_difficulty ? *g_difficulty : -1;
            cNetPlayers* players = cNetPlayers::instance();
            out.players = players ? players->count() : 0;
            out.net = !out.players ? Net::single : !players->internet ? Net::lan : players->openNet ? Net::open
                                                                                                    : Net::closed;
            readRegion(hero->sector, out.region);
            return true;
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
            return false;
        }
    }

    DiscordRpc::Activity menus()
    {
        DiscordRpc::Activity a;
        if (const auto* network = static_cast<const cUI_Network*>(UiState::menu(kNetworkMenu)))
        {
            // The network menu's first frame sets openNet for Open Internet (cNetPlayers).
            const cNetPlayers* players = cNetPlayers::instance();
            const char* internet = players && players->openNet ? "Open Net" : "Closed Net";
            switch (network->screen)
            {
            case cUI_Network::lan:
                a.details = "Looking for a LAN game";
                break;
            case cUI_Network::lobby:
                a.details = Fmt::format("In the {} lobby", internet);
                break;
            case cUI_Network::character:
                a.details = players && !players->internet ? std::string("Choosing a hero for a LAN game")
                                                          : Fmt::format("Choosing a hero for {}", internet);
                break;
            default:
                a.details = Fmt::format("Logging on to {}", internet);
                break;
            }
        }
        else
        {
            a.details = UiState::menu(kCharacterMenu) ? "Choosing a hero" : "In the main menu";
        }
        return a;
    }

    DiscordRpc::Activity game(const GameState& g)
    {
        DiscordRpc::Activity a;
        const HeroClass* heroClass = g.type < std::size(kClasses) && kClasses[g.type].name ? &kClasses[g.type] : nullptr;
        const std::string hero = heroClass ? Fmt::format("{}, level {}", heroClass->name, g.level)
                                           : Fmt::format("Level {}", g.level);
        const std::string name = utf8(TextEdit::plain(g.name));
        a.details = name.empty() ? hero : Fmt::format("{} · {}", name, hero);
        std::string state;
        switch (g.net)
        {
        case Net::single: state = "Single player"; break;
        case Net::lan: state = "LAN game"; break;
        case Net::closed: state = "Closed Net"; break;
        case Net::open: state = "Open Net"; break;
        }
        if (g.net != Net::single)
        {
            state += Fmt::format(", {} player{}", g.players, g.players == 1 ? "" : "s");
        }
        if (g.difficulty >= 0 && g.difficulty < static_cast<int32_t>(std::size(kDifficulties)))
        {
            state += Fmt::format(" · {}", kDifficulties[g.difficulty]);
        }
        // The record's name is the key of the region's text (UI_REGION_WUSTE); without a text the region is left out.
        const std::string region = g.region[0] ? utf8(TextEdit::plain(Language::text(g.region))) : std::string();
        if (!region.empty())
        {
            state += Fmt::format(" · {}", region);
            a.largeText = region;
        }
        a.state = state;
        if (heroClass)
        {
            a.smallImage = heroClass->asset;
            a.smallText = hero;
        }
        return a;
    }
}

void DiscordPresence::install()
{
    if (!Config::discord.richPresence)
    {
        return;
    }
    const Sig::Entry entries[] = {
        {"difficulty (Discord)", "8B 4C 24 68 8B 54 24 2C A1 ?? ?? ?? ?? 83 F8 04", 9, Sig::Take::Abs32, &g_difficulty},
        {"region table (Discord)", "B9 ?? ?? ?? ?? 33 C0 38 1C 01 74 16 40 83 F8 20", 1, Sig::Take::Abs32, &g_regionTable},
    };
    if (Sig::resolve(entries))
    {
        LOG("Discord: without what was not found");
    }
    if (*kApplicationId)
    {
        DiscordRpc::start(kApplicationId);
    }
    else
    {
        LOG("Discord: no application id in this build, the presence is only logged");
    }
    g_started = true;
}

void DiscordPresence::onFrame()
{
    const uint64_t now = GetTickCount64();
    if (!g_started || now - g_sampledAt < kSampleMs || UiState::mode() == UiState::Mode::None)
    {
        return;
    }
    g_sampledAt = now;
    // The engine's render thread runs from loading a world until the game is left.
    const cEngine* engine = FrameHooks::engine();
    if (!g_since || (engine != nullptr) != g_inGame)
    {
        g_inGame = engine != nullptr;
        g_since = std::time(nullptr);
    }
    DiscordRpc::Activity a;
    GameState state{};
    if (!engine)
    {
        a = menus();
    }
    else if (engine->flags & cEngine::loading)
    {
        a.details = "Loading the world";   // the main thread loads it: the objects are not read meanwhile
    }
    else if (readGame(state))
    {
        a = game(state);
    }
    else
    {
        a.details = "In game";
    }
    a.start = g_since;
    a.largeImage = "logo";
    if (a.largeText.empty())
    {
        a.largeText = "Sacred Gold";
    }
    if (std::string line = a.details + " | " + a.state; line != g_logged)
    {
        LOG("Discord: {}", line);
        g_logged = std::move(line);
    }
    DiscordRpc::set(a);
}

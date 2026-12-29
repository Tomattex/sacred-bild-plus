#include "game/build.h"
#include "config/game.h"
#include "game/area_sectors.h"
#include "game/art_aim.h"
#include "game/art_effects.h"
#include "game/art_fixes.h"
#include "game/background_pause.h"
#include "game/rune_preview.h"
#include "game/smith_sockets.h"
#include "game/companion_items.h"
#include "game/smith_table.h"
#include "game/auto_sort.h"
#include "game/classic_ui.h"
#include "game/click_walk.h"
#include "game/foe_cursor.h"
#include "game/footsteps.h"
#include "game/freeze_watch.h"
#include "game/game_keys.h"
#include "game/smith_price.h"
#include "game/texture_repairs.h"
#include "game/tree_fade.h"
#include "game/underworld_portals.h"
#include "game/zoom.h"
#include "game/controller.h"
#include "game/d3d_stats.h"
#include "game/discord_presence.h"
#include "game/fast_math.h"
#include "game/granny_simd.h"
#include "game/file_cache.h"
#include "game/floating_texts.h"
#include "game/mapped_files.h"
#include "game/file_io_stats.h"
#include "game/sacred_addr.h"
#include "game/focus.h"
#include "game/window_fit.h"
#include "game/wisp_lights.h"
#include "game/frame_hooks.h"
#include "game/movie.h"
#include "game/options_screen.h"
#include "game/gpu_skin.h"
#include "game/granny_async.h"
#include "game/granny_parallel.h"
#include "game/ground_mesh.h"
#include "game/ground_quads.h"
#include "game/language.h"
#include "game/language_fonts.h"
#include "game/layout_check.h"
#include "game/lobby_select.h"
#include "game/map_cache.h"
#include "game/map_fog.h"
#include "game/portal_sound.h"
#include "game/quest_items.h"
#include "game/quest_companions.h"
#include "game/quest_drops.h"
#include "game/held_items.h"
#include "game/mounted_teleport.h"
#include "game/region_kills.h"
#include "game/save_buffer.h"
#include "game/save_compression.h"
#include "game/voice_events.h"
#include "game/voice_lines.h"
#include "game/sound_names.h"
#include "game/collect_button.h"
#include "game/shown_damage.h"
#include "game/volume_sliders.h"
#include "game/hero_remarks.h"
#include "game/frame_time.h"
#include "game/combat_master.h"
#include "game/combo_time.h"
#include "game/summon_time.h"
#include "game/follower_arrows.h"
#include "game/message_time.h"
#include "game/menu_return.h"
#include "game/portraits.h"
#include "game/save_list.h"
#include "game/world_overlay.h"
#include "game/demon_illusion.h"
#include "game/loaded_effects.h"
#include "game/art_keys.h"
#include "game/art_page.h"
#include "game/critical_flash.h"
#include "game/damage_numbers.h"
#include "game/exit_granny.h"
#include "game/footprints.h"
#include "game/save_check.h"
#include "game/see_through.h"
#include "game/cast_clips.h"
#include "game/spark_limit.h"
#include "game/spell_lights.h"
#include "game/sleep_time.h"
#include "game/talk_close.h"
#include "game/windows_settings.h"
#include "game/view_place.h"
#include "game/voice_end.h"
#include "game/water_bed.h"
#include "game/weather_times.h"
#include "game/night_light.h"
#include "game/rain_snow.h"
#include "game/rain_sound.h"
#include "game/quest_lines.h"
#include "game/loaded_corpses.h"
#include "game/loaded_clips.h"
#include "game/loaded_doors.h"
#include "game/cursor_tracking.h"
#include "game/attack_clicks.h"
#include "game/spell_zones.h"
#include "game/loaded_loops.h"
#include "game/multi_instance.h"
#include "game/open_wounds.h"
#include "game/art_timers.h"
#include "game/potion_counts.h"
#include "game/potions.h"
#include "game/attribute_panels.h"
#include "game/set_lines.h"
#include "game/attributes.h"
#include "game/bag_marks.h"
#include "game/containers.h"
#include "game/ground_items.h"
#include "game/item_quality.h"
#include "game/item_sounds.h"
#include "game/stash_sort.h"
#include "game/trade.h"
#include "game/item_lines.h"
#include "game/item_notes.h"
#include "game/render_waits.h"
#include "game/cast_key.h"
#include "game/chat_history.h"
#include "game/hero_route.h"
#include "game/hero_sets.h"
#include "game/hero_step.h"
#include "game/effects_bar.h"
#include "game/enemy_panel.h"
#include "game/follower_portraits.h"
#include "game/resolution.h"
#include "game/screenshot.h"
#include "game/skin_check.h"
#include "game/sound_lock.h"
#include "game/sound_voices.h"
#include "game/sprite_frames.h"
#include "game/sprite_quads.h"
#include "game/inventory_cells.h"
#include "game/static_placeholders.h"
#include "game/item_sparkles.h"
#include "game/jump_landing.h"
#include "game/text_edit.h"
#include "game/ui_anchor.h"
#include "game/ui_windows.h"
#include "game/version_label.h"
#include "game/ui_canvas.h"
#include "game/pets.h"
#include "game/quest_item_names.h"
#include "game/quest_runes.h"
#include "game/quest_scripts.h"
#include "game/cave_ways.h"
#include "game/compass_tip.h"
#include "game/diary.h"
#include "game/fight_fixes.h"
#include "game/fight_notices.h"
#include "game/music.h"
#include "game/notices.h"
#include "game/sound_events.h"
#include "game/overview_map.h"
#include "game/portal_click.h"
#include "game/world_map.h"
#include "game/script_edits.h"
#include "game/quest_spawns.h"
#include "game/spawn_sides.h"
#include "game/world_align.h"
#include "game/world_passes.h"
#include "net/connection.h"
#include "net/net_trace.h"
#include "net/lan_client.h"
#include "net/matchmaker.h"
#include "net/object_refs.h"
#include "net/session_waits.h"
#include "net/lobby_cancel.h"
#include "net/tincat_shim.h"
#include "net/udp_transport.h"
#include "overlay/overlay.h"
#include "config/debug.h"
#include "log.h"
#include "patch.h"
#include "sig.h"

#include <windows.h>
#include <cstdint>
#include <iterator>

namespace
{
#include "game/sacred_sigs.inc"

    // Builds the signatures were checked against (tools/gen_sigs.py); others work if their code is the same.
    struct KnownBuild
    {
        uint32_t timestamp;
        const char* name;
    };
    constexpr KnownBuild kKnownBuilds[] = {
        {0x451BBE74, "sacred.exe, German"},
        {0x452F85C7, "Sacred.exe, English (GOG; Steam: the same exe wrapped by SteamStub)"},
        {0x451BBDBF, "gameserver.exe, German"},
        {0x45462A42, "SacredReborn Gameserver.exe"},
        {0x452F8580, "GameServer.exe, English (GOG, Steam)"},
        {0x43146D12, "SacredClosedNet.exe, third-party build from Aug 2005 (Sacred Gear never runs in it)"},
    };

    // ReBorn's jump from the object culling code into the code it appended to the exe (what makes it handle the
    // screen size itself); the German and English builds do not have it.
    constexpr char kReBornMarker[] = "0F BF 54 24 68 E9 ?? ?? ?? ?? 90 90 90 90 90 90 03 D7 89 7C 24 60";
    bool g_reBorn = false;

    bool findReBorn()
    {
        uintptr_t found = 0;
        const Sig::Entry marker[] = {{"ReBorn marker (only in ReBorn)", kReBornMarker, 0, Sig::Take::Match, &found}};
        return Sig::resolve(marker) == 0;
    }
}

bool Sacred::reBorn() { return g_reBorn; }

void Sacred::logHostExe()
{
    const auto* base = reinterpret_cast<const uint8_t*>(GetModuleHandleW(nullptr));
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS32*>(base + reinterpret_cast<const IMAGE_DOS_HEADER*>(base)->e_lfanew);
    const auto ts = nt->FileHeader.TimeDateStamp;
    const char* name = "unknown build";
    for (const KnownBuild& b : kKnownBuilds)
    {
        if (b.timestamp == ts)
        {
            name = b.name;
        }
    }
    if (g_reBorn)
    {
        name = "SacredReborn.exe, Sacred ReBorn (the German build, patched)";
    }
    LOG("Host exe: timestamp={:08x} sizeOfImage={:08x} ({})", ts, nt->OptionalHeader.SizeOfImage, name);
}

bool Sacred::resolveAddresses()
{
    g_reBorn = findReBorn();
    logHostExe();
    size_t missing = Sig::resolve(kAddressSigs);
    if (g_reBorn)
    {
        LOG("Sacred ReBorn: it patched the resolution code itself and loads the language files itself");
    }
    else
    {
        // The language files (Language::install) and the menu's version label use these; a build without them keeps the
        // exe's text and shows no label.
        const size_t optionalMissing = Sig::resolve(kOptionalAddressSigs);
        if (optionalMissing)
        {
            LOG("{} optional addresses not found: the language setting or the menu's version label stays off", optionalMissing);
        }
    }
    if (missing)
    {
        LOG("{} of {} game addresses not found", missing, std::size(kAddressSigs));
    }
    Layout::check();
    return missing == 0;
}

void Sacred::installHooks()
{
    MultiInstance::install();
    WindowsSettings::install();
    SleepTime::install();
    D3DStats::setTiming(Config::debug.d3dStats);
    FileCache::install();
    GrannyAsync::install();
    WorldAlign::install();     // its own transaction first: its renderTileRow hook runs inside GroundMesh's
    GroundMesh::install();     // its own transaction as well: its renderTileRow hook runs inside Resolution's
    FastMath::install();
    Patch::begin();
    FrameHooks::install();
    Resolution::install();
    Focus::install();
    WindowFit::install();
    UiCanvas::install();
    UiWindows::install();
    UiAnchor::install();
    Overlay::install();
    PortalClick::install();     // before Controller: its aim assist decides over this pick
    Controller::install();
    ClickWalk::install();
    Zoom::install();
    OptionsScreen::install();
    Movie::install();
    Screenshot::install();
    TextEdit::install();
    ChatHistory::install();
    ArtTimers::install();
    PotionCounts::install();
    EffectsBar::install();
    CastKey::install();
    GameKeys::install();
    InventoryCells::install();
    VersionLabel::install();
    LobbySelect::install();
    MapCache::install();
    StaticPlaceholders::install();  // after MapCache: hooks recordCache itself only without it
    SoundLock::install();
    SoundVoices::install();
    GroundQuads::install();
    SpriteQuads::install();
    ItemSparkles::install();
    GrannySimd::install();
    GpuSkin::install();
    GrannyParallel::install();
    SkinCheck::install();
    Language::install();
    LanguageFonts::install();
    if (Patch::commit())
    {
        LOG("Game hooks installed");
    }
    Pets::install();
    AreaSectors::install();
    AutoSort::install();
    FloatingTexts::install();
    DamageNumbers::install();
    Config::game.walkOn = Config::game.walkOn && HeroRoute::install();
    HeroStep::install();        // after those who follow it
    EnemyPanel::install();
    FightNotices::install();
    FoeCursor::install();
    ClassicUi::install();
    PortalSound::install();
    QuestItems::install();
    QuestDrops::install();
    QuestCompanions::install();
    QuestScripts::install();
    ScriptEdits::install();
    Notices::install();
    QuestSpawns::install();
    QuestItemNames::install();
    QuestRunes::install();
    SpawnSides::install();
    FollowerPortraits::install();
    JumpLanding::install();
    HeldItems::install();
    MountedTeleport::install();
    RegionKills::install();
    SaveBuffer::install();
    SaveCompression::install();
    VoiceLines::install();
    SoundNames::install();
    VoiceEvents::install();
    Music::install();
    SoundEvents::install();
    FightFixes::install();
    ArtAim::install();
    SummonTime::install();
    FollowerArrows::install();
    Portraits::install();
    MessageTime::install();
    SaveList::install();
    MenuReturn::install();
    SpellLights::install();
    CastClips::install();
    SparkLimit::install();
    WorldOverlay::install();
    ComboTime::install();
    Containers::install();     // before those that ask it
    ItemQuality::install();
    Potions::install();
    ItemSounds::install();
    BagMarks::install();
    StashSort::install();
    GroundItems::install();
    ItemNotes::install();
    ItemLines::install();
    Trade::install();
    Attributes::install();
    AttributePanels::install();
    SetLines::install();
    ArtFixes::install();
    CollectButton::install();
    ShownDamage::install();
    VolumeSliders::install();
    HeroRemarks::install();
    FrameTime::install();
    CombatMaster::install();
    DemonIllusion::install();
    WispLights::install();
    MapFog::install();
    CaveWays::install();
    CompassTip::install();     // before WorldMap and OverviewMap, which change calls of the same function
    WorldMap::install();
    OverviewMap::install();
    Diary::install();
    TextureRepairs::install();
    UnderworldPortals::install();
    TreeFade::install();
    Footsteps::install();
    SmithPrice::install();
    SmithSockets::install();
    SmithTable::install();
    CompanionItems::install();
    RunePreview::install();
    ArtEffects::install();
    ArtPage::install();
    BackgroundPause::install();
    FreezeWatch::install();
    LoadedEffects::install();
    ArtKeys::install();
    CriticalFlash::install();
    ExitGranny::install();
    WeatherTimes::install();
    RainSound::install();
    RainSnow::install();
    NightLight::install();
    VoiceEnd::install();
    Footprints::install();
    WaterBed::install();
    ViewPlace::install();
    SeeThrough::install();
    SaveCheck::install();
    TalkClose::install();
    QuestLines::install();
    LoadedCorpses::install();
    LoadedClips::install();
    LoadedDoors::install();
    CursorTracking::install();
    AttackClicks::install();
    SpellZones::install();
    LoadedLoops::install();
    OpenWounds::install();
    SpriteFrames::install();
    if (Config::debug.d3dStats)
    {
        WorldPasses::install();
        FileIoStats::install();
    }
    MappedFiles::install();     // after FileIoStats, which calls Windows directly: mapped handles never reach it
    HeroSets::install();        // after MappedFiles: a set's file names go to it too
    Connection::install(false);
    ObjectRefs::install();
    SessionWaits::install();
    RenderWaits::install();
    UdpTransport::install(false);
    Matchmaker::install(false);
    TincatShim::install(false);
    LobbyCancel::install();
    NetTrace::install();
    LanClient::install();
    DiscordPresence::install();
}

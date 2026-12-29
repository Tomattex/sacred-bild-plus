cmake_minimum_required(VERSION 3.25)
project(SacredBild LANGUAGES CXX RC)

if(NOT CMAKE_SIZEOF_VOID_P EQUAL 4)
  message(FATAL_ERROR "SacredBild must be built for Win32 (x86): Sacred is a 32-bit process.")
endif()

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
# RelWithDebInfo is the build that ships: inline like Release (CMake's default for it is /Ob1).
string(REPLACE "/Ob1" "/Ob2" CMAKE_CXX_FLAGS_RELWITHDEBINFO "${CMAKE_CXX_FLAGS_RELWITHDEBINFO}")
# ... and link like Release: CMake's default incremental linking pads every function and keeps unreferenced ones.
string(REPLACE "/INCREMENTAL" "/INCREMENTAL:NO /OPT:REF /OPT:ICF" CMAKE_SHARED_LINKER_FLAGS_RELWITHDEBINFO "${CMAKE_SHARED_LINKER_FLAGS_RELWITHDEBINFO}")
# Global data in sections of their own too, so /OPT:REF drops what nothing uses.
add_compile_options(/Gw)

# MSBuild schedules single compiles across all projects (not one project after another, each with its own /MP pool).
set(CMAKE_VS_GLOBALS "UseMultiToolTask=true" "EnforceProcessCountAcrossBuilds=true")

find_package(imgui CONFIG REQUIRED)
find_package(kcp CONFIG REQUIRED)
find_package(SDL3 CONFIG REQUIRED)
# RmlUi (Sacred Gear's HTML/CSS-style mod UI, gear/ui/rml.cpp) and stb_image (the images its documents name).
find_package(RmlUi CONFIG REQUIRED)
find_package(ZLIB REQUIRED)
find_path(STB_INCLUDE_DIRS "stb_image.h" REQUIRED)
find_path(DETOURS_INCLUDE_DIRS "detours/detours.h" REQUIRED)
find_library(DETOURS_LIBRARY_RELEASE detours PATHS "${VCPKG_INSTALLED_DIR}/${VCPKG_TARGET_TRIPLET}/lib" NO_DEFAULT_PATH REQUIRED)
find_library(DETOURS_LIBRARY_DEBUG detours PATHS "${VCPKG_INSTALLED_DIR}/${VCPKG_TARGET_TRIPLET}/debug/lib" NO_DEFAULT_PATH REQUIRED)
set(DETOURS_LIBRARY optimized ${DETOURS_LIBRARY_RELEASE} debug ${DETOURS_LIBRARY_DEBUG})
# LuaJIT (Sacred Gear): vcpkg installs its headers under include/luajit and the library as lua51.lib.
find_path(LUAJIT_INCLUDE_DIRS "luajit/lua.hpp" REQUIRED)
find_library(LUAJIT_LIBRARY_RELEASE NAMES lua51 luajit-5.1 luajit PATHS "${VCPKG_INSTALLED_DIR}/${VCPKG_TARGET_TRIPLET}/lib" NO_DEFAULT_PATH REQUIRED)
find_library(LUAJIT_LIBRARY_DEBUG NAMES lua51 luajit-5.1 luajit PATHS "${VCPKG_INSTALLED_DIR}/${VCPKG_TARGET_TRIPLET}/debug/lib" NO_DEFAULT_PATH REQUIRED)
set(LUAJIT_LIBRARY optimized ${LUAJIT_LIBRARY_RELEASE} debug ${LUAJIT_LIBRARY_DEBUG})

set(COMMON_DEFINITIONS WIN32_LEAN_AND_MEAN NOMINMAX _CRT_SECURE_NO_WARNINGS)
set(COMMON_OPTIONS /W4 /permissive- /utf-8 /Zc:__cplusplus /EHsc /MP)

# What SacredBild and Sacred Gear share: the log, formatting, code patches and hooks, signature search. Each DLL links
# its own copy (its own log file, its own Detours transactions).
add_library(sacred_core STATIC
  src/fmt.cpp
  src/host_guard.cpp
  src/instance.cpp
  src/log.cpp
  src/patch.cpp
  src/sig.cpp
)
target_include_directories(sacred_core PUBLIC src PRIVATE ${DETOURS_INCLUDE_DIRS})
target_link_libraries(sacred_core PUBLIC ${DETOURS_LIBRARY})
target_compile_definitions(sacred_core PUBLIC ${COMMON_DEFINITIONS})
target_compile_options(sacred_core PRIVATE ${COMMON_OPTIONS})

# Largest sources first: MSBuild (/MP) and Ninja start compiles in list order, so a big file listed late would
# finish alone at the end of a fresh build.
function(sort_sources_by_size_desc var)
  set(sized)
  set(rest)
  foreach(src IN LISTS ${var})
    if(src MATCHES "\\.cpp$")
      file(SIZE "${CMAKE_CURRENT_SOURCE_DIR}/${src}" size)
      list(APPEND sized "${size}|${src}")
    else()
      list(APPEND rest "${src}")
    endif()
  endforeach()
  list(SORT sized COMPARE NATURAL ORDER DESCENDING)
  list(TRANSFORM sized REPLACE "^[0-9]+\\|" "")
  set(${var} ${sized} ${rest} PARENT_SCOPE)
endfunction()

set(DDRAW_SOURCES
  src/main.cpp
  src/proxy.cpp
  src/config.cpp
  src/crash_dump.cpp
  src/profiler.cpp
  src/firewall.cpp
  src/font_letters.cpp
  src/install_check.cpp
  src/language_files.cpp
  src/report.cpp
  src/settings_cfg.cpp
  src/settings_window.cpp
  src/ui/spanish.cpp
  src/ui/translate.cpp
  src/update_check.cpp
  src/system_ddraw.cpp
  src/game/build.cpp
  src/game/focus.cpp
  src/game/window_fit.cpp
  src/game/frame_hooks.cpp
  src/game/classic_textures.cpp
  src/game/classic_ui.cpp
  src/game/discord_presence.cpp
  src/game/floating_texts.cpp
  src/game/damage_numbers.cpp
  src/game/enemy_panel.cpp
  src/game/fight_notices.cpp
  src/game/foe_cursor.cpp
  src/game/hero_route.cpp
  src/game/hero_step.cpp
  src/game/gameserver.cpp
  src/game/granny_async.cpp
  src/game/granny_parallel.cpp
  src/game/language.cpp
  src/game/language_fonts.cpp
  src/game/map_cache.cpp
  src/game/portal_sound.cpp
  src/game/quest_items.cpp
  src/game/quest_item_names.cpp
  src/game/quest_runes.cpp
  src/game/quest_scripts.cpp
  src/game/notices.cpp
  src/game/script_edits.cpp
  src/game/quest_spawns.cpp
  src/game/script_state.cpp
  src/game/spawn_sides.cpp
  src/game/follower_portraits.cpp
  src/game/jump_landing.cpp
  src/game/quest_drops.cpp
  src/game/quest_companions.cpp
  src/game/held_items.cpp
  src/game/mounted_teleport.cpp
  src/game/region_kills.cpp
  src/game/save_buffer.cpp
  src/game/voice_events.cpp
  src/game/voice_lines.cpp
  src/game/sound_names.cpp
  src/game/collect_button.cpp
  src/game/shown_damage.cpp
  src/game/volume_sliders.cpp
  src/game/hero_remarks.cpp
  src/game/frame_time.cpp
  src/game/combat_master.cpp
  src/game/combo_time.cpp
  src/game/summon_time.cpp
  src/game/follower_arrows.cpp
  src/game/message_time.cpp
  src/game/portraits.cpp
  src/game/menu_return.cpp
  src/game/save_list.cpp
  src/game/save_hero.cpp
  src/game/save_picture.cpp
  src/game/world_overlay.cpp
  src/game/demon_illusion.cpp
  src/game/wisp_lights.cpp
  src/game/map_fog.cpp
  src/game/fight_fixes.cpp
  src/game/music.cpp
  src/game/sound_events.cpp
  src/game/cave_ways.cpp
  src/game/companion_items.cpp
  src/game/compass_tip.cpp
  src/game/diary.cpp
  src/game/overview_map.cpp
  src/game/portal_click.cpp
  src/game/quest_log.cpp
  src/game/towns.cpp
  src/game/world_map.cpp
  src/game/footsteps.cpp
  src/game/freeze_watch.cpp
  src/game/art_aim.cpp
  src/game/art_effects.cpp
  src/game/art_fixes.cpp
  src/game/background_pause.cpp
  src/game/own_text.cpp
  src/game/rune_preview.cpp
  src/game/smith_sockets.cpp
  src/game/smith_table.cpp
  src/game/smith_price.cpp
  src/game/texture_repairs.cpp
  src/game/tree_fade.cpp
  src/game/underworld_portals.cpp
  src/game/loaded_effects.cpp
  src/game/art_keys.cpp
  src/game/art_page.cpp
  src/game/critical_flash.cpp
  src/game/exit_granny.cpp
  src/game/weather_times.cpp
  src/game/rain_snow.cpp
  src/game/night_light.cpp
  src/game/voice_end.cpp
  src/game/footprints.cpp
  src/game/quad_batch.cpp
  src/game/water_bed.cpp
  src/game/view_place.cpp
  src/game/see_through.cpp
  src/game/low_health.cpp
  src/game/repeat_art.cpp
  src/game/save_check.cpp
  src/game/sleep_time.cpp
  src/game/talk_close.cpp
  src/game/windows_settings.cpp
  src/game/rain_sound.cpp
  src/game/quest_lines.cpp
  src/game/loaded_corpses.cpp
  src/game/loaded_clips.cpp
  src/game/loaded_doors.cpp
  src/game/cursor_tracking.cpp
  src/game/attack_clicks.cpp
  src/game/spark_light.cpp
  src/game/spark_limit.cpp
  src/game/spell_lights.cpp
  src/game/spell_zones.cpp
  src/game/loaded_loops.cpp
  src/game/open_wounds.cpp
  src/game/save_compression.cpp
  src/game/potion_counts.cpp
  src/game/attribute_panels.cpp
  src/game/set_lines.cpp
  src/game/attributes.cpp
  src/game/bag_marks.cpp
  src/game/containers.cpp
  src/game/ground_items.cpp
  src/game/ground_light.cpp
  src/game/item_quality.cpp
  src/game/item_sounds.cpp
  src/game/stash_sort.cpp
  src/game/trade.cpp
  src/game/item_lines.cpp
  src/game/item_notes.cpp
  src/game/potions.cpp
  src/game/render_waits.cpp
  src/game/multi_instance.cpp
  src/game/art_timers.cpp
  src/game/cast_clips.cpp
  src/game/cast_key.cpp
  src/game/game_keys.cpp
  src/game/chat_history.cpp
  src/game/hero_sets.cpp
  src/game/static_placeholders.cpp
  src/game/sound_lock.cpp
  src/game/sound_voices.cpp
  src/game/fast_math.cpp
  src/game/granny_math.cpp
  src/game/granny_simd.cpp
  src/game/file_io_stats.cpp
  src/game/file_cache.cpp
  src/game/mapped_files.cpp
  src/game/ground_quads.cpp
  src/game/sprite_quads.cpp
  src/game/sprite_frames.cpp
  src/game/inventory_cells.cpp
  src/game/item_sparkles.cpp
  src/game/key_layout.cpp
  src/game/ground_mesh.cpp
  src/game/world_align.cpp
  src/game/layout_check.cpp
  src/game/skin_check.cpp
  src/game/granny_mesh.cpp
  src/game/gpu_skin.cpp
  src/game/world_passes.cpp
  src/game/aim_assist.cpp
  src/game/pets.cpp
  src/game/area_sectors.cpp
  src/game/auto_sort.cpp
  src/game/controller.cpp
  src/game/hero_move.cpp
  src/game/click_walk.cpp
  src/game/zoom.cpp
  src/game/options_screen.cpp
  src/game/ui_nav.cpp
  src/game/gear_nav.cpp
  src/game/ui_state.cpp
  src/game/ui_windows.cpp
  src/game/movie.cpp
  src/game/d3d_stats.cpp
  src/game/effects_bar.cpp
  src/game/device_proxy.cpp
  src/game/resolution.cpp
  src/game/screenshot.cpp
  src/game/text_edit.cpp
  src/game/text_fixes.cpp
  src/game/ui_draw.cpp
  src/game/lobby_select.cpp
  src/game/version_label.cpp
  src/game/ui_anchor.cpp
  src/game/ui_canvas.cpp
  src/input/bindings.cpp
  src/input/gamepad.cpp
  src/input/inject.cpp
  src/input/input_mode.cpp
  src/input/key_names.cpp
  src/overlay/overlay.cpp
  src/overlay/prompts.cpp
  src/ddraw9/device.cpp
  src/ddraw9/device_skin.cpp
  src/ddraw9/device_ground.cpp
  src/ddraw9/smaa.cpp
  src/ddraw9/directdraw.cpp
  src/ddraw9/format.cpp
  src/ddraw9/model_texture.cpp
  src/ddraw9/gpu.cpp
  src/ddraw9/surface.cpp
  src/ddraw9/vertex_buffer.cpp
  src/render/atlas.cpp
  src/render/batcher.cpp
  src/ui/banner.cpp
  src/ui/form.cpp
  src/ui/form.rc
  src/net/address.cpp
  src/net/adapters.cpp
  src/net/connection.cpp
  src/net/lobby_cancel.cpp
  src/net/net_messages.cpp
  src/net/discord_rpc.cpp
  src/net/net_trace.cpp
  src/net/lan_client.cpp
  src/net/object_refs.cpp
  src/net/session_waits.cpp
  src/net/lan_protocol.cpp
  src/net/lan_server.cpp
  src/net/matchmaker.cpp
  src/net/tincat_shim.cpp
  src/net/udp_endpoint.cpp
  src/net/udp_protocol.cpp
  src/net/udp_transport.cpp
  src/exports.def
  src/version.rc
)
sort_sources_by_size_desc(DDRAW_SOURCES)
# Version resources: version_info.h comes from the version files plus the git short sha (and -dirty), regenerated on every
# build (cmake/VersionInfo.cmake), and is only touched when its text changes.
set(VERSION_INFO_DIR ${CMAKE_BINARY_DIR}/generated)
add_custom_target(version_info ALL
  COMMAND ${CMAKE_COMMAND} -DSRC_DIR=${CMAKE_CURRENT_SOURCE_DIR} -DOUT=${VERSION_INFO_DIR}/version_info.h -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/VersionInfo.cmake
  BYPRODUCTS ${VERSION_INFO_DIR}/version_info.h
  COMMENT "Generating version_info.h"
  VERBATIM)

add_library(ddraw SHARED ${DDRAW_SOURCES})
add_dependencies(ddraw version_info)
target_include_directories(ddraw PRIVATE ${VERSION_INFO_DIR})
target_include_directories(ddraw PRIVATE src ${DETOURS_INCLUDE_DIRS} ${STB_INCLUDE_DIRS})
# The resource script embeds the button prompts' atlas (tools/gen_prompts.py).
set_source_files_properties(src/version.rc PROPERTIES OBJECT_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/src/overlay/prompts.png;${VERSION_INFO_DIR}/version_info.h")
target_link_libraries(ddraw PRIVATE sacred_core ${DETOURS_LIBRARY} imgui::imgui kcp::kcp SDL3::SDL3-static psapi dxguid gdi32 ole32 oleaut32 mfplat mfuuid ws2_32 iphlpapi comctl32 imm32 winhttp delayimp)
target_compile_options(ddraw PRIVATE ${COMMON_OPTIONS})
target_precompile_headers(ddraw PRIVATE src/pch.h)
# SAFESEH must stay off: Detours trampolines are not registered handlers.
# The map file lets tools/profile_report.py name functions in SacredBild's own samples.
target_link_options(ddraw PRIVATE /SAFESEH:NO /MAP)
# Winsock and the IP helper load on first use (LAN relay), Media Foundation with the first movie, Common Controls
# in the settings window (version 6 there, from its activation context).
target_link_options(ddraw PRIVATE /DELAYLOAD:ws2_32.dll /DELAYLOAD:iphlpapi.dll /DELAYLOAD:mfplat.dll /DELAYLOAD:comctl32.dll /DELAYLOAD:winhttp.dll)
set_target_properties(ddraw PROPERTIES OUTPUT_NAME "ddraw")

# Optional: copy the DLL into the game folder after build (-DSACRED_GAME_DIR=...).
set(SACRED_GAME_DIR "" CACHE PATH "Sacred install folder to deploy ddraw.dll into after building")
if(SACRED_GAME_DIR)
  add_custom_command(TARGET ddraw POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:ddraw> "${SACRED_GAME_DIR}/ddraw.dll"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_PDB_FILE:ddraw> "${SACRED_GAME_DIR}/ddraw.pdb")
endif()

# Sacred Gear: the LuaJIT mod kit, a DLL of its own (docs/Gear.md). It does not need SacredBild: SacredBild loads it
# from the game folder, and any other DLL loader (an ASI loader, an injector) can load it instead.
option(SACREDGEAR "Build Sacred Gear (SacredGear.dll)" ON)
if(SACREDGEAR)
  add_library(SacredGear SHARED
    gear/main.cpp
    gear/hooks.cpp
    gear/lua_host.cpp
    gear/tables_lua.cpp
    gear/save_lua.cpp
    gear/net_lua.cpp
    gear/files_lua.cpp
    gear/automation_lua.cpp
    gear/world/world_lua.cpp
    gear/world/party_lua.cpp
    gear/items/items_lua.cpp
    gear/ui/ui_lua.cpp
    gear/world/classes.cpp
    gear/world/classes_alias.cpp
    gear/items/itemuse.cpp
    gear/sounds.cpp
    gear/items/equipevents.cpp
    gear/items/itemtexture.cpp
    gear/items/master.cpp
    gear/world/killstat.cpp
    gear/world/party.cpp
    gear/items/potionpick.cpp
    gear/items/shop.cpp
    gear/world/buffs.cpp
    gear/world/item_fx.cpp
    gear/world/pfx.cpp
    gear/world/pfx_emit.cpp
    gear/world/zones.cpp
    gear/world/gameclock.cpp
    gear/world/weather.cpp
    gear/tables.cpp
    gear/overlay.cpp
    gear/sitehook.cpp
    gear/world/world.cpp
    gear/pipe.cpp
    gear/automation.cpp
    gear/ui/ui.cpp
    gear/ui/padnav.cpp
    gear/ui/text.cpp
    gear/items/pickup.cpp
    gear/items/drops.cpp
    gear/netmsg.cpp
    gear/chat.cpp
    gear/items/inventory.cpp
    gear/items/itemtip.cpp
    gear/save.cpp
    gear/savegames.cpp
    gear/ui/replace.cpp
    gear/gamecfg.cpp
    gear/ui/keyblock.cpp
    gear/ui/input.cpp
    gear/items/itemicon.cpp
    gear/realm.cpp
    gear/ui/rml.cpp
    gear/ui/dds.cpp
    gear/vfs.cpp
    gear/ui/css_compat.cpp
    gear/resource.cpp
    gear/gear.rc
  )
  add_dependencies(SacredGear version_info)
  target_include_directories(SacredGear PRIVATE ${VERSION_INFO_DIR} gear ${LUAJIT_INCLUDE_DIRS}/luajit ${DETOURS_INCLUDE_DIRS} ${STB_INCLUDE_DIRS})
  # The kernel: its parts (gear/lua/kernel.parts) joined into the one chunk gear.rc embeds. gear.rc depends on every file in
  # lua/ and res/, so a new embedded file needs only its line in gear.rc.
  file(STRINGS ${CMAKE_CURRENT_SOURCE_DIR}/gear/lua/kernel.parts GEAR_KERNEL_PARTS REGEX "^[^#].*")
  list(TRANSFORM GEAR_KERNEL_PARTS PREPEND ${CMAKE_CURRENT_SOURCE_DIR}/gear/lua/)
  add_custom_command(OUTPUT ${VERSION_INFO_DIR}/gear_kernel.lua
    COMMAND ${CMAKE_COMMAND} -DLUA_DIR=${CMAKE_CURRENT_SOURCE_DIR}/gear/lua -DOUT=${VERSION_INFO_DIR}/gear_kernel.lua -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/JoinKernel.cmake
    DEPENDS ${GEAR_KERNEL_PARTS} ${CMAKE_CURRENT_SOURCE_DIR}/gear/lua/kernel.parts ${CMAKE_CURRENT_SOURCE_DIR}/cmake/JoinKernel.cmake
    COMMENT "Joining the Sacred Gear kernel"
    VERBATIM)
  # gear.rc embeds the texts gzipped (cmake/PackResource.cmake), under packed/ of the generated directory.
  set(GEAR_PACKED)
  file(GLOB GEAR_TEXTS CONFIGURE_DEPENDS RELATIVE ${CMAKE_CURRENT_SOURCE_DIR}/gear ${CMAKE_CURRENT_SOURCE_DIR}/gear/lua/*.lua ${CMAKE_CURRENT_SOURCE_DIR}/gear/lua/*.rml)
  list(FILTER GEAR_TEXTS EXCLUDE REGEX "^lua/kernel")
  foreach(text ${GEAR_TEXTS} gear_kernel.lua)
    if(text STREQUAL "gear_kernel.lua")
      set(source ${VERSION_INFO_DIR}/${text})
    else()
      set(source ${CMAKE_CURRENT_SOURCE_DIR}/gear/${text})
    endif()
    add_custom_command(OUTPUT ${VERSION_INFO_DIR}/packed/${text}
      COMMAND ${CMAKE_COMMAND} -DIN=${source} -DOUT=${VERSION_INFO_DIR}/packed/${text} -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/PackResource.cmake
      DEPENDS ${source} ${CMAKE_CURRENT_SOURCE_DIR}/cmake/PackResource.cmake
      VERBATIM)
    list(APPEND GEAR_PACKED ${VERSION_INFO_DIR}/packed/${text})
  endforeach()
  add_custom_target(gear_packed DEPENDS ${GEAR_PACKED})
  add_dependencies(SacredGear gear_packed)
  file(GLOB GEAR_EMBEDDED CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/gear/lua/* ${CMAKE_CURRENT_SOURCE_DIR}/gear/res/*)
  list(APPEND GEAR_EMBEDDED ${GEAR_PACKED} ${VERSION_INFO_DIR}/version_info.h)
  set_source_files_properties(gear/gear.rc PROPERTIES OBJECT_DEPENDS "${GEAR_EMBEDDED}")
  target_link_libraries(SacredGear PRIVATE sacred_core ${LUAJIT_LIBRARY} RmlUi::RmlUi ZLIB::ZLIB shell32)
  target_compile_definitions(SacredGear PRIVATE RMLUI_STATIC_LIB SACREDGEAR_BUILD)
  target_compile_options(SacredGear PRIVATE ${COMMON_OPTIONS})
  # SAFESEH off as for ddraw (Detours trampolines); /MAP for profiles.
  target_link_options(SacredGear PRIVATE /SAFESEH:NO /MAP)
  target_precompile_headers(SacredGear PRIVATE gear/pch.h)
  set_target_properties(SacredGear PROPERTIES OUTPUT_NAME "SacredGear")
  if(SACRED_GAME_DIR)
    add_custom_command(TARGET SacredGear POST_BUILD
      COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:SacredGear> "${SACRED_GAME_DIR}/SacredGear.dll"
      COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_PDB_FILE:SacredGear> "${SACRED_GAME_DIR}/SacredGear.pdb")
  endif()
endif()

# The SSE2 replacements for granny.dll's math against the original code (src/game/granny_math.h):
# `grannysimd <path to granny.dll> [bench]`, exit code 0 = passed.
option(SACREDBILD_GRANNYSIMD "Build tools/grannysimd" OFF)
if(SACREDBILD_GRANNYSIMD)
  add_executable(grannysimd tools/grannysimd/grannysimd.cpp src/game/granny_math.cpp)
  target_include_directories(grannysimd PRIVATE src)
  target_compile_options(grannysimd PRIVATE /W4 /permissive- /utf-8 /Zc:__cplusplus /EHsc /MP)
endif()

# Test bench for the UDP transport and the matchmaker client outside the game (tools/nettest/nettest.cpp).
option(SACREDBILD_NETTEST "Build tools/nettest" OFF)
if(SACREDBILD_NETTEST)
  add_executable(nettest
    tools/nettest/nettest.cpp
    src/config.cpp
    src/fmt.cpp
    src/instance.cpp
    src/log.cpp
    src/net/address.cpp
    src/net/adapters.cpp
    src/net/lan_protocol.cpp
    src/net/matchmaker.cpp
    src/net/udp_endpoint.cpp
    src/net/udp_protocol.cpp
    src/net/udp_transport.cpp
  )
  target_include_directories(nettest PRIVATE src)
  target_link_libraries(nettest PRIVATE kcp::kcp ws2_32 iphlpapi winmm)
  target_compile_definitions(nettest PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX _CRT_SECURE_NO_WARNINGS)
  target_compile_options(nettest PRIVATE /W4 /permissive- /utf-8 /Zc:__cplusplus /EHsc /MP)
  target_precompile_headers(nettest PRIVATE src/pch.h)
endif()

# SPDX-License-Identifier: MPL-2.0
# Copyright (c) 2026 retromodding90 and the Open-rFactor contributors
# The port's sources in three lists, and the PC's re-simulation copy (below; PORTING "Platform layer and the port's
# choices per platform"). Read by
# platforms/vita/CMakeLists.txt and by the PC version's CMake (platforms/pc/CMakeLists.txt), so that no list is copied:
#   RFV_SOURCES_COMMON  the game and the port's own logic in standard C, the drawing's logic included: no sce* call, no
#                       vitaGL, only plat.h and gfx.h for the machine (they also compile for the PC);
#   RFV_SOURCES_VITA    the platform layer on the Vita (plat.h): the only files with sce* calls besides the drawing;
#   RFV_SOURCES_VITAGL  the rendering interface (gfx.h) over vitaGL: the only files with gl*, vgl* and GXM calls (step A2
#                       of the PC version, PORTING "Rendering interface"); the PC brings its Vulkan one instead.
# Paths are absolute, under RFV_SRC_DIR (the common code, game/, unless the includer sets it first) and RFV_VITA_SRC_DIR
# (the Vita's platform layer and vitaGL drawing, platforms/vita/src/). The videos' player (RFV_SOURCES_VIDEO, bink.c)
# needs FFmpeg's headers and libraries: ffmpeg.cmake builds them for either machine (rfv_ffmpeg).
if(NOT DEFINED RFV_SRC_DIR)
  get_filename_component(RFV_SRC_DIR "${CMAKE_CURRENT_LIST_DIR}/../game" ABSOLUTE)
endif()
if(NOT DEFINED RFV_VITA_SRC_DIR)
  get_filename_component(RFV_VITA_SRC_DIR "${CMAKE_CURRENT_LIST_DIR}/../platforms/vita/src" ABSOLUTE)
endif()

# The choices of the port's table (port.h) that are types, so made by the build: the definitions the PC's build gives
# the common sources (the Vita's gives none). MB_DOUBLE: the multibody's reals in double, as the game
# (PORT_MULTIBODY_FLOAT 0 on the PC, mbody.h); PHYS_DOUBLE: the rest of the player's car and the free objects in double
# where the game keeps double (PORT_PLAYER_FLOAT 0 on the PC, simreal.h); AI_EVAL_DOUBLE: the float expressions of
# the physics' and the AI's files (physics*.c, ai*.c) evaluated in double and rounded where stored, as the game's x87
# at 53 bits (PORT_AI_FLOAT_EVAL 0 on the PC).
set(RFV_DEFINITIONS_PC MB_DOUBLE PHYS_DOUBLE AI_EVAL_DOUBLE)

set(RFV_SOURCES_COMMON
  ${RFV_SRC_DIR}/common.c
  ${RFV_SRC_DIR}/port.c
  ${RFV_SRC_DIR}/prof.c
  ${RFV_SRC_DIR}/jobs.c
  ${RFV_SRC_DIR}/fsutil.c
  ${RFV_SRC_DIR}/modfs.c
  ${RFV_SRC_DIR}/modfs_cache.c
  ${RFV_SRC_DIR}/modfs_folders.c
  ${RFV_SRC_DIR}/modfs_open.c
  ${RFV_SRC_DIR}/modfs_rooms.c
  ${RFV_SRC_DIR}/modfs_rules.c
  ${RFV_SRC_DIR}/modfs_session.c
  ${RFV_SRC_DIR}/modarc.c
  ${RFV_SRC_DIR}/stocklist.c
  ${RFV_SRC_DIR}/stocklist_names.c
  ${RFV_SRC_DIR}/simthread.c
  ${RFV_SRC_DIR}/mas.c
  ${RFV_SRC_DIR}/matreg.c
  ${RFV_SRC_DIR}/vidstats.c
  ${RFV_SRC_DIR}/osc.c
  ${RFV_SRC_DIR}/lang.c
  ${RFV_SRC_DIR}/image.c
  ${RFV_SRC_DIR}/d3dxdxt.c
  ${RFV_SRC_DIR}/d3dxdxt.h
  ${RFV_SRC_DIR}/d3dxdxt_core.h
  ${RFV_SRC_DIR}/jpeg.c
  ${RFV_SRC_DIR}/png.c
  ${RFV_SRC_DIR}/menu.c
  ${RFV_SRC_DIR}/content.c
  ${RFV_SRC_DIR}/gmt.c
  ${RFV_SRC_DIR}/gmtcrypt.c
  ${RFV_SRC_DIR}/hat.c
  ${RFV_SRC_DIR}/vehrefs.c
  ${RFV_SRC_DIR}/rfm.c
  ${RFV_SRC_DIR}/career.c
  ${RFV_SRC_DIR}/season.c
  ${RFV_SRC_DIR}/opponents.c
  ${RFV_SRC_DIR}/profile.c
  ${RFV_SRC_DIR}/credits.c
  ${RFV_SRC_DIR}/apps.c
  ${RFV_SRC_DIR}/apps_career.c
  ${RFV_SRC_DIR}/apps_draw.c
  ${RFV_SRC_DIR}/apps_field.c
  ${RFV_SRC_DIR}/apps_input.c
  ${RFV_SRC_DIR}/apps_lists.c
  ${RFV_SRC_DIR}/apps_mp.c
  ${RFV_SRC_DIR}/apps_replay.c
  ${RFV_SRC_DIR}/apps_surveys.c
  ${RFV_SRC_DIR}/apps_theme_model.c
  ${RFV_SRC_DIR}/apps_widgets.c
  ${RFV_SRC_DIR}/ui.c
  ${RFV_SRC_DIR}/display.c
  ${RFV_SRC_DIR}/intro.c
  ${RFV_SRC_DIR}/loadbar.c
  ${RFV_SRC_DIR}/movie.c
  ${RFV_SRC_DIR}/settings.c
  ${RFV_SRC_DIR}/objects.c
  ${RFV_SRC_DIR}/deform.c
  ${RFV_SRC_DIR}/soft.c
  ${RFV_SRC_DIR}/physics.c
  ${RFV_SRC_DIR}/physics_files.c
  ${RFV_SRC_DIR}/physics_assembly.c
  ${RFV_SRC_DIR}/physics_load.c
  ${RFV_SRC_DIR}/physics_tyres.c
  ${RFV_SRC_DIR}/physics_head.c
  ${RFV_SRC_DIR}/physics_drivetrain.c
  ${RFV_SRC_DIR}/physics_engine_life.c
  ${RFV_SRC_DIR}/physics_collision.c
  ${RFV_SRC_DIR}/physics_aero.c
  ${RFV_SRC_DIR}/physics_line_aids.c
  ${RFV_SRC_DIR}/physics_ffb.c
  ${RFV_SRC_DIR}/physics_prof.c
  ${RFV_SRC_DIR}/physics_mb_setup.c
  ${RFV_SRC_DIR}/physics_multibody.c
  ${RFV_SRC_DIR}/physics_damage.c
  ${RFV_SRC_DIR}/physics_service.c
  ${RFV_SRC_DIR}/physics_ai.c
  ${RFV_SRC_DIR}/physics_state.c
  ${RFV_SRC_DIR}/physics_ai_control.c
  ${RFV_SRC_DIR}/physics_ai_caps.c
  ${RFV_SRC_DIR}/physics_ai_full.c
  ${RFV_SRC_DIR}/physics_resim.c
  ${RFV_SRC_DIR}/upfile.c
  ${RFV_SRC_DIR}/mbody.c
  ${RFV_SRC_DIR}/mbody_unrolled.c
  ${RFV_SRC_DIR}/mbody_vector.c
  ${RFV_SRC_DIR}/simmath.c
  ${RFV_SRC_DIR}/simmath_trig.c
  ${RFV_SRC_DIR}/ai.c
  ${RFV_SRC_DIR}/ai_drive.c
  ${RFV_SRC_DIR}/ai_field.c
  ${RFV_SRC_DIR}/ai_formation.c
  ${RFV_SRC_DIR}/ai_formwatch.c
  ${RFV_SRC_DIR}/ai_laps.c
  ${RFV_SRC_DIR}/ai_learn.c
  ${RFV_SRC_DIR}/ai_lines.c
  ${RFV_SRC_DIR}/ai_perf.c
  ${RFV_SRC_DIR}/ai_pits.c
  ${RFV_SRC_DIR}/ai_plugin.c
  ${RFV_SRC_DIR}/ai_player.c
  ${RFV_SRC_DIR}/ai_reactions.c
  ${RFV_SRC_DIR}/ai_steps.c
  ${RFV_SRC_DIR}/ai_tick.c
  ${RFV_SRC_DIR}/ai_traffic.c
  ${RFV_SRC_DIR}/ai_walk.c
  ${RFV_SRC_DIR}/ai_yellow.c
  ${RFV_SRC_DIR}/garage.c
  ${RFV_SRC_DIR}/garage_setups.c
  ${RFV_SRC_DIR}/garage_monitor.c
  ${RFV_SRC_DIR}/controls.c
  ${RFV_SRC_DIR}/stepin.c
  ${RFV_SRC_DIR}/shot.c
  ${RFV_SRC_DIR}/ffb.c
  ${RFV_SRC_DIR}/ffbmodel.c
  ${RFV_SRC_DIR}/padsteer.c
  ${RFV_SRC_DIR}/ffbrec.c
  ${RFV_SRC_DIR}/steerfile.c
  ${RFV_SRC_DIR}/steering.c
  ${RFV_SRC_DIR}/wiperfile.c
  ${RFV_SRC_DIR}/carlist.c
  ${RFV_SRC_DIR}/cartree.c
  ${RFV_SRC_DIR}/inputtest.c
  ${RFV_SRC_DIR}/race.c
  ${RFV_SRC_DIR}/race_cameras.c
  ${RFV_SRC_DIR}/race_replay.c
  ${RFV_SRC_DIR}/race_start.c
  ${RFV_SRC_DIR}/race_stewards.c
  ${RFV_SRC_DIR}/race_pits.c
  ${RFV_SRC_DIR}/race_session.c
  ${RFV_SRC_DIR}/race_weather.c
  ${RFV_SRC_DIR}/race_results.c
  ${RFV_SRC_DIR}/race_sound.c
  ${RFV_SRC_DIR}/race_control.c
  ${RFV_SRC_DIR}/race_capture.c
  ${RFV_SRC_DIR}/race_draw.c
  ${RFV_SRC_DIR}/race_net.c
  ${RFV_SRC_DIR}/rearview.c
  ${RFV_SRC_DIR}/results.c
  ${RFV_SRC_DIR}/weather.c
  ${RFV_SRC_DIR}/water.c
  ${RFV_SRC_DIR}/weather_fx.c
  ${RFV_SRC_DIR}/sky.c
  ${RFV_SRC_DIR}/sky_atmosphere.c
  ${RFV_SRC_DIR}/sky_clouds.c
  ${RFV_SRC_DIR}/sky_picture.c
  ${RFV_SRC_DIR}/sky_post.c
  ${RFV_SRC_DIR}/sky_program.c
  ${RFV_SRC_DIR}/sky_weather.c
  ${RFV_SRC_DIR}/grade.c
  ${RFV_SRC_DIR}/splash.c
  ${RFV_SRC_DIR}/splash_half.c
  ${RFV_SRC_DIR}/rainfx.c
  ${RFV_SRC_DIR}/rainfx_expo.c
  ${RFV_SRC_DIR}/rainfx_car.c
  ${RFV_SRC_DIR}/rainfx_maps.c
  ${RFV_SRC_DIR}/rainfx_glass.c
  ${RFV_SRC_DIR}/rainfx_lens.c
  ${RFV_SRC_DIR}/rainfx_drips.c
  ${RFV_SRC_DIR}/vfx.c
  ${RFV_SRC_DIR}/replay.c
  ${RFV_SRC_DIR}/replay_file.c
  ${RFV_SRC_DIR}/replay_playback.c
  ${RFV_SRC_DIR}/nethash.c
  ${RFV_SRC_DIR}/netauth.c
  ${RFV_SRC_DIR}/netdl.c
  ${RFV_SRC_DIR}/netdl_archives.c
  ${RFV_SRC_DIR}/netdl_client.c
  ${RFV_SRC_DIR}/netdl_host.c
  ${RFV_SRC_DIR}/srvnote.c
  ${RFV_SRC_DIR}/srvcopy.c
  ${RFV_SRC_DIR}/netflow.c
  ${RFV_SRC_DIR}/netwire.c
  ${RFV_SRC_DIR}/netzip.c
  ${RFV_SRC_DIR}/netarc.c
  ${RFV_SRC_DIR}/netsvm.c
  ${RFV_SRC_DIR}/porttext.c
  ${RFV_SRC_DIR}/netdht.c
  ${RFV_SRC_DIR}/netfind.c
  ${RFV_SRC_DIR}/netgate.c
  ${RFV_SRC_DIR}/netproto.c
  ${RFV_SRC_DIR}/netrel.c
  ${RFV_SRC_DIR}/netcar.c
  ${RFV_SRC_DIR}/netcheat.c
  ${RFV_SRC_DIR}/netrpwin.c
  ${RFV_SRC_DIR}/netreplay.c
  ${RFV_SRC_DIR}/net.c
  ${RFV_SRC_DIR}/net_admin.c
  ${RFV_SRC_DIR}/net_cars.c
  ${RFV_SRC_DIR}/net_client.c
  ${RFV_SRC_DIR}/net_frame.c
  ${RFV_SRC_DIR}/net_internet.c
  ${RFV_SRC_DIR}/net_migrate.c
  ${RFV_SRC_DIR}/net_race.c
  ${RFV_SRC_DIR}/net_ready.c
  ${RFV_SRC_DIR}/net_receive.c
  ${RFV_SRC_DIR}/net_rendezvous.c
  ${RFV_SRC_DIR}/net_swap.c
  ${RFV_SRC_DIR}/studio.c
  ${RFV_SRC_DIR}/hud.c
  ${RFV_SRC_DIR}/sndfmt.c
  ${RFV_SRC_DIR}/audio.c
  ${RFV_SRC_DIR}/sound.c
  ${RFV_SRC_DIR}/spotter.c
  ${RFV_SRC_DIR}/theme.c
  ${RFV_SRC_DIR}/theme_api.c
  ${RFV_SRC_DIR}/themefont.c
  ${RFV_SRC_DIR}/themestore.c
  ${RFV_SRC_DIR}/third_party/stb_truetype.c
  ${RFV_SRC_DIR}/third_party/dr_mp3.c
  ${RFV_SRC_DIR}/third_party/cgltf.c
  ${RFV_SRC_DIR}/third_party/monocypher/monocypher.c
  ${RFV_SRC_DIR}/third_party/monocypher/monocypher-ed25519.c
  ${RFV_SRC_DIR}/third_party/lzma/7zArcIn.c
  ${RFV_SRC_DIR}/third_party/lzma/7zBuf.c
  ${RFV_SRC_DIR}/third_party/lzma/7zCrc.c
  ${RFV_SRC_DIR}/third_party/lzma/7zCrcOpt.c
  ${RFV_SRC_DIR}/third_party/lzma/7zDec.c
  ${RFV_SRC_DIR}/third_party/lzma/7zStream.c
  ${RFV_SRC_DIR}/third_party/lzma/Bcj2.c
  ${RFV_SRC_DIR}/third_party/lzma/Bra.c
  ${RFV_SRC_DIR}/third_party/lzma/Bra86.c
  ${RFV_SRC_DIR}/third_party/lzma/BraIA64.c
  ${RFV_SRC_DIR}/third_party/lzma/CpuArch.c
  ${RFV_SRC_DIR}/third_party/lzma/Delta.c
  ${RFV_SRC_DIR}/third_party/lzma/Lzma2Dec.c
  ${RFV_SRC_DIR}/third_party/lzma/LzmaDec.c
  ${RFV_SRC_DIR}/main.c
  ${RFV_SRC_DIR}/main_autotest.c
  ${RFV_SRC_DIR}/main_autotest_read.c
  ${RFV_SRC_DIR}/main_cmdtest.c
  ${RFV_SRC_DIR}/main_draw.c
  ${RFV_SRC_DIR}/main_drive.c
  ${RFV_SRC_DIR}/main_drive_tests.c
  ${RFV_SRC_DIR}/main_menu.c
  ${RFV_SRC_DIR}/main_menu_tests.c
  ${RFV_SRC_DIR}/main_mp.c
  ${RFV_SRC_DIR}/main_perf.c
  ${RFV_SRC_DIR}/main_session.c
  ${RFV_SRC_DIR}/main_theme.c
  ${RFV_SRC_DIR}/cmdline.c
  ${RFV_SRC_DIR}/nav.c
  ${RFV_SRC_DIR}/menumouse.c
  ${RFV_SRC_DIR}/uikeys.c
  ${RFV_SRC_DIR}/textinput.c
  ${RFV_SRC_DIR}/trace.c
  ${RFV_SRC_DIR}/occl.c
  ${RFV_SRC_DIR}/texcache.c
  ${RFV_SRC_DIR}/glview.c
  ${RFV_SRC_DIR}/shaders.c
  ${RFV_SRC_DIR}/asm.c
  ${RFV_SRC_DIR}/hlsl.c
  ${RFV_SRC_DIR}/particles.c
  ${RFV_SRC_DIR}/lights.c
  ${RFV_SRC_DIR}/shadows.c
  ${RFV_SRC_DIR}/omni.c
  ${RFV_SRC_DIR}/cockpit.c
  ${RFV_SRC_DIR}/cockpit_displays.c
  ${RFV_SRC_DIR}/cockpit_raster.c
  ${RFV_SRC_DIR}/texanim.c
  ${RFV_SRC_DIR}/pylon.c
  ${RFV_SRC_DIR}/camera.c
  ${RFV_SRC_DIR}/drone.c
  ${RFV_SRC_DIR}/cinema.c
  ${RFV_SRC_DIR}/kiosk.c
  ${RFV_SRC_DIR}/track.c
  ${RFV_SRC_DIR}/track_scn.c
  ${RFV_SRC_DIR}/track_textures.c
  ${RFV_SRC_DIR}/track_build.c
  ${RFV_SRC_DIR}/track_gdb.c
  ${RFV_SRC_DIR}/track_water.c
  ${RFV_SRC_DIR}/track_ground.c
  ${RFV_SRC_DIR}/track_groups.c
  ${RFV_SRC_DIR}/track_aiw.c
  ${RFV_SRC_DIR}/track_pits.c
  ${RFV_SRC_DIR}/track_survey.c
  ${RFV_SRC_DIR}/track_draw.c
  ${RFV_SRC_DIR}/track_sun.c
  ${RFV_SRC_DIR}/track_wet.c
  ${RFV_SRC_DIR}/track_sky.c
  ${RFV_SRC_DIR}/track_tod.c
  ${RFV_SRC_DIR}/spin.c
  ${RFV_SRC_DIR}/spin_survey.c
  ${RFV_SRC_DIR}/spin_textures.c
  ${RFV_SRC_DIR}/spin_livery.c
  ${RFV_SRC_DIR}/spin_gen.c
  ${RFV_SRC_DIR}/spin_meshes.c
  ${RFV_SRC_DIR}/spin_showroom.c
  ${RFV_SRC_DIR}/spin_projectors.c
  ${RFV_SRC_DIR}/spin_body.c
  ${RFV_SRC_DIR}/spin_dent.c
  ${RFV_SRC_DIR}/spin_soft.c
  ${RFV_SRC_DIR}/spin_soft_replay.c
  ${RFV_SRC_DIR}/spin_rain.c
  ${RFV_SRC_DIR}/spin_pieces.c
  ${RFV_SRC_DIR}/spin_load.c
  ${RFV_SRC_DIR}/spin_draw.c
  ${RFV_SRC_DIR}/spin_car.c
  ${RFV_SRC_DIR}/spin_wipers.c
  ${RFV_SRC_DIR}/crew.c
  ${RFV_SRC_DIR}/crew_load.c
  ${RFV_SRC_DIR}/crew_bodies.c
  ${RFV_SRC_DIR}/crew_colours.c
  ${RFV_SRC_DIR}/crew_rope.c
  ${RFV_SRC_DIR}/crew_trolley.c
  ${RFV_SRC_DIR}/crew_steps.c
  ${RFV_SRC_DIR}/crew_feet.c
  ${RFV_SRC_DIR}/crew_life.c
  ${RFV_SRC_DIR}/crew_frame.c
  ${RFV_SRC_DIR}/crew_early_end.c
  ${RFV_SRC_DIR}/crew_jobs.c
  ${RFV_SRC_DIR}/crew_checks.c
  ${RFV_SRC_DIR}/crewtrolley.c
  ${RFV_SRC_DIR}/crewhose.c
  ${RFV_SRC_DIR}/crewpack.c
)

# The pit crew's sealed models (game/crewpack.h; docs/PORTING.md, "The fuel trolley of a private build"): the key that
# opens them. A build without the fuel trolley (the default, and every build of the public sources) links
# crewkey_public.c, which has none: a set's sealed model is then not read and the set keeps its own props.
set(RFV_SOURCES_CREW_KEY
  ${RFV_SRC_DIR}/crewkey_public.c
)
list(APPEND RFV_SOURCES_COMMON ${RFV_SOURCES_CREW_KEY})

# The re-simulation's copy of the player's physics (the physics' files, physics.c and its physics_*.c but the harness's,
# and the multibody's mbody.c, mbody_unrolled.c and mbody_vector.c compiled again, their names renamed: physrp_names.h),
# which the server's judge runs (netreplay.c; docs/MULTIPLAYER.md, "Cheating: the re-simulation"): the PC's only, with
# RFV_DEFINITIONS_RESIM, which tells netreplay.c it is there. The Vita never hosts (~MP Cheat Checks 0) and keeps the
# memory its code and tables would take (2.2 MiB); its recorder answers a server's asks all the same.
set(RFV_SOURCES_RESIM
  ${RFV_SRC_DIR}/physrp.c
  ${RFV_SRC_DIR}/physrp_mb.c
)
set(RFV_DEFINITIONS_RESIM RFV_RESIM_COPY)

# Car Tool (game/cartool.h; docs/CAR_TOOL.md): a closed program of Open-rFactor's releases, cartool.exe beside rfpc.exe,
# opened by the launcher (the author's decision). rfpc.exe, in the working repository too, and the
# Vita link its public piece (RFV_SOURCES_CARTOOL_PUBLIC: the interface main.c calls, Car Tool absent, said once in the
# log at +cartool or +wipertool); the PC's build makes cartool.exe of the engine's objects and Car Tool's own files
# (RFV_SOURCES_CARTOOL) where they are (platforms/pc/CMakeLists.txt).
# The game's Bink videos: bink.c reads them with FFmpeg (LGPL 2.1), for rfpc.exe and the Vita (RFV_SOURCES_VIDEO);
# cartool.exe and dedicated.exe, closed, link bink_none.c instead (RFV_SOURCES_VIDEO_NONE): they carry no FFmpeg and
# play no video, which Car Tool's studio never shows and the dedicated program never plays (docs/RELEASING.md).
set(RFV_SOURCES_VIDEO
  ${RFV_SRC_DIR}/bink.c
)
set(RFV_SOURCES_VIDEO_NONE
  ${RFV_SRC_DIR}/bink_none.c
)
set(RFV_SOURCES_CARTOOL_PUBLIC
  ${RFV_SRC_DIR}/cartool_public.c
)

# The dedicated server (game/dedicated.h; docs/MULTIPLAYER.md, "Step 5: the dedicated server, a closed program"): a
# closed program of Open-rFactor's releases, dedicated.exe beside rfpc.exe, which the launcher's Dedicated server page
# starts (the author's decision). rfpc.exe, in the working repository too, Car Tool and the Vita link
# its public piece (RFV_SOURCES_DEDICATED_PUBLIC: the interface main.c and net.c call, the dedicated server absent: the
# game's word +dedicated answered in the log and a box); the PC's build makes dedicated.exe of the engine's objects, its
# own files (RFV_SOURCES_DEDICATED) and its window (platforms/pc/CMakeLists.txt) where they are, without FFmpeg
# (RFV_SOURCES_VIDEO_NONE: it plays no video). The engine keeps what a server without a car of its own is and what a
# player's game needs of a dedicated server (net.c, race.c, apps.c).
set(RFV_SOURCES_DEDICATED_PUBLIC
  ${RFV_SRC_DIR}/dedicated_public.c
)

set(RFV_SOURCES_VITA
  ${RFV_VITA_SRC_DIR}/plat_vita.c
  ${RFV_VITA_SRC_DIR}/plat_vita_fs.c
)

set(RFV_SOURCES_VITAGL
  ${RFV_VITA_SRC_DIR}/gfx_vitagl.c
  ${RFV_VITA_SRC_DIR}/gfx_vitagl_prog.c
)

# The catalogue's cache (content.c) is keyed with its own sources (build_id.cmake): what reads the VEH, GDB, HDV and
# GEN files and stamps them (byteorder.h: the numbers of the cache's records), the mod archives' layer (modfs*.c,
# modarc.c: an archive's names and dates in the listings), and the platform's file layer, whose listings of folders
# give the dates (the Vita's here; the PC passes its own: build_id.cmake's CATALOG_PLATFORM).
set(RFV_CATALOG_COMMON
  ${RFV_SRC_DIR}/content.c
  ${RFV_SRC_DIR}/content.h
  ${RFV_SRC_DIR}/byteorder.h
  ${RFV_SRC_DIR}/vehrefs.c
  ${RFV_SRC_DIR}/vehrefs.h
  ${RFV_SRC_DIR}/fsutil.c
  ${RFV_SRC_DIR}/fsutil.h
  ${RFV_SRC_DIR}/modfs.c
  ${RFV_SRC_DIR}/modfs_cache.c
  ${RFV_SRC_DIR}/modfs_folders.c
  ${RFV_SRC_DIR}/modfs_internal.h
  ${RFV_SRC_DIR}/modfs_open.c
  ${RFV_SRC_DIR}/modfs_rooms.c
  ${RFV_SRC_DIR}/modfs_rules.c
  ${RFV_SRC_DIR}/modfs_session.c
  ${RFV_SRC_DIR}/modplace.h
  ${RFV_SRC_DIR}/modarc.c
)
# The multiplayer's network identity (docs/MULTIPLAYER.md, "The decisions": the version and a hash of the code that
# touches the simulation and of the simulation-changing port choices; build_id.cmake's RFV_NET_ID): two builds whose
# simulation could differ never race together. The simulation's files are in it with their headers: the physics, the
# AI, the race's own steps (race*.c), the ground the cars stand on (track*.c, hat.c) and the game's random draws
# (gamerand.h). The protocol's own files are in it too.
set(RFV_NET_IDENTITY
  ${RFV_SRC_DIR}/physics.c
  ${RFV_SRC_DIR}/physics.h
  ${RFV_SRC_DIR}/physics_internal.h
  ${RFV_SRC_DIR}/physics_files.c
  ${RFV_SRC_DIR}/physics_assembly.c
  ${RFV_SRC_DIR}/physics_load.c
  ${RFV_SRC_DIR}/physics_tyres.c
  ${RFV_SRC_DIR}/physics_head.c
  ${RFV_SRC_DIR}/physics_drivetrain.c
  ${RFV_SRC_DIR}/physics_engine_life.c
  ${RFV_SRC_DIR}/physics_collision.c
  ${RFV_SRC_DIR}/physics_aero.c
  ${RFV_SRC_DIR}/physics_line_aids.c
  ${RFV_SRC_DIR}/physics_ffb.c
  ${RFV_SRC_DIR}/physics_prof.c
  ${RFV_SRC_DIR}/physics_mb_setup.c
  ${RFV_SRC_DIR}/physics_multibody.c
  ${RFV_SRC_DIR}/physics_damage.c
  ${RFV_SRC_DIR}/physics_service.c
  ${RFV_SRC_DIR}/physics_ai.c
  ${RFV_SRC_DIR}/physics_state.c
  ${RFV_SRC_DIR}/physics_ai_control.c
  ${RFV_SRC_DIR}/physics_ai_caps.c
  ${RFV_SRC_DIR}/physics_ai_full.c
  ${RFV_SRC_DIR}/physics_resim.c
  ${RFV_SRC_DIR}/physics_harness.c
  ${RFV_SRC_DIR}/mbody.c
  ${RFV_SRC_DIR}/mbody.h
  ${RFV_SRC_DIR}/mbody_internal.h
  ${RFV_SRC_DIR}/mbody_unrolled.c
  ${RFV_SRC_DIR}/mbody_vector.c
  ${RFV_SRC_DIR}/simmath.c
  ${RFV_SRC_DIR}/simmath_trig.c
  ${RFV_SRC_DIR}/simmath.h
  ${RFV_SRC_DIR}/simmath_internal.h
  ${RFV_SRC_DIR}/simreal.h
  ${RFV_SRC_DIR}/simeval.h
  ${RFV_SRC_DIR}/simeval_end.h
  ${RFV_SRC_DIR}/simvec.h
  ${RFV_SRC_DIR}/vec3.h
  ${RFV_SRC_DIR}/scalar.h
  ${RFV_SRC_DIR}/byteorder.h
  ${RFV_SRC_DIR}/hash.h
  ${RFV_SRC_DIR}/common.c
  ${RFV_SRC_DIR}/common.h
  ${RFV_SRC_DIR}/textspan.h
  ${RFV_SRC_DIR}/gamerand.h
  ${RFV_SRC_DIR}/ai.c
  ${RFV_SRC_DIR}/ai_drive.c
  ${RFV_SRC_DIR}/ai_field.c
  ${RFV_SRC_DIR}/ai_formation.c
  ${RFV_SRC_DIR}/ai_formwatch.c
  ${RFV_SRC_DIR}/ai_laps.c
  ${RFV_SRC_DIR}/ai_learn.c
  ${RFV_SRC_DIR}/ai_lines.c
  ${RFV_SRC_DIR}/ai_perf.c
  ${RFV_SRC_DIR}/ai_pits.c
  ${RFV_SRC_DIR}/ai_plugin.c
  ${RFV_SRC_DIR}/ai_player.c
  ${RFV_SRC_DIR}/ai_reactions.c
  ${RFV_SRC_DIR}/ai_steps.c
  ${RFV_SRC_DIR}/ai_tick.c
  ${RFV_SRC_DIR}/ai_traffic.c
  ${RFV_SRC_DIR}/ai_walk.c
  ${RFV_SRC_DIR}/ai_yellow.c
  ${RFV_SRC_DIR}/ai.h
  ${RFV_SRC_DIR}/ai_internal.h
  ${RFV_SRC_DIR}/ai_plugin.h
  ${RFV_SRC_DIR}/ai_plugin_abi.h
  ${RFV_SRC_DIR}/race.c
  ${RFV_SRC_DIR}/race_cameras.c
  ${RFV_SRC_DIR}/race_replay.c
  ${RFV_SRC_DIR}/race_start.c
  ${RFV_SRC_DIR}/race_stewards.c
  ${RFV_SRC_DIR}/race_pits.c
  ${RFV_SRC_DIR}/race_session.c
  ${RFV_SRC_DIR}/race_weather.c
  ${RFV_SRC_DIR}/race_results.c
  ${RFV_SRC_DIR}/race_sound.c
  ${RFV_SRC_DIR}/race_control.c
  ${RFV_SRC_DIR}/race_capture.c
  ${RFV_SRC_DIR}/race_draw.c
  ${RFV_SRC_DIR}/race_net.c
  ${RFV_SRC_DIR}/race.h
  ${RFV_SRC_DIR}/race_internal.h
  ${RFV_SRC_DIR}/track.c
  ${RFV_SRC_DIR}/track_scn.c
  ${RFV_SRC_DIR}/track_textures.c
  ${RFV_SRC_DIR}/track_build.c
  ${RFV_SRC_DIR}/track_gdb.c
  ${RFV_SRC_DIR}/track_water.c
  ${RFV_SRC_DIR}/track_ground.c
  ${RFV_SRC_DIR}/track_groups.c
  ${RFV_SRC_DIR}/track_aiw.c
  ${RFV_SRC_DIR}/track_pits.c
  ${RFV_SRC_DIR}/track_survey.c
  ${RFV_SRC_DIR}/track_draw.c
  ${RFV_SRC_DIR}/track_sun.c
  ${RFV_SRC_DIR}/track_wet.c
  ${RFV_SRC_DIR}/track_sky.c
  ${RFV_SRC_DIR}/track_tod.c
  ${RFV_SRC_DIR}/track.h
  ${RFV_SRC_DIR}/track_internal.h
  ${RFV_SRC_DIR}/hat.c
  ${RFV_SRC_DIR}/hat.h
  ${RFV_SRC_DIR}/weather.c
  ${RFV_SRC_DIR}/weather.h
  ${RFV_SRC_DIR}/weather_physics.h
  ${RFV_SRC_DIR}/water.c
  ${RFV_SRC_DIR}/water.h
  ${RFV_SRC_DIR}/objects.c
  ${RFV_SRC_DIR}/objects.h
  ${RFV_SRC_DIR}/deform.c
  ${RFV_SRC_DIR}/deform.h
  ${RFV_SRC_DIR}/soft.c
  ${RFV_SRC_DIR}/soft.h
  ${RFV_SRC_DIR}/upfile.c
  ${RFV_SRC_DIR}/upfile.h
  ${RFV_SRC_DIR}/port.c
  ${RFV_SRC_DIR}/port.h
  ${RFV_SRC_DIR}/netproto.c
  ${RFV_SRC_DIR}/netproto.h
  ${RFV_SRC_DIR}/netrel.c
  ${RFV_SRC_DIR}/netrel.h
  ${RFV_SRC_DIR}/netcar.c
  ${RFV_SRC_DIR}/netcar.h
  ${RFV_SRC_DIR}/physrp.c
  ${RFV_SRC_DIR}/physrp_mb.c
  ${RFV_SRC_DIR}/physrp.h
  ${RFV_SRC_DIR}/physrp_names.h
  ${RFV_SRC_DIR}/physrp_keys.h
  ${RFV_SRC_DIR}/netrpwin.c
  ${RFV_SRC_DIR}/netrpwin.h
  ${RFV_SRC_DIR}/netreplay.c
  ${RFV_SRC_DIR}/netreplay.h
)
set(RFV_CATALOG_VITA
  ${RFV_VITA_SRC_DIR}/plat_vita_fs.c
)
# D3DX's encoder sets the rounding mode around its loops (d3dxdxt.c): no float folded or moved as if it never changed.
if(NOT CMAKE_SCRIPT_MODE_FILE)
  set_source_files_properties("${RFV_SRC_DIR}/d3dxdxt.c" PROPERTIES COMPILE_OPTIONS "-frounding-math")
endif()

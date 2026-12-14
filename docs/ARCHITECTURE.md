# The code's map

This page is for a new reader of the code: what is where, how the parts talk to each other, and where to change what.
Each part is explained in depth in the manuals ([PORTING.md](PORTING.md), [PORTING_PC.md](PORTING_PC.md)) and the
game's behaviour in the specifications ([specs/](specs/)); this page only shows the way.

## The folders

| Folder | What |
|---|---|
| `game/` | the game, written once for every machine: the simulation, the AI, the race, the track and the cars, the menus, the sound, the multiplayer, the rendering's logic, the readers of the game's files |
| `game/third_party/` | the libraries kept in the tree (Monocypher, LZMA, cgltf, dr_mp3, stb_truetype), as their authors wrote them |
| `platforms/pc/src/` | the PC's machine layer (`platform/`), its Vulkan renderer (`vulkan/`), the renderer's choice and the null renderer of `Headless=1` (`gfx/`) |
| `platforms/pc/shared/` | what `rfpc.exe` and the PC's other programs share (`orf_*.c`: the game's video modes, its `Config.ini`, the wheels pack, the force feedback's calibration...) |
| `cmake/` | the build pieces every machine reads: the source lists (`sources.cmake`), FFmpeg (`ffmpeg.cmake`), the caches' and the network's identities (`build_id.cmake`), the licences shipped (`notices.cmake`) |
| `packs/` | the data the port ships beside the program: the pit crew, the weather's sounds, the cars' steering, the wheels |
| `tools/` | the physics bench, the checks, the smoke run, the fuzzers, the analysis scripts |
| `docs/` | the manuals, the specifications, the roadmap, the multiplayer's plan, the modders' pages |

## The families of `game/`

A system is one module: `name.c` with `name.h`, its interface to the rest of the game. A large system is split by
subject into `name_subject.c` files, and `name_internal.h` holds what its files share and nothing else reads. A file
starts with a comment that says what it holds.

| Family | What | Start with |
|---|---|---|
| `main.c`, `main_*.c` | the program's start and its frame: the menus' input and drawing, the driving's frame, the session built from the menus, the multiplayer's pages, the test words of `autotest.txt` | `main.c`, `main_internal.h` |
| `apps.c`, `apps_*.c` | the menus' applications: the game's `APP_` widgets of the pages (the series, the profile, the vehicle, the career, the field, the replays, the multiplayer's lists), the surveys of the test words | `apps.h` |
| `menu.c`, `osc.c`, `nav.c`, `theme*.c` | the game's menu files (UI.OSC and its pages), the navigation between pages, the menu themes in Lua (`~Menu Theme`) | `menu.h`, `nav.h`, `theme.h` |
| `race.c`, `race_*.c` | the session as the game runs it: its steps, the start, the pits, the flags and the stewards, the cameras, the results, the weather given to the cars, the race's part of the multiplayer, the race's drawing | `race.h`, `race_internal.h` |
| `physics.c`, `physics_*.c`, `mbody*.c` | the cars' physics: the vehicle's files, the tyres, the drivetrain, the aerodynamics, the collisions, the damage, the AI's own physics, the multibody of the player's car | `physics.h`, `physics_internal.h`, `mbody.h` |
| `ai.c`, `ai_*.c` | the other drivers: their lines and traffic, their braking walks, their pit stops, the formation lap, the yellow flags, the learning of `Autocalibrate AI Mode` | `ai.h`, `ai_internal.h` |
| `ai_plugin.c`, `ai_plugin_abi.h` | the AI's plugin point: what the engine hands to a plugin the player names in his profile (its AI cars, the track and each car's merged data, and the state of each after each step of its physics while it runs on the player's full model, `~AI Player Physics`); the plugin may give a car's controls back before each step | `ai_plugin.h`, [AI_PLUGIN.md](AI_PLUGIN.md) |
| `track.c`, `track_*.c`, `hat.c` | the track: its scene (SCN), its GDB and its AI's waypoints (AIW), its meshes and materials, its ground and the cars' queries of it, its pits, its time of day, its wet surface | `track.h`, `track_internal.h`, `hat.h` |
| `spin.c`, `spin_*.c` | the cars as drawn: their GEN meshes fitted by the upgrades, their liveries, their wheels, their dents, their wipers, the showroom | `spin.h`, `spin_internal.h` |
| `cockpit*.c`, `hud.c`, `rearview.c` | the cockpit's instruments, the driving HUD from `rFHUD.mas`, the mirrors | `cockpit.h`, `hud.h` |
| `weather.c`, `weather_fx.c`, `weather_physics.h` | the session's weather: the hour, the air, the clouds, the rain, the track's wetness; its effects outside the physics; the weather handed to the physics | `weather.h` |
| `sky.c`, `sky_*.c` | the port's dynamic sky: the atmosphere, the clouds, the lightning, the scene's light (`~Dynamic Sky`) | `sky.h` |
| `rainfx.c`, `rainfx_*.c` | the port's rain on the cars: their wetness, the drops on the glass and the body, the wipers' clearing | `rainfx.h` |
| `garage.c`, `garage_*.c` | the garage: the setups, their `.svm` files, the monitor's pages | `garage.h` |
| `replay.c`, `replay_*.c` | the replays: the recorder, the `.Vcr` file, the playback | `replay.h` |
| `crew.c`, `crew_*.c` | the port's animated pit crew (`packs/pitcrew`) | `crew.h` |
| `net.c`, `net_*.c`, `net*.c` | the multiplayer: the session (`net_*.c`), the protocol (`netproto.c`), its reliable layer (`netrel.c`), the remote cars (`netcar.c`), the downloads (`netdl*.c`), the Internet list (`netdht.c`, `netfind.c`), the router (`netgate.c`), the passwords (`netauth.c`), the cheating checks (`netcheat.c`, `netreplay.c`) | `net.h`, [MULTIPLAYER.md](MULTIPLAYER.md) |
| `modfs.c`, `modfs_*.c`, `modarc.c` | the mods as archives of the game's `Mods` folder and of its categories `Mods/Series` and `Mods/Locations`, seen as files under the game's folder (`~Mod Archives`) | `modfs.h`, `modplace.h` |
| `sound.c`, `audio.c`, `sndfmt.c` | the game's sounds from its own files, over the machine's sound output | `sound.h` |
| `gmt.c`, `mas.c`, `image.c`, `rfm.c`, `profile.c`, `settings.c`, `content.c`... | the readers of the game's files: models, archives, pictures, series, the player's profile, the options, the catalogue of cars and tracks | each one's header |
| `glview.c`, `shaders.c`, `hlsl.c`, `asm.c` | the drawing's common layer: the screen and its targets, the 2D of the HUD and the menus, the game's programs and the mods' shaders | `glview.h`, `shaders.h` |
| `port.h`, `port.c` | the port's choices: what the port does that the game does not, one line each with its Vita and PC values | `port.h` |
| `common.c`, `fsutil.c`, `ascii.h`, `hash.h`, `iniline.h`... | the helpers every file shares: paths, texts, names, files, hashes, the lines of the game's ini files | `common.h` |
| `plat.h`, `gfx.h`, `jobs.h` | the three interfaces to the machine: the platform, the renderer, the work on several cores | the headers |
| `simmath*.c`, `gamerand.h`, `simreal.h`, `simeval.h` | the simulation's own mathematics, the game's random generator, the precision of the simulation's numbers | `simmath.h`, `gamerand.h` |

## The machines

The game's code is standard C and reaches the machine through three interfaces only: `game/plat.h` (files, folders,
clock, threads, input, sound output, network sockets, the libraries it loads, the log), `game/gfx.h` (everything drawn) and `game/jobs.h` (work
spread over the cores, built on `plat.h`). A function the game needs from the machine goes into one of them and into
every machine's implementation, never behind an `#ifdef` in `game/`.

- **The PC** (`rfpc.exe`): `platforms/pc/src/platform/plat_pc*.c` implement `plat.h` (files and roots, the window, the
  keyboard and the mouse, DirectInput's controllers, XInput's pads, the display modes, the UDP sockets; the processor's
  time by function sampled for the bench, `plat_pc_sample.c`);
  `platforms/pc/src/vulkan/vk_*.c` implement `gfx.h` with Vulkan (`vk_core.c` the device, `vk_frame*.c` the frame and
  its passes, `vk_prog*.c` the game's programs written as GLSL, `vk_hlsl.c` the mods' shaders through glslang,
  `vk_tex.c` the textures, `vk_post.c` and `vk_tone.c` the picture's last passes: the sky's effects, the tone
  mapping). PC manual: PORTING_PC "The PC platform layer" and PORTING_PC "The rendering interface on the PC".
- **The port's choices per machine**: a line of `game/port.h` has a value for the Vita and one for the PC; the PC's is
  the game's behaviour (PORTING "Platform layer and the port's choices per platform").

## How the parts talk to each other

### The program's frame

`main()` (`game/main.c`) starts the machine, finds the game's folder, mounts the mod archives (`modfs.c`), opens the
display, reads the menus' files and the content's catalogue, then runs one frame after another until the player
leaves. Each frame:

1. the multiplayer's datagrams in and out (`net_frame`, on the main thread, while no step runs);
2. the controllers and the pointer read;
3. when a session is driven, the driving's frame (`main_drive.c` `drive_frame`): the steps of the simulation, the
   views, the HUD, the swap;
4. otherwise the menus' frame: the page's input (`main_menu.c`), the requests of the pages (a session to load, a
   series to change), the menus' drawing (`main_draw.c`, or the menu theme's).

### The simulation, in fixed steps

The simulation advances in steps of 1/60 s, whatever the frame rate: a frame runs as many steps as its time owes
(`race.c` `race_run_steps`, then `race_update` for each step). A step runs the AI cars (their ticks of 1/40 s, in
passes), the player's car (`phys_step`: sub-steps of 1/360 s, with the player's commands of each one, `stepin.c`), the
pit crew, the weather, the race's control and the replay's recorder. The drawing never moves the simulation: the
cameras and the effects read the state the steps left.

- **On several cores.** In a driving frame the steps run on a second core (`simthread.c`) while the main thread draws
  the state the last frame left (PORTING "Simulation on several cores"). Inside the steps, the AI cars' passes run on
  worker threads (`phys_ai_ahead`, through `jobs.c`); they read only their own car and write only it, so the result is
  the same byte for byte whatever the number of workers (PORTING "Simulation spread over several threads";
  `tools/simscan.py` checks it).
- **A plugin of the AI.** A library the player names in his profile (`ai_plugin.c`, [AI_PLUGIN.md](AI_PLUGIN.md))
  is told each AI car of the field and, while the AI cars run on the player's full model (`~AI Player Physics`,
  [AI_PLAYER_PHYSICS.md](AI_PLAYER_PHYSICS.md)), a car's state after each of its steps of 1/360 s, numbered by the
  car's steps and stamped with its physics time: the plugin point sets the physics' step hook (`phys_set_step_hook`)
  for the session, called on the thread that runs the steps, one car at a time. A plugin that receives only changes
  nothing, so a step's result is the same with or without it; one that asks for the controls may give a car's controls
  before each step (a car it shifts has the automatic aids step aside). Without a plugin named, or when one cannot be
  used, nothing of it runs.
- **The same numbers everywhere.** The simulation's mathematics go through `simmath.h` (PORTING "Mathematical
  functions of the simulation"), its random draws through `gamerand.h` (PORTING "The game's random generator"), and
  the common code is built with `-ffp-contract=off`, so that every machine computes the same race.
- **The network's identity.** The files that can change the simulation's result are listed in `cmake/sources.cmake`
  `RFV_NET_IDENTITY`; their hash is part of the multiplayer's identity, so two builds whose race could differ never
  play together.

### The drawing

The race's drawing (`race_draw.c`) prepares the views (the main view, the mirrors, the cockpit's faces, the shadows'
and the reflections' targets), then draws the track (`track_draw.c`), the cars (`spin_draw.c`), the sky, the
particles and the rain, then the HUD (`hud.c`) and the menus' 2D (`glview.c`). What is drawn, in which order, with
which program, is decided in `game/`; every draw goes through `gfx.h`, whose implementation is the machine's (PORTING
"Rendering interface"). The programs are described once (`shaders.c`: the game's materials; `sky_program.c`: the sky)
and each renderer writes them in its own language; the mods' HLSL shaders are read in `hlsl.c` and `asm.c`.

### The network

The multiplayer's session (`net.c`) runs on the main thread between the frames' steps. A server or a client sends and
receives the port's own protocol (`netproto.c`: every message bounded and checked) over a reliable layer (`netrel.c`)
on the machine's UDP sockets (`plat.h`). Each machine simulates the cars it drives and sends their states; the others
are remote cars (`netcar.c`), which the steps read through the AI's remote source at their own clock. Joining a server
may download its mods (`netdl.c`); the Internet list is found through BitTorrent's DHT (`netdht.c`, `netfind.c`).
The plan, the protocol's rules and the security model: [MULTIPLAYER.md](MULTIPLAYER.md).

### The game's files

Every reader opens files through `plat.h`'s file functions (`plat_open`, `plat_read`...), which `modfs.c` implements
over the machine's own: the archives of the game's `Mods` folder are then files under the game's folder for every
reader (PORTING "Mod archives (port choice)"). The game's files are only read, never written; what the port writes
goes into its own folders (`plat_own_root`, `plat_port_dir`, `plat_cache_dir`).

## Where to change what

- **A physics rule.** In the `physics_*.c` file of its system (`physics_tyres.c`, `physics_aero.c`,
  `physics_drivetrain.c`...; the multibody in `mbody*.c`; the multibody's written-out solver `mbody_unrolled.c` is
  written by `tools/gen_mbody_unrolled.py`: change the script). Read the specification it follows first (its
  `spec_*.md` section is cited in the code). Then run the physics bench (`tools/simtest/README.md`) and the smoke run:
  every difference must be explained by the change.
- **A screen.** The game's pages are the player's `UI.OSC`, read as they are (`menu.c`, `osc.c`); what a page's
  widgets do is in `apps_*.c` (the `APP_` widgets), `garage*.c` (the garage's pages) or `settings.c` (the options); the
  pages' input and drawing are `main_menu.c` and `main_draw.c`, the navigation `nav.c`. The driving's HUD is `hud.c`;
  a menu theme is `theme*.c` and its Lua scripts (`docs/MODDING_THEMES.md`).
- **A port option.** A new line of `game/port.h`'s `enum PortChoice` with its comment (the long description), and its
  row in `game/port.c` (its `~Key`, its Vita value, its PC value: the PC's is the game's behaviour). The code reads it
  with `port_value`, `port_on` or `port_fixed`, never with a constant of its own. The manual gets its section. A choice
  that can change the race (the physics, the AI, the rules) is also part of the network's identity.
- **A file format.** Its reader in `game/` (`gmt.c`, `mas.c`, `image.c`, `rfm.c`, `track_scn.c`, `track_gdb.c`,
  `track_aiw.c`, `physics_files.c`, `replay_file.c`, `sndfmt.c`...), from its specification. A reader takes the bytes
  and their count and refuses what does not fit; a reader of a downloaded file gets a fuzz target in
  `tools/filefuzz/`.
- **A translated text.** The game's own texts come from the game's dictionary (`lang.c`, `lang_tr`): never translated
  by the port. A text the port adds to the game's pages is English in the code and translated in the port's small
  dictionary, `porttext.c` (PORTING "The port's texts in the game's language").
- **A machine.** A need of the game from the machine goes into `plat.h`, `gfx.h` or `jobs.h` and into each machine's
  implementation (`platforms/pc/src/`); never an `#ifdef` of a machine in `game/`.
- **A new file.** It goes into its list of `cmake/sources.cmake` (the common sources, a machine's, the closed
  programs'), and into `RFV_NET_IDENTITY` when it can change the simulation's result.

The rules every change follows (the clean room, the game's exact behaviour, the port's choices, the checks) are in
[CONTRIBUTING.md](CONTRIBUTING.md).

## `tools/`

| Tools | What |
|---|---|
| `simtest/` | the physics bench: the cars' physics without the rest of the game, 32 reference outputs (needs an rFactor 1 installation) |
| `aiplugin/` | the example plugin of the AI's plugin point (`game/ai_plugin_abi.h`, [AI_PLUGIN.md](AI_PLUGIN.md)) and its build |
| `smoke.py`, `simlog_diff.py` | the PC's smoke run (a headless race of `rfpc.exe`) and the comparison of its simulation lines |
| `check_all.py` | every check in one command (below) |
| `check_build.py` | the common code and the bench compiled with zig cc, without any file of the game (the CI's) |
| `code_quality.py` | the code's readability figures (long files and functions, copies, exe addresses...) against `code_quality_baseline.txt`, which may only go down |
| `doc_refs.py` | the references of the code and the docs to the manuals' headings |
| `simscan.py` | what a simulation function reads and writes (the threads' rule) |
| `gen_mbody_unrolled.py`, `gen_physrp.py` | the files written by a script: the multibody's written-out solver, the names of the re-simulation's copy of the physics |
| `netfuzz/`, `filefuzz/`, `fuzz_driver.h`, `netdht/`, `netsim.py`, `natsim.py`, `netgap.py` | the multiplayer's fuzzers and simulators (the protocol's readers, the downloaded files' readers, the DHT, a lossy network, a router) |
| `ci_pc.py` | the CI's PC build on Windows |
| `helpers.py` | the helpers the Python tools share (a percentile, a file's SHA-256) |
| `telemetry/` | the plugin that records the real game's telemetry |
| the rest | analysis scripts, each with its use in its first lines (`camlog.py`, `ffbrec.py`, `hatcheck.py`, `stocklist.py`...) |

## The checks in one command

```
python -I tools/check_all.py [--baseline <a run on main>] [--root <rFactor 1>] [--userdata <frozen UserData>]
```

It builds the PC version (and the VPK where the Vita's sources and the VitaSDK are), then runs the checks that need no
file of the game (`check_build.py` with `gen_mbody_unrolled.py --check` and `code_quality.py --check`, the Python
tools compiled, `doc_refs.py`, the site's figures and the launcher's translations where they are), then, with an
rFactor 1 installation (`--root` or `RFACTOR_ROOT`), the physics bench in both precisions and the smoke run with 0 and
2 workers and in the rain. Each check says PASS, FAIL, or SKIPPED with its reason (no Windows, no installation, a part
not in this checkout). Run it on `main` first (`--out` a folder of your own), then on your branch with `--baseline`
that folder: the bench's outputs and the smoke's simulation lines are compared with it. `--no-build` keeps the
programs already built. The options are in the script's first lines.

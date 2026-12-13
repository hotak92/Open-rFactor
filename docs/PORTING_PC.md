# Manual of the PC version: Open-rFactor (folder rfpc)

Document for carrying on the work. Last update: 22 November 2026 (errors of substance found by the translation corrected, `docs/translation/content_errors.md`; this header was not kept up to date after 15 November 2026: each section carries its own date, §25 to §32 go on to 18 November 2026). Before: 15 November 2026 (XInput pads: the Xbox pad read through XInput in its DirectInput place, separate triggers, preset, vibrations, navigation with the pad; presets of the installation; submodule `rfvita` on the branch `xinput`, fb536de, §6.9, §15). Before: 14 November 2026 (step D2, PC side: the game's window, surface, mouse and cursor, anti-aliasing, presentation and the display keys of `Config.ini`; submodule `rfvita` at 61ae624). Before: 14 November 2026 (step D1: the game's commands and force feedback through DirectInput 8, `rfvita` at 30fa5ba; step C: the complete Vulkan rendering, `rfvita` at 4200676; step B: the PC skeleton, `rfvita` at 67c0aed).

## 1. Goal

A PC x64 version in Vulkan of the clean-room recreation of rFactor 1, **entirely faithful to the real game**. The Vita version (`rfvita`) keeps its adaptations to the console. Both versions share the game's code: a function is written once, in the common code (`game/`), and serves both.

**Make the most of everything the PC allows** (the user's request, 14 November 2026), with a clear line:
- **On by default**: everything that only lifts a limit of the 2006 machine, without changing anything in the game's behaviour or picture. For example: 64 bits (no more memory limit of 2 to 4 GB with the big mods), all the cores, Vulkan, background loading and caches, modern screen resolutions and refresh rates, modern controls (pads, wheels, force feedback).
- **As an option, off by default**: everything that would change the picture or the behaviour of the real game, even for the better. Each option is named, documented and can be turned off.
- The game's graphics options (filtering and anisotropy, anti-aliasing, details) stay the game's, read in its settings.

## 2. Organisation

| Folder | Contents |
|---|---|
| `game/` | the game's common code, drawing included (`glview.c`, `shaders.c`, `hlsl.c`, `spin.c`, `track.c`, `cockpit.c`, `particles.c` behind the rendering interface `gfx.h`) |
| `platforms/pc/src/platform/` | PC platform layer (`plat.h`): `plat_pc.c` (machine, settings, journal, memory, threads, clock, word of the game's random generator, sound, text input), `plat_pc_fs.c` (roots, files, folders, copy of `UserData`), `plat_pc_input.c` (window made from `rfpc.ini`, surface, focus, keyboard, the system's mouse and cursor, pad of the menus, test words of `window.txt`), `plat_pc_dinput.c` (pads, wheels, pedals, force feedback and the G27's lights through DirectInput 8), `plat_pc_xinput.c` (the XInput pads among the game's devices, their preset, their motors, the simulated pad of the tests, §6.9); `pc.h` (what the PC's files share); `pc_compat.h` (force-included in the common code, §6.6) |
| `platforms/pc/src/gfx/` | the rendering interface `gfx.h` on the PC (§8): `gfx_pc.c` (the choice of the renderer, what both renderers answer alike), `gfx_null.c` (the null renderer of `Headless`), `gfx_pc.h` |
| `platforms/pc/src/vulkan/` | the Vulkan renderer (§7, §8): `vk_core.c` (instance, device, swap chain), `vk_mem.c` (memory), `vk_tex.c` (textures), `vk_frame.c` (frames, command buffers, submissions, the frame's end, the device made again) and its family `vk_frame_*.c` (`_record` the passes recorded by threads, `_targets` targets, views and passes, `_draw` states, buffers and draws, `_prepass` the depth prepass and the ambient occlusion, `_shadows` the sun's cascades and the cars' cover maps, `_copies` the copies and reading the pixels, `_rain` the rain drawn over the cars' parts and glass, `_checkpoints` the option Checkpoints; `vk_frame_internal.h` what they share), `vk_prog.c` (programs, glslang, caches) with `vk_prog_glsl.c` (their GLSL), `vk_hlsl.c` (HLSL shaders of the mods), `vk_int.h` |
| `platforms/pc/cmake/` | `zig-toolchain.cmake`: the toolchain (§5) |
| `tools/` | tools: `smoke.py` (the smoke run: one headless run of `rfpc.exe` on a fresh copy of a profile, its journal kept; `AGENTS.md`), `simlog_diff.py` (compares the `sim` lines of two journals) |
| `docs/` | this manual |
| `build/`, `dist/`, `run/` | outputs of the build (`build/pc/release`, `build/pc/debug`, `build/pc/zig`), program (`dist/rfpc`, `dist/rfpc-debug`) and its folder `run/`: outside the repository |

There is no shader folder: the programs are written in GLSL at run time (§8.6).

## 3. Planned steps

1. **A, in `rfvita`: separate what depends on the machine.**
   - A platform layer: files, threads and clock, commands, sound output, keyboard, journal. **A1 done** (67c0aed).
   - A rendering interface whose first implementation is vitaGL (`gfx.h`). **A2 done** (7cbb2a8).
   - The port choices specific to the Vita gathered and set per platform (`port.h`, done).
   - Nothing changes in the Vita's behaviour: harness, pictures, simulation identical in serial and in parallel.
   - Fixes of the common code found at step B (simulation maths, the game's random generator, paths under the own root, path buffers, key of the catalogue): **done** (4200676, §10.4).
2. **B, here: the PC skeleton. Done on 14 November 2026** (§5, §6, §9, §10).
   - CMake x64, window and commands, sound, PC platform layer.
   - Reading the game, copy of `UserData`, menus.
3. **C, here: the complete Vulkan rendering. Done on 14 November 2026** (§7, §8, §11).
   - The game's programs in GLSL, then SPIR-V.
   - HLSL shaders of the mods compiled at run time.
   - Render targets: mirror, dials drawn by the GPU like the game.
   - Effects.
4. **D: faithfulness.**
   - The game's commands (DirectInput), wheels and force feedback: **D1 done on 14 November 2026** (common: `rfvita` 30fa5ba; PC: §6.7, §12).
   - Display and 2D interface (resolution and window, interface area, menus in 800 × 600, mouse and cursor, focus, `Max Framerate`, keys of `Config.ini`: `FSAA`, `VSync`, `WidescreenUI`): **D2 done on 14 November 2026** (common: `rfvita` 61ae624; PC: §7, §8.3, §13).
   - Comparison with the real game.

5. **E: multi-core.** The real rFactor ran on one core only, which limited full grids. The PC version uses all the cores, without changing anything in the game's results: each parallelisation must give a simulation identical byte for byte to the serial mode, and an identical picture. What is planned:
   - the simulation on its own thread, as on the Vita (already done in the common code);
   - the physics and the controllers of the AI cars spread over the cores, the game's order kept for what depends on it (random draws, contacts);
   - recording the Vulkan commands on several threads (the command pools per thread are ready, §8.2);
   - loading (track, cars, textures, shaders) in the background;
   - the effects and the sound on their own threads.
   - A "serial" mode stays available for comparison, like `serial` / `parallel` today.

## 4. Differences between the PC version and the Vita version

| | Vita | PC |
|---|---|---|
| Rendering | vitaGL (GXM), programs in CG | Vulkan 1.3, programs in GLSL written at run time (§8) |
| Textures | cap of 1024 and cache, GPU memory budget, recompression | the game's, at their size and in their format (BC1 to BC3 kept) |
| Cube maps | resampled in longitude / latitude | real cube maps (`texture(samplerCube, R)`) |
| Mirror | target limited to 1024 wide | the game's size |
| Cockpit dials | drawn by the CPU | drawn by the GPU, like the game |
| Programs | 3 textures at most, uniforms resized | like the game |
| Vertices | normals and tangents packed | in float (`~Packed Vertices` 0) |
| Mod shaders | translated into CG; `DEPTH` output impossible on the SGX | compiled by glslang as Direct3D 9 HLSL, `DEPTH` written |
| Simulation | limited catch-up if the console falls behind; on the second core | like the game; serial by default (`~Simulation Threads` 0), `parallel` to try it |
| Mathematical functions of the simulation | `simmath.c` (rfvita) | the same, compiled from the same source: same bits (§10.3) |
| The game's random generator | `gamerand.h`, word per thread in newlib's block | `gamerand.h`, word per thread `_Thread_local` (§6.4) |
| Profiles | `ux0:data/rfvita/UserData` (the Vita's copy) | `run/UserData` (the PC's copy) for the player's installation; an Open-rFactor copy's own `UserData` (§6.2) |
| The game's commands | the Vita's pad, the port's codes (`PS Vita.ini`, `~Vita Pad Bindings` 1) | the game's (`~Vita Pad Bindings` 0): pairs of the profile's controller file, JOY1 to JOY3 and force feedback through DirectInput 8, keyboard in DIK codes (§6.7) |
| Force feedback | none (no motor; `~Force Feedback Model` 0) | the port's model: the torque of each front wheel's tyre and geometry at every step, sent by a thread of its own (`~Force Feedback Model` 1, §45) |
| Steering per car | none (`~Steering Per Car` 0: Steering Wheel Range for every car) | each car's steering wheel rotation and power steering, the axis scaled, a soft stop, the drawn wheel 1 for 1 (`~Steering Per Car` 1, §47) |
| C library | newlib 4.1.0 (VitaSDK) | Windows' UCRT and zig's compiler-rt (outside the simulation) |
| Screen and interface | 960 × 544; menus in a 4:3 box (`~Menus 4:3` 1), cross drawn at the cursor (`~Drawn Cursor` 1), the screen's cadence (`~No Frame Limiter` 1) | the window's surface in pixels, the game's interface area (`WidescreenUI`), the system's mouse and cursor, `Max Framerate`, `FSAA` as multisampling, `VSync` (§7) |

## 5. Build

```
powershell -File <Open-rFactor>\platforms\pc\build_pc.ps1                 (Release: dist\rfpc\rfpc.exe)
powershell -File <Open-rFactor>\platforms\pc\build_pc.ps1 -Config Debug   (dist\rfpc-debug\rfpc.exe, validation layer)
powershell -File <Open-rFactor>\platforms\pc\build_pc.ps1 -Clean          (makes the build folder again)
```

The script checks the tools, configures once (`build/release` or `build/debug`), builds, and writes a commented `rfpc.ini` beside the exe if it is missing. The result: `rfpc.exe` (5 MiB, SDL3 linked statically) and its `rfpc.pdb`, and **`glslang.dll`** (8.4 MiB, the Vulkan SDK's, copied beside it at build time, §8.6). From the system come: `vulkan-1.dll` (driver), `dinput8.dll` (pads and force feedback, §6.7), the UCRT (Windows 10 and later) and, for `glslang.dll` only (built by MSVC), the Visual C++ 2015–2022 runtime (`MSVCP140.dll`, `VCRUNTIME140.dll`, `VCRUNTIME140_1.dll`), present on most gaming PCs. Without it, `glslang.dll` does not load: only the programs already in `run/cache/spirv` can be used (journal: `vulkan: glslang.dll not found beside rfpc.exe…`); to be settled for a distribution (§14).

### 5.1 Toolchain: zig cc 0.16

**Choice: `zig cc` 0.16.0** (clang 20, mingw-w64 headers, the system's UCRT), target `x86_64-windows-gnu`, with CMake 3.25+ (4.4.3 here) and Ninja (1.13).
- The common code is GNU C: `__atomic_*` (`texcache.c`), `__sync_*` (`audio.c`), attributes (`mbody.h`), `strings.h`, `unistd.h`, `malloc.h`. MSVC 2022's `cl.exe` has none of that, and the Build Tools 17.14 installed have no clang-cl (only clang-format and clang-tidy): a compatibility layer in front of each common file would have been needed.
- Step A1 already compiled the 43 common files for Windows x64 with `zig cc`: same compiler, same headers.
- zig comes from the Python package `ziglang` (`pip install ziglang==0.16.0`, already present). `cmake/zig-toolchain.cmake` finds it (or `RFPC_ZIG`) and writes once small `.cmd` relays in `build/zig` (`cc`, `c++`, `ar`, `ranlib`, `rc`) with its path: CMake wants one program per tool.
- `AGENTS.md` announced MSVC: its "Build" line is updated.

### 5.2 Options

- **Common code** (`RFV_SOURCES_COMMON` of `sources.cmake`, drawing included since A2, and the PC's own `RFV_SOURCES_RESIM`, the re-simulation's copy of the player's physics, with `RFV_DEFINITIONS_RESIM` (manual, "Multiplayer: the re-simulation"); `RFV_SOURCES_VITAGL` and `RFV_SOURCES_VITA` are never compiled here): `-std=gnu11 -O3 -ffp-contract=off -fno-math-errno`, like the Vita (`-O3 -fno-math-errno`), **without contracting `a*b+c` into FMA** (the Vita's VFPv3 has none; the harness is compiled the same way; `simmath.c` too). The target is the x86-64 baseline (SSE2), whatever the machine that builds: no FMA instruction either. `-include platforms/pc/src/platform/pc_compat.h` (§6.6).
- **PC code**: `-O2 -Wall`. Debug: `-g` everywhere and `RFPC_DEBUG` (validation layer by default).
- The build is **without warnings** (`-Wall`, a few benign families of the common code turned off in `CMakeLists.txt`).
- The common sources come from `cmake/sources.cmake` (`RFV_SRC_DIR`, `RFV_SOURCES_COMMON`), with no copied list. `RFPC_DIST` another output folder.
- `build_id.h` is made by the common script (`cmake/build_id.cmake`): the renderer's identity is that of `platforms/pc/src/vulkan/vk_prog.c`; the catalogue's key takes the PC's file layer (`-DCATALOG_PLATFORM=platforms/pc/src/platform/plat_pc_fs.c`, whose listings give the dates).

### 5.3 Dependencies (one version, one hash)

| Library | Version | Fetched | Role |
|---|---|---|---|
| SDL3 | 3.4.18 (2 October 2026) | `FetchContent`, archive of the release, SHA-256 `9c75cf16…34a3`; static, without renderer, GPU or camera | window, focus, keyboard, mouse, pad of the menus (XInput and HIDAPI gamepads; out of DirectInput, §6.7), sound output, text input, Vulkan loader |
| zlib | 1.3.2 | `FetchContent`, SHA-256 `bb329a0a…9d16`; its 15 sources compiled here into one static library | MAS archives, replays, catalogue |
| FFmpeg | 7.1.5 (20 June 2026) | `FetchContent` of the official archive `ffmpeg.org/releases`, SHA-256 `de668509…558f` (signature `.asc` checked); configured by its `configure` (Git's `sh`), built here into three shared libraries beside `rfpc.exe` since 8 December 2026 (`avformat-61.dll`, `avcodec-61.dll`, `avutil-59.dll`; `cmake/ffmpeg.cmake`, §18); LGPL 2.1 | the game's Bink videos: demuxer `bink`, decoders `bink`, `binkaudio_rdft`, `binkaudio_dct` |
| Vulkan | SDK 1.4.363.1 (`C:\VulkanSDK\1.4.363.1`, `VULKAN_SDK`) | headers only; the loader `vulkan-1.dll` is opened by SDL at run time (no link to `vulkan-1.lib`) | Vulkan; validation layers in Debug |
| DirectInput 8 | the system's (`dinput8.dll`); linked through `dinput8` and `dxguid` (mingw libraries provided by zig) | pads, wheels, pedals (JOY1 to JOY3), force feedback, the G27's lights (§6.7) |
| glslang | the one of SDK 1.4.363.1 (`Bin\glslang.dll`) | copied beside the exe at build time; opened by `LoadLibrary`, called through its C interface (`glslang_c_interface.h`) | GLSL and HLSL to SPIR-V at run time (§8.6, §8.7) |

Nothing is installed on the machine: the archives go into `build/*/_deps`. FFmpeg also needs, at the first build of a folder, Git for Windows' `sh` and Python (§18).

## 6. The PC platform layer (`src/platform`)

All of `plat.h` is implemented. `plat_id` = `PLAT_PC`: the whole `port.h` table is off (journal: `port choices (PC): Texture Max Size=0, … Simulation Threads=0, Catch-up Limit=0, …`).

### 6.1 Machine, settings, journal

- `plat_start`: console in UTF-8, clock, `timeBeginPeriod(1)`, the exe's folder taken as the current folder (relative paths, `run/` by default, start from the exe wherever it is launched from; they no longer need to be short: the common code's buffers are `PATH_CAP`, 512 bytes, since 4200676), reading the settings, roots, SDL (pad of the menus, sound; SDL kept out of DirectInput), check of the installation, copy of `UserData`, then the enumeration of the game's controllers (DirectInput, §6.7).
- **Installation not found** (without `UIData/UI.OSC`): with a window, the game's screen says so (`show_message` of `main.c`, drawn like the rest, End = Start to quit); without a window (`Headless`), a message box and exit.
- **Settings**: `rfpc.ini` beside the exe (`Key=Value`), then the command line (`--Key value`, `--Key` alone is 1), which wins. Keys: `GameRoot` (`--root`), `RunDir` (`--run`), the window (`Width`, `Height`, `Fullscreen`, `Display`, `Refresh`, §7.1), the display keys of `Config.ini` read again on top (`WidescreenUI`, `FSAA`, `VSync`, `SubViews`, `ShaderLevel`, §7.3), `Validation`, `Checkpoints` (diagnostic of a device's loss: a checkpoint before each draw, §30.5, §30.6, and what held a faulting GPU address, §30.8), `Robustness` (diagnostic of a device's loss: the GPU's accesses bounded, §30.7), `Headless`, `QuitAfter` (tests: number of frames before a clean exit), `TestVolume` (tests: volume of the output in per cent when `autotest.txt` is there, 2 by default), `TestWindowed` (tests: a full screen asked drawn in a window, the exclusive full screen's steps without its display mode, §75.2), the options off by default (`ControllerHotPlug`, §6.7; `ExclusiveFullscreen`, `Tearing`, `NoFocusPause`, §7.5; `NoOverlays`, §75.4); test settings of the rendering: `TestAllPrograms`, `TestNoShaders` (§8.6); the folder of the animated pit crew's sets, a port feature: `PitCrewDir` (§34); the port's choices, `~Name=value` (the machine's value of a choice of `game/port.h`, under a profile's `rfvita_options.ini`; the Open-rFactor launcher writes them, §40.5). The `rfpc.ini` that `platforms/pc/build_pc.ps1` writes (if it is missing) names them all, as commented lines except `GameRoot`, `RunDir` and `Headless`.
- **Journal**: `log.txt` in `run/` (the one of `main.c`, with its three previous journals); each line also on the console and in the debugger (`plat_log_echo`). Since 4 December 2026 `rfpc.exe` is a window program (linked with `-Wl,--subsystem,windows`: zig cc ignores `-mwindows`), so no console opens beside the game; its output goes to the file or the pipe it is given (the tests'), else to the console it was started from, when there is one (`shared/orf_console.h` `orf_console`, which `plat_pc.c` calls). `Open-rFactor.exe` is linked the same way (`launcher.cmake`; its `orf_console` attaches the same way for the command line). The platform's lines (`pc_log`) written before `main.c` gives its writer are kept, then written: `gfx_init`, called just after `glview_set_log`, plugs `pc_log` into `glview_log` (since step D1; before, they went only to the console).
- `plat_emulator_words` = 0; `plat_exit`: Vulkan stopped (its validation summary), SDL, exit.

### 6.2 Roots and data

- `plat_game_root(0)` = the installation, read only: `GameRoot`, else the first folder above `rfpc.exe` that holds `UIData/UI.OSC` (rfpc put in the installation, as here). With neither, there is no installation to read: rfpc says so in a message box (the folder it searched from, `GameRoot=` in `rfpc.ini` or `--root`) and ends, in a window as without one.
- `plat_own_root`, `plat_port_dir` = `run/` (`RunDir`, relative to the exe); `plat_cache_dir` = `run/cache`. In an
  Open-rFactor copy, `plat_own_root` is the copy's root (below).
- **First start** (the player's own installation): `<game>/UserData` is copied into `run/UserData` (into `run/UserData.part`, renamed at the end: an interrupted copy is made again); the game's read-only files become writable in the copy. The real `UserData` is never written afterwards, nor read, except its `Controller` folder (the game's `ControllerDir`): a controller file added to the installation after the first start is offered too (§6.9).
- **The installation is never written.** Since 4200676, the common code writes everything under `plat_own_root` (garage, replays, results, §10.4). The "map of the installation" of `plat_pc_fs.c` stays as a net for the functions of `plat.h`: a path under `<game>/UserData` always means `run/UserData`, except `UserData/Controller` and the files in it (since 15 November 2026: treated like the rest of the installation); any other path under `<game>` is written into `run/<same path>`, read there if it exists there and in the installation otherwise; a folder lists both. Deleting or renaming a file that exists only in the installation fails. Checked at step B: no file date changed under `<rFactor>` (outside `rfpc`) after a complete race.
- **An Open-rFactor copy** (26 November 2026, §40.1): an installation made by the installer carries `OpenRFactor.install` at its root; `rfpc` says so at its start (`rfpc: game ... (Open-rFactor's copy, ...)`). The copy belongs to Open-rFactor: its installer and its launcher may change its game files (the rain tyres, `Config.ini`). **Its own folders** (27 November 2026, the user's request: "the ReplayFridge and the UserData folder are in rfpc/run, when the game's at the root should simply be used"): `rfpc` uses the copy's `UserData`, `ReplayFridge` and the folders its `Config.ini` names (`ReplayDir`, `LogDir`...) as the game uses its own, from its root: `plat_own_root` is the copy's root and the map above is off (`g_copy`); `run/` keeps only the port's files (`log.txt`, `autotest.txt`, `shaders.txt`, `cache/`). A copy started by a version before has its profiles and replays in `run/UserData` and `run/ReplayFridge`: at the start, `pc_copy_takes_run` puts each such folder of `run/` (`UserData`, `ReplayFridge` and the first part of `SaveDir`, `ReplayDir`, `LogDir`, `ScreenShotsDir`, `ControllerDir`) back at the copy's root, nothing removed: every file of `run/`'s folder goes to its place at the root (it is the one rfpc and the launcher read and wrote since rfpc's first start in the copy, so it wins); a different file of the root it replaces is first moved, at its same place, into `<folder>.before-<date>` at the copy's root; a file the same at the root is left; a file only at the root stays; then `run/`'s folder is renamed `<folder>.moved-<date>` (kept; the player may remove it); a file that could not be copied leaves `run/`'s folder as it is for the next start. The log says it: `rfpc: the copy's own UserData: run/UserData put back at <copy>/UserData (6 files copied, 12 the same left, 2 of the copy's replaced: those put aside in UserData.before-<date>); run's folder kept as UserData.moved-<date>`. The common code takes the profiles from `<own root>/UserData` (the game's default `SaveDir`), as before. A folder without the mark is the player's own installation, read only, as above: nothing changes there (`run/`, its copy of `UserData`, the map).

### 6.3 Files

UTF-8 to UTF-16 (`CreateFileW`, `FindFirstFileW`…), `/` or `\`. A table of handles (1,024); each handle keeps its position and reads and writes through `OVERLAPPED`: `plat_pread` does not move the position, and the threads can read the same file. Read, write and delete sharing (the journal can be read during the game, rotated while it is open). `plat_dir_*` reads the whole folder at opening (`.` and `..` skipped, UTC dates). `plat_space`: `GetDiskFreeSpaceExW`.

Libraries (the AI's plugin point, `docs/AI_PLUGIN.md`; `plat_lib_open`, `plat_lib_symbol`, `plat_lib_close` in `plat_pc.c`): `LoadLibraryExW` with `LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_DEFAULT_DIRS`, so that what the library needs is taken from its own folder and from the system's, never from the current folder nor from the `PATH`; `GetProcAddress`; `FreeLibrary`.

### 6.4 Threads, clock, per-thread state

- Win32 threads; the core asked for is a **preferred core** (`SetThreadIdealProcessor`), not a hard affinity: the scheduler knows the machine better (hybrid cores, other programs). Stack: at least 1 MiB reserved (the Vita's sizes, 32 KiB for the mixer, are too tight in x64). Priorities: sound highest, streaming above normal. Thread names (`SetThreadDescription`).
- `thread_core_count` = logical cores (32 on the development machine). Win32 semaphores, `SRWLOCK` mutexes.
- `thread_now_us`: `QueryPerformanceCounter`; `thread_sleep_us`: high-resolution timer (fallback `Sleep`).
- **The game's random generator**: `thread_rand_state` returns the thread's word (`_Thread_local`, 1 in a new thread), which `game_rand` of `gamerand.h` (the `rand()` of the game's MSVC 2005 CRT, in the common code) advances.
- `thread_state_get` / `set`: the SSE control register (`MXCSR`) takes the place of the FPSCR, and the word of the game's random generator goes from one thread to the other with it.

### 6.5 Memory

`plat_heap_size` = 0 (no floor), `plat_heap_info` says nothing, `plat_large_malloc` = `malloc`, no `mspace` (the track's batches take the heap), `plat_block_size` = `_msize`.

### 6.6 What the common code takes from the C library (`pc_compat.h`)

Force-included in front of each common file (never in front of the PC's): **`fopen` / `gzopen`**. The common code still opens a few files through the C library (streams and `.Vcr` of `replay.c`, test pictures of `cockpit.c` and `occl.c`, `autotest.txt`), all under the own folder; their paths are in UTF-8, like all the port's: they are opened by their UTF-16 form (`_wfopen`, `gzopen_w`), which the UCRT's `fopen` (the system's code page) would not do.

`rand()` no longer goes through here: the common code has its generator (`gamerand.h`, §6.4), and no longer takes any mathematical function of the C library in the simulation (`simmath.c`).

### 6.7 Commands and force feedback (step D1)

The common code of step D1 (`rfvita` 30fa5ba: `controls.c`, `ffb.c`, `inputtest.c`; "Commands and force feedback of the PC, common part" of `docs/PORTING.md`) reads the pairs of the profile's controller file like the game and computes the force feedback. The platform gives it the game's devices (`plat_joy_*`, `plat_keys`, `plat_focus`) and plays the effects (`plat_ffb_*`). Spec: `docs/specs/spec_pc_entrees.md` (§11: what step D1 of the PC added to it).

**Choice: DirectInput 8 itself for the pads, wheels, pedals, the force feedback and the G27's lights** (`plat_pc_dinput.c`), SDL3 for the window, the focus, the keyboard, the mouse and the pad of the menus (`plat_pc_input.c`). What SDL 3.4.18 does not do like DirectInput (read in its sources):
- its DirectInput joysticks line up the axes present one after the other without saying which is X, RZ or a slider, impose the range −32,768…32,767 and, when a device with force feedback is opened, send `DISFFC_RESET` and **put back the driver's centring** (`DIPROPAUTOCENTER_ON`), while the game does not touch it as long as `FFB Effects Level` is 0; its HIDAPI joysticks (PlayStation, Switch…) have the layout of a console pad, not the one DirectInput sees;
- its DirectInput haptics: an infinite duration (`SDL_HAPTIC_INFINITY`) becomes 0xFFFFFFFF × 1,000 µs on 32 bits, that is **71.6 minutes** (the steering effect would stop in a long race); periods in milliseconds (the game gives them in µs); gain in per cent; each effect put on all the actuators (3 at most); update without `DIEP_NORESTART` (the driver may restart the effect); no "actuators off" for the pause; and the escape of the G27's lights does not go through SDL.

All this being possible through DirectInput itself, it is done like the game: the pads, the force feedback and the lights have no difference of their own on the PC, except those of the list "Remaining differences" below. SDL no longer enters DirectInput (`SDL_HINT_JOYSTICK_DIRECTINPUT` = 0 before `SDL_Init`, `plat_pc.c`) and its haptics are no longer initialised. Links: `dinput8` and `dxguid` (the system's libraries, provided by zig; `dinput8.dll` comes from Windows).

**Slots JOY1 to JOY3** (`plat_pc_dinput.c`; spec §1.1, §1.3, §6):
- at start (end of `plat_start`) and at each `plat_joy_enumerate` (the game's re-enumerations, `ffb.c`): DirectInput 8 (`DirectInput8Create`, version 0x800), game controllers plugged in (`DI8DEVCLASS_GAMECTRL`, `DIEDFL_ATTACHEDONLY`), **in DirectInput's order**: the first three are JOY1, JOY2, JOY3, the next ones ignored (the game's rule; with the port choice `~All Game Controllers`, on by default on the PC since 21 November 2026, the next ones are JOY4 to JOY16: §33); a device is designated by its DirectInput instance; with the port choice `~Controllers Keep Their Slots` (on by default on the PC since 27 November 2026), each device the profile remembers goes back to its slot whatever DirectInput's order, the new ones to the free slots (§42); no code according to a device's name (except the G27's lights, like the game);
- opening like the game (spec §11.1): simple joystick format (`c_dfDIJoystick`: X, Y, Z, RX, RY, RZ, sliders 0 and 1, 4 hats, 32 buttons), **exclusive background** cooperation, capabilities, **dead zone 0 for the whole device**, acquisition; all three opened, closed and opened again (the game's double pass). The cooperation needs a window: a "message-only" helper window of the port (like SDL's), which also exists without a game window (`Headless`);
- what the game reads from a device (`plat_joy_info`): product name (`tszProductName`, in UTF-8), buttons and hats declared, force feedback (`DIDC_FORCEFEEDBACK`), axes of the format present (by offset), **range of each axis read** (`DIPROP_RANGE`, never set: 0…65,535 for almost all), actuators in the device's order (`DIDOI_FFACTUATOR`), kept by their objects and put on the format's axes by those objects, never by the enumerated offsets, which are the device's own (§33);
- journal: `rfpc: JOY1 "<name>" (DirectInput, vendor 045e product 0b13): axes X Y Z RX RY, 16 buttons, 1 hats, force feedback none` (a range other than 0…65,535 between brackets after the axis; with force feedback, its actuators; "G27 lights"); `rfpc: no game controller (DirectInput): JOY1 to JOY3 empty`.

**Reading** (once per frame, at the end of `plat_pad_read`): `Poll`, then the state of each slot, as DirectInput gives it: an absent axis is 0 (the common code reads it at the low stop, spec §3.1), an absent hat −1 (centred), a button is pressed when its byte has the high bit; hats in hundredths of a degree or `PLAT_HAT_CENTRED`. Failed reading: the last values kept, `lost` = 1, new acquisition **at most every 3 s** (one timer for all three), then reading again; the same device plugged back is found again by DirectInput (same instance) and takes its place back; a new device waits for the re-enumeration. Journal: `JOY1 lost (unplugged or taken)…`, `JOY1 acquired again`.
- **Option `ControllerHotPlug`** (`rfpc.ini` or `--ControllerHotPlug 0`; **on by default since 27 November 2026**, the user's wish, though it changes the game's behaviour: the one option of this kind on by default; `ControllerHotPlug=0` gives the game's, a device plugged in found only at the game's next enumeration): when a device arrives (`WM_DEVICECHANGE`, `RegisterDeviceNotification` on the helper window), for 5 s and every 0.5 s, the game controllers that are in no slot take the empty slots, in DirectInput's order (with `~Controllers Keep Their Slots`: each to the slot the profile remembers for it, the new ones to the free slots, §42). Their force feedback comes at the next Reset FFB, as for a device that came back.
- **XInput pads** (Xbox): since 15 November 2026, with the port choice `~XInput Pads` (1 on PC, by default), read through XInput in the place DirectInput gives them, with its layout, their triggers also each on its own axis, and their motors: §6.9; DirectInput no longer shows them twice. With `~XInput Pads="0"` (a profile's `rfvita_options.ini`): read through DirectInput as the game reads them (triggers combined on Z, d-pad as hat 0, buttons in the HID driver's order), without force feedback, as at step D1.

**Keyboard** (`plat_keys`; since 15 November 2026, §16): the system keyboard of **DirectInput** opened on the game's window (`plat_pc_dinput.c`, `pc_kbd_read`: the 256 DIK keys as DirectInput gives them), its cooperation level taken from `Keyboard Flags` of the profile's controller file (`plat_keyboard_flags`); without a window (`Headless`) or if DirectInput refuses it, the SDL state of each scancode as before: SDL → DIK table: the DIK code is the key's "set 1" scancode (+ 0x80 for the keys prefixed E0), where SDL reads Windows' scancodes; Pause and Num Lock by their DirectInput meaning (0xC5, 0x45); keypad "=" at 0x8D (`DIK_NUMPADEQUALS`). **Everything at 0 without the focus** (the game reads no key without it) and during a text input (and the frame after), like the pad of the menus. The game names only DIK 0–89 and 128–215; the other codes (F16 to F24, multimedia keys…) are kept all the same.

**Focus** (`plat_focus`): `SDL_EVENT_WINDOW_FOCUS_GAINED` / `LOST`; without a window (`Headless`), always 1. Since step D2, the common code pauses the session and its sounds when the focus is lost and resumes it when it comes back (spec §2.3, §9.6), and sleeps `Inactive Sleep Time` as long as it does not have it; it also does the Reset FFB when the focus comes back in a session. The mixer is never cut. Option `NoFocusPause`: §7.5.

**Pad of the menus** (`PlatPad`, provisional, as at step B): the first pad that SDL knows as a gamepad (XInput or SDL's HIDAPI drivers; `rfpc: menu pad: "Xbox Series X Controller" (SDL gamepad)`), buttons by position (south = Cross, east = Circle, west = Square, north = Triangle), shoulders LB / RB = L1 / R1 (the page's tabs), triggers LT / RT = L / R (one page of a list), Back = Select, Start, sticks, d-pad. This is not the game (no navigation of the menus with the pad, spec §4.3): it is the port's tool, completed on 15 November 2026 (§6.9.5). **The keyboard is no longer a pad** (15 November 2026, submodule with the menu mouse, `docs/PORTING.md` "Menu mouse (PC) and touch screen (Vita)"): it is the game's keyboard (`plat_keys`), which the common code reads like the game: in the menus Enter clicks the page's `EnterTarget`, Esc its `EscTarget` (none in `UI.OSC`), nothing else; in the car Esc opens the exit box (up / down arrows and Enter choose in it); arrows, Space, Tab, Page Up / Down, Home and End no longer do anything in the menus. **Outside the menus the pad of the menus does nothing** (6 December 2026): in the car a gamepad acts only through the commands the player bound (6.9.5.1).

**Coding of the game's pairs** (spec §2; corrected: the first number is a **type**, not a device):
- `(0, n)`: a keyboard key, n = DIK code of the key's position (names of a QWERTY keyboard: Enter 28, S 31, Q 16, arrows 200 / 208 / 203 / 205…); 89 = unbound;
- `(1, n)`: an element of a pad; **the code alone designates the slot and the element** (interleaved codes): half-axes X…RZ (odd: + side, even: − side) JOY1 1–12, JOY2 30–41, JOY3 110–121; sliders S0 / S1 JOY1 102–105, JOY2 106–109, JOY3 154–157; buttons 1 to 16 JOY1 13–28, JOY2 42–57, JOY3 122–137; button 17: 29 / 161 / 177; buttons 18 to 29: 58–69 / 162–173 / 178–189; buttons 30 to 32: 158–160 / 174–176 / 190–192; four hats per pad (up, right, down, left): JOY1 70–85, JOY2 86–101, JOY3 138–153;
- another type: nothing;
- files shipped: G27 Accelerate Y− (4, `Center` of Y at 1), Brake RZ− (12), Clutch In S1− (105), Pit Display B18 (58), paddles B5 / B6 (17 / 18), looks on hat 0; G25 pedals combined on slider 0 (102 / 103); profile `xfg` (Xbox pad seen by DirectInput) Accelerate Z− (6), Brake Z+ (5);
- the reading, the names shown ("JOY1 B18"…) and the capture are in `controls.c` (common).

**Force feedback** (`plat_ffb_*`; spec §5, §11.1): the DirectInput effects that `ffb.c` describes, made as the game makes them:
- `plat_ffb_device` (first effect of a device): unacquire, `DIPROP_FFGAIN` = 10,000 × `FFB Gain` cut towards zero (given by the common code, `ffb.c`, as the game converts it; rounded before 21 November 2026), `DIPROP_AUTOCENTER` off, acquire again; if the centring cannot be turned off: 0 and no effect on that device (journal). With `FFB Effects Level` 0 or `FFB Gain` 0, nothing is opened or touched: the driver's centring stays (gain 0 and the options' strength slider from −100 % to 100 %, whose sign goes into `FFB steer force input max` and `FFB rumble strip pull factor`: `PORTING.md`, "Commands: the force feedback strength slider from −100 % to 100 %", spec `spec_pc_entrees.md` §18);
- `plat_ffb_create`: a `DIEFFECT` in Cartesian coordinates on the axes' offsets (`DIEFF_CARTESIAN | DIEFF_OBJECTOFFSETS`; a spring on its actuators' objects, `DIEFF_OBJECTIDS`, as the game: §33), duration (infinite: `INFINITE`), the effect's gain, without trigger button or delay, envelope when it has times (the hit: fall to 0 over 0.1 s), and the parameters of its type: periodic (sine, square, triangle, rising and falling sawtooth) with amplitude, offset and **period in µs**, constant force, friction, damper, spring (one condition per axis, 8 axes at most); downloaded as soon as it is created (the device is acquired);
- `plat_ffb_update`: `SetParameters(DIEP_TYPESPECIFICPARAMS | DIEP_NORESTART)`, with `DIEP_DIRECTION` for the constant force (the hit): the game's flags; an update never restarts the effect, and a driver that cannot change it while it plays refuses, as for the game (journal, once per effect);
- `plat_ffb_start`: `Start(iterations, 0)`, 0 iterations = `INFINITE`; `plat_ffb_stop`; `plat_ffb_free` (stop, unload, release); `plat_ffb_release` (the slot's remaining effects released, the device to be prepared again);
- `plat_ffb_actuators` (pause): `DISFFC_SETACTUATORSOFF` / `DISFFC_SETACTUATORSON`, the game's command (the effects run, no force comes out, conditions included);
- `plat_ffb_leds` (the G27's lights, slot whose name contains "Logitech G27", like the game): the game's escape to the Logitech driver (`IDirectInputDevice8::Escape`, command 0, block of 20 bytes: its size, version 1, rpm, rpm of the first light, rpm where all are lit); a refusal of the driver is written once;
- at exit (`plat_exit`): effects released, devices given back.

**Remaining differences with the game** (named; updated on 15 November 2026, §16):
- ~~keyboard never exclusive, display flag not followed~~: the game's whole rule since 16 November 2026 (§28);
- the pad of the menus is the port's (§6.9.5); the mouse is the game's since step D2 (§7.2);
- cooperation window: the game's (DirectInput opened at its creation, like the game, §28); the port's helper window only without a window (`Headless`) and for `ControllerHotPlug`;
- the 3 s timer of the lost devices follows the real clock: the game compares it with its global elapsed time (spec §14.5), equivalent;
- the 9 ms sampling thread (`Fixed Rate Inputs`) is not ported (common code: reading per frame; spec §14.4); the analogue filter is (`Analog Control Filter`, common).

### 6.8 Sound, text input

- **Sound**: `plat_audio_open(48000, 512)` opens an SDL3 stream on the default output; `plat_audio_write` waits as long as more than one block is queued (the previous block is playing), like the Vita's output.
- **Program exit and sound** (16 November 2026): `plat_exit` (window closed, `QuitAfter`) comes from the main thread at any moment, while the mixer's thread (`audio.c`) is in `plat_audio_write`; `SDL_Quit` freed the stream under it (read of freed memory in `SDL_GetAudioQueueQueued`, `SDL_audioqueue.c` line 614: the end of about one test in 20 to 60 stopped with an access violation, code 139 or 127 in Git Bash, or else `ExitProcess(0)` won the race and the error went unnoticed). Found with a temporary exception reporter (stack symbolised through the PDB), the same on the base 5cbd845 (2 in 80 runs) and with the shadows (1 in 60): older than the shadows. Fixed: `plat_exit` raises a flag then waits until no call is in `plat_audio_write` (`audio_stop_writers`), a call that comes after no longer touches the stream; 180 runs afterwards (menu and race alternately), no violation.
- **Volume of the tests**: when `autotest.txt` is in the own folder (`RunDir`), the whole output is turned down to `TestVolume` per cent (2 by default; 100 leaves it as it is) by the gain of the SDL stream, after the mixing and the game's volumes; the journal says so (`rfpc: sound: test (autotest.txt): output turned down to 2 %`). Reason: each test build runs from its own folder, and Windows' mixer, which keeps one volume per program path, starts again at full volume for each new one. A normal game (without `autotest.txt`) is never turned down.
- **Text input** (15 November 2026, with point 8 of "Menu mouse (PC) and touch screen (Vita)" of `docs/PORTING.md`): the PC's keyboard types into the entry boxes **like the game**, through its key queue (common code `uikeys.c`, `textinput.c`: Tab to the next box, Esc empties and ends, Enter ends without clicking the `EnterTarget`, a click elsewhere gives the keyboard back keeping the text). The platform says the keyboard's language (`plat_keyboard_language`: that of Windows' active layout, `GetKeyboardLayout`; 0 without a window or when the pad led last) and the character of a key (`plat_key_char`: `ToAsciiEx` on the layout of the language asked for: the active one, or another of that language that the user installed, `GetKeyboardLayoutList`, the program never loads a layout into the system; without it, the active one (M: the game has its own tables); language 0: the keyboard's real state, the game's "Windows conversion"; otherwise Shift, Alt as AltGr and Num Lock from the code's flags, Ctrl without effect as in the game's tables; a dead key gives its sign). SDL's text input (`plat_text_start`) no longer serves the boxes opened with the keyboard and the mouse; a box opened from the pad takes the port's keyboard (§6.9.5). Without a window (`Headless`), 0: the port's keyboard serves.

### 6.9 XInput pads (`plat_pc_xinput.c`, port choice `~XInput Pads`), pad of the menus, presets (15 November 2026)

The user's request: "review the controls: add XInput, which will get a default preset, and a possible navigation with the pad". **The driving preset (§6.9.3, §6.9.4) is removed on 15 November 2026** ("the preset, for the moment, remove it; we just keep the preset of the menu navigation"): rfpc no longer writes `Xbox Controller (XInput).ini` and no longer offers it; the XInput reading and the navigation of the menus with the pad stay. Under DirectInput, which the game reads, an Xbox pad has its two triggers on a single Z axis (they cannot be read separately: pressed together, they cancel out) and no force feedback: it is a limit of 2006 that XInput lifts without changing anything in the game, so **on by default** (rule of §1). Common part: `docs/PORTING.md`, "XInput pads of the PC, pad of the menus and presets (common part)"; spec: `spec_pc_entrees.md` §13.

**6.9.1 Place and reading.**
- At each enumeration (start, the game's re-enumerations, `ControllerHotPlug`), a controller that DirectInput lists and whose HID path (`DIPROP_GUIDANDPATH`) contains "IG_" (Microsoft's rule) is an XInput pad. With `~XInput Pads` at 1 (PC column of `port.h`), its slot, the one DirectInput's order gives it (or, with `~Controllers Keep Their Slots`, the one the profile remembers for its DirectInput instance: §42), is read through SDL's gamepads (SDL's XInput driver; SDL stays out of DirectInput) and DirectInput does not open it: **a single device**. With 0 (key `~XInput Pads="0"` of a profile's `rfvita_options.ini`, read when it loads: the devices are then enumerated again), DirectInput's view, like the game.
- Which SDL gamepad is which DirectInput device: the same HID path when SDL has it, else the same vendor and the same product, else the first one left of the XInput family (path `XInput#n`, "IG_", Xbox pad); two identical pads may therefore be swapped compared with DirectInput's order (XInput and DirectInput say nothing that links them).
- Reading once per frame (`pc_joy_read`); a pad that went away (sleep, unplugged) keeps its last values (`lost` = 1) and is searched for again at most every 3 s, like a lost DirectInput device. Without a gamepad found for it, the slot is opened by DirectInput (journal).
- Journal: `rfpc: JOY1 "Xbox Controller (XInput)" (XInput through SDL: "Xbox Series X Controller", XInput#0, vendor 045e product 0b13; DirectInput's view left out): axes X Y Z RX RY S0 S1 …, 16 buttons, 1 hat, force feedback on X Y (its motors)`; with 0: `rfpc: JOY1: an XInput pad, read as DirectInput shows it (~XInput Pads 0: the triggers on Z, no motors)`.

**6.9.2 What the game sees** (a DirectInput device with DirectInput's layout, plus what XInput adds; name "Xbox Controller (XInput)" whatever the model, XInput giving all of them the same layout):

| Element of the game | Pad | Values |
|---|---|---|
| X, Y | left stick | 0 left / up … 65,535 right / down |
| Z | LT and RT together, like DirectInput | 32,767 at rest, LT towards 65,535, RT towards 0: the files made with the pad under DirectInput (the profile `xfg`: Accelerate Z−, Brake Z+) read the same |
| RX, RY | right stick | like X, Y |
| RZ | none (like DirectInput) | 0: half-axis − at 1 (the game's rule for an absent axis) |
| S0, S1 | LT alone, RT alone | 0 released … 65,535 pressed ("JOY1 S0+", "JOY1 S1+"); at rest, raw 0: half-axis − at 1, + at 0 (the game's rule) |
| buttons 1 to 10 | A, B, X, Y, LB, RB, Back, Start, LS, RS | DirectInput's order for an XInput pad |
| buttons 11 to 16 | Guide, Share, paddles P1 to P4 | when SDL's driver gives them (the XInput driver gives neither Share nor the paddles; Windows keeps Guide) |
| hat 0 | d-pad | hundredths of a degree, diagonals included (they press nothing, the game's rule) |
| force feedback | motors | actuators X (left motor, heavy) and Y (right, light) |

**6.9.3 ~~The preset "Xbox Controller (XInput)"~~ (removed on 15 November 2026; the text that follows is history).** Written by the program (nothing of the game is copied), in the format of the game's controller files, into `run/UserData/Controller/Xbox Controller (XInput).ini` when it is missing (deleting it makes it written again). It is chosen as the game chooses its presets: **new profile** with the pad in JOY1 (§6.9.4), `Basic Controls` on the name of pad 1 (the game loads `<name>.ini`), and the list PRESETS of the controls page (§6.9.8). Layout:

| Command | Pad | The game's code |
|---|---|---|
| Accelerate | RT | (1, 104) JOY1 S1+, `Center` 0 (the whole travel) |
| Brake | LT | (1, 102) JOY1 S0+, `Center` 0 |
| Steer Left / Steer Right | left stick | (1, 2) X− / (1, 1) X+; dead zone 0.10, `Sensitivity` 0.35 (softer centre) |
| Shift Up / Shift Down | RB / LB | (1, 18) B6 / (1, 17) B5 (the shoulders, like R / L on the Vita) |
| Handbrake | B | (1, 14) B2 (Circle on the Vita) |
| Driving Cameras | Y | (1, 16) B4 (Triangle on the Vita) |
| Look Left / Look Right | right stick left / right | (1, 8) RX− / (1, 7) RX+ (like the Vita) |
| Swingman Camera / Rear Look | right stick up / down | (1, 10) RY− / (1, 9) RY+ (like the Vita) |
| Pit Menu Up / Down / Inc / Dec | d-pad up / down / right / left | (1, 70) / 72 / 71 / 73: P0U, P0D, P0R, P0L (like the Vita) |
| Restart Race | Back | (1, 19) B7 (Select on the Vita) |
| Speed Limiter | A | (1, 13) B1 |
| Pit Request | X | (1, 15) B3 |
| Starter | LS | (1, 21) B9 |
| Cycle HUD MFDs | RS | (1, 22) B10 |

Start stays the port's Esc (the pad of the menus: exit box in the car, exit page in the menus); Guide, Share and the paddles stay free. The other commands are not in the file: they take the game's default of the recording (keyboard: Instant Replay R, Pause P, Clutch Q…), like the game for a file that does not name them, and the profile's file writes them at its first save. `[ Joystick ]`: the 24 axes (dead zones 0.10 of the sticks, `Center` 0 of the sliders, the rest 0 / 0.5 / 0.5). `[ Force Feedback ]`: the game's rumble pad (`FFB Device Type` 3, `FFB Effects Level` 4) with light effects: steering load `output max` 0.20 (the right motor hums in a corner, gets lighter when the front slides), engine `zero magnitude` 0.25 (left motor, beyond 3,800 rpm), kerb 0.40 (right motor), hit 1.0 (both), no steering or brake vibration, friction, damper and springs at 0 (no effect on motors). The force feedback page shows "Game Pad" and "Full".

**6.9.4 New profile** (the game's rule, `sub_45C600`, spec §14.1): `Basic Controls` 2 (a pad 1, the XInput pad included), 3 or 1, written; a pad 1 "Logitech G25 Racing Wheel…" or "Logitech G27 Racing Wheel…" gives `LogitechG25.ini` or `LogitechG27.ini` instead. No more XInput preset (`PlatJoyInfo.preset` removed).

**6.9.5 The pad of the menus** (the port's tool; an SDL pad stands in for the Vita's pad; the keyboard is no longer part of it since 27bae3f):
- A = Cross (clicks at the cursor), B = Circle (goes back), X = Square, Y = Triangle (camera at the monitor), Start = the exit page (like the Vita), Back = Select, d-pad and left stick (selection in a list, setting of the widget under the cursor, cursor), right stick (scrolling), **LB / RB: the page's previous / next tab** (MAPPINGS, RATES, FORCE FEEDBACK…), LT / RT: one page of a list (the Vita's L / R).
- **Visible focus**: as soon as a button or a stick of the pad is used, the system's cursor is hidden and the port's orange cross is drawn at the menus' cursor (the widget under it is highlighted); the mouse moved, clicked or its wheel gives back the system's cursor. The game's mouse (`game_pointer`) is not touched.
- The port's steps (cursor speed, repetition of the d-pad, scrolling) count in sixtieths of a second: the PC's menus run at more than 2,000 frames per second without `Max Framerate`, and the cursor crossed the screen in an instant there.
- **Input**: a text box opened from the pad takes the port's keyboard (drawn, led by the pad: A types, X deletes, Y space, Start confirms, B cancels) instead of the system's text input (`plat_text_start` returns 0 when the pad led last, `pc_gamepad_last`).
- Capture of a command with the pad: the A button that opens the wait is not taken (a button held at the opening counts once released, common).
- Labels: the game's path on PC shows no pad button name (the texts are the game's: ESC, ENTER); only the port's screen "installation not found" says "START to quit" (the pad's Start; End no longer serves there): left as is.

**6.9.5.1 Outside the menus, only the player's bindings** (6 December 2026, the author's rule: "apart from the menus' navigation, every binding must come from the bindings the player makes himself"). The game knows only the commands the player sets: the controls page, one of the game's presets he picks, the profile's controller file; a pad does nothing else there. On the PC a gamepad (an XInput pad, or any gamepad SDL sees as the menus' pad) now acts the same way, with two exceptions. The inventory (`game/`, `platforms/pc/src/platform/`):
- **Kept, the menus' navigation**: the pad of the menus (6.9.5: `PlatPad`, `plat_pad_read`) on the game's and the port's pages out of the car (the menus, the monitor between the sessions with its Y for the next camera group and its Back for the picture over the screen, the Replay Studio and its buttons), its pointer (`display_pad_pointer`), the port's keyboard (`textinput.c`), the themes (`theme.c`), the download box and the multiplayer's boxes (`~MP Box Keys`), the port's screen "START to quit" (`show_message`).
- **Kept, the drone camera** (§70): the XInput pads fly it where its picture is the whole screen (`drone.c`, `plat_joy_xpad`; `drone_pad_frame` takes their elements meanwhile).
- **Removed on 6 December 2026** (both were read in the car on the PC as on the Vita): the pad's Start opened the box of Escape, or ended an instant replay; its right stick turned the driver's head (the free look of the car's frame, `car_input`, under the box of Escape too). They are the Vita's alone now, whose pad is its commands' device (`~Vita Pad Bindings`, `controls_game_pairs` 0: the Vita has no keyboard); on the PC the keyboard's Escape stays the game's, and a look needs a look command bound to the stick. A pad without a binding does nothing in the car.
- **Already off on the PC, unchanged**: `~Monitor Pad Menus`, `~Pad Skips Videos`, `~Skip Formation Pad`, `~Kiosk Pad Return`, `~Studio Pad Undo` (no code nor launcher turns it on; the launcher hides it), `~Exit Box Keys`; `~Vita Pad Bindings` (the Vita keeps its own controller file); `~Pad FFB Steering` (off by default, the launcher's switch: it shapes the player's own steering binding, it binds nothing).
- **No binding of the port**: no controller file of the port goes with an XInput pad (6.9.3, removed on 15 November 2026), and nothing applies a preset when one is plugged in. What a profile gets by itself is the game's: a new profile's Basic Controls 2 with a first controller (any, the XInput pad included), 3 with a second one only, else 1, or the G25's and G27's files (6.9.4, `controls_new_profile`); a controller file that lacks a command takes Basic Controls 2's or 1's binding of it (`game_load_base`, spec_pc_entrees 14.1), as the game does with any first controller.
- Seen with the test word `padwatch` (`game/inputtest.h`, with `bindwatch`) and the window's test pad in JOY1 (`window.txt` `xpad`, 6.9.7; `joysim list` empty: no device of the machine), `race drive track=Brianza_JR steps=1 opponents=0 rfm=OWChallenge06.rfm`, headless, the profile `xfg` with and without bindings on the pad. Before, without any binding on the pad: the right stick at 0.6, −0.4 gave `padwatch: free look 0.60 0.41`, the pad's Start `box of Escape 1, paused 1`. After, without a binding: no free look, the pad's Start nothing, every command at 0; the keyboard's Escape (`key 1`) opens the box. After, with the pad bound (Accelerate Z−, Brake Z+, Steer X, Driving Cameras B4, Pit Menu Down the cross pad's down): left stick at 0.5 → Steer Right 0.50, RT → Accelerate 1, LT → Brake 1, Y → Driving Cameras (the camera to TV Cockpit), the cross pad's down → Pit Menu Down; no free look, the pad's Start nothing.

**6.9.6 Vibrations.** The game addresses its effects to the actuator axes (spec §5.2); with `FFB Device Type` 3 ("Game Pad", the game's rumble-pad rule, whatever profile sets it; the XInput preset that set it was removed on 15 November 2026, §6.9.3), the steering, the kerb and the hit go on Y, the engine and the brake on X, the hit on X and Y. The platform plays these DirectInput effects like the driver of a rumble pad (spec §13.4, port choice as far as the driver goes): each running effect, at the instant (offset plus amplitude times the wave, or level of the constant force under its envelope), times its gain and the device's (`FFB Gain`), its size summed per motor, X → left motor, Y → right motor; friction, damper and springs: nothing. Sent by `SDL_RumbleGamepad` at each change (at least 10 ms between two), renewed every 0.5 s (SDL stops the motors after 1 s without news); pause: actuators off, motors at 0. The triggers' motors are never used: the game has no axis for them ("what the game does"). A profile with `FFB Effects Level` 0 (the profile `xfg`) makes nothing vibrate, like the game. With the pad's steering column (port choice `~Pad FFB Steering`, §55) the steering's motor plays the car torque's quick part, and the game's jolt and rumble strip come back.

**6.9.7 Test words** (`run/window.txt`, §7.6; also without a window): `xpad on [slot]` / `off` (a simulated pad replaces the readings of the real one, in the slot and for the menus; `slot`: the slot only; without an XInput pad in a slot, it takes the first free one), `xpad rest`, `xpad press|release|tap NAME` (A B X Y LB RB BACK START LS RS GUIDE SHARE P1…P4, UP DOWN LEFT RIGHT), `xpad LX|LY|RX|RY V` (−1…1), `xpad LT|RT V` (0…1), `xpad motors` (the motors at the instant), `xpad rumble L R MS` (the motors by hand), `command NAME [V]` (the command as the game read it at the previous frame, `_` for a space, compared with V: `ok` / `FAIL`), `presets` (the list PRESETS in its order), `presetload NAME` (PRESETS on NAME, then Load).

**6.9.8 The list PRESETS** (common; read in the exe, spec §13.1): the `*.ini` of `run/UserData/Controller` then those of the installation's `UserData/Controller`, read only (the path map of `plat_pc_fs.c` allows it for that folder alone, §6.2); with equal names, the copy wins; a preset of the installation is loaded from the installation and only the profile's file is written; "Save" refuses a name taken in either and writes into the copy. Like the game: all the `*.ini` without opening them (before: four of the game's eight presets were missing, because of the null bytes of their header), sorted by file name in byte order, shown without the extension in capitals; no more bound (32 files, 63 characters). **`PS Vita` is no longer offered** (the codes of the Vita's pad) and the PC no longer writes it: the `run/UserData/Controller/PS Vita.ini` of the main test folder (14 November 2026, 18:45:12) comes from the first start of a build from before step D1 (`rfvita` c142d09, 20:23), when the PC still read its commands through that file; it can be deleted by hand.

## 7. Window, display and Vulkan (step D2)

Spec: `docs/specs/spec_pc_video.md` (§7.2: what the PC does by default; §7.3: the options off by default). Common code: "Display and 2D interface (step D2), common part" of `docs/PORTING.md` (`display.c`, `rfvita` 61ae624): the interface area, the menus in 800 × 600, the HUD, the mouse, the cursor, the focus, `Max Framerate` are done there; the PC gives the surface, the mouse, the cursor and the focus, and draws at the surface's size.

### 7.1 The window (`pc_window_open`, `plat_pc_input.c`)

- SDL3 Vulkan window, **resizable**, high density, centred on its screen. Closing the window ends the program.
- `Width` × `Height` (`rfpc.ini` or command line): the **surface in pixels** (on a scaled desktop, the window takes `Width` / density points); `Fullscreen=1`: **borderless** full screen **at the desktop's resolution and refresh rate**; `Display=N`: the N-th screen that SDL lists (0: the main one; the game's `VideoDriver`).
- **Without `Width`, `Height` or `Fullscreen`: the desktop in borderless full screen** (spec §7.2). With `Width` or `Height` only: a window (the other side is 1,280 or 720).
- The game, for its part, takes a mode index in `Config.ini` (`VideoMode`, a list specific to the machine, the launcher `rF Config.exe` if the index is outside the list), a fixed window without resizing in windowed mode: none of that on PC by default (any resolution, no list or launcher); the option `UseConfigVideoMode` (off by default, §7.5) takes that mode back, the list made again like the game.
- Journal: `rfpc: window, surface 1280x720 pixels (pixel density 1.00), display 1 of 1`, or `rfpc: full screen, borderless at the desktop's 3440x1440, 165.00 Hz, surface 3440x1440 pixels …`.

### 7.2 Surface, mouse, cursor, focus (`plat.h` of step D2)

- **`plat_surface_size`**: the client area in pixels (`SDL_GetWindowSizeInPixels`), **0 × 0 as long as the window is minimised**, and a number that changes at each change of size (read again after each reading of SDL's events). Without a window (`Headless`): `Width` × `Height`, else 1,280 × 720, number 0; the null renderer has the same screen.
- **The renderer's screen follows the surface between two frames only**: at the end of a frame, after its presentation, if the surface changed, the screen (colour, depth, resolved picture) is made again at its size and the swap chain with it. `gfx_screen_size` returns the screen's size: `display.c` (area, map of the menus) and `glview.c` (2D projection, clipping) read it at the start of the frame and get the same as the renderer. Window minimised: the screen keeps its size, nothing is presented (16 ms of waiting per frame).
- **`plat_mouse`**: followed through SDL's events as the game follows the messages of its window: position in pixels of the surface (SDL's points × density), over it or not (entering and leaving the window), left, right, middle buttons, **one notch per wheel message** (+1 / −1 whatever its amplitude); the state is taken at each `plat_pad_read`. Without the focus: neither button nor wheel, the pointer stays where it was. The common code relates it to the interface area (the game's formula, spec §4.6): a click in a band does nothing. **The "finger" of step B is removed**: the mouse no longer simulates the Vita's touch screen. Since 15 November 2026, the common code makes it **the game's mouse** in the menus (port choice `~Touch Gestures` at 0 on PC, `spec_pc_video.md` §9.8): one event per frame, the pressed widget kept until the release, actions `Click` at the press and `Release` at the release on the button, arrows, track and thumb of the lists, repetition of the spinners, wheel of one line; no more dragging of the lists.
- **Cursor**: `plat_cursor_load` loads `UIData\cursor0..3.cur` of the installation through `LoadCursorFromFileW` if they exist (none in the development installation), else the system's arrow (shape 0) and wait cursor (shape 1); `plat_cursor_show`: `SDL_ShowCursor` / `SDL_HideCursor` and the shape through `SetCursor`, **applied again at each `WM_SETCURSOR`** on the client area, like the game (the procedure of SDL's window is wrapped for that message alone). Without a file, the game's own shapes come before the system's, as in the game: **the cursor resources 105 to 108 of the installation's `rFactor.exe`**, read at start (`plat_cursor_load_exe`: `LoadLibraryExW` as data only, `LoadImageW` at the size of the system's cursors like `LoadCursor`, the module given back at once; nothing is copied or embedded). Journal: `rfpc: cursor 0: …/rFactor.exe, resource 105 loaded` and `display: cursor shapes: 0 rFactor.exe resource 105, …`. **An Open-rFactor copy** holds no `rFactor.exe` (27 November 2026, §40.2): its installation read the four resources from the original's and wrote them as cursor files, `<copy>\rfpc\cursors\cursor105.cur` to `cursor108.cur` (`plat_kept_cursors_dir`), which come after the game folder's `rFactor.exe` and before the system's; Windows makes the same cursors from them (`LoadCursorFromFileW`) as from the resources (the hotspot, the colour and mask bitmaps of the four shapes compared). Journal: `display: cursor shapes: 0 rFactor.exe resource 105 (kept in the copy), …`.
- **`plat_focus`**: SDL's focus events (§6.7); the common code does the pause, the resuming and the sleeps.

### 7.3 The game's display keys (`display_keys()`)

- `Config.ini` is read by the common code before the display is opened (`display_load`, the exe's defaults for the absent keys); `gfx_init` (`gfx_pc.c`) then writes on top, into the common code's structure and before anything takes them, the keys that `rfpc.ini` or the command line give: `WidescreenUI`, `FSAA`, `VSync`, `SubViews`, `ShaderLevel` (journal: `rfpc: rfpc.ini over Config.ini: VSync 1 (Config.ini: 0)`). **`Config.ini` is never written** by `rfpc`; in an Open-rFactor copy the launcher writes the copy's own, as `rF Config.exe` did (§40.5).
- `ShaderLevel`: the override acts on the shaders (`shaders.c` takes `display_keys()->shader_level`, `rfvita` 1898928): `--ShaderLevel 1` gives `shaders: ShaderLevel 1` in `shaders.txt`. 0 or a value outside 1..3: the card's level, DX9, like the game (spec §9.12).
- Development installation: `WidescreenUI=1`, `FSAA=35`, `VSync=0`, `SubViews=0`, `ShaderLevel=3`; the PC therefore draws by default in MSAA 8 with MAILBOX.

### 7.4 Vulkan (`vk_core.c`, `vk_frame.c`)

- `vk_core.c`: functions loaded through `SDL_Vulkan_GetVkGetInstanceProcAddr` (no link to `vulkan-1.lib`), one by one (lists `VK_GLOBAL` / `VK_INSTANCE` / `VK_DEVICE` of `vk_int.h`); Vulkan 1.3 instance; SDL surface; GPU: a discrete one first, with a queue that draws and presents; device with `VK_KHR_swapchain` and, from Vulkan 1.2 / 1.3: dynamic rendering, `synchronization2`, extended dynamic states, descriptor indexing (bindless table, update after bind, partial elements), buffer addresses (`bufferDeviceAddress`), `shaderDemoteToHelperInvocation` (the `discard` of the mods' HLSL), BC textures, anisotropy, timestamp queries.
- **Depth** (spec §1.8, §7.2): D24X8 (`X8_D24_UNORM_PACK32`: 24 bits without stencil, the game's), else D24S8, else D32 float with the same projection (cards without D24). Journal: `depth D24X8 (as the game)`.
- **Anti-aliasing** (`FSAA`, spec §1.5, §7.2): the screen is multisampled; 2, 4, 16 as they are; 3 and 6 → none since 16 November 2026 (no 3 or 6 in Vulkan: the card does not announce them, the game's rule, §28; before: 4 and 8); 32 to 36 (the driver's "non-maskable" qualities) → 2, 4, 8, 8, 16 (port choice); 0, 1, 5, 7 to 15, 37 and more → none, **like the game**. A number the card does not have (RGBA8 colour and depth together, `vkGetPhysicalDeviceImageFormatProperties` and the framebuffer's limits) → none, like the game when the card refused the mode. The picture is resolved at the end of the frame (`vkCmdResolveImage`) before the copy into the swap chain, the screenshots and the reading of the pixels; the render targets (mirror, dials) stay at one sample, like Direct3D 9's target textures; the pipelines' key carries the pass's number of samples. Journal: `vulkan: FSAA 35: the screen multisampled, 8 samples (the GPU has 1 2 4 8)`.
- **Presentation**: B8G8R8A8_UNORM chain (the game's colours are already the screen's), `minImageCount + 1` images; **`VSync=1` → FIFO**; **`VSync=0` → MAILBOX** if the card has it (not capped, like the game, without tearing, like the game's windowed mode under a compositor), else IMMEDIATE; since 16 November 2026 like the game (§28): in a window `VSync` is not read (MAILBOX), in full screen `VSync=0` → IMMEDIATE (tearing). Option `Tearing`: IMMEDIATE in a window too (§7.5).
- **`Delay Video Swap`** (PLR, read again at each frame): with FIFO, the presentation does not wait: as long as the frame presented just before is not finished (its fence is not reached: with FIFO, the GPU waits for the screen) or no image of the chain is free (acquisition without waiting), the frame is **dropped** and the next one is shown, like the game's presentation "without waiting" (Direct3D: "still drawing"); with MAILBOX or IMMEDIATE, nothing to do. Counted in `prof vk:` (`frames dropped (Delay Video Swap)`). **Only for a frame of the loop**: the PC reads `display_swap_may_drop()` (read again at each frame); the other frames (loading, legal screen, "Saving Replay"…) wait, as in the game, which passes the key only from the end of the frame of its loop (spec §9.9).
- **`Max Framerate`**: in the common code (`display_limit`), just before each `glview_swap` of the loop (menus, driving in serial and in parallel, Esc box); checked on PC (§13). Since 15 November 2026 (§16), also before **any other presentation** (`display_limit_screen`: loading, "Saving Replay", `show_message`, conversion of the textures, legal screen), like the game, which presents everything through the same limiter (spec §9.9); the loading screen also does the loop's sleep (`Active` / `Inactive Sleep Time`) between two frames, like the game's bar.
- **Validation** (Debug, or `Validation=1`): `VK_LAYER_KHRONOS_validation` with the synchronisation checks (`VK_EXT_validation_features`); `Validation=2`: with, instead, the checks done on the GPU (`GPU-assisted`: reads of the bindless table, buffer addresses, slow; since 18 November 2026, §30); messages counted and written to the journal, summary at exit (`vulkan: validation: N errors, M warnings`). The messages of the loader itself (here the implicit layer of ReShade installed on the machine, which does not load) are written `vulkan loader:` without being counted. Results: §11.1 (step C), §13 (step D2).
- `Headless=1`: neither window nor Vulkan, no waiting for a frame, the null renderer (§8.1): the logic runs as fast as the machine (≈ 4,000 simulation steps per second).

### 7.5 Options off by default (spec §7.3)

Each changes the game's picture or behaviour: 0 by default, named in `rfpc.ini` (commented lines of `platforms/pc/build_pc.ps1`), written to the journal at start (`rfpc: options (off by default, …): ExclusiveFullscreen 0, Tearing 0, NoFocusPause 0, ControllerHotPlug 0`).

| Option | Effect | State |
|---|---|---|
| `ExclusiveFullscreen` (with `Refresh`) | Full screen in the screen mode closest to `Width` × `Height` (the desktop without them) at `Refresh` Hz (0: the desktop's refresh rate), like the game's exclusive full screen, latency and Alt-Tab included: SDL changes the screen's mode as long as the window is in full screen and gives it back at exit (`SDL_SetWindowFullscreenMode`), from the start with `Fullscreen=1` or when the window goes to it. With `VK_EXT_full_screen_exclusive` in the mode controlled by the program since 16 November 2026 (§28); the display mode set once Vulkan has shown its first picture since 10 December 2026 (§75.2). | done |
| `Tearing` | With `VSync=0`: IMMEDIATE (tearing) rather than MAILBOX, like the game's full screen without `VSync`. | done |
| `NoFocusPause` | A session is not paused when the focus is lost (`plat_focus_pause`, 16 November 2026, §28); the rest of the focus rule is the game's (`Inactive Sleep Time`, keys and mouse not read, Reset FFB on return). | done |
| `ControllerHotPlug` | §6.7 (step D1); on by default since 27 November 2026 (the user's wish). | done |
| `NoOverlays` | The implicit Vulkan layers (the overlays') left out of this program alone, through its own environment before the loader is loaded; the launcher's "Start without overlays", which the safe start ticks (10 December 2026, §75.4, §75.5). | done |
| `FovBelow34` | `Vertical FOV Angle` read from 1 to 100 instead of 34 to 100 (34 keeps the camera's field): a value of the PLR under 34 narrows the vehicle's cameras; the menu keeps the game's bounds. | done: port choice `~FOV Below 34` (`rfvita`, Vita 0, PC 0), set by `port_override` from `gfx_pc.c` |
| `UseConfigVideoMode` | The mode of `Config.ini`: the game's list of modes made again with Windows' Direct3D 9 (`plat_pc_vidmode.c`, `d3d9.dll` loaded only with the option, no device made): adapter `VideoDriver`, its identifier equal to `VideoGUID` (written like the game), modes X1R5G5B5, R5G6B5, A8R8G8B8, X8R8G8B8 in that order, filters `MinimumVidRes` / `MaximumVidRes`, one entry per (width, height, refresh rate), `VideoMode` as index (spec §2.1, §9.13). `WindowedMode=0`: exclusive full screen in that mode at its refresh rate (the path of `ExclusiveFullscreen`), on the adapter's screen; `WindowedMode=1`: a window of that size, **not resizable**. Where the game would launch `rF Config.exe` and stop (another adapter, index outside the list): the window of `rfpc.ini`, with the reason in the journal. `UseConfigVideoMode=2` also writes the list. | done |
| `RenderInterpolation` | Positions interpolated between two steps of 1/360 s. | not done (common code) |
| `ModernAA` | Anti-aliasing beyond `FSAA` (FXAA, supersampling). | not done; an imposed MSAA is already obtained through `FSAA=` in `rfpc.ini` |
| `FullColorUI` | Ignore `Low Detail UI` (the interface in full colours). | done: port choice `~Full Color UI` (`rfvita`, Vita 0, PC 0), set by `port_override` from `gfx_pc.c` |
| `ReversedZ` | Reversed float depth. | not done |
| `SkyUpdateSeconds` | `Sky Update Frames` and `Shadow Updates` counted in time. | not done (common code; the port has no static shadows) |
| `VideoAspect` | Proportions of the Bink videos kept. | not done (the videos exist since §18; state: §28) |

### 7.6 Test words of the window (`run/window.txt`)

For the tests (like `capture.txt`): a file `window.txt` in the own folder (`RunDir`) gives commands, executed one per frame (at `plat_pad_read`), then it is deleted; it is searched for every 30 frames as long as no list is running. Commands: `size L H` (the surface in pixels, outside full screen), `fullscreen`, `windowed`, `minimize`, `restore`, `move X Y` (the pointer, pixels of the surface), `click X Y` (moved, left button pressed for 3 frames), `down`, `up` (left button; `move` between the two: a drag), `rdown`, `rup` (right button), `wheel N` (N wheel messages), `key K [N]` (the key of DIK code K, in decimal, held for N frames, 3 by default: 28 Enter, 1 Esc, 200 / 208 up / down arrows; read even without the focus), `capture NAME` (the next frame into `captures/NAME.png`), `log TEXT` (a mark in the journal), `wait N` (N frames), `devicelost` (the next presentation answers `VK_ERROR_DEVICE_LOST`: the device is let go and made again as after a reset of the driver, without causing one; §30), `surfacelost` (the next acquisition answers `VK_ERROR_SURFACE_LOST_KHR`); the simulated pad and the checks of the commands of §6.9.7 (`xpad …`, `command NAME [V]`, `presets`, `presetload NAME`); the game controllers of the tests of §42.5 (`joysim …`). Without a window (`Headless`), only `xpad`, `joysim`, `command`, `presets`, `presetload`, `key`, `log` and `wait` act. 512 lines at most (128 before). The mouse that these commands move is read even without the focus (a test launched from a console may not have it). None of this exists without the file.

## 8. Rendering (step C)

### 8.1 The rendering interface on the PC (`src/gfx`)

- `gfx.h` (`game/`, A2) is the interface that the common code calls to draw: frames, targets, states, buffers, textures, programs, draws, matrices, memory. All the drawing logic (`glview.c`, `shaders.c`, `hlsl.c`, `spin.c`, `track.c`, `cockpit.c`, `particles.c`) is common.
- `gfx_pc.c` defines each function of `gfx.h`: what the PC's two renderers answer alike (OpenGL's matrices computed in C, fixed answers of the PC column of `port.h`, text of the memory figures), the rest through the table of the renderer chosen at `gfx_init` (`GfxBackend`, list `GFX_BACKEND_API` of `gfx_pc.h`).
- **Fixed answers of the PC**: no GPU memory budget (`gfx_mem_room` always 1, `gfx_mem_free` the GPU's figure); targets the right way up (line 0 at v = 0), with depth, scissors and clearing; single-level textures sampled correctly.
- **Null renderer** (`gfx_null.c`, `Headless=1`): all of `gfx.h` without drawing anything, for the tests without a window. A texture is a name and the size of its picture at the level asked for (read in the header, never decoded; 0 for a file that is not a picture, like Vulkan); targets, buffers and programs are names; the blocks that the CPU fills are real memory. It replaces `src/nullgfx` of step B (deleted).

### 8.2 Frames in flight, memory, synchronisation (`vk_frame.c`, `vk_mem.c`)

- **Two frames in flight.** The recording of a frame opens at its first command (the cockpit's faces and the mirror are drawn before `glview_begin`): wait for the fence of its slot, release of what the previous frame in that slot had given back, reset of the command pool, of the arena and of the staging. Each frame has an upload command buffer (copies to the new textures and buffers, layout changes) submitted before the drawing one.
- **Memory**: pages of 128 MiB (vertex and index buffers, GPU memory), 32 MiB (blocks that the CPU writes, visible to it) and 256 MiB (images, per memory type), shared out first-fit, pieces given back and joined again; a piece larger than a page has its own page. What a frame may still read (a released texture, a buffer that receives new data) is given back two frames later. Per frame in flight: an **arena** that the CPU writes (parameter blocks, "client" vertices and indices, addressed by the GPU through buffer addresses) and the **staging** of the uploads. Too much staging between two frames (a loading, beyond 256 MiB): what is recorded is submitted and waited for.
- **One command pool per thread and per slot** is made (ready for step E); today only the main thread records.
- **Time**: timestamp queries around each frame (GPU time) and where the frame's work changes zone (the sun's shadows, the sky, the rear view, the reflections: §43); `prof vk:` line with each block of measures of the driving frames (every 5 s in the car, without any test word), the zones in the `perf` lines (§43).
- **Reading the pixels** (`gfx_read_pixels`): copy of the screen to the arena, wait, lines returned from bottom to top like OpenGL. **Screenshots**: a name written in `run/capture.txt` (or the command `capture NAME` of `run/window.txt`, §7.6) gives `run/captures/<name>.png` at the end of the next frame (file deleted once done); it is the picture sent to the screen (resolved when the screen is multisampled).

### 8.3 The screen and the interface

- **The screen** is an RGBA8 image, multisampled according to `FSAA`, with D24X8 depth, **at the surface's size** (§7.2), resolved then copied (blit) into the swap chain's image at the end of each frame.
- **No more 960 × 544 screen enlarged** (steps B and C): the screen coordinates that the common code gives (viewports, scissors, 2D projection) are the surface's pixels. On PC `~Menus 4:3`, `~Drawn Cursor` and `~No Frame Limiter` are 0: the common code places the menus (800 × 600 stretched) and the HUD in the game's interface area (`display.c`: the whole surface, a 4:3 band with `WidescreenUI=0`, the central third beyond a ratio of 3.70), clears the bands, relates the mouse to the area; the 3D takes the whole screen, horizontal field deduced at each frame from the view's ratio in pixels (Hor+). A resized window makes the area again (the game's rule, applied more often).
- OpenGL's conventions kept: viewports and scissors counted from the bottom of the screen (viewport of negative height on the screen), line 0 of a target at v = 0 (positive viewport, face winding reversed in the targets), depth from −1 to 1 brought by each program to Vulkan's, 0 to 1.

### 8.4 Textures (`vk_tex.c`)

- In the files' formats, as the game keeps them: DXT1 as BC1 (one-bit alpha), DXT2 / DXT3 as BC2, DXT4 / DXT5 as BC3, **levels stored in the file**; the detail skip (Texture Detail) takes the file's smaller level (`image_dds_level`); an uncompressed DDS becomes RGBA8 level by level. BMP / TGA / JPEG decoded (a material stage's map with the game's colour keys of its stage, `PORTING.md` "Texture transparency of every image format (the game's rule)"; other pictures with the magenta of `image_decode`) at their level, their levels made by halves (2 × 2 boxes, like the console's port).
- **Real cube maps** (six faces), read through the direction of the reflection; no recompression, no size cap.
- **Sampling according to `mip_mode`** (the game's texture filter): one level, the nearest level (Bilinear), two levels blended (Trilinear), blended with anisotropy X2 to X16 (the game's anisotropic filters).
- **Bindless table**: each texture has a place in a table (2D and cube images through the same index; 16 immutable samplers apart); the programs read the place and the sampler pushed with each draw.

### 8.5 Render targets, states, draws

- **Targets**: an RGBA8 colour image read as a texture (the mirror, the faces of the cockpit's dials, what `glview.c` asks for), a depth when it is asked for; **at the game's size** (`~Rearview Target Limit` 0). The dials are drawn by the GPU, like the game (`~Cockpit Faces CPU` 0). The cockpit's material reads a face **in repetition**, like any map (the game: Wrap); a target is made with a clamped edge and the common code sets the repetition on the faces and the mirror (`gfx_tex_repeat`; fixed on 15 November 2026, §19).
- **States**: the pipelines hold the blending and the vertex layout; faces, depth test and write, comparison, depth bias, viewport, scissors and vertex stride are dynamic states of Vulkan 1.3. One pipeline per program + blending + vertex layout + presence of depth, made at the first draw.
- **Buffers**: like `glBindBuffer` in the vitaGL implementation, `gfx_buf_data`, `gfx_buf_block` and `gfx_buf_peek` bind the named buffer for the next draws; a block (memory that the CPU writes) is read in place by the GPU (the vertices of the effects).
- **Push constants** (112 bytes): model-view matrix, GPU addresses of the parameter blocks of the frame and of the material, texture word of each unit (place in the table, sampler).
- **Vertices** in float (`~Packed Vertices` 0); locations of the port's arrays: 0 position, 1 normal, 2 colour, 3 to 6 pairs of uv, 7 tangent, 8 binormal.
- **Base program** (OpenGL's fixed function with which the game still draws: map × colour, sun on the normal, fog, alpha test): a GLSL program too, one per set of vertex arrays; its state is kept here as OpenGL kept it.

### 8.6 The game's programs (`vk_prog.c`)

- **Method chosen: GLSL text written at run time**, from each `GfxProgDesc`, following §3 of `docs/PORTING.md` ("Rendering interface") family by family, like the Vita's CG generator (`gfx_vitagl_prog.c`), with the **real cube maps** (`texture(samplerCube, R)`, R in world space) and **no difference specific to the Vita** (no longitude / latitude, no limit of three textures, complete uniforms). The units are those of `shader_prog_units`.
  - Why not variants compiled at build time: the descriptions are combinations (family, maps, options); the complete list gives 5,148 of them, of which the game uses only a small part; a single generator, read from the description, follows §3 without a table to keep up to date, and each program is compiled only once per machine (cache).
  - `TestAllPrograms=1` writes and compiles all the descriptions that the families of the game's shader names give (a superset of the 150 names of `coreshaders.mas`): **5,148 compiled, 0 refused, 7.5 s**, journal `vulkan: TestAllPrograms: …`.
  - `TestNoShaders=1`: no program, everything is drawn with the base program (like the word `noshaders` in Vita3K): for comparison.
- **Shadows** (16 November 2026, `docs/PORTING.md` "Shadows (the game's rule)"): family `f.shadow` written like the Vita's CG (projected map bounded to its cell, blur of 5 reads, blob, tests of the fixed receivers at the pixel with `dFdx`/`dFdy`, fog); its block `GfxShadowParams` (192 bytes) takes the place of the material's (`vkg_prog_shadow`). `gfx_target_basic_flipped` is 0: a map drawn with the base program reads in the direction it was drawn. The Vita's choices (`~Shadow Map Max Size`, `~Max Shadows`, `~No Shadows On Cars`, `~Shadow Maps Each Frame`) are off on PC; the words `shadowmapmax=128 maxshadows=12 shadowpool=1` try them (validation layer: 0 errors).
- **The dynamic sky** (24 November 2026, `docs/PORTING.md` "Dynamic sky, clouds, weathers and storms (the port's own)"; port choice `~Dynamic Sky`, PC 1): family `f.sky`, written by `sky_vertex_glsl` and `sky_fragment_glsl`: the vertex program passes the dome's eye-space position, the pixel program is the common text (`sky_program_text`, CG syntax mapped by `#define`s: `frac`, `atan2`, `SKY_ROW(i)` = the block's row, `SKY_TEX` = the noise atlas on unit 0 read with `textureLod` at level 0, since the march reads it in loops, `SKY_FOG` and `fFog` the frame's fog); its block `GfxSkyParams` (22 rows, 352 bytes) takes the place of the material's (`vkg_prog_sky`, `GfxProg.mp` grown to 88 floats). The text is appended whole (`put_text`: `put` grows its buffer by 1 KiB steps only). Validation layer: 0 errors (monsoon with bolts, Variable at night).
- **glslang**: `glslang.dll` of the Vulkan SDK, beside the exe, opened by `LoadLibrary` and called through its C interface; target SPIR-V 1.6 / Vulkan 1.3. Dynamic loading: the exe starts without it (and says so in the journal).
- **SPIR-V cache**: `run/cache/spirv/<hash>.spv`, the hash (FNV 64 bits) taking the cache's format, glslang's version, the stage, the language, the entry point and the whole text; a program is compiled only once per machine.
- **Pipelines**: made at the first draw (27 or 28 in a race), from Vulkan's pipeline cache, kept in `run/cache/pipelines.bin` (read at start, written at exit).
- **A program given back** (30 November 2026, `gfx_prog_free`; the port's choice `~Series Refresh`, `docs/PORTING.md` "Change of series (port choice)": the shaders of the series left): `vk_prog_free` stops the thread that makes pipelines ahead (its queue emptied, the pipeline it makes waited for), takes the program out of the registry (its number given again to the next program: the registry is as long as the programs alive, `vk_prog_alive`) and its pipelines and their jobs out of the table (filled again without them), and gives its modules, its pipelines, its registers and itself to `vk_mem.c`'s list of what is let go of once the frames that may read them are done (kinds 4 to 6: a pipeline, a module, a block of the C heap). The `mem` lines end their GPU part with the programs alive and the process's private memory (`programs 482; process 1923 MiB`).

### 8.7 HLSL shaders of the mods (`vk_hlsl.c`)

A mod's `.VSH` / `.PSH`, read and analysed by the common code (`hlsl.c`) as the game reads them (§4 of `docs/PORTING.md`), are compiled **as they are written** by glslang's HLSL front end in Direct3D 9 mode (`sampler2D`, `tex2D`, DX9 semantics), with only what Vulkan needs:
- glslang's preprocessor first (`Define` lines of the GFX, `#if`);
- the registers that the game fills by number (c0… of each stage) read as rows, the convention in which `hlsl.c` fills them (`#pragma pack_matrix(row_major)`): `mul(matrix, vector)` as the mods write it; c0–c3 (view × projection) brought to Vulkan's depth;
- the integer and boolean registers (numbers of omni lights) are not filled by the port: static at 0; the float registers beyond those the port fills (vertices c0–c19, pixels c0–c4) are 0 too, **as on the Vita**, each global on its own registers (Direct3D lets two share the same ones, here the arrays of the omni and spot lights; a SPIR-V block does not);
- the outputs named for Vulkan (`POSITION` of the vertex, `COLORn` / `DEPTH` of the pixel); entry point `main`, the source function being the one the GFX names;
- in the SPIR-V: vertex inputs on the port's arrays, varyings placed by semantic (`TEXCOORDn` → n, `COLORn` → 16 + n, `FOG` → 20…), registers in two uniform blocks (vertices, pixels; dynamic offsets), samplers `sN` at binding 2 + N; an output of the vertex that no input of the pixel reads (`FOG`) is removed (Vulkan would warn).
- **Refusal by glslang**: no program; the common code applies the game's fallback (`ShaderDowngrade`, lower levels, then `L0BumpT0` / `L0DiffuseT0`), and the journal says why (`shaders: mod … does not compile on the PC …`).
- **Not applied**: Direct3D 9's fixed fog after the pixel shader (the `FOG` output of a vertex shader: the fixed pipeline then blends the pixel's colour and the fog's, `f · couleur + (1 − f) · brouillard`). Vulkan has no fixed stage: it must be added to the pixel shader (a wrapper of its entry point that receives `FOG` and the fog's colour), as §4 of `docs/PORTING.md` plans. The Vita does not apply it either (`FOG` output put aside): PC and Vita are alike, but not yet like the game. What the game puts in the fog's registers (c9 of the vertex, state `D3DRS_FOGCOLOR`) is to be confirmed in the exe (step D).
- **Result on RallyWorld 4.0**: the mod's 7 shaders (`L2BumpSpecMapT0Custom`, `L2BumpSpecT0Custom`, `L2FresnelCubeMapSpecAddT0`, `L2FresnelCubeMapSpecMapT0`, `L2SpecularMapT0Custom`, `L2LightFlare`, `L2LightFlareHeadlights`) **compiled, no refusal** (journal: `shaders: mod … compiled on the PC (glslang, HLSL DX9): 340 vertex and 5 pixel registers…`), clean validation (§11.1).

### 8.8 What the PC keeps of the game (PC column of `port.h`)

None of the Vita's choices: no longitude / latitude maps, no DXT recompression, no texture cap or cache, no GPU memory budget, mirror at the game's size, dials by the GPU, no limit of three textures, vertices in float, no culling of the port. No option that changes the picture is added at step C; the provisional layout of the interface of step C (960 × 544 enlarged) is replaced at step D2 by the game's (§8.3).

## 9. Running

```
dist\rfpc\rfpc.exe                                   (the desktop in borderless full screen; installation found above the exe, or given by GameRoot / --root)
dist\rfpc\rfpc.exe --root D:\rFactor --run run2     (another installation, another own folder)
dist\rfpc\rfpc.exe --Width 1920 --Height 1080        (a window of 1,920 × 1,080 pixels, resizable)
dist\rfpc\rfpc.exe --WidescreenUI 0 --FSAA 4 --VSync 1   (keys of Config.ini read again on top, for this program only)
dist\rfpc\rfpc.exe --Fullscreen --ExclusiveFullscreen --Width 1920 --Height 1080 --Refresh 60   (option: exclusive full screen)
dist\rfpc\rfpc.exe --Headless --QuitAfter 20000     (tests without a window, clean exit after 20,000 frames)
dist\rfpc\rfpc.exe --TestAllPrograms                (compiles all the program descriptions, reports)
```

- Tests: `run\autotest.txt` takes the same words as the Vita, for example `race drive log track=Brianza_JR walldrive simlog steps=1 nopad`; `navtest noime` for the menus; `cmd=Pause@6` freezes the scene (`cmd: Pause, the session is paused`), `weather=3` the rain, `fxdrive` the effects, `rfm=` / `veh=` the series and the car.
- Screenshots: write a name into `run\capture.txt` (§8.2). Window and mouse during a test: `run\window.txt` (§7.6).
- Comparing two simulations: `python -I tools\simlog_diff.py <log A> <log B>` (lines, first difference, fields that differ).
- To compare with Vita3K, take its data as the installation (`--root <Vita3K>\pref\ux0\data\rfvita`, read without writing) and put into `run\UserData` a copy of its `UserData` made just before the Vita3K race.

## 10. The milestone of step B (14 November 2026)

### 10.1 The game's logic runs on the PC

- **Start** on `<rFactor>`: `UserData` copied (62 files, 44 MiB), catalogue read in `GameData` (`catalog: 2583 vehicles, 37 tracks in 265 ms`, cache written into `run/cache`), the profile's series (OW Challenge 2006, `r_Trainer12`), sound open, menus ready in 0.27 s.
- **Menus**: `navtest noime`, the 32 steps (pages, dialogs, profiles, input, career) pass.
- **Race**: `race drive log track=Brianza_JR walldrive simlog steps=1 nopad` loads the track (496 GMT, complete collision: 28,583 triangles), the car, the grid, drives and writes its `simlog`. Without a window: 365,160 steps (6,086 s of race, the finish and the results written into `run/UserData/LOG/Results`) in 90 s.
- **The PC's determinism**: the same race in Release without a window (without waiting) and in Debug with a window and vertical sync gives the first 390 `sim` lines identical to the byte. In serial and with the simulation thread (`parallel` and `~Simulation Threads="1"` in `rfvita_options.ini`: line `prof thr: … frames with the steps on core 1`), the 1,320 lines up to step 7,920 are identical to the byte.
- No file of the installation modified.

### 10.2 Comparison with the Vita

Same words, same data: Vita3K (VPK of `rfvita`'s `main` 67c0aed built for the test) and the PC on the copy of Vita3K's data (profile `xfg`, series RallyWorld 4.0, 12 AIs), `UserData` copied just before.

- **Identical up to step 660**: the first 143 `sim` lines (the race, the 12 AIs, the weather, the order) are the same to the byte.
- **First visible difference**: step 720, the race's line, the player's position `pp=299.0/…` (PC) against `299.1/…` (Vita). The player's car (`walldrive`) diverges first: its heading differs at the second digit from 1.5 s of driving, then it goes off differently (spin at 2.5 s). The AIs stay identical longer (first difference between steps 960 and 2,160, first through the wake `wk=`).

### 10.3 The first difference: `sinf`, one bit (fixed in `rfvita`, 4200676)

A diagnosis (temporary copies, nothing in the repositories) wrote in hexadecimal each call of the mathematical library of `physics.c` and `mbody.c` during the first 150 steps of `walldrive`, on both machines (mode `serial`):
- **Before the first difference, everything is identical to the bit**: arguments, results, order of the calls (same computation, without FMA, same roundings).
- **First difference** (step 0 of the window): `sinf(0x3ac00001)` (0.00146484 rad) in `rot_vector` (`physics_head.c`, `s = sinf(a)` after `a = acosf(c)`) returns **0x3abffffc on PC, 0x3abffffd on the Vita**. Then `sinf(0xc225479d)` (−41.32) in `terrain_offset` (relief of the AIs): 0x3eec14d3 (PC) against 0x3eec14d2 (Vita).
- The PC gives in both cases **the correct rounding**; the Vita is one bit off. These are two libraries: on the Vita, newlib 4.1.0's `sinf`; on PC, the `sinf` of zig's compiler-rt (taken from musl).
- Then the arguments diverge, and the simulation, chaotic, amplifies the difference.

**Fixed** in the common code (`simmath.c`, rfvita 916e830, in 4200676): the simulation has its own mathematical functions, compiled from the same C source on both machines (musl). Proof from `rfvita` ("Mathematical functions of the simulation" of its manual): 87,334 `sim` lines identical to the byte up to step 403,080 between Vita3K and the PC (null renderer, `Headless`). With the Vulkan renderer: §11.4.

### 10.4 Fixes needed in the common code (`rfvita`)

Done in `rfvita` on 14 November 2026 (4200676) unless stated otherwise:

1. **Mathematical library of the simulation**: `simmath.c` (§10.3). **Done.**
2. **`rand()`**: the game's random generator (`gamerand.h`: that of the MSVC 2005 CRT, `x·214013 + 2531011`, 15 bits, `RAND_MAX` 32,767), one word per thread given by `thread_rand_state` (§6.4); the PC no longer replaces `rand()` (`pc_compat.h`). **Done.**
3. **`garage.c`** writes under `plat_own_root` (`run/` on PC). **Done**; the map of the installation is now only a net (§6.2).
4. **`replay.c`**: `ReplayDir` under `plat_own_root`, `stat()` replaced by `plat_stat`; `fopen` / `gzopen` stay those of the C library on that path of the user (the PC opens them in UTF-16, §6.6). **Done.** (And `results.c`: `LogDir` under `plat_own_root`.)
5. **`controls.c`**: device 1 there is the Vita's pad with the port's codes (1 to 8 half-sticks, 32 + n buttons) in `UserData/Controller/PS Vita.ini`, while for the game the first number of a pair is a type (1: an element of a DirectInput pad, whose code alone chooses the slot and the element, §6.7). For the PC: read the profile's controller file with the game's codes (keyboard, pads, wheels). **Done** in `rfvita` 30fa5ba (step D1, `controls.c`; `plat_input_*` replaced by `plat_joy_*`, `plat_keys`, `plat_focus`); PC side: §6.7, §12.
6. **What remained of vitaGL in the "drawn" files** (`spin.c` `buf_heap_bytes`, `shaders.c` `cur_vao`): **settled by A2** (7cbb2a8): they are behind `gfx.h`, in `gfx_vitagl*.c`, which the PC does not compile.
7. **`build_id.cmake`**: the catalogue's key takes the platform's file layer as a parameter (`CATALOG_PLATFORM`; on PC `plat_pc_fs.c`, §5.2). **Done.**
8. **Path buffers**: `PATH_CAP` (512 bytes) in all the common code. **Done.**
9. **`show_message`** (`main.c`): visible since step C (§6.1). **Settled.**

## 11. The milestone of step C (14 November 2026)

The game is visible on PC: menus with the showroom's car, loading screens, race (sky, track, grandstands, cars, cockpit, dials, mirrors, interface), rain and its drops, effects (smoke, skid marks, backfires); the mods' shaders (RallyWorld 4.0); the screen of `show_message`. Machine: RTX 4090, Vulkan driver 1.4.341, Windows 11.

### 11.1 Validation

`dist\rfpc-debug\rfpc.exe` (Khronos layer with the synchronisation checks), resizing during the game (1,600 × 900, 800 × 600, 1,920 × 1,080, 1,280 × 720) and one minimising of the window; done again on the final base (`rfvita` 4200676) and after the fix of the effects (§11.2):
- **menus** (`navtest noime`, the 32 steps, showroom): **0 errors, 0 warnings**;
- **loading and race RallyWorld 4.0 with the mod's HLSL shaders in the rain** (`race drive log track=Brianza_JR rfm=RALLYWORLD4.rfm weather=3`, then `track=Lienz_GP` where the track's TDF has the drops, 12 AIs, cockpit and mirrors, 90 s each): **0 / 0**;
- **loading and race OW Challenge 2006 with the effects** (`race fxdrive log track=Brianza_JR`, 9 AIs, smoke, skid marks, backfires, 80 s): **0 / 0**.

Three defects found by the validation and fixed along the way: a refused mod pipeline left the bindless table unbound (`set 0 is not compatible…`), the mods' SPIR-V had overlapping registers (`Structure member … overlaps`) and a wrongly named entry point; all three made RallyWorld's interface unreadable.

### 11.2 Comparison of the pictures with the Vita

**Method**: the same scene frozen on both machines (`cmd=Pause`, `steps=1 nopad`, same data): Vita3K (**VPK of `rfvita`'s `main` 4200676 built and installed in Vita3K for these tests**, `vita3k.txt` left at `nolight`) against the PC on Vita3K's data (`--root <Vita3K>\pref\ux0\data\rfvita`, `--Width 960 --Height 544`: the interface at scale 1, without a band), with a copy of Vita3K's `UserData` made just before each Vita3K test (profile `xfg`, RallyWorld 4.0, 12 AIs). Screenshots: Vita3K's window brought down to 960 × 544; on the PC, the picture of the screen read like `gfx_read_pixels` (`run/capture.txt`). Two screenshots 1 s apart on each side: the scene is frozen (0 pixels of difference on each machine, in all the scenes). Counted: the pixels one of whose components differs by more than 8/255, the frames-per-second counter left aside.

| Scene (words) | Different pixels | Mean difference | Diagnosis: PC without mips (`MIP Mapping="0"`) |
|---|---|---|---|
| Menus: page of the tracks (`page=SELECTCIRCUITPAGE`) | **0 (0.00 %)** | 0 | — |
| Cockpit and mirrors, Brianza_JR (`race drive … cmd=Pause@10`) | 12.10 % | 3.30/255 | 4.52 % (1.65/255) |
| Outside, free camera (`cmd=Swingman_Camera@6,Pause@10`) | 29.70 % | 6.84/255 | 6.35 % (1.88/255) |
| Rain with drops, Lienz_GP (`weather=3 cmd=Pause@14`, cockpit) | 11.51 % | 3.29/255 | 2.63 % (1.09/255) |
| Effects: smoke, skid marks (`race fxdrive … cmd=Pause@15`) | 8.25 % | 2.14/255 | 1.56 % (0.41/255) |

- **The geometry is the same to the pixel** in all the scenes (cars, camera, drops, smoke cloud, skid marks: the simulation and the picture start from the same state, §11.4).
- **The main difference comes from the mips**: the Vita samples the textures' base level (`mip chains 0` in its journal; no anisotropy, `mip_mode` 3 to 6 read as 2), the PC the file's levels with the game's filter (`Texture Filter="3"`, anisotropic X4). The PC is therefore softer in the distance, the Vita sharper and aliased. Doing the PC scene again with `MIP Mapping="0"` in its copy of the profile (diagnosis only) removes 63 to 81 % of the different pixels.
- **What remains**, looked at area by area: the reflections (bodies with `L2FresnelCubeMap…`, glazing of the buildings, windows under the grandstands: real cube map on PC, longitude / latitude map on the Vita), wire fences and fine patterns of the stage maps (the Vita's DXT recompression), the mirrors (the game's size on PC), the surfaces that OpenGL's fixed lighting lights (cut in Vita3K by `nolight`). These are the Vita's choices of §5 "Rendering interface" of `docs/PORTING.md` (and Vita3K's word); no other difference was found.
- **Defect found and fixed by this comparison**: the effects (smoke, skid marks, drops, sparks) were not drawn on PC (80.7 % of different pixels in the effects scene): `gfx_buf_block` did not bind the named buffer, as `glBindBuffer` does in the vitaGL implementation (`gfx_buf_data` and `gfx_buf_peek` neither). Fixed.
- The pictures (Vita3K | PC | difference × 4, red beyond 8/255) are kept outside the repository.

### 11.3 Performance

Release, 1,920 × 1,080, `VSync=0`, `log` (lines `prof vk:`, `prof gpu:` and `perf:` every 10 s), RTX 4090, nothing else on the GPU:

| Case | CPU: recording a frame | GPU per frame | Draws / pipeline changes | Frames per second |
|---|---|---|---|---|
| Light: OW Challenge 2006, Brianza_JR, 9 AIs, cockpit and mirrors | 0.36 ms (+ submission 0.02, presentation 0.06) | 0.12 ms (max 0.14) | 744 / 394 | ≈ 1,970 |
| Heavy: RallyWorld 4.0, Barcelona_GP, 12 AIs, the mods' HLSL shaders, effects, cockpit and mirrors | 0.28 to 0.29 ms | 0.12 to 0.13 ms (max 0.33) | 605 to 625 / 191 to 200; 8 to 9 descriptor sets of mods | ≈ 2,240 |

- Line of the heavy case: `prof vk: 11230 frames; CPU: recording 0.29 ms a frame (from its first command to its submission), submit 0.02 ms, acquire 0.00 ms, present 0.06 ms; GPU 0.12 ms a frame (max 0.16); 625 draws, 200 pipeline binds a frame; pipelines made 28, mod descriptor sets 9 a frame; uploads 0 (0.0 MiB), staging 0.0 MiB, flushes 0; arena 59 KiB a frame`; `prof gpu: main 483 draws 212441 tris, mirror 120 draws 57094 tris, … Vulkan textures 450 (253 MiB)`.
- The game's line (`perf:`) of the heavy case: `2246.0 fps, … draw 0.3 ms, swap 0.1 ms … ai 12`.
- The race word `race` gives 12 AIs with this profile (like `rfvita`'s proofs); a full grid is for step E.

### 11.4 Simulation PC = Vita3K with the Vulkan renderer

Words of step B (`race drive log track=Brianza_JR walldrive simlog steps=1 nopad`), same data and same `UserData` (copied from Vita3K just before its test): Vita3K with the VPK of 4200676 (simulation on its thread, core 1, the Vita's setting) for 7 min, and the PC **with the window and the Vulkan renderer** (Release, 960 × 544, `VSync=0`, simulation in serial, the PC's setting, 28 s): **4,875 `sim` lines identical to the byte up to step 22,500** (`tools/simlog_diff.py`: `identical byte for byte`), beyond the end of the race (step 16,800). The rendering does not touch the simulation.

## 12. The milestone of step D1, PC side (14 November 2026)

Submodule `rfvita` at 30fa5ba (its `main`); **no change of the common code**. The PC part is in §6.7. Machine: that of §11 (Windows 11).

**Devices plugged in during the tests**: an **Xbox Series X|S pad over Bluetooth LE** (seen by DirectInput: "Périphérique d'entrée compatible Bluetooth LE XINPUT", 045E:0B13, axes X, Y, Z, RX, RY, 16 buttons, 1 hat, without force feedback; seen by SDL: "Xbox Series X Controller") and the keyboard. **No wheel, pedals or force feedback device.**

- **Build** Release and Debug without warnings.
- **Enumeration**: JOY1 = the pad, JOY2 and JOY3 empty. At rest, DirectInput gives X, Y, Z, RX, RY at 32,767, RZ and the sliders at 0 (absent), the four hats at −1 (centred, the absent ones included); the game reads RZ−, S0− and S1− from them at 1 (absent axis at the low stop, spec §3.1), which `padcodes` shows (`pad: 12 JOY1 RZ- type 1 value 1.000`, then 103 and 105).
- **Test words** in the test folder `dist/rfpc/runD1` (`--run runD1`), `race drive log track=Brianza_JR padcodes capturetest ffblog`, in a window, Release and Debug:
  - `padcodes`: `decoding ok (0 failed)`, bindings of `LogitechG27.ini` decoded (Clutch In S1− 105, Pit Display B18 58, Push To change camera view B23 63…); then each change of a code of the real devices;
  - `capturetest`: `ok (0 failed)` (Y− and `Center` 1, S0+ and `Center` 0, X− and 0.5, combined axis set back to 0.5, Esc unbinds, duplicate: question, Enter overwrites and unbinds, Esc restarts, Caps Lock reserved); the test profile's `Controller.ini` was not written (same hash as the installation's);
  - `ffblog` with the profile `xfg` (`FFB Effects Level` 0): no effect, nothing opened (`prof ffb: … 0 effects … level 0`); `ffblog=LogitechG27`: worked example `ok (0 failed)`, then the virtual wheel (no force feedback device): 7 effects computed at each frame of a session, 2,969 `ffb:` lines in 55 s of race, nothing is sent.
- **Exclusive access**: a test program (outside the repository) acquired the pad exclusively while `rfpc.exe` also held it exclusively, and the reverse, without either losing its reading: under Windows 11, DirectInput does not impose exclusivity between programs for this HID device. The path "device lost, last values kept, taken back every 3 s" could therefore not be caused without unplugging: **not checked** (no unplugging during the tests).
- **`ControllerHotPlug=1`**: the line in the journal and the arrival notification registered; no device plugged in during the test: **not checked** beyond that.
- **Not checked for lack of a device**: effects sent, updates without restarting, actuators off, gain, centring, the G27's lights, direction of the force (sign of `input max`).
- **Simulation**: `race drive log track=Brianza_JR walldrive simlog steps=1 nopad`, `--Headless --QuitAfter 20000`: **3,320 `sim` lines**, like the base (3193b1c, `rfvita` 4200676).
  - With `~Vita Pad Bindings="1.00000"` in the test profile's `rfvita_options.ini` (the base's path of the commands: `PS Vita.ini` and the pad emptied by `nopad`): **identical to the byte** to the base (`tools/simlog_diff.py`). The platform (DirectInput, keyboard, focus, journal) does not touch the simulation.
  - With the PC's path of step D1 (the default on PC at 30fa5ba: the profile's `Controller.ini` and the game's devices): the same 3,320 lines, two runs identical to each other, but the player's car diverges from the base at step 900 (`pp=205.8` against `205.9`; `walldrive` at 3.0 s: 281.16 against 281.17), and from step 840 with the pads cut (local diagnosis, without DirectInput). So it is not the platform: it is the common code D1, where the PC's commands come from the profile's file, and where `nopad` empties only the pad of the menus, not the game's devices (the pad at rest, X and Z at 32,767, that is 1.5·10⁻⁵ of the travel under the centre, counts). Exact cause not searched for further: to be dealt with in `rfvita` (§14).
  - **Explained and fixed** in `rfvita` 7fd0332 (`PORTING.md`, "Commands: `nopad` and the null input of the game's path"): it is not the game's path. On the Vita's path, `nopad` puts the pad's sticks at 128, one notch to the right of the curve's centre (127.5): the car receives 1/255 of steering (with `Sensitivity` 0.5) during the whole countdown, and `walldrive` takes the commands only at the green. The game's path, without a device, reads 0. Proofs (Headless, 3,320 lines): the steering forced to 0 before the green on the Vita's path gives the game's path to the byte, and the reverse. A pad at rest (32,767 under the centre 32,767.5, absent axes fully on their − half-axis) is the game's behaviour. `nopad` now also hides the three slots and the keyboard while driving (`controls_test_no_devices`): a test no longer depends on what is plugged in. **Rule**: two machines or two builds are compared on the **same path** of the commands; for the game's path in Vita3K, `~Vita Pad Bindings="0"` in the `rfvita_options.ini` of the copied profile.
- **Window**: the same race with the test words, `--QuitAfter 1500` (then 3000 with a screenshot): it starts and draws (cockpit, mirrors, AIs; ≈ 165 frames per second, ≈ 54 with the virtual wheel of `ffblog=LogitechG27`, which writes one journal line per frame); Debug with the validation layer: `vulkan: validation: 0 errors, 0 warnings`.
- **Journal**: the platform's `rfpc:` lines now go into `log.txt` (`pc_log_attach`, called by `gfx_init` just after `glview_set_log`); until now they went only to the console.
- **Simulation PC = Vita3K**: not done again: the common code is the one that `rfvita` checked at 30fa5ba, and the platform changes nothing in it (proof above).

## 13. The milestone of step D2, PC side (14 November 2026)

Submodule `rfvita` at 61ae624 (its `main`); **no change of the common code**. The PC part is in §7 and §8.3. Machine: that of §11 (RTX 4090, Vulkan driver 1.4.341, Windows 11), a screen of 3,440 × 1,440 at 164–165 Hz without scaling (density 1.00). Test folders outside the repository: `dist/rfpc/runD2`, `dist/rfpc/runAA` (journals per test in `runAA/logs`), `dist/rfpc/runSim`, `dist/rfpc-debug/runD2`; each test with an `autotest.txt` (sound at 2 %), the window driven by `window.txt` (§7.6).

- **Build** Release and Debug without warnings.
- **`uizone`** (Release, 1,024 × 768): `uizone: 0 mismatches with the spec`; the machine's screen: `this screen 1024x768: menus in the zone (x 1.2800 y 1.2800 at 0.00,0.00); its centre -> (400,300)`.
- **Sizes and areas** (journal `display: screen …, zone …`), menus (`page=MAIN+MENU`) and race (`race drive log track=Brianza_JR`, cockpit, mirrors, HUD), the window's size changed during the test:

| Surface | `WidescreenUI=1` (Config.ini) | `WidescreenUI=0` (`--WidescreenUI 0`) |
|---|---|---|
| 1,024 × 768 | 1024 × 768 at 0 | 1024 × 768 at 0 |
| 1,280 × 720 | 1280 × 720 at 0 (menus × 1.6 and × 1.2) | 4:3 band of 959 × 720 at 160 |
| 1,920 × 1,080 | 1920 × 1080 at 0 | band of 1439 × 1080 at 240 |
| 2,560 × 1,080 | 2560 × 1080 at 0 | band of 1439 × 1080 at 560 |
| 3,440 × 900 (ratio 3.82) | central third, 1146 × 900 at 1146 | central third, 1146 × 900 at 1146 |
| 3,440 × 1,440 (full screen) | 3440 × 1440 at 0 | band of 1919 × 1440 at 760 |

  The values are those of the spec (§4.1) and of `uizone`. On the screenshots: menus stretched over the whole surface with 1 (the game in wide screen), a 4:3 band between two black bands with 0, central third on the very wide surface; HUD in the area; 3D over the whole surface, Hor+ field; showroom car not distorted. Screenshots: menus `dist/rfpc/runD2/captures/m1_*.png` (`WidescreenUI` 1: 1024x768, 1280x720, 1920x1080, 2560x1080, 3440x900, full screen 3440x1440, after minimising) and `cA_*.png` (1920x1080, 0); race `dist/rfpc-debug/runD2/captures/v_race_*.png` (1, Debug) and `dist/rfpc/runAA/captures/ws0_race_*.png` (0).
- **Mouse** (command `click`): 1,920 × 1,080, `WidescreenUI=0`: a click in the left band (100, 540) does nothing (the page does not change); a click on the wrench button (300, 408: x = 240 + 33.6 × 1439/800, y = 226.6 × 1.8) opens the branch CUSTOMIZE (PLAYER, SETTINGS, VEHICLE). 1,280 × 720, `WidescreenUI=1`: the same button, at (54, 272), opens it too. Screenshots `runD2/captures/cA_1920x1080_ws0_before.png`, `cA_after_band_click.png`, `cA_after_wrench_click.png`, `cB_after_wrench_click.png`.
- **Anti-aliasing** (menus at 1,280 × 720; journals `runAA/logs/fsaa*.txt`, screenshots `runAA/captures/aa_*.png`, enlarged comparison `runAA/aa_compare_car.png`): the RTX 4090 has 1, 2, 4 and 8 samples for RGBA8 and D24X8 together, not 16. `FSAA` 0 → none; 4 → 4; 6 → 8; 34 → 8; 35 (the installation's `Config.ini`) → 8; 16 → 16 asked for, absent: none (in the area compared, 0 pixels of difference with `FSAA` 0). The edges of the showroom car are smoothed at 4 and at 8.
- **Sync**: `VSync=1` → FIFO (165 frames per second, the screen's refresh rate); `VSync=0` → MAILBOX; `VSync=0` and `Tearing=1` → IMMEDIATE; in a window as in full screen. **`Delay Video Swap=1`** with FIFO, in a race: 729 frames dropped out of 1,509 in 10 s (the loop at about twice the refresh rate, the screen at 165); with 0, none. A first version (acquisition without waiting alone, as spec §7.2 says) dropped none: on this driver, the wait for the screen happens at the fence of the previous frame, hence the check of that fence (§7.4).
- **`Max Framerate=60`** (PLR of the test profile, MAILBOX): 61.2 frames per second, 15.3 ms of sleep per frame (whole milliseconds truncated: the game's rule): the limiter acts before each presentation.
- **Full screen**: without `Width`, `Height` or `Fullscreen`, the borderless desktop (3,440 × 1,440 at 165 Hz); `--Fullscreen --ExclusiveFullscreen --Width 1920 --Height 1080 --Refresh 60`: screen mode 1,920 × 1,080 at 60 Hz, the desktop given back (3,440 × 1,440 at 164 Hz) at exit. Switches full screen / windowed and back to the previous size during the tests: the swap chain and the screen follow.
- **Focus**: window minimised in a race: `display: the focus is lost, the session is paused`, then when it is restored `display: the focus is back, the session goes on`. With `NoFocusPause=1`, the same minimising: no pause (`focus pauses 0`).
- **Validation** (Debug, `dist/rfpc-debug/runD2`): two tests, menus then a RallyWorld 4.0 race (cockpit, mirrors, the mods' shaders), with resizings (1,600 × 900, 1,024 × 768, 1,920 × 1,080, 2,560 × 1,080, 3,440 × 900, 1,280 × 720), two minimisings, two switches full screen / windowed and screenshots; the first in MSAA 8 with MAILBOX, the second without MSAA with FIFO and `Delay Video Swap=1` (452 frames dropped): **`vulkan: validation: 0 errors, 0 warnings`** both times. Two defects found by the validation and fixed along the way: the resolved picture had a view although it is only copied (`vkCreateImageView` refused), and the frame's arena did not have the usage `TRANSFER_DST` while the screenshots and `gfx_read_pixels` copy the screen into it (a latent defect since step C, whose validation tests took no screenshots).
- **Simulation**: `race drive log track=Brianza_JR walldrive simlog steps=1 nopad`, `--Headless --QuitAfter 20000`, `~Vita Pad Bindings="1"` in the test profile's `rfvita_options.ini`: **3,320 `sim` lines identical to the byte** to those of the base 05bed55 (built separately, same setting; `tools/simlog_diff.py`: `identical byte for byte`), done again on the final version.
- **A race in a window** starts and draws (cockpit, mirrors, HUD, AIs) at all the sizes tried.

## 14. What remains open after D2

**Step D (faithfulness)**:
- ~~`VideoMode` and `WindowedMode` of `Config.ini` are not read; option `UseConfigVideoMode` not done~~: done on 15 November 2026 (§7.5, §17); the exclusive full screen in the mode of `Config.ini` was not launched on the user's machine (it changes the screen's mode), the window was.
- Common code, for the PC's display:
  - ~~`ShaderLevel` of `rfpc.ini` only reaches `DisplayKeys`~~: done (§7.3, §17);
  - ~~option `FovBelow34`~~: done (§7.5, §17);
  - ~~`NoFocusPause` goes through `plat_focus`~~: `plat_focus_pause` (§28);
  - ~~`Max Framerate` is not applied to the screens outside the main loop~~: it is, as in the game (§7.4, §17);
  - the rest of point 13 of "Display and 2D interface (step D2)" of `docs/PORTING.md`: `SubViews=2` in three views (on 15 November 2026, the exe shows that its side views are not projections placed side by side: a screenshot of the real game must decide, `docs/PORTING.md`, "Display: what step D2 left open", point 7), roundings of a few widgets, wait shape while the showroom vehicle loads, right and middle buttons of the widgets that redefine them, capture of the mouse of the free view, Bink videos (no usable decoder without a third party to download, §16); ~~`Low Detail UI`, gamma fades, legal screen~~: done (§16).
- ~~The game's cursor shapes are resources of its exe (105 to 108)~~: read in the player's `rFactor.exe` at run time (§7.2, §17).
- ~~`ExclusiveFullscreen` goes through SDL's mode change, without `VK_EXT_full_screen_exclusive`~~: the extension is taken (§28).
- On a machine with a scaled screen (density ≠ 1): `Width` × `Height` in pixels of the surface and the mouse in pixels, not checked (density 1.00 here).
- Commands, continuation of D1 (common code unless stated): queue of keyboard events with modifiers for the interface (input, Ctrl+F), `Keyboard Layout Override`, key blocked "until a date" (agent of the menus); 9 ms sampling thread (`Fixed Rate Inputs`, spec §14.4); ~~Toggle AI Control → `ffb_reset`~~ (done on 16 November 2026: rfvita, "Toggle AI Control: the player's car handed to the AI"; the game's binding, key I); ~~`Keyboard Flags`, `Analog Control Filter`, re-enumeration at the start button with a G27, new profile with a G25 / G27~~ (done on 15 November 2026, §16).
- ~~`nopad` on PC and the difference of the game's path without input~~: done in `rfvita` 7fd0332 (§12).
- On a real wheel (G25 / G27 / DFP): direction of the force, effects, updates without restarting, pause, the G27's lights, device unplugged and plugged back, `ControllerHotPlug`.
- Direct3D's fixed fog after the mods' pixel shaders (`FOG` output, §8.7): contents of c9 to be confirmed in the exe.
- Distribution: `glslang.dll` needs the Visual C++ 2015–2022 runtime; a glslang compiled with zig (static) would avoid it.

**Step E (multi-core)**: recording of the commands on several threads (pools per thread ready), loading and compiling the programs in the background (the pipelines are today made at the first draw, on the main thread), the AIs' simulation spread.
- **Common part done** (`rfvita` f17b490, `PORTING.md`, "Simulation spread over several threads (step E, common part)"): the physics passes of each AI leave for worker threads as soon as its controller has finished (fixed partition: the n-th car of the tick on thread n modulo the number of threads), the physics loop stays serial and takes these passes back; the AI's controllers stay serial (too linked to each other to be spread identically). `~Simulation Workers`: PC −1 ("useful number", 2 threads), Vita 0; words `workers=N`, `opponents=N`; line `prof work:`. **Result identical to the byte** for 0 to 16 threads (9 and 12 AIs, long race of 15 laps). Gain on PC: −3 to −4 % of the steps' time with 12 AIs (the passes weigh only about 8 % of a step). Nothing to do in the PC's code (`platforms/pc`).
- ~~The port's grid limited to 12 AIs~~: done in `rfvita` 7faf9c2 (`PORTING.md`, "Number of opponents (the game's rule)"): no more table per car below the exe's maximum (103 opponents, 105 slots); `~Max Opponents` Vita 12, PC 0 = the game's rule (`Max Opponents` of the rFm, 19 without the key). PC tests: NSCRS06 with 63 opponents (Brianza_JR, 8 grid cells extrapolated and 10 cars without a garage like the game; Jacksonville500), simulation identical to the byte between 0 and 2 threads; step of 0.97 ms (0.90 with 2 threads) at 63; memory 72 MiB. Nothing to change in `rfpc`.

**Miscellaneous**: ~~limit of the journals in `Headless`~~ (`HeadlessLogLimit`, §28). `Headless` without waiting makes the journals very long (one `log` line per second of race): plan a `QuitAfter`. With `log` and `VSync=0`, the journal grows fast (22 MiB in 110 s at 2,200 frames per second).

## 15. XInput pads, preset and navigation with the pad (15 November 2026)

Branch of `rfpc` on main 27bae3f; submodule `rfvita` on its branch `xinput` (4 commits on 8c7274f, fb536de). PC part: §6.9; common part: `PORTING.md`, "XInput pads of the PC, pad of the menus and presets (common part)"; spec: `spec_pc_entrees.md` §13. Test folders outside the repository: `dist/rfpc/runXI`, `runXP`, `runSim`, `runSim2`, `runSimPad`, `dist/rfpc-debug/runXI`; each run with an `autotest.txt` (sound at 2 %). Base of comparison: fb60bcd (submodule f17b490), built separately.

- **Build** Release and Debug without warnings; VPK of `rfvita` (branch `xinput`) without warnings.
- **The real pad** (Xbox Series X|S over Bluetooth LE; asleep at the start of the tests: neither DirectInput nor XInput saw it, then switched on again): `rfpc: JOY1 "Xbox Controller (XInput)" (XInput through SDL: "Xbox Series X Controller", XInput#0, vendor 045e product 0b13; DirectInput's view left out)`, **a single device**, and the pad of the menus on the same gamepad. At rest (`padcodes`): all its codes at 0 except RZ− (absent axis), S0− and S1− (triggers released: raw 0, half-axis − at 1, the game's rule); Z± at 0 (combined Z at 32,767). Preset written at start (`run/UserData/Controller/Xbox Controller (XInput).ini`, 12,206 bytes).
- **`~XInput Pads="0"`** in the profile's `rfvita_options.ini`: when the profile loads `rfpc: game controllers enumerated again`, `~XInput Pads 0`, `JOY1: an XInput pad, read as DirectInput shows it`, then JOY1 "Périphérique d'entrée compatible Bluetooth LE XINPUT" (DirectInput, X Y Z RX RY, 16 buttons, 1 hat, without force feedback): the view of step D1, a single device.
- **Decoding of the preset** (simulated pad of `window.txt` in JOY1, `command NAME V`): **54 checks, 0 failures**. Profile `xfg` as the game left it (Accelerate Z−, Brake Z+): RT → Accelerate 1, LT → Brake 1, both together → 0 and 0 (the limit of 2006), stick to the left → Steer Left 1, B → Shift Up (B2), X → Shift Down (B3). Then `Basic Controls` set on the pad **from the pad** (cursor on CONTROLS, d-pad to the right twice): the preset loaded (screenshot `runXI/captures/xi_b_preset.png`: Throttle JOY1 S1+, Brake JOY1 S0+, Steer X− / X+, Shift Up B6, Shift Down B5); RT 1 → Accelerate 1, RT 0.5 → 0.5, LT 0.75 → Brake 0.75, **LT and RT together → 1 and 1**, stick fully → 1, at half travel → 0.370 (dead zone 0.10, `Sensitivity` 0.35: 0.7 y + 0.3 y² with y = 0.444), in the dead zone → 0; RB, LB, B, A, X, Y, Back, LS, RS → Shift Up, Shift Down, Handbrake, Speed Limiter, Pit Request, Driving Cameras, Restart Race, Starter, Cycle HUD MFDs; Share → nothing; right stick → Look Left / Right, Rear Look, Swingman Camera; d-pad → Pit Menu Up / Down / Inc / Dec.
- **Navigation with the pad** (simulated pad; screenshots `runXI/captures/xi_d*.png`, `xn_*.png`, `xt_*.png`): RB → RATES then FORCE FEEDBACK ("Game Pad", "Full"), LB → RATES; Start → the exit page, B → back; the port's orange cross drawn as long as the pad leads, the widget under it highlighted; the mouse moved (`move`): no more cross, the system's cursor; d-pad down on the list of the commands, RT one page; left stick: the cursor at the Vita's step in real time (≈ 670 pixels per second at 1,280 × 720, menus at ≈ 2,400 frames per second); A on Save then on the name's box: the port's keyboard, "ABO" typed with the pad, B cancels. During these tests, the user's real pointer over the window sometimes moved the cursor (events of the real mouse): no effect on what is checked.
- **New profile** (`proftest=XIPAD`, the real pad in JOY1): `controls: new profile XIPAD: JOY1 "Xbox Controller (XInput)": Xbox Controller (XInput).ini taken as its controller file`; the test profile is deleted at the end of the word.
- **PRESETS** (`runXP`, modified copy of `UserData`: `LogitechG25.ini` removed from the copy, `PS Vita.ini` added, 40 files with names of 91 characters and "aaa minuscules"): **50 entries**, in capitals, in the game's order (AZ KEYBOARD, ESSAI 00…39, LOGITECHDFP…, LOGITECHG25, LOGITECHG27, LOGITECHWINGMANFF, LOGITECHWINGMANFFTHORSTEN, XBOX CONTROLLER (XINPUT), AAA MINUSCULES), **without PS VITA**, LOGITECHG25 coming from the installation; `presetload LOGITECHG25`: the profile's file identical to the byte to the installation's, nothing written into the copy (`LogitechG25.ini` still absent), date of the installation's unchanged (30 June 2006).
- **Vibrations** (`race drive log track=Brianza_JR walldrive ffblog nopad steps=1 cmd=Reset_Force_Feedback@1`, without a window, the preset, `xpad motors` every 150 frames): 5 effects (steering, springs, engine, hit, kerb); left motor 0.05 to 0.06 at full throttle (the engine, `off` 461 in `ffb:`), the hit on the wall 0.098 / 0.062, then 0.006 to 0.009 on both, the car against the wall; the real pad received the motors in an earlier test (`rfpc: JOY1: the XInput pad's motors on`). **Not felt**: nobody was holding the pad.
- **Simulation**: `race drive log track=Brianza_JR walldrive simlog steps=1 nopad`, `--Headless --QuitAfter 20000`: **3,320 `sim` lines identical to the byte** to the base fb60bcd (`tools/simlog_diff.py`): without a pad, with the simulated pad at rest in JOY1, and (build merged with 27bae3f) with the real pad plugged in.
- **Race in a window** (Debug, 1,280 × 720, Brianza_JR, cockpit, mirrors, AIs): it starts and draws; `vulkan: validation: 0 errors, 0 warnings`.
- **the harness (`tools/simtest`)** (`build.sh` on the rebased branch `xinput`, `sim_xi.exe`): `highest origin after the hit 0.183 m, 7 impacts, engine dead 0, final x -222.42 (wall -252.4)`; `refs.sh`: 32 outputs identical to `refs_base`.

**Still open** (including what needs the user's hand):
- **To try by hand with the real pad**: the real buttons, sticks and triggers in the controls page (capture, preset) and in the car; the feel and the direction of the vibrations (engine on the left, steering and kerb on the right, hit on both; set `FFB steer force output max`, `FFB throttle vibe zero magnitude`, `FFB rumble strip magnitude` in the force feedback page); the navigation of the menus with the pad (LB / RB, A, B, Start, the d-pad, typing with the port's keyboard); a pad switched off then on again during a race (taken back at most every 3 s).
- Two identical XInput pads: their order may differ from DirectInput's (§6.9.1; still open, §16). An XInput pad hot-plugged with `ControllerHotPlug=1`: waits for its SDL gamepad (§16), not tried with the real pad.
- SDL's XInput driver gives the triggers on 8 bits and neither Share nor the paddles; SDL's WGI driver (off by default) would give more, with other differences: not tried.
- The triggers' motors are not used (the game has no axis for them); ~~the rumble pad's two M terms~~ and ~~the limit of 25 characters of the current name~~: ported (§16); the `PS Vita.ini` of `dist/rfpc/run/UserData/Controller` was not deleted (the user's file).
- The rule of the tabs (LB / RB) is taken from the pages of the game and of RallyWorld (`button_tab_style`, `static_art_button Tab`): a mod's interface with tabs made otherwise would not have it.
- `plat_pc_fs.c` goes into the catalogue's key: the catalogue is made again once at the first start of this build.

## 16. Commands like the game, continued (15 November 2026)

Submodule `rfvita` on the branch of the commands (cdb05b6, then the rest); common part: `PORTING.md`, "Commands: the profile's controller file like the game, capture with the pad, presets, rumble pad, filter"; spec `spec_pc_entrees.md` §14. The user's rule: "all the controls exactly like the real game; the only difference is that we have a navigation with the pad"; XInput only for a plugged-in Xbox pad.

**What the platform does**:
- **XInput preset removed**: `pc_xpad_preset_write`, `PlatJoyInfo.preset` and the rest deleted; an XInput pad is read through XInput (separate triggers, motors) only when an XInput pad is in a slot; without it, everything is the game's DirectInput path.
- **The game's keyboard through DirectInput** (`plat_pc_dinput.c`): `GUID_SysKeyboard`, `c_dfDIKeyboard`, on the game's window; cooperation from `Keyboard Flags` (foreground if bit 1, background otherwise; `DISCL_NOWINKEY` without bit 4: the Windows key is blocked as long as the game is in front; non-exclusive); refused, the other side once (the game does the same); a failed reading acquires again at once. Journal: `rfpc: keyboard: DirectInput, Keyboard Flags 1: foreground, non-exclusive, the Windows key blocked while the game is in front`. Without a window, or refused: the SDL state as before.
- **Cooperation window**: when the window opens (`pc_joy_window`), the slots already open move to the game's window (exclusive, background), like the game; the helper window stays for `Headless` and the notifications of `ControllerHotPlug`.
- **`ControllerHotPlug`**: an XInput pad listed by DirectInput whose SDL gamepad is not there yet (a Bluetooth pad that wakes up) leaves the slot empty and is searched for again at the next go (every 0.5 s for 5 s), rather than taking DirectInput's view.

**Checks** (Release, test folders outside the repository, `autotest.txt` at each run, sound at 2 %):
- build without warnings; `git apply --check` of the patch on 1bcbe24;
- keyboard: the line above at a start in a window; the capture of a key (`key 49`: N) gives `(0, 49)`;
- capture with the pad, presets, restart: `PORTING.md` (point 7 of the section cited);
- simulation `race drive log track=Brianza_JR walldrive simlog steps=1 nopad`, `--Headless --QuitAfter 20000`: 3,320 lines identical to the byte to the base, the game's path and the Vita's path.

**Still open**: two identical XInput pads and DirectInput's order (nothing links an XInput slot to DirectInput's HID path; a single pad here); `ControllerHotPlug` with the real pad woken up during a game; the feel of the rumble pad; a real wheel (direction of the force, lights, re-enumeration at the start with a G27).

## 17. Display: what D2 left open (15 November 2026)

Submodule `rfvita` on the branch of this work (1898928, on 7faf9c2); common part: `docs/PORTING.md`, "Display: what step D2 left open"; spec: `spec_pc_video.md` §9.9 to §9.14 (read in the exe, copy `p1_pneu`). Base of comparison: b4968ae (submodule 7faf9c2), built separately.

**What changes in `rfpc`**:
- `plat_pc_input.c`: `plat_cursor_load_exe` (cursors 105 to 108 of the player's `rFactor.exe`, §7.2); `pc_window_open` takes the game's mode with `UseConfigVideoMode` (§7.5).
- `plat_pc_vidmode.c` (new): the game's list of modes through Windows' Direct3D 9; `pc.h`: `PcVideoMode`, `pc_config_video_mode`.
- `gfx_pc.c`: options `FovBelow34` and `FullColorUI` (port choices of the common code, `port_override`), line `rfpc: options …`; `vk_frame.c`: `display_swap_may_drop()` for `Delay Video Swap` (§7.4).
- `platforms/pc/build_pc.ps1`: the lines of `rfpc.ini` (`ShaderLevel` acts, `FovBelow34`, `FullColorUI`, `UseConfigVideoMode`); `CMakeLists.txt`: `plat_pc_vidmode.c`.

**Checks** (machine of §11, screen 3,440 × 1,440; each run with an `autotest.txt`, sound at 2 %; windows of 1,280 × 720 with `--NoFocusPause 1`):
- **Build** Release and Debug without warnings.
- **Cursors**: `rfpc: cursor 0: <rFactor>/rFactor.exe, resource 105 loaded` (and 106 to 108), `display: cursor shapes: 0 rFactor.exe resource 105, …`.
- **`ShaderLevel`**: `--ShaderLevel 1` (then 2) → `shaders: ShaderLevel 1` (2); without: 3 (`Config.ini`).
- **`FovBelow34`**: `--FovBelow34 1` → `uizone: Vertical FOV Angle … (~FOV Below 34): 20->20 …`, `uizone: 0 mismatches`; without: `20->52`.
- **Limiter outside the loop**: `Max Framerate=20` in the copy's PLR, Brianza_JR race without a window: `prof disp: … pictures outside the loop 9 (8 held, 348.9 ms)` (the legal screen and the loading frames held back; the base held none). **`Delay Video Swap=1`** with `--VSync 1` (FIFO): `frames dropped (Delay Video Swap) 834` out of 1,727 frames of the loop, the 9 frames outside the loop presented while waiting.
- **Legal screen and fade** (word `introshots`): `introshots: fade 0->2 in 0.25 s, 197 frames; centre pixel 0.00:0,0,0 0.10:8,9,9 0.20:15,17,18 … 0.78:58,68,71 … 1.00:74,87,91` (proportional to the level); four pictures of the fade written (RallyWorld's `LegalNotice.jpg`, rFm of the test profile); `intro: LegalNotice.jpg shown, Gametitle.jpg absent, 0.37 s` without a window.
- **`Low Detail UI=1`** in the copy's PLR: 612,151 pixels of the menu change (DXT1 blocks of the backgrounds, fonts in 4 bits); with `--FullColorUI 1`: **0 pixels** of difference with `Low Detail UI=0`.
- **`UseConfigVideoMode`**: the list of modes made again on this machine (only X8R8G8B8 gives modes: 144, 126 entries); the installation's `VideoGUID` is that of adapter 0 and `VideoMode=117` designates **3,440 × 1,440 at 100 Hz** there. Test in a window with a test game folder (`GameRoot` made of junctions to the installation, read only, and a copy of `Config.ini` with `VideoMode=27`, `WindowedMode=1`): `rfpc: UseConfigVideoMode: VideoMode 27 of the game's 126 modes of adapter NVIDIA GeForce RTX 4090 (D7B71E3E-…): 1280x720 at 100 Hz, a window (WindowedMode=1)`, fixed window of 1,280 × 720, `intro: … (fades none: WindowedMode=1)`. The exclusive full screen (the installation's `Config.ini`) was not launched: it would change the mode of the user's screen; it is the path of `ExclusiveFullscreen` (§13) with this mode.
- **Validation** (Debug, Brianza_JR race with the legal screen, then a race with FIFO and `Delay Video Swap=1`): `vulkan: validation: 0 errors, 0 warnings` both times.

**Still open**: `SubViews=2` (a screenshot of the real game must decide, spec §9.10); ~~Bink videos~~: done with FFmpeg built by the build (§18); the exclusive full screen of `UseConfigVideoMode` to be tried by the user.

## 18. Bink videos (15 November 2026)

`rfpc.exe` plays the videos; `cartool.exe` (Car Tool) and `dedicated.exe` (the dedicated server, §61.5), closed since
5 December 2026, link `game/bink_none.c` instead of `bink.c` and carry no FFmpeg: every video is refused there as a
missing file is (`movie.c` shows none); Car Tool's studio never shows one, the dedicated program plays none (`cmake/sources.cmake`, `RFV_SOURCES_VIDEO_NONE`; `docs/RELEASING.md`).

Submodule `rfvita` on the branch of this work (e3d104c, on 217014e); common part, FFmpeg, licence and the game's behaviour: `docs/PORTING.md`, "Bink videos"; spec: `spec_pc_video.md` §9.15 (read in the exe, copy `p1_pneu`). Base of comparison: d548b90 (submodule 217014e).

**What changes in `rfpc`**:
- `CMakeLists.txt`: `rfv_ffmpeg(…)` of `cmake/ffmpeg.cmake` with the PC's options: `--enable-cross-compile --target-os=mingw32 --arch=x86_64`, `--cc` and `--host-cc` "`zig cc -target x86_64-windows-gnu`" (the zig of `RFPC_ZIG`, put on the `PATH` of `configure`), zig's `--ar` / `--ranlib`, `--nm=false` (zig has no `nm`; `configure` uses it only to find the symbol prefix, empty on x86-64), `--disable-x86asm` (no nasm; the Bink decoders have no x86 assembler). `rfpc_game` takes FFmpeg's headers, `rfpc` its three libraries (`bcrypt` and `user32` of the system, asked for by `configure`): static until 8 December 2026, since then shared, `rfv_ffmpeg(SHARED "${RFPC_DIST}" ...)` (`--disable-static --enable-shared`, each library's objects of `SHLIBOBJS` linked by zig into `avformat-61.dll`, `avcodec-61.dll` and `avutil-59.dll` beside `rfpc.exe`, which imports them; `cmake/ffmpeg_objs.py`). `licenses/FFmpeg-NOTICE.txt` and `licenses/COPYING.LGPLv2.1` copied beside the exe.
- `platforms/pc/build_pc.ps1`: the header line (SDL3, zlib and FFmpeg fetched by CMake).
- No line of the platform or of the renderer: the pictures go through `gfx_tex_face` / `gfx_tex_write_rect` (copy recorded with the frame's uploads, before its draws; the common code writes the frame once the frame has started), the sound through the mixer's SDL output (`TestVolume` applies), the key through the DirectInput keyboard (`plat_keys`).

**Dependency** (§5.3): FFmpeg 7.1.5, `FetchContent` of `https://ffmpeg.org/releases/ffmpeg-7.1.5.tar.xz`, SHA-256 `de668509…558f` (signature `.asc` checked with FFmpeg's release key); only the demuxer `bink` and the decoders `bink`, `binkaudio_rdft`, `binkaudio_dct` (libavformat, libavcodec, libavutil), shared libraries beside `rfpc.exe` (static until 8 December 2026), LGPL 2.1 or later. Git for Windows' `sh` (CMake finds it beside `git.exe`) and Python are needed at the first build; `configure` takes 75 s once per build folder. `rfpc.exe` 5,464,576 → 6,171,648 bytes.

**Licence**: since 8 December 2026 `rfpc.exe` loads FFmpeg's three DLLs beside it (before, it linked FFmpeg statically): the LGPL asks for the notice and the licence's text with the program (folder `licenses/`), FFmpeg's source (the official archive, named in the notice, unmodified) and the possibility of using the program with another FFmpeg (replace the DLLs with another build of the same major versions, or build them again: change the archive in `cmake/ffmpeg.cmake`). Linked dynamically, FFmpeg also allows the content bought under a licence that accepts LGPL code only that way (`docs/THIRD_PARTY_CONTENT.md`). A distribution of `rfpc` keeps the DLLs and `licenses/` beside the exe (the release's setup carries them, the launcher copies them into the player's copy with `rfpc.exe`); since 26 November 2026 it also holds the program's licence (the MPL-2.0 since 8 December 2026), `THIRD_PARTY_NOTICES.md` and the notice of every other component the PC links or ships (SDL3, zlib, glslang, zig's runtime pieces, the code of `game/third_party`: `cmake/notices.cmake`).

**Checks** (machine of §11; each run with an `autotest.txt`, sound at 2 %; windows of 1,280 × 720 with `--NoFocusPause 1`; profile of the copy `run/UserData` set on `SRGrandPrix05.rfm`, the installation's not being touched):
- **Build** Release and Debug without compilation warnings (a CMake warning in SDL3's architecture detection, about the length of the test folder's paths, specific to that folder).
- **Introduction**: `ISILogo.bik` 172 frames in 5.70 s (822 frames presented, VSync), sound 5.75 s given to the mixer and played, decoding 0.17 ms, conversion 0.52 ms, upload 0.07 ms per frame; `MOVIEFILES\SRGrandPrix05.bik not played (no such file)`; `PreGame.bik` skipped by the Space key (DIK 57, `run/window.txt`) after 75 frames: `ended by the key 57`, fades, legal screen. With the installation's RallyWorld profile: `MOVIEFILES\RW\…` absent, no video (the game does the same).
- **Animated background**: `MAIN MENU`, `RFM\SRGrandPrix05.bik` (800 × 336, 15 fps) on the gizmo's rectangle, 75 frames every 5 s, decoding 0.11 to 0.15 ms, conversion 0.47 ms, upload 0.03 ms; three screenshots 20 frames apart: the banner changes between each.
- **`binkcheck`**: 0 rows different (C against C on PC).
- **Validation** (Debug, `dist/rfpc-debug`, Khronos layer with the synchronisation): `ISILogo.bik` in full, `PreGame.bik` skipped with the key, the animated background of the main menu: `vulkan: validation: 0 errors, 0 warnings`.
- Screenshots (test folder outside the repository): `dist/rfpc/run/captures/rel_isilogo.png`, `rel_pregame.png`, `rel_menu_1.png`, `rel_menu_2.png` (Release of `platforms/pc/build_pc.ps1`), `dist/rfpc-dev/run/captures/pc_menu_1..3.png`.

**Still open**: as for the common part (end-of-race videos of the championship, buttons `FullScreenBink`, `.bik` textures of the materials, RAD's exact colours).

## 19. Black dials in the cockpit view (15 November 2026)

Submodule `rfvita` on the branch of this work (2600885, bdfac60, 7b5935e, on 042a45f); common part and details: `docs/PORTING.md`, "Black dials on PC, the console's videos".

- **Symptom** (seen by the user): in the cockpit view, the dials are black discs, without a needle; the gear engaged and the LCD stay empty. Reproduced with the Hammer (`SRGrandPrix05`), the NSC (`NSCRS06`) and Panoz's GTS (the profile's series); RallyWorld's GT ONE was displayed.
- **Since when**: since the first Vulkan renderer (688b86b, step C); all the builds tried show it (2c252e9, the one of the XInput pads, the one of step E of 14 November in the evening). Neither 217014e nor `Low Detail UI` (the profile has 0; test at 1 after the fix: everything is displayed).
- **Cause**: a dial face is a render target (`~Cockpit Faces CPU` 0), made with a clamped edge (`vk_tex_register` makes it clamped: sampler CLAMP_TO_EDGE). The cockpit's material reads it with UVs outside 0..1 (Hammer v −0.94..−0.06; displays v −1..0): only the picture's edge, black, was read. The game reads any material map in Wrap; the mirror already was (`gfx_tex_repeat` of the common code).
- **What changes in `rfpc`**: nothing but the submodule. The common code sets the repetition on each face's target (`gfx_tex_repeat`, which `vk_tex_repeat` applies: REPEAT sampler when the material is drawn); the drawing into the target (background, needles, glyphs) does not change.
- **Checks** (each run with an `autotest.txt`, sound at 2 %, window of 1,280 × 720, `--NoFocusPause 1`, profile copied from `run/UserData`): screenshots before / after of the Hammer, the NSC, Panoz's GTS, the GT ONE and the Hammer with `Low Detail UI=1` (test folder outside the repository); graduated dials, needles, gear "N", LCD (tyres, fuel; position, laps and gear on the GTS). Debug with the validation layer (synchronisation included), the Hammer in the cockpit until `QuitAfter`: faces displayed, `vulkan: validation: 0 errors, 0 warnings`.
- **Videos**: two `movie:` lines at start say where the game looks for its videos with the profile's series and what those folders contain, for example with Panoz: `movie: MovieDir MOVIEFILES\ (Config.ini): ISILogo.bik PreGame.bik` and `movie: menu backgrounds: GamesDir RFM\: OWChallenge06.bik SRGrandPrix05.bik (this series' RFM\Panoz.bik: absent, its widgets draw nothing, as the game); OptionsAnim UIDATA\MOVIES\: ffo.bik logo.bik main.bik (…)`.

## 20. Paddles of the Xbox pad and clicks of the main menu (15 November 2026)

Two findings of the user on the PC, fixed **in the common code** (`game/`, nothing to change in `platforms/pc/src/`); the details are in `docs/PORTING.md`, "Commands of a frame without a step" and "Menus: the widget of a press, the main menu's showroom…", and in the specs `spec_pc_entrees.md` §15 and `spec_pc_video.md` §9.8.17.

- **Shift Up on B, Shift Down on X: one gear in five.** Nothing came from the pad or from SDL: the PC runs well beyond 60 frames per second (165 on the user's screen, `VSync 1`), and the port gave the edge of a press only at the first 1/60 s step of the frame; two frames in three have none. The game, for its part, takes the held paddles and makes the edge at its step. Measured with the simulated pad (`window.txt`, `xpad press B` / `xpad release B`, held 40 to 120 ms, the user's bindings (1, 14) and (1, 15)) and the word `gearlog`: before, 50 presses read, 16 gears shifted; after, 50 out of 50; at 2,500 frames per second (`--VSync 0`), 30 out of 30; presses of a single frame, 40 out of 40. The other press commands (Speed Limiter, headlights, Pit Request, cameras…) lost their presses the same way: 5 out of 12 before, 12 out of 12 after.
- **Main menu**: the tabs of the navigation bar (PLAYER, SETTINGS, VEHICLE…) turned the showroom's car instead of opening their page, and the car turned against the mouse. The game gives a press to the widgets of the layer (navigation bar, buttons) before those of the page (the showroom), and a drag to the right there makes the side of the car seen go to the right. Checked in a window of 1280 × 720 (`page=MAIN+MENU`, clicks of `window.txt`, screenshots).
- **Typical test** (sound at 2 %): `autotest.txt` = `race drive gearlog track=Brianza_JR`, run `rfpc.exe --NoFocusPause 1 --Width 1280 --Height 720 --Fullscreen 0 --VSync 1`, then, once in the car, a `window.txt` with `xpad on`, `xpad press B`, `wait 12`, `xpad release B`, `wait 45`…; the journal counts the presses and the gears (`gear: …`).

## 21. Headlights: the game's projected beam (15 November 2026)

The rule is in the common code (`docs/PORTING.md`, "Headlights (the game's rule)"; `docs/specs/spec_phares.md`): the projector `HEADLIGHT` of each car projects its texture onto the track and, with `Headlights On Cars`, onto the other cars, after the transparent objects of each view, as screen (`InvDstColor, One`), `Max Headlights` beams per view. What the PC adds to it (`src/`):

- `gfx_prog_projector` (`gfx_pc.c`, `gfx_pc.h`, `gfx_null.c`): the block `GfxProjParams` of a program of the family `f.proj`, in place of the material's block; `vk_frame_draw.c` stores it in `mp` (24 floats, 96 bytes written into the arena for this family, 80 for the others).
- `vk_prog.c`: the family's GLSL (`proj_vertex_glsl`, `proj_fragment_glsl`): the receiver's vertex with the same inputs as its own programs (the pipeline feeds them the same way), the term √max(0 ; N·l), the projected coordinates divided by w at the vertex, the base map at UV 0 and the projected map (clamped sampler: the texture is made without repetition); block `ProjP { mat4 T; vec4 L; vec4 k; }`.
- PC column of `port.h`: `~Max Beams` 0 and `~No Beams On Cars` 0, the game's rule.

Checked (copy of `rfpc` 22f2f7c, `rfvita` of the branch, Debug, validation layer): Brianza_JR at 22:00 (`starttime=1320`), 6 AIs, `cmd=Headlights@4`, views cockpit, TV cockpit, nose, swingman, track camera, mirror: beams on the road, the grass, the cars in front and, at night, the cockpit lit by the cars arriving behind; red rear lights; by day (`starttime=840`) the beam is hardly seen any more. Validation: 0 errors, 0 warnings. Cost (RTX 4090, Debug): on the grid, 12 beams per frame (view and mirror) redraw 100,000 triangles of track and 1.8 million triangles of cars, pass 4 ms (CPU, Debug); in a race, 2 to 8 beams, 0.3 to 1.7 ms.

## 22. Sound: the game's rule (16 November 2026)

Submodule `rfvita` on its sound branch; **no change of the PC's code**. The common part is in `PORTING.md`, "Sound (the game's rule)"; the spec: `spec_son.md`.

- The PC follows the game without reservation: each car has the sounds of its `.sfx`, inside and outside read with it (`~Opponent Sound Banks` 0, `~Lazy Inside Sounds` 0), the voice pool is the profile's (`Maximum Effects`, 16 by default, 1 to 64).
- Nothing changes in `plat_pc`: the SDL output receives the same blocks of 512 samples; `TestVolume` still applies after the mixing (2 % with an `autotest.txt`).
- Tests: `soundlog[=N]` (one line per car that sounds and the voices taken, in `log.txt`), `soundrec=S` (S seconds of the output into `run\soundrec.wav`, 16-bit stereo 48 kHz: the sound is measured in that file, without raising the volume); `prof` lines: `sound` (the sound's step) and `prof sound:` (the mixer).
- Checks (Release, `autotest.txt` at each run, sound at 2 %): `race drive log track=Brianza_JR walldrive simlog steps=1 nopad`, `--Headless --QuitAfter 20000`: 3,320 `sim` lines identical to the byte to the base 9a02791; `race drive log track=Brianza_JR fxdrive soundlog=30 soundrec=15 nopad` in a window of 1,280 × 720 (`--NoFocusPause 1`): 20 AIs, 16 voices taken out of 16, sound step 0.001 to 0.004 ms per frame, mixer 0.027 ms per block (15.8 voices), recording read (RMS level 0.06 on the grid, 0.18 at idle at the start, 0.49 at full load); Lienz_GP (`rfm=Lienz2006`): 7 crowd regions found in the `.SCN`.

## 23. Commands: the 9 ms thread and all the commands of the controller file (16 November 2026)

Submodule `rfvita` on its branch of the commands; the common part is in `PORTING.md`, "Commands: all those of the controller file, the instant of each step and the 9 ms thread"; specs `spec_pc_entrees.md` §16, `spec_commandes.md` §21.

**What the platform does**:
- **`plat_joy_sample` / `plat_joy_can_sample`** (`plat_pc_dinput.c`): the thread of `Fixed Rate Inputs` reads a slot now, like the reading per frame (`Poll`, `GetDeviceState`, simple joystick format); a failed reading returns the last values with `lost` (the taking back every 3 s stays that of the frame). A **lock** (`SRWLOCK`, the mutex of the game's inputs) is taken at the entry points only: reading per frame (`pc_joy_read`), enumeration, `plat_joy_info`, `plat_joy_state`, the simulated pad, the sample; the order of the locks is that of `controls.c` then of the platform.
- **XInput pad** (`plat_pc_xinput.c`, `pc_xpad_sample`): SDL's gamepads are renewed only on the main thread; the sample therefore reads the pad through **`XInputGetState`** (`xinput1_4.dll`, else `xinput9_1_0.dll`, loaded on demand) with its user number (the player index that SDL gives the pad, checked at opening), put at the scales of SDL's XInput driver (sticks up negative, triggers 0…32,767); Guide, Share and the paddles, which `XInputGetState` does not give, as the frame read them; without a known number, the frame's state. The simulated pad of `window.txt` is read as it is.

**Checks** (Release, test folders outside the repository `dist/rfpc/run*`, `autotest.txt` at each run, sound at 2 %):
- build without warnings; `git apply --check` of the patch on 024529e;
- simulation `race drive log track=Brianza_JR walldrive simlog steps=1 nopad`, `--Headless --QuitAfter 20000`: 3,320 lines identical to the byte to the base 024529e, the game's path (the thread runs: 114 samples per second, all the passes read in the samples) and the Vita's path, after each step;
- window of 1,280 × 720, `--VSync 1` (165 frames/s), simulated pad: 40 presses of B / X of 10 frames, 40 gears (`gearlog`); labels, free view, screenshot (GRAB_000 in JPG, BMP, PNG, DDS read back): `PORTING.md`;
- the same race on Vita3K's data through the Vita's path (`--root` on `pref\ux0\data\rfvita`): identical to the byte to Vita3K (`PORTING.md`).

**Still open** (reasons): two identical XInput pads (nothing links an XInput user number to a DirectInput device; the HID path carries only "IG_"); `ControllerHotPlug` with the real pad woken up during a game (nobody can press it here); the feel of the rumble pad and a real wheel (H-pattern shifter, clutch pedal, direction of the force); exclusive `Keyboard Flags` (named difference: it would cut the keyboard messages that the port's text boxes read).

## 24. Shaders of the mods: the game's registers, alpha test and fog of Direct3D (16 November 2026)

The rule is in the common code (`docs/PORTING.md`, "Shaders of the mods: the game's registers, Direct3D's alpha test and fog, LightFlare glows"; `docs/specs/spec_shaders.md` §13, read in the exe): what the game puts in each register (c0 = world × view × projection, c9 = the two coefficients of the linear fog, c14 = the sun's direction, c20-c23 = the inverse of the view, i0 = (0, 0, 1, 0)), the light block of a material, and what Direct3D 9 does after the pixel shader (alpha test, fog of the factor `FOG`). Before, RallyWorld's seven shaders compiled on PC but the cars' `L2LightFlare*` glows were drawn at the world's origin (c0 without the world): never seen.

What the PC adds to it (`platforms/pc/src/vulkan`):

- `vk_hlsl.c`: the text given by `hlsl.c` has its conditionals resolved and the port's entry around that of the mod's pixel shader (`HlslShader.ps_entry`, `rfv_ps`); `prepare` and `vk_spirv` take `vs_entry` / `ps_entry`; the vertex registers are filled up to c23 (`place_registers`: 24); the port's two registers (`HLSL_PS_FOG` c32, `HLSL_PS_TEST` c33, beyond those that a `ps_2_0` can name) are placed after the others like the other unfilled registers, their place kept in `GfxProg.port_reg`.
- `vk_frame_draw.c` `vkg_prog_reg`: a pixel register 32 or 33 goes to that place.
- `vk_int.h`: `port_reg`.
- The depth written by the glows' pixel shader (`DEPTH`) stays written by the pixel shader (`~Mod Depth Per Vertex` 0 on PC), like the game.

Checked (copy of `rfpc` 9a02791, submodule on the work's branch; each run with an `autotest.txt`, sound at 2 %, window of 1,280 × 720, `--NoFocusPause 1`):

- the seven shaders: `compiled on the PC … Direct3D's alpha test and fixed fog after its pixel shader`; 344 vertex registers and 7 pixel ones for the five of `CBUMPSPEC.GFX` / `FRESNEL.GFX`, 24 and 7 for the glows;
- Nürburgring GP, RallyWorld, GT ONE with headlights on, track camera in front of the grid, session paused (`camtest camdrive=3 cmd=Headlights@3 cmd=Pause@6 shots=10.5`, by day and with `starttime=1320`): before, no glow; after, halos at the headlights and the rear lights; Brianza_JR, four views: outside the halos and the frame counter, 0 pixels of difference;
- the fixed fog: a test copy of the glow's shader that writes `FOG = 0,25` (test game folder through `--root`, junctions to the installation and a copy of `GameData\Shared`) gives a panel at 75 % of the fog's colour;
- Debug, validation layer (synchronisation included): `vulkan: validation: 0 errors, 0 warnings`.

A separate finding: `rfpc.exe` sometimes stops on a fault at exit, after the line `vulkan: pipeline cache kept` (code 139), with the build of 9a02791 as with this one (2 runs in about a dozen each); the pictures and the journal are complete. Not searched here.

## 25. Rendering outside the shadows: videos, SubViews, lighting, materials, sky, scene, mirrors, loading (16 November 2026)

The rule of each point is in the common code and `PORTING.md` (sections of 16 November 2026: "Bink videos: textures of the scenes, archives, FullScreenBink, RAD's colours; SubViews=2", "Mirrors and rendering of the cockpit", "Sky, clouds and fog", "Loading screen and what remains of the display", "Keys of the scene, reflections and animated instances", "Materials and textures", "Lighting of the scene and at night") and in the specs `spec_pc_video.md` §9.10 / §9.15, `spec_retros_cockpit.md`, `spec_ciel.md`, `spec_affichage_restes.md`, `spec_scene_reflets.md`, `spec_materiaux_textures.md`, `spec_eclairage.md`.

The PC follows the game on all these points (`~Still Track Videos` 0, `~One View` 0: Jacksonville's giant screen plays, `SubViews=2` gives the three views; `PORT_VIEW_NO_CLEAR` 1 as on the Vita). What the PC adds to it (`src/`):

- `vulkan/vk_tex.c`, `vk_frame_draw.c`, `vk_int.h`, `vk_hlsl.c`, `gfx/gfx_pc.c` / `.h`, `gfx/gfx_null.c`: the level bias of each stage (`D3DSAMP_MIPMAPLODBIAS`) through samplers with `mipLodBias` made on demand (`VK_SAMPLERS` 512, binding 2 written), also for the mods' shaders; `gfx_basic_bias` and the new form of `prog_maps`.
- `vulkan/vk_prog.c`, `vk_frame_draw.c`, `vk_int.h`: the scenes' omni lights in the programs' GLSL (six at most per object, forms DX9 / DX8 / DX7), the material's block raised to 288 bytes.

Checked (copy of `rfpc` 5cbd845 + this patch, submodule on the branch `gfx3`; each run through an `autotest.txt`, sound at 2 %, window, `--NoFocusPause 1`): Release and Debug; Jacksonville500 at night (47 omni lit, track lit), Brianza_JR, Targa Florio (RallyWorld's test root, 25,103 meshes, 3,401 Billboards), cockpit views and virtual mirrors, `--SubViews 2 --WidescreenUI 0`, background of the menus read in an archive: `vulkan: validation: 0 errors, 0 warnings` at each Debug test.

The fault at exit (code 139) noted in §23 was not seen again: 18 runs in a row (Brianza_JR race and page `OPTIONS BASIC`) all exit with 0.

## 26. Championship, career and interface like the game (16 November 2026)

Nothing changes in the PC's code (`platforms/pc`): everything is in the common code (`game/`, manual: "Championship and career (the game's rule)" and "Interface: what remained open"). What the PC takes from the game (PC column of `port.h`):
- **`~Exit Box Keys` = 0**: the Esc box in the car, drawn like the game (`HUDTEXTURE.TGA`, `RFACTORFTHUD`), is led only with the mouse; the keyboard and the pad do nothing in it as long as it is open (the Vita, without a mouse, keeps the d-pad and Cross).
- The championship, the winnings and the totals of the career, the draw of the opponents and the game's entry boxes are common to both machines. Tests: words `champtest season=NAME`, `gaintest`, `cchsave` (`autotest.txt`, sound at 2 %).

## 27. Rendering outside the shadows, continued: program families, Ctrl+F, D3DX's encoder, effects, groups, wipers (16 November 2026)

The common code is described in `docs/PORTING.md` ("Program families…", "Loading screen and what remains of the display", "DXT encoder and D3DX's filter", "Remaining effects…", "Groups of the scene…"). PC side:
- `vk_prog.c`: the programs' text comes from the common code (`shader_vertex_body`, `shader_pixel_body`, CG syntax turned into GLSL by `#define`s: `float4` → `vec4`, `saturate`, `lerp`, `rsqrt`, parameters to `pc.mp.*` / `pc.fp.*`); `vertex_glsl` / `fragment_glsl` now do only the declarations, the maps and what Direct3D does after the pixel shader; `TestAllPrograms=1`: 246 descriptions, 0 failures. `vk_frame_draw.c`: the float of the bump stage (`kz`).
- `plat_pc.c`: `plat_ttf_atlas`, the font of the Ctrl+F counter made by GDI like the engine (Arial 12 bold, `CreateFontA(-MulDiv(points, 96, 72))`, picture of 256 × 64, measures then drawing character by character, `DrawTextA` with `DT_CALCRECT | DT_NOCLIP | DT_SINGLELINE`, spacing 2 × ceil(0.3 × height)); `gdi32` linked (`CMakeLists.txt`).
- D3DX's encoder (`d3dxdxt.c`, compiled with `-frounding-math`): on PC, the machine's rounding passes the check (`software copy 8a48862f (the PC's: 8a48862f), 0 differ`); Brianza 37 maps, 2.08 Mtexels, 160 to 172 ms.
- Checked: PC Debug, `walldrive` at Brianza: `vulkan: validation: 0 errors, 0 warnings`; the smoke (`runsmoke`, `walldrive simlog`, `--Headless --QuitAfter 20000`) is identical byte for byte to `log_ref_current.txt` (da678c8) up to the encoder (c9b8732) and no longer is with the remaining effects (order of the grid at step 60: the preparation of the effects' places reads the shared table and `rand()` like the game); the groups and the wipers change nothing in it.
- Test game folder outside the installation (`--root`, junctions to `<rFactor>` read only, `Brianza` and a RallyWorld Mini Cooper S copied then changed): `Group=` in the copy of `Brianza_JR.SCN` (current group, the linked `STORAGE` drawn in the cockpit, absent at the trackside), `WIPERLEFT` / `WIPERFIGHT` and `WiperRates` / `WiperAngles` on the Mini (the blades sweep). Useful test words: `--NoFocusPause 1` (the other test windows take the focus and paused the session), `--VSync 1` (`QuitAfter` in frames at the screen's refresh rate).

## 28. PC finishing touches: command line, trace, single instance, display, caps, force feedback (16 November 2026)

Work item 15 of the inventory. Spec: `docs/specs/spec_finitions_pc.md` (read in the exe, copy `p1_aero`). Common code: `docs/PORTING.md`, "PC finishing touches (work item 15)". What follows **replaces** what §6.7 said (keyboard never exclusive, helper window), §7.4 (FSAA 3 → 4 and 6 → 8, `VSync` applied in windowed mode), §7.5 (`NoFocusPause` through `plat_focus`, exclusive full screen without `VK_EXT_full_screen_exclusive`) and §14 (the same points, `Headless` without a limit, `SubViews=2`).

**What the PC does**:
- **Single instance** (`plat_pc.c`, like `OSMan::Enter`): the mutex `Global\rFactor_APP_MUTEX_` taken at start; already taken (the game or this program): the box "Error" / "Another instance of rFactor is already running." on the desktop and exit. Given back at exit. **Named difference**: not in a test (`autotest.txt`: several copies run at once); `TestSingleInstance=1` takes it all the same. Never with `+dedicated` (3 December 2026): `rFactor Dedicated.exe` takes no named lock (`spec_multijoueur` §7.3), so the game starts beside a dedicated server, and several run at once (§61.3). The screen saver, which the game turns off in the system's setting for its duration, is kept away by SDL while its video runs (same effect, no system setting touched).
- **The game's command line**: `plat_command_line` (plat.h) returns the line without the program's name; the game's words are looked for in it as `WinMain` looks for them, beside the port's `--Key value`. `+highprio`: high priority class. `+fullproc`: accepted, the PC always runs on all the processors (step E; without it the game pins itself to the first). `trace=N`, `+logtime`: the game's trace (common code, `trace.c`) in `run/UserData/Log/trace.txt` and `tracedyn.txt`.
- **`NoFocusPause`**: `plat_focus` returns the real focus; `plat_focus_pause` (new function of plat.h, 1 on the Vita) says whether its loss pauses the session. The option removes only the pause: `Inactive Sleep Time`, keys and mouse not read, Reset FFB when the focus comes back stay the game's. (The tests launched with `--NoFocusPause 1` therefore sleep 25 ms per frame without the focus, like the game.)
- **`VK_EXT_full_screen_exclusive`** (`vk_core.c`): with the exclusive full screen of the options (`ExclusiveFullscreen`, `UseConfigVideoMode` with `WindowedMode=0`), the extension (and `VK_KHR_get_surface_capabilities2`) is asked for; as long as the window is in full screen, the swap chain is in the mode controlled by the program on the window's screen, the exclusive mode taken with the focus, taken again after its loss (`VK_ERROR_FULL_SCREEN_EXCLUSIVE_MODE_LOST_EXT`: chain made again). Without the option, the driver decides as before.
- **Presentation like the game**: in a window, `VSync` is not read (MAILBOX, else IMMEDIATE: not capped, the compositor shows the whole picture); in full screen, `VSync=1` → FIFO, `VSync=0` → IMMEDIATE (tearing, like the game; else MAILBOX). `Tearing=1` sets IMMEDIATE in a window too. A switch window / full screen makes the chain again.
- **FSAA 3 and 6**: no anti-aliasing (Vulkan does not have these numbers of samples: the card "does not announce them", the game's rule); before: 4 and 8.
- **`Keyboard Flags`** like the game (`plat_pc_dinput.c`): exclusive with bit 2; foreground when bit 1 differs from `WindowedMode` (on PC: the window is not in full screen), background otherwise; Windows key blocked without bit 4; refused, the other side once. The exclusive mode no longer hinders anything: the text boxes read the game's key queue.
- **Cooperation window**: with a window, DirectInput is opened only at its creation, on it (the game opens its inputs after its video); the port's "message-only" helper window now serves only without a window (`Headless`) and for the arrival notices of the option `ControllerHotPlug`.
- **Pad of the menus**: the orange cross is replaced by **the game's cursor** (shapes 105 to 108 of its exe): as long as the pad points and the window has the focus, the system's pointer is taken to the menus' cursor (`plat_mouse_warp`, `SDL_WarpMouseInWindow`), and that move does not count as a gesture of the mouse; the port's cross stays only without the focus or under the simulated mouse of a test. Test word `raise` of `window.txt` (the window in front, with the focus if the system allows it).
- **`Headless`** without `QuitAfter`: the game stops cleanly when `log.txt` goes beyond `HeadlessLogLimit` MiB (512 by default, 0 no limit), checked every 1,024 frames.
- **`SubViews=2`**: closed; the common code draws the three views as a fan read in the exe (`spec_pc_video` §9.10), `~One View` 0 on PC.

**Checks** (Release, copy `runpcf` of `runsmoke`, `autotest.txt` at each run, sound at 2 %):
- build Release and Debug without warnings; VPK of `rfvita` without warnings;
- smoke `race drive log track=Brianza_JR walldrive simlog steps=1 nopad`, `--Headless --QuitAfter 20000`: identical to the byte to `log_ref_current.txt` after each step; `workers=0` and `workers=2` identical;
- the harness (`tools/simtest`): `0.186 m, 8 impacts, engine dead 0, final x -221.35 (wall -251.5)`, `refs.sh`: 32 outputs identical to `refs_base`;
- `trace=3 +logtime +highprio`: `trace.txt` ("TRACE LEVEL = 3", lines `44108.8s: main.c 4667: Entered main()`), `tracedyn.txt` (`abcdabcd…`), the high class in the journal;
- single instance: one copy with `TestSingleInstance=1` running, a second copy (without `autotest.txt`): the box "Error" opened, `Another instance of rFactor is already running.` in the journal, exit before the sound;
- window of 1,280 × 720: `present mode MAILBOX (VSync 1, a window: VSync not read, as the game)`; `keyboard: DirectInput, Keyboard Flags 1 (a window): foreground` (the background with `DISCL_NOWINKEY` refused, the other side taken, like the game); simulated pad that points, window in front (`raise`): `the gamepad points, the system's pointer (the game's cursor) taken to 981,120`;
- races in a window (Brianza_JR, cars, cockpit) with the GMT tables at the file's size: `collision check: complete` as before;
- `ffblog=LogitechG27`: worked examples `ok`.
**The port's own options of §7.5 (state on 16 November 2026, for the user's decision; none removed, no default changed)**:

| Option | What it does | Default | Compared with the game |
|---|---|---|---|
| `RenderInterpolation` | Planned: positions shown interpolated between two steps of 1/360 s. **Not done.** The game, for its part, already extrapolates the pose drawn from the last step up to the frame's clock (speed and angular speed, `spec_perf` §6), which the common code ports (`ai_pose_shown`, `player_shown`): the option would no longer have jerks to correct. | — (absent) | would change the picture (a pose different from the game's) |
| `ModernAA` | Planned: anti-aliasing beyond `FSAA` (FXAA, supersampling). **Not done**; any MSAA is obtained through `FSAA=` in `rfpc.ini` (the game's key read again on top of `Config.ini`). | — | would change the picture |
| `ReversedZ` | Planned: reversed float depth. **Not done.** The PC keeps the game's D24X8 (its bias `Overlay Z Bias`, its distant flickering). | — | would change the picture (less flickering, bias to be set again) |
| `SkyUpdateSeconds` | Planned: `Sky Update Frames` and `Shadow Updates` counted in time (as at 60 Hz) instead of frames. **Not done.** The PC counts in frames, like the game: at 165 Hz the sky is computed again 2.75 times more often than at 60 Hz. | — | would change the behaviour (fewer recomputations than the game at a high rate) |
| `VideoAspect` | Planned: proportions of the Bink videos kept instead of stretching them over the area. **Not done**; the videos exist since §18 (FFmpeg) and are stretched over the interface area, like the game. | — | would change the picture (black bands around the videos) |

## 29. Device lost: the frozen picture of Orchard Lake (18 November 2026)

**What happened.** The user's journal (Orchard_Lake_Oval, NSCRS, first free practice of a weekend, `Toggle AI Control` at 8.5 s, car stopped): the session went on until the window was closed (clock at ×1.00, the view's eye moves 300 to 400 m per 5 s block on the line the AI follows, the sound and the journal too), but the last three `prof vk:` blocks give `GPU 0.00 ms a frame (max 0.00)` and 3,900 frames per second instead of 1,300: no frame is rendered or waited for any more. Windows' system journal has, at 01:26:33, 93 `nvlddmkm` 153 events in the same second: the driver reset the card (TDR) and rfpc's Vulkan device was lost. The picture stayed the previous one: "the game froze".

**What the game does** (`sub_5FF150`, its presentation under Direct3D 9): at `D3DERR_DEVICELOST`, as long as `TestCooperativeLevel` answers `D3DERR_DEVICENOTRESET`, it lets go of its resources, calls `Reset`, restores them (its method +20) and draws again; a failure writes `Device lost ;o` or `Cannot reset device ;(` into its trace.

**In rfpc** (state on 18 November 2026 in the morning, **replaced by §30**: the device is now made again like the game's `Reset`). `vk_core_lost`: `VK_ERROR_DEVICE_LOST` from a submission, a fence, the acquisition or the presentation is written once in the journal (`vulkan: VK_ERROR_DEVICE_LOST at …, frame N`) and each `prof vk:` line recalls it (`the device is lost since frame N`). rfpc **does not make** its device **again**: that needs recreating each image, buffer, program and descriptor set from copies kept in memory (Direct3D 9's driver does it alone for the game's `MANAGED` textures), a work item of the Vulkan renderer in its own right; until then, after a TDR, the session goes on without a picture and the journal says why.

**What caused it** is not established: the same test (same profile, same free practice, same route, 285 s, window, Khronos validation layer with the synchronisation) gives no validation error, including in the 12 blocks where the list of the track's merged runs fills up (`run list … full`, the fallback by separate runs); this driver had already had isolated 153 events (21 October to 16 November, 1 to 4 each time) outside rfpc. The next journal will say whether the device is lost and at which frame.

## 30. Cadence in a window and device made again like the game's `Reset` (18 November 2026)

Continuation of §29. Spec: `docs/specs/spec_finitions_pc.md` §6 (read in the exe, copy `p1_aero`, queries `dl01` to `dl13`). Nothing changes in the common code (`rfvita` stays at f2b994e).

### 30.1 Cadence in a window: the game's rule, kept

**What the game does (H)**: `sub_5F0830` fills its presentation parameters. In a window, it writes **`D3DPRESENT_INTERVAL_IMMEDIATE`** whatever the value of `VSync` (neither `DEFAULT` nor `ONE`, which would, under Direct3D 9, have waited for the vertical retrace); in full screen, interval 1 (`ONE`) with `VSync=1` if the adapter announces it, else `IMMEDIATE` (tearing). No other write of the interval in the engine; the `Reset` takes the same parameters again. What bounds the cadence: `Max Framerate` (default 0) and the sleep `Active Sleep Time` of the message loop (`sub_466D30`, default −1: none). The game in a window **is therefore not set on the screen's refresh**: the card draws without stopping, like `rfpc`.

**In rfpc**: the rule of §28 is the game's and stays: in a window MAILBOX (else IMMEDIATE), in full screen FIFO with `VSync=1`, IMMEDIATE with `VSync=0`. The player bounds the cadence as in the game, through `Max Framerate` in his PLR (since 27 November 2026 the launcher's Display page sets it: §40.5, "The frame rate cap").

**Measures** (Release, window of 2,560 × 1,080, MSAA 8, Brianza_JR in a race, 60 s; `nvidia-smi` every 0.5 s; the desktop alone already gives 30 % and 50 W; copy of the profile with `Inactive Sleep Time=-1` and `--NoFocusPause 1`, for the cadence of a window in front without taking its focus):

| Program | Frames per second (blocks of 5 s) | GPU load | Power |
|---|---|---|---|
| before (2884f41), 2 tests | 680 to 1,170 | 54 % (45 to 59) | 182 W |
| after, 2 tests | 970 to 1,490 | 70 % (60 to 75), 95 % at the first | 210 to 234 W |
| after, `Max Framerate=120` (the game's key) | 118 to 123 | 38 % (the desktop included) | 42 W |

The loop goes faster after (+25 %: the blocks written by the CPU are now in its memory, cached, §30.2); the rule, for its part, has not changed. The first "before" test fell to 54 frames per second after 35 s (the desktop took over): it is not counted.

### 30.2 The lost device, made again

**What the game does (H)**: at each presentation as long as the device is lost, `TestCooperativeLevel`; still lost, nothing else (the loop, the simulation, the sound go on, the screen keeps its last picture); as soon as `Reset` is possible, it lets go of its video memory (`sub_602410`: back buffer, depth, surfaces of the target textures, buffers of the scenes), clears its state cache, `Reset` with the same parameters, puts the device's state back, then restores (`sub_602740`): target textures made again **and cleared**, buffers made again and filled from the engine's copies; Direct3D 9 alone gives back the "managed" textures from its copy in system memory. The game is never interrupted.

**In rfpc** (`vk_frame.c`, "the device lost, made again"; `vk_core.c`, `vk_mem.c`, `vk_tex.c`, `vk_prog.c`, `vk_hlsl.c`):
- **Detection**: `VK_ERROR_DEVICE_LOST` from a submission, a fence, the acquisition, the presentation or the swap chain (`vk_core_lost`, written once per loss: `vulkan: VK_ERROR_DEVICE_LOST at …, frame N (loss K)`). From then on nothing is recorded or submitted any more (`vk_live`); what the common code creates in the meantime (textures, buffers, targets, programs) is kept on the CPU side and made with the device.
- **At the end of that frame** (the moment the game presents): everything is let go of (`device_drop`: what was waiting for its frames, sets of the mods, pipelines and modules, the sun's cascades, the screen's two copies (its picture's and its depth's, §30.5), targets, buffers, textures, objects of the frames, memory pages, swap chain, device; the surface, the messenger and the instance stay since §30.7), then **made again** (`device_remake`): device, samples, swap chain (on the same instance, surface and GPU; those made again first only when that device is refused); objects of the frames, memory; the bindless table and its samplers (those with a bias included); **each texture from its copy**; the programs from their kept SPIR-V (the pipelines are made again when the draws ask for them, with the disk's pipeline cache); the screen and **each target made again and cleared** (black, depth 1, like the game's restoring; mirror, dials, shadows are drawn again when the common code draws them, the fixed shadows at the next signal of the sky as in the game); **each buffer from its copy**. The common code's handles (textures, buffers, targets, programs, blocks) stay valid: nothing changes for it.
- **Copies on the CPU side** (what Direct3D 9's "managed" pool does): each texture keeps its levels as uploaded (`VkTexCopy`); `gfx_tex_write_rect` (pictures of the videos) updates the copy; each buffer keeps its bytes. Cost: the size of the textures and buffers in the CPU's memory (136 MiB of textures in a race at Brianza_JR).
- **Blocks written by the CPU** (`gfx_block_new`: effects, lists of the track's runs, showroom): the common code keeps their address; they are therefore now in the program's memory (`VirtualAlloc`), **imported** into the device (`VK_EXT_external_memory_host`), which keeps addresses and contents across a loss (the memory is imported again). Without the extension, the old memory (BAR) is kept and the device is not made again (journal: `the device is not made again: the GPU has no VK_EXT_external_memory_host`), as before.
- **Failure** (driver still resetting): everything is released again, the session goes on without a picture, new try every second (**port choice**: the game asks at each presentation, which costs nothing under Direct3D; making a device costs one second here, §30.3).
- **Surface lost** (`VK_ERROR_SURFACE_LOST_KHR` at the acquisition, at the presentation, at the swap chain): surface and swap chain made again on the same device at the end of the frame (`vk_core_surface_remake`); if the queue cannot present on the new one, the whole device is made again.
- **What the driver says**: with `VK_EXT_device_fault` (present on the card), a real loss writes the driver's description, the faulting addresses (read, write, execution) and its codes (`vulkan: device fault: …`), for the next reset.
- **Guard**: an indexed draw that would read indices beyond its buffer (the GPU would read the rest of the page then vertices anywhere: a fault) is written in the journal and left aside (`vulkan: a draw reads indices …`, `prof vk: draws reading indices past their buffer`). Never seen.
- Journal: `vulkan: the lost device let go of in 27 ms`, `vulkan: the device made again (loss 1, 1 made again) in 1087 ms at frame 7375 (instance to swapchain 1047, textures 30, programs 1, targets and buffers 10): 473 textures (136 MiB) from their copies, 1592 buffers (0 failed), 11 render targets cleared, 35 programs; process memory 968 MiB, GPU memory used 417 MiB`; `prof vk: devices lost N, made again N`.
- **Test words** (`window.txt`, §7.6): `devicelost` (the next presentation answers `VK_ERROR_DEVICE_LOST`, the frame itself skipped: the whole path of a real loss follows, without a reset of the driver); `surfacelost` (the next acquisition answers `VK_ERROR_SURFACE_LOST_KHR`).
- `Validation=2`: the Khronos layer with its checks done on the GPU (reads of the bindless table, buffer addresses), to look for a fault.

### 30.3 Checks

- **Debug, validation layer with the synchronisation, simulated losses**: Brianza_JR in a race (cockpit, mirrors, dials): 5 losses of which two 5 frames apart, one surface lost; menus (monitor with the live view, video background): 3 losses and one surface lost; **Orchard_Lake_Oval, NSCRS06 (the user's case)**: 12 losses of which two 2 frames apart, one surface lost: **`vulkan: validation: 0 errors, 0 warnings`** each time (the layer reports at the device's destruction any forgotten object: none). The picture comes back whole at the next frame (screenshots before and after: textures, mirrors, dials, HUD displays), the session goes on (the car moves, the race starts).
- **Memory**: after each rebuild, private memory of the process 973 to 1,040 MiB without drift over 12 losses at Orchard (968 to 1,033 over 6 losses in Release at Brianza_JR), GPU memory used 417 MiB each time: no leak.
- **Time** (Release): letting go 25 to 35 ms; making again 1.05 to 1.2 s, of which **1.0 s for `vkCreateInstance`** (the loader and the implicit layers installed on the machine; the same time at start: `vulkan: made in … ms: instance …`), 30 to 90 ms for 136 MiB of textures, 1 ms for 35 programs.
- **Validation=2** (Debug, Orchard_Lake_Oval NSCRS06): a race (formation, 260 s) and a test day (`testday`, 265 s): **0 errors** (3 information warnings of the layer about its own settings); no draw outside its index buffer.
- Smoke `race drive log track=Brianza_JR walldrive simlog steps=1 nopad` (`--Headless --QuitAfter 20000`): identical to the byte to `log_ref_current.txt`; `workers=0` and `workers=2` identical; the harness (`tools/simtest`) unchanged (0.186 m, 8 impacts, -221.35 (wall -251.5), 32 outputs of `refs.sh` identical to `refs_base`).

### 30.4 The cause of the reset of 18 November

- **System journal**: at 01:26:33, 93 `nvlddmkm` 153 events ("Error occurred on GPUID: 100") in 0.6 s (01:26:33.225 to .812), all identical, **without** the `Display` 4101 event or the `LiveKernelEvent` 141 that Windows writes when its watchdog (2 s) resets the card. That pair exists on the machine (12 August, 10 September, 21 October, 3 November twice: a few 153 then 4101 and 141, outside rfpc). On 18 November, the card therefore did not exceed a timeout: it is the NVIDIA driver itself that reset rfpc's context, which points to a fault in rfpc's work (a memory access, a descriptor) rather than work that is too long.
- **Work per frame**: the user's journal gives 0.5 to 1.2 ms of GPU per frame (at most 10.4 ms): far from the 2 s timeout. **Free cadence**: it is the game's rule (§30.1); a high cadence alone does not make a fault.
- **Search in the port**: the validation with the synchronisation (§29, then here with the losses) and the checks on the GPU (`Validation=2`, two tests at the track and with the user's car) find **no error**; no draw outside its index buffer. No cause coming from the port is established. The 153 events from 21 October to 6 November come before rfpc (step B, 14 November): this driver already had them, with other programs; the one of 16 November at 22:48 (a single one) is not attributed.
- **What is done for the next one**: the session goes on and the picture comes back in one second (§30.2); `VK_EXT_device_fault` will write in the journal what the driver knows of the fault (address and nature), which will make it possible to link it to an object of the port.

### 30.5 The crashes of 25 November: the depth's copy and the cascades' view kept through a loss

- **What the user saw** (17:51 and 17:56, rF3 at Brianza_ItalianGP in the rain, Weather mode 6, 3,440 × 1,440, `FSAA=35`
  = 8 samples, RTX 4090; the same at 13:45 on `bedcdf5`): a first loss at a frame's fence (`nvlddmkm` 153 events, no
  `Display` 4101: not the watchdog) with an **invalid read** at an address no GPU address can be (`0x001813c700301100`,
  53 bits: a 64-bit value loaded from memory and used as an address), the device made again, a **second loss two frames
  later** with an **invalid write** at `0x36db2x000`, then the process ended in the driver (`nvoglv64.dll`, `0xc0000005`,
  Application event 1000). At 13:45 the first loss was made again without a second one, and the crash came at the exit.
- **The second loss and the crash: what a loss kept** (reproduced at will with `window.txt` `devicelost` during a race in
  the rain at the user's definition; with `Validation=1` the layer names each object):
  1. **The depth's copy** (`vk_depth_copy`, ~Wet Reflections, the splashes' veil, the beams in the air, §37, since 24 November):
     `device_drop` let the picture's copy go but not the depth's. Its image, its two views and its memory, the dead
     device's, stayed, and the next frame's copy used them on the new device (`vkCmdPipelineBarrier2`: invalid
     `VkImage`; `vkCmdBeginRendering`: invalid `resolveImageView`): the resolve wrote to the old device's address (the
     second loss's invalid write); at 13:45 the exit destroyed them with the new device (the crash). The layer also
     counted them at `vkDestroyDevice` (3 objects leaked).
  2. **The cascades' view in the table** (`vk_tex.c`): the cascades were let go of, but the table kept their view and
     wrote it, destroyed, into the new table's binding 3 as soon as it was made again (`vkUpdateDescriptorSets`: invalid
     `VkImageView`), before the cascades were made again: the driver read a freed object (the crash during the second
     remake).
- **Fix** (`vk_frame_copies.c`): `copies_drop` lets both copies go (images, views, memory, their places in the table) at a loss
  and at the end; `sun_images_free` makes the table forget the view (`vk_tex_sun_view(0)`). Found beside them: the skin's
  palette address (`GfxProg.bones_addr`) had no epoch, unlike every other block of the arena: it now has the arena's
  (`bones_epoch`), so an address of an arena reset since, or of a lost device's, is never pushed.
- **Checks**: race in the rain at Brianza_ItalianGP, rF3, 3,440 × 1,440, 8 samples, `devicelost` 2 or 3 times 20 to
  40 s apart. Before: the second remake ends the process (`0xC0000005`); with `Validation=1`: the leaked objects, the
  invalid view written into the table, the invalid image and resolve view, then the crash. After: 3 losses, the picture
  back each time, the session goes on and the program ends normally; with `Validation=1`: **0 errors, 0 warnings**.
- **What a loss cleared and nothing drew again** (the user's look at a test window): the targets are made again cleared,
  as the game's `Reset` clears its target textures, and the game draws its cockpit's faces every frame; the port draws a
  face only when its picture changes, so a readout whose value stayed (the rF3's LCD: its pages, the place, the laps)
  stayed black after a loss. `gfx_targets_epoch` (game/gfx.h; here the count of devices made again) now has every face
  the GPU draws drawn whole again, a still reflection mapper's faces at its timer's next turn, the fixed shadow maps and
  the studio's thumbnails again (PORTING, "Rendering interface (step A2 of the PC version, 14 November 2026)"). The rest
  was already made again each frame or from a copy (the rear view, the cascades, the clouds' map, the screen's copies;
  the water's and the puddles' maps, the team colours, the sky's noise, the videos: textures with their CPU copy,
  written through). Checked in pause on the rF3's cockpit at Brianza_ItalianGP in the rain (3,440 × 1,440, 8 samples): a
  capture before a forced loss and one after: before the fix 43,929 pixels of the LCD differ (black), after it **0
  pixels of the whole screen**.
- **The first loss**: not reproduced. The user's case driven by the AI (`race drive log nopad laps=8
  track=Brianza_ItalianGP rfm=OWChallenge06.rfm veh=rF321.veh opponents=9 weather=6 wseed=0xCBDFD150
  cmd=Toggle_AI_Control@2 fuelat=0.5,6.5`: the player's car under the AI asks for its stop at the end of its first
  racing lap, is served at the end of the second (tyres and fuel) and races on; `drive` without `race` for practice) at
  the user's definition and samples: no loss in a race of 16 minutes at 175 frames a second with three laps after the
  stop, one of 25 minutes at 35 frames a second (the screen locked) with five laps after it, nor in the other runs of
  the search. With `Checkpoints`, every draw's pushed addresses and the views' block its frame's block points to lay
  inside the frame's arena at the submission and still once the frame was done (548 million checks in the first race,
  none outside). The brief's hypothesis, a draw reading a pointer from a push slot it did not fill, does not hold here:
  each draw zeroes its whole push block (`VkPush`, 120 bytes) and pushes it before drawing, and every program's block
  has the layout the C writes (FrameP 176 bytes with `sh` at 160, MatP 80 or 288, ProjP 96 or 176, ShadowP 192, SkyP its
  rows, SunP 1,200, BasicP 160, BoneP 48 a joint). What the driver gives does not name the draw: the instruction
  pointers are the same at the first loss and at the second (whose cause is known), so they name the programs in flight,
  not the access. Its mechanism was found the same evening from the journal `Checkpoints=1` gave (§30.6): a texture
  read through a place outside the bindless table; no word can read outside it since.
- **The diagnostic option `Checkpoints`** (`rfpc.ini` or `--Checkpoints 1`, off by default; nothing of it is made
  without it): `VK_NV_device_diagnostic_checkpoints`; a checkpoint before each draw, copy of the screen and frame's end
  (`RC_CHECK`, in the passes' pieces too), the CPU keeping what the last 16,384 stand for: the session's clock
  (`gfx_mark_clock`), frame, pass, target, the object and its car the common code named (`gfx_mark`: a car part's
  instance and the player's, an AI's or the safety car, the track's scene or sky, the animated crew, the splashes, the
  veil, the effects, the beams in the air), the pipeline's program and its kind, the maps' files (`vk_tex_note`), the
  push block. At a loss (the test command `devicelost` too, to see the lines) the journal gets the checkpoints the GPU
  reached at the top and the bottom of its pipeline and the draws in flight between them (`vulkan: checkpoint …`; all of
  them since §30.6). Each draw's pushed addresses (its frame's block, its material's, its palette, and the views' block
  its frame's block points to) are also checked against the slot's arena at the frame's submission and again once its
  fence is waited, before the arena is reset (a block written over while the GPU could read it), and since §30.6 the
  maps' places; the counts at the end (`vulkan: checkpoints: … checked …, wrong …`). Cost: on the user's race start in
  the rain (5,000 frames, `steps=1`, about 175 frames a second, 2,500 to 3,100 draws a frame), the recording 2.0 ms a
  frame without the option and with this change as before it (1.96 / 2.01 ms), 2.1 ms with it; the GPU's time unchanged
  (5.5 ms).
- **`Validation=2` at the user's definition**: with the instrumented programs (the cascades' filter, the reflections'
  march, the lamps; even with the descriptor checks off and at 1,280 × 536) a frame takes seconds and Windows' watchdog
  resets the GPU (`Display` 4101): GPU-AV cannot run this scene; the address checks of `Checkpoints` stand in for it.

### 30.6 The first loss: a map's place outside the table (25 November, evening)

- **What the journal named** (`Checkpoints=1`, the user's practice at Brianza_ItalianGP in the rain, rF3 among the
  r_Trainers, the TV cockpit with its rear view, 3,440 × 1,440, 8 samples): at 700.21 s of the session (frame 208,399)
  an invalid read at `0x0018125500904000`, the GPU in the main view's pass (the screen), the track's scene in flight
  (its programs 5, 12, 26 and 10) up to the effects (the walls' skid marks, program 30), every address the draws pushed
  inside their frame's arena at the submission and still once the lost frame was waited. The four first losses seen read
  at the same kind of address, a 53-bit one: `0x00181298011016fe` (13:45), `0x001813c700301100` (17:51),
  `0x001813ff00301100` (17:56), `0x0018125500904000` (20:19).
- **What those programs read, and what can change during a session**: pointers: the push block's three (the frame's
  block, the material's, the palette) and the views' block the frame's block points to (`sh`), all in the frame's arena
  (checked). The bindless table (`vk_tex.c`): the push block's eight words (the material's maps, made with the track and
  the cars), the views' block's (the clouds' map; the last frame's two copies with ~Wet Reflections; the water's table
  and atlas with ~Puddles or ~Rain Shelter), binding 3 (the cascades) and 4 (their comparing sampler); the samplers
  (binding 2: the 16 base ones, then one per level bias met, each in a place of its own). A place's descriptor is
  written when a texture or a target is made in it (a new place, or one given back: `vk_tex_free` gives its place back
  two frames later, `vk_later_slot`, once that frame's fence is waited, and its view is destroyed then too), when a
  target's view is made again (a remake), binding 3 when the cascades change size (after `vkDeviceWaitIdle`); the copies
  and the atlas are written in place by copies, their places unchanged. So the free and the reuse wait for the frames in
  flight. In the user's session: 545 textures from the fourth minute on, 20 render targets made and none let go of: no
  place was written in the eight minutes before the loss.
- **The mechanism, made again at will** (test builds, not kept: faults made on purpose during the race in the rain,
  their reports compared with the user's): a material block's address set to a 53-bit value like the user's, on 300
  draws of the track's lit programs: no loss (the programs' loads at such an address do not fault); the depth's resolve
  into freed memory: an invalid write at the image's address, without instruction pointers; **a base map's word naming a
  place outside the table** (place 262,144 or 1,048,575, on 300 draws): a loss at once, an **invalid read at
  `0x001813e000801f00`**, then `0x001812e800702900`, with the instruction pointers `0x2000401a0`, `0x200000a10`,
  `0x200000a00`, `0x200000a70`: the user's kind of address, and the very instruction pointers of the losses of 17:51 and
  17:56 (`0x2000401a0` and the `0x200000aXX` group; the second loss of those sessions repeated the first's list, the
  driver's list is not that loss's own). A place just past the 2D maps (32,768 + 256, inside the cube maps' binding) and
  an unmade sampler place gave no loss. The driver reads a texture's handle from the table at the place the word names;
  outside the table it reads memory that holds none, takes it for one, and the GPU reads the texels at an address no
  memory has. The user's losses are such a read (at 17:51 and 17:56 the base map's read of a track program); which word
  went wrong is not known: every word the C side writes comes from `tex_word` (a place holding a texture of its kind,
  else the default) and the checks below found none wrong in the runs here.
- **Fix** (`vk_prog.c`, `vk_hlsl.c`, `vk_tex.c`): no read of the table can leave it, and no place of it holds anything
  but a live view. The programs take a word's place as `min(place, 32767)` and its sampler as `min(sampler, 511)`
  (`K_TABLE_INDEX`: `TIX`, `SIX`; the mods' wrapper bounds the clouds' map's the same way). The table is filled when it
  is made and made again (`table_fill`): each place's 2D and cube descriptors hold its own view where it holds a texture
  of that kind, else the white map and the black cube, and the sampler places past those made hold the first base
  sampler; a place given back gets the defaults again instead of keeping the destroyed view. A word gone wrong now reads
  a default map for its draw. The same faults on purpose with the fix (both places outside the table, the place in the
  cube maps' binding, a sampler place of 4,095): no loss, the race goes on.
- **Checks added to `Checkpoints`**: each draw's maps (its push block's words the program reads: a program's eight, a
  mod's set's eight, the basic program's and a 2D draw's first, a cascade's first when tested; the views' block's, taken
  at the draw from what the CPU wrote there) are checked at the draw (a place holding a texture of its kind, a sampler
  made: `… a map's place without its texture or a sampler not made, at the draw`), and their places' writes
  (`vk_tex_gen`: a count per place, raised when its descriptor is written or the place given back) compared at the
  submission and once the frame is done (`… a map's place written again while the frame could read it`); at a loss, both
  slots' last frames are checked again as their arenas hold them (`at the loss`). The journal at a loss now lists every
  draw in flight (from the mark passed at the bottom to the one reached at the top, 2,048 at most, with their count),
  says which stage each of the two marks names (at the top its draw begun, at the bottom the work before it done) and
  the maps the views' block named. A mod's draw gets its set, its registers' places and its maps' places. Soaks (the
  user's race in the rain, the TV cockpit, 3,440 × 1,440, 8 samples), two at once for an hour on the build before the
  fix with these checks: 340,000 frames with the passes' usual pieces (64 draws) and 290,000 with `RecordChunk=8` (about
  22,000 secondary command buffers in a 5-second block instead of about 330): no loss and no line from the checks. The
  rear view drew nothing in them (`mirror 0 draws`), where the user's drew 194 to 289 draws a frame.
- **Cost** (the user's race start in the rain, 5,000 frames, `steps=1`, 2,200 to 3,150 draws a frame): without
  `Checkpoints` the recording 1.8 to 2.1 ms a frame and the GPU 5.0 to 5.4 ms, the same before and after the fix (the
  bounds cost nothing measurable; a run's first block with the new programs compiles them once into the SPIR-V cache);
  with it 2.1 to 2.4 ms, 178 to 188 frames a second, 25.8 million checks and none wrong. A first version that read the
  views' block's words back from the arena (the GPU's memory, slow for the CPU to read) cost 6 to 8 ms a frame: they are
  taken at the draw now.
- **Checks**: with the fix, a race in the rain with `Validation=1` and a forced loss (`devicelost`, the table made and
  filled again): 0 errors, 0 warnings; the bench 32/32 identical in float and in double (the walls −222.82 / −222.40);
  the smoke with 0 and 2 workers identical to each other and to `log_ref_current.txt`; `check_build` 93/0; `doc_refs` 0
  broken; the PC and VPK builds without warnings. The picture: a paused race is the same picture from one capture to the
  next, but not from one run to the next (the race is elsewhere), so the fix's sameness rests on what it changes: a word
  naming a place of the table reads the same place (`min` changes nothing below the bound) and that place's descriptor
  is the one written before; only places no word of the C side names hold the defaults.

### 30.7 The losses of 25 November in the evening, and the crash at the next load

- **What the journal showed** (`Checkpoints=1` on `cce541e`, practice at Brianza_ItalianGP in the rain, rF3, 3,440 ×
  1,440, 8 samples): a loss at 280.18 s (frame 77,602) with an **invalid read at `0x0018134800801f00`** (the family of
  §30.6), the track's scene and the player's car in flight up to the effects (sparks, program 31); a loss at 587.53 s
  with an **invalid read at `0x0000000004bcc000`** and the instruction that faulted named (`0x200043bc0`, "fault"),
  the track's sky and the player's car up to the effects (program 30); both made again in 1.15 s and the session went
  on; every check of `Checkpoints` passed (0 wrong in 130 and 247 million). Then, back at the menus, the F1 2000
  series loaded at Brianza_ItalianGP: the process ended in the driver (`nvoglv64.dll` 32.0.16.1088, `0xc0000005` at
  `0xe48c29`).
- **The crash: made again at will, without any loss**: the series' change in one run (test word
  `seq=rF321.veh,series=F1_2000_RVR.rfm,Jaguar_07.veh`): the F1 2000 load ends the process at the same offset, at the
  same place of the journal (after the crews' team colours, `body 8`). A test build (not kept) wrote the faulting
  stack through `dbghelp`: `vkCmdBindVertexBuffers2` ← `bind_vertices` ← `draw_prepare` ← an AI car's part drawn into
  the sun's cascades (`track_sun_shadows`, `sun_cars_exec`, `spin_draw_car`); `Validation=1`: `vkEndCommandBuffer`
  inside an active rendering, then the layer itself faulted on the next bind. **Cause**: the F1 2000 field's last body
  is loaded at its first draw, which is its car's draw into a cascade; its textures went through the staging past its
  bound of 256 MiB, and the staging's flush (`flush_now`, `submit(0)`) ended the frame's command buffer inside the
  cascade's pass (begun on the command buffer itself by `vkg_sun_cascade_begin`, unlike the passes of
  `rendering_begin`, which a flush ends cleanly); the pass's next draw recorded into no command buffer. The losses
  before it had nothing to do with it. **Fix** (`vk_frame.c`): no flush inside a cascade's pass; the staging grows
  until the pass ends, the next staging after it flushes. Checked: the same run goes through, F1 2000 driven and left,
  `Validation=1` 0 errors; two forced losses with the series changed between them and back (rF3, F1 2000, rF3): no
  crash, 0 errors.
- **The device made again on the same instance**: a loss let go of everything down to the instance and made it again
  (1,045 ms of 1,155, the driver loaded again each time), for nothing a lost device asks (the game's `Reset` keeps its
  Direct3D 9 object). `vk_core_drop` now lets go of the swapchain and the device only; `vk_core_remake` makes the
  device and its swapchain again on the same instance, surface and GPU, and makes everything from the instance on only
  when that device is refused (a GPU gone, a driver changed). A loss now costs 160 to 240 ms instead of 1.15 s.
  Checked with `Validation=1`: two losses in a race in the rain, 0 errors, 0 warnings, the program ended normally (no
  object left at the end).
- **The losses themselves: open.** What is established:
  - the first family is a texture read through something that is not a handle (§30.6 made it again by reading outside
    the table); since `cce541e` no word reads outside the table and every place holds a live view, yet it came back:
    the handle the GPU used came from elsewhere (the cascades' binding 3, read without a word, is one candidate; a
    descriptor the driver lost another) — not proven;
  - the second family's address is low: a texel read through a header whose address is 0 would read there (the
    cascades' array is 320 MiB, its second layer from 64 MiB) — a hypothesis, not proven;
  - the window of 129 draws in flight both times is not the driver's granularity: the faults made on purpose gave 152
    and 307; the effects at the top is the end of the 3D pass the window reached;
  - ruled out here: the staging's flush (the user's flushes come only after each remake, when the textures are sent
    again); a race in the rain with the player's car into a wall (sparks, skid marks) with `Validation=1`: 0 errors;
    GPU-AV (`Validation=2`) cannot run (the layer's internal error, "Failed to wait for fence", already in the menus
    at 1,280 × 536).
- **The diagnostic option `Robustness`** (`rfpc.ini` or `--Robustness N`, 0 by default; the game's Direct3D 9 never
  bounded its accesses): a mask: 1 the buffers' bounds (`robustBufferAccess`, with `robustBufferAccess2` of
  `VK_EXT_robustness2`: vertices, indices), 2 the images' (`robustImageAccess`, `robustImageAccess2`: a texel outside
  its image reads zero), 4 null descriptors (`nullDescriptor`); 7 all. The device's line says what it got (`vulkan:
  diagnostic option Robustness 7: buffers bounded (robustBufferAccess2), images bounded (robustImageAccess2), null
  descriptors allowed (nullDescriptor)`). The programs' buffer addresses (the arena's blocks) are not covered. If the
  losses stop with 7, they come from an access out of bounds, and 1, 2 and 4 alone tell which kind. Cost on the user's
  race start (5,000 frames, `steps=1`): none measurable (178 to 188 frames a second, the recording 1.9 to 2.2 ms, the
  GPU 5.1 to 5.6 ms, with or without).
- **Checks**: the bench 32/32 identical in float and in double (the walls −222.82 / −222.40); the smoke with 0 and 2
  workers identical to each other and to `log_ref_current.txt`; `check_build` 93/0; `doc_refs` 0 broken; the PC and
  VPK builds without warnings; the `prof` lines without the options as before (the recording 1.9 to 2.1 ms, the GPU
  5.1 to 5.9 ms on `main` and on the branch).

### 30.8 The low address of the losses: what held it

- **What the user's sessions showed with `Robustness=7`** (`Checkpoints=1`, `e50d62a`, rF3 at Brianza_ItalianGP,
  3,440 × 1,440, 8 samples): two long sessions without a loss (one dry, one in the rain up to a wetness of 0.27), then a
  practice in the rain with two: at 101.29 s (frame 75,061) an **invalid write at `0x0000000004bce000`**, no
  instruction named, the GPU at the effects (sparks, program 31) both at the top and the bottom; at 715.07 s an
  **invalid read at the same address**, the faulting instruction named, 310 draws in flight from the track's scene
  (program 5) to an AI car's part (program 3). The evening before, without the option: `0x4bcc000`, 8 KiB away. Every
  check of `Checkpoints` passed (0 wrong in 466 million) and no loss of the `0x0018…` family (§30.6) came back in the
  three sessions. The draws at both losses read the views' block that names the render target, the screen's copy and
  the depth's copy (the wet track's reflections, the soft effects). The same address before and after a device made
  again (another order of making), a write then a read: an access the bounds of `Robustness` do not cover, at an
  address that does not follow the order things are made in.
- **What the driver maps, on this machine** (the user's: RTX 4090, the same driver), seen with the journal below in a
  race in the rain like the user's (rF3, Brianza_ItalianGP, 9 AI, the player's car driven by the AI, 3,440 × 1,440,
  8 samples): the swapchain's three pictures at `0x9000000`, `0xa600000` and `0xbc00000` (20 MiB each); the first page
  of images from `0xd400000`, the CPU-written blocks from `0x1d600000`; every other page and chunk from `0x300200000`
  up. The images in a page report the page's whole range, except the depth images: the driver maps each in a range of
  its own, apart from its memory: the small targets' depths just below the swapchain (`0x77c8c00` to `0x8ee8c00`), the
  screen's depth at `0x310400000` (158 MiB), the cascades at `0x355e00000` (320 MiB), the depth's copy at
  `0x369e13c00` (20 MiB). **After the load nothing more is bound or let go of**: 746 reports at frame 16,167 and the
  same 746 at frame 93,383, six minutes of race later; in that session no GPU allocation is released while a frame may
  use it, and nothing was ever bound at `0x4bce000` or `0x4bcc000` (the nearest range, target 5's depth, starts 44 MiB
  above). Two readings remain: an object the user's session maps there and lets go of while a frame uses it (their
  sessions go through the showroom and several restarts of the session: 1,088 MiB of image pages against 512 here), or
  an address worked out from a base of 0, a view or an attachment without its address: 79 MiB in is 49 % into the
  screen's multisampled depth or colour (158 MiB each, the middle of the screen; a write by the effects there has no
  instruction), or 24 % into the cascades (their second layer, written by their passes, read by the track's program).
  Neither is proven.
- **The journal of the driver's addresses** (diagnostic option `Checkpoints=1`; nothing of it is made without it):
  `VK_EXT_device_address_binding_report` (its feature `reportAddressBinding`) and the messenger of `VK_EXT_debug_utils`
  (enabled for it when `Validation` is off): the driver reports each range of GPU addresses it binds or lets go of for
  an object. The last 65,536 reports are kept (`vk_core.c`: the range, bound or let go of, the object's type, handle
  and name, the frame). The port names its objects (`vkSetDebugUtilsObjectNameEXT`): each image before its memory is
  bound (the screen's colour, depth and resolved picture, each target's colour and depth by number, the screen's and
  the depth's copies, the cascades, each texture by its number and file), the swapchain's pictures, the memories (the
  pages by kind and size, the arena's and the staging's chunks by slot, the read-back's buffer). At a loss, each
  invalid read, write or execution address of `VK_EXT_device_fault` is looked up over its precision (a page)
  (`vk_core_addr_report`): the memory whose range holds it and, while it is bound, what of the port is at that offset
  (`vk_frame_addr_owner`, `vk_mem_addr_owner`: the page, its range free or taken or waiting to be given back, a
  texture, a target's image, a copy, the cascades, a buffer, a CPU-written block, an arena's or the staging's chunk and
  whether this round used it); the objects of their own range that held it, bound or let go of and at which frame (6
  at most, newest first); the nearest ranges bound now below and above it (an access past the end of one); held by
  nothing bound, the images of their own range at least that large and how far into each the address falls from a
  base of 0 (the screen's colour lives in a page, 158 MiB like its depth). The test command `gpuaddr A`
  (`window.txt`) prints the same for any address, `gpuaddr 0` every range bound now, lowest first. Checked with
  `gpuaddr` on this machine: a target's depth, the swapchain's picture, the screen's colour in its page, an arena's
  chunk, the depth's copy and `0x4bce000` (`vulkan: address 0x4bce000: no range of the driver's reports held it`, then
  49.0 % into the screen's depth, 23.7 % into the cascades).
- **What the user's next loss tells**: a named object whose range held the address and was let go of a few frames
  before (a use after its release: its path is then known), a named object still bound (an access the driver refused
  inside it), or nothing ever bound there (an address worked out from a base of 0, and the objects that large).
- **Cost** (the user's race start in the rain, 5,000 frames, `steps=1`): without the option the same as `main`
  (187 to 200 frames a second on both, the recording 1.82 to 3.69 ms a frame on `main` and 1.85 to 3.71 on the
  branch, the GPU 4.84 to 5.29 and 4.86 to 5.28 ms); with `Checkpoints=1` the journal is within the noise (179.6 to
  189.7 frames a second without it, 179.1 to 189.2 with it; the recording 2.10 to 4.06 and 2.14 to 4.14 ms, the GPU
  5.06 to 5.50 and 5.09 to 5.52 ms). The ring takes 5.5 MiB, made with the option only.
- **Checks**: `Validation=1` with `Checkpoints=1`, a loss forced (`devicelost`) and `gpuaddr` after the device made
  again, at 1,720 × 720: 0 errors, 0 warnings (the reports' type on the messenger of the instance's making was refused
  by the layer: they have a messenger of their own, made after the layer's); the bench 32/32 identical in float and in
  double (the walls −222.82 / −222.40); the smoke with 0 and 2 workers identical to each other and to
  `log_ref_current.txt`; `check_build` 93/0; `doc_refs` 0 broken; the PC and VPK builds without warnings.

## 31. Dynamic reflections (`ReflectionMapper=`), wheels, instruments per car, sound of the cameras (16 November 2026, evening)

The common code is described in `docs/PORTING.md` ("Dynamic reflections, wheels and suspensions, animations and instruments per car, sound of the cameras, what remains of the HUD") and in `spec_scene_reflets.md` §14, `spec_circuits.md` §13, `spec_son.md` §15, `spec_hud.md` §15, `spec_lcd_tableau.md` §12. PC side:
- `vulkan/vk_frame.c`: `vkg_cube_from_targets`, the `CUBIC` map of a mapper made from its six views: the rendering in progress is closed, each target becomes a copy source, its pixels are copied (`vkCmdCopyImage`) into the layer of the same rank of the cube (faces +x, −x, +y, −y, +z, −z of Direct3D), then cube and targets go back to being read by the shaders. The 2D targets now also have the usage "copy source".
- Device lost (§30): the faces are targets like the others (made again and cleared); the cube comes from `tex_make` with its copy at zero, made again empty; no copy is made as long as the device is not made again; the map comes back at the mapper's next drawing according to its rule.
- `vulkan/vk_tex.c`: `vk_tex_cube_blank`, an empty R8G8B8A8 cube of one level (six layers at 0) created on demand; `vk_int.h`: its declaration and `vkCmdCopyImage` in the loader's list.
- `gfx/gfx_pc.c` / `.h`, `gfx/gfx_null.c`: the entry `gfx_cube_from_targets` of the engines' table (the null engine returns a texture name without drawing anything).
- The PC's choice (PC column of `port.h`): `~Shared Opponent Cockpits` = 0: each cockpit model loaded has its set of instruments, like the game.
- Checked: see the section of `PORTING.md` (Release and Debug, `vulkan: validation: 0 errors, 0 warnings`, smoke identical to `log_ref_current.txt` with `workers=0` and `workers=2`, words `rmaptest rmapshow` on Brianza_JR and a test scene outside the installation).

## 32. Several threads in the rendering: passes in secondary buffers, pipelines ahead, texture encoder (18 November 2026)

End of work item 15 (PC finishing touches). Common code: `docs/PORTING.md`, "PC finishing touches, end (work item 15)". What follows replaces "today only the main thread records" (§8.2) and step E of §14 ("recording of the commands on several threads, loading and compiling the programs in the background").

**Passes recorded by threads** (`vk_frame_record.c`):
- A pass whose same pass of the previous frame (its rank in the frame) drew at least two chunks is kept as a list on the main thread: each command it would have recorded (pipeline, descriptor set, dynamic states, vertices, indices, push constants, draw, clear), already resolved (pipelines made, parameter blocks written in the frame's arena, sets of the mods made); every `RecordChunk` draws (64), the chunk goes to a worker thread (`jobs.h`), which records it into a secondary buffer of its own pool (one per thread and per frame slot, `VkCommandBufferInheritanceRenderingInfo`), first setting back the state the pass had at its start; the last chunk is recorded by the main thread. At the end of the pass, the primary buffer begins the pass for secondaries (`VK_RENDERING_CONTENTS_SECONDARY_COMMAND_BUFFERS_BIT`) and executes them in their order; afterwards the primary's state is forgotten (the next commands set everything again). Each draw receives the same state, the same pipeline, the same buffers and parameters, in the same order: the same picture. A small pass (interface, dials) stays recorded directly.
- Options: `RecordThreads` (−1 by default: one worker thread, the useful count measured; 0: everything directly, as before; N), `RecordChunk` (64). Test word `recthreads N` of `window.txt` (the threads used from the next frame, and in the journal the recording time of the period just past).
- Measures (Release, RTX 4090, 1,280 × 720, scene frozen by `cmd=Pause`, the same frame measured with 0 then N threads in the same race, 3,000 frames per measure):

| Scene | Draws / frame | 0 threads | 1 thread | 2 threads | 3 threads |
|---|---|---|---|---|---|
| RallyWorld 4.0, Barcelona_GP, 12 AIs, the mods' shaders | ≈ 700 | 0.345 / 0.347 ms | 0.349 ms | 0.351 / 0.343 ms | 0.351 ms |
| NSCRS06, Brianza_JR, 63 opponents | ≈ 2,000 | 0.947 / 0.950 ms | 0.822 ms | 0.819 / 0.832 ms | 0.824 ms |

  Time of the main thread from the frame's first command to its submission. Gain of 13 % (0.12 ms) on the full grid, nothing lost on the light scene (± 1 %); before the choice of the passes by their size, the light scene lost 0.03 ms (small passes dearer as a list). Vulkan's commands are only a small part of the frame: the bulk stays the game's drawing (choice, sorting, parameters), on the main thread.
- **Picture identical to the pixel**: the same frozen race, screenshots with 3 threads, 0 threads, then 3 threads again: **0 pixels different** (Brianza_JR NSCRS06 and RallyWorld Barcelona_GP with the mods' shaders, 1,280 × 720).

**Pipelines made ahead** (`vk_prog.c`, option `PipelinesAhead`, 1 by default): the keys that the draws ask for are kept in `run/cache/pipekeys.bin`, with, in place of the program's number (which depends on the order of creation), the signature of its SPIR-V; when a program is created (loading of the track, of the cars, of a mod shader, base program at start), the keys known for its signature are given to a thread that makes their pipelines while the loading goes on (the same creation as at the first draw; Vulkan's pipeline cache protects itself). A draw that asks for a key still queued takes it back and makes it itself, or waits for the one in progress. Line `prof vk: pipelines: …`. Measures (RallyWorld Barcelona_GP, one race): with the pipeline cache warm, 51 to 61 pipelines made by the draws, **2.6 ms** of the main thread → **0**; without `pipelines.bin` (the port's cold cache, the driver's remaining), **15.8 ms** → **1.3 ms** (10 new keys of this race). No waiting measured.

**Texture encoder** (common code, `~Texture Encode Workers`): D3DX's DXT encoding (`Compressed Textures`, the largest part of the textures of a loading) cut into chunks given to threads, identical bytes. RallyWorld Barcelona_GP: 54 maps encoded in **575.8 ms → 101.8 ms**; 57 `updig` hashes identical to the code before.

**Device lost** (§30): the recording threads are waited for before the device is let go of (`rc_abandon` at the end of the frame, at the lost submission, at the release of the pools); the pipelines' thread empties its queue and finishes the one in progress before `vk_prog_drop`, then, the device made again, makes ahead again the pipelines known for each program. Debug with validation, RallyWorld Barcelona_GP under `RecordThreads 3`, `recthreads 3 / 0 / 1 / 3` and `devicelost`: **0 errors, 0 warnings**; a first test showed 16 errors ("state … invalidated"): after secondaries, a small pass recorded directly still believed the primary's state; fixed (state forgotten after `vkCmdExecuteCommands`). After `devicelost` in pause, the picture differs by 1 % (the targets made again cleared, the dials not yet drawn again), exactly as with `RecordThreads 0 PipelinesAhead 0` (the same number of pixels): it is the `Reset` of §30.

**Test words** of `window.txt`: `recthreads N`, `quit` (the program stops as when its window is closed: caches written).

**Checks**: Release and Debug without warnings; smoke `race drive log track=Brianza_JR walldrive simlog steps=1 nopad` identical to the byte to `log_ref_current.txt`, `workers=0` and `workers=2`; validation Debug 0 / 0 with `devicelost`; pixel screenshots above.

**What the player sees or feels**: no picture changed (to the pixel); shorter loadings when the game encodes textures (RallyWorld: nearly half a second per race); more pipelines made at the first frame of a race (fewer jerks at the start); on a full grid, a few more frames per second.

## 33. A separate shifter and the force feedback of a Cammus wheel (21 November 2026)

The user's machine (Windows 11): a Cammus DDWB direct-drive wheel base, Cammus LC100 pedals, an Oddor handbrake and a Fanatec ClubSport shifter (H pattern and sequential), each on its own USB port. Two reports: the shifter is never recognised in the controls page (the real game misses it too), and the wheel has no force feedback at all (the real game's works on it). Common part: `PORTING.md`, "Commands: a fourth controller (a separate shifter), the wheel's actuators and the force feedback that was never read"; spec `spec_pc_entrees.md` §17.

**33.1 The devices, as DirectInput lists them** (a local diagnostic outside the repository: `EnumDevices`, `EnumObjects` before and after the joystick format, `GetObjectInfo` by the format's offsets, `EnumEffects`, effects created on the device not acquired, none started):

| Rank | Device | Type / subtype | Axes of the format | Buttons, hats | Force feedback |
|---|---|---|---|---|---|
| 1 | CAMMUS LC100 Pedals, 3416:1019 | supplemental (0x1C) / 2 | Y, Z, RX (listed at the device's 0x08, 0x04, 0x00) | 0, 0 | none |
| 2 | ODDOR-HANDBRAKE, 1021:8888 | supplemental / 2 | S0 | 1, 0 | none |
| 3 | CAMMUS DDWB Wheel Base, 3416:1001 (interface `mi_02`) | driving (0x16) / 3 | X, Y, RX, RY, RZ, S0, S1; its steering axis X listed at the device's **0x1C** (slider 1's offset in the format) | 96, 0 | constant, ramp, square, sine, triangle, sawtooth up and down, spring, damper, inertia, friction, custom; one actuator, X; gain 10,000, centring on |
| 4 | FANATEC ClubSport USB Adapter (shifter mode), 0EB7:1A92 | supplemental / 2 | none | 10, 0 | none |

**33.2 The shifter.** It is the fourth game controller: the game, and the port that copied its rule, take three. The port choice `~All Game Controllers` (rfvita `port.h`, PC 1, Vita 0) fills JOY4 to JOY16 with the next ones, in DirectInput's order (`g_slots_max`; the hot plug of `ControllerHotPlug` fills them too); their pairs are the port's type 2, which the game reads as unbound (common part). Journal: `rfpc: ~All Game Controllers 1: every game controller takes a slot, those after the first three as JOY4.. (the game ignores them)`, then `rfpc: JOY4 "FANATEC ClubSport USB Adapter (shifter mode)" (DirectInput, vendor 0eb7 product 1a92): axes none, 10 buttons, 0 hats, force feedback none`; with the choice at 0 (`~All Game Controllers="0"` in a profile's `rfvita_options.ini`): `rfpc: 1 more game controller ignored, the first "FANATEC …" …: the game reads the first three`. The XInput slots (`plat_pc_xinput.c`) follow the same 16 slots.

**33.3 The force feedback.** What the user's log showed (`run/log.txt`): `force feedback on S1` for the wheel base, `prof ffb: … 0 effects, 0 sent, level 0` at every start, and after the options were touched in a session `device gain 0, the driver's centring spring off` then `effect of type 4 not made (0x80070057)` and still 0 effects. Three findings:
- **Level 0 at each start**: the profile's controller file comes from a preset of the game's first series (12 zero bytes in its first line); the common settings stopped reading it there, so `FFB Effects Level` and every other key of the file were their defaults (common part; fixed in `settings.c`).
- **The actuator**: `actuator_cb` compared the enumerated `dwOfs` (the device's own offset) with the format's offsets; for this wheel base X is listed at 0x1C = `DIJOFS_SLIDER(1)`, so its actuator became S1, the steering axis X had none (no steering, friction, damper, kerb, jolt, vibrations: spec §5.2) and the spring went to S1, refused (`E_INVALIDARG`). Now: each format axis's object is read (`GetObjectInfo` by offset: `axis_id`), each enumerated actuator is kept by its object (`act_id`) and put on the format's axis that has that object; springs are made with `DIEFF_OBJECTIDS` on those objects (the game's `sub_4A5580`), the other effects on the format's offsets as before. Journal: `force feedback on X`.
- **`device gain 0`**: the line printed the property's field after it had been reused for the centring; the gain sent was right. Now `device gain N (FFB Gain x 10000)` and, for each effect, `rfpc: JOYn force feedback: <type> effect on <axes and directions> made (downloaded)` or `not made (0x…)`.
- Not the cause (checked): the device's selection (the slot of Steer Left), the cooperation (exclusive, background, the game's window), the effect types (the wheel supports all of the game's), the gain property, the centring.

**33.4 Checks** (Release, `F:` test folders outside the repository, `autotest.txt` at each run, sound at 2 %): build without warnings; smoke with 0 and 2 workers identical to the byte to each other and to `log_ref_current.txt` (3,320 lines; `commands read in` 2.5 against 2.2 us/frame: 16 slots walked); `padcodes`, `capturetest`: ok (0 failed), the real shifter in JOY4; a copy of the user's profile with `nopad` (the force feedback muted: nothing sent to the wheel): `prof ffb: … 8 effects, … level 4`, against `0 effects … level 0` with the build of `main`; on the wheel base, not acquired, DirectInput accepts the game's periodic, constant force with its envelope, friction and damper on X by offset and the spring on X's object, and refuses the spring on S1's offset (the old one). **Not checked here**: the forces felt (nobody at the wheel) and the shifter pressed (the user's test).

## 34. Animated pit crew: `PitCrewDir` and skin programs (19 November 2026)

**This is not a feature of the game.** It is the port's feature described in `docs/PORTING.md`, "Animated pit crew (a port feature)": in place of the still instance `STARTBOX.GMT` of the player's car, an animated crew taken from a crew set installed by the player, outside the game and outside the repositories. The PC adds only three things.

- **`PitCrewDir`** (`rfpc.ini`, or `--PitCrewDir`): the folder of the crew sets, absolute or relative to `rfpc.exe` (`plat_pit_crew_dir`, `plat_pc.c`). Each set is a subfolder, with `crew.ini` and its binary glTF models. Without the key (since 23 November 2026), `pitcrew` beside `rfpc.exe`: the pack of `packs/pitcrew` (its licences in `packs/pitcrew/LICENSE.md`), which the build copies there; the key given empty (`PitCrewDir=`): no animated crew, the game's crew. `platforms/pc/build_pc.ps1` names it, commented, in the `rfpc.ini` it writes. The `~Pit Crew Folder` of a profile's `rfvita_options.ini` comes before it. The PC's `port.h` lines: `~Animated Pit Crew` 2, `~Pit Crew Low Model` 0 (the full model), `~Pit Crew CPU Skinning` 0, `~AI Pit Crews` 1, `~Pit Crew Sets The Minimum Stop` 1, `~Pit Crew Open-Wheel Pace` 1.5 (22 November 2026: the AI cars' own crews and the stop never shorter than the crew's gestures, `PORTING.md` "The stop never shorter than the crew, and the AI cars' own crews"), `~Pit Crew Closed-Wheel Pace` 2, `~Pit Crew Stock Cars` 1 and `~Pit Crew Stock-Car Pace` 1.65 (22 November 2026: the stock-car set for the cars whose HDV applies the game's stock car rules, `PORTING.md` "The stock-car set and the stock cars"), `~Pit Crew Team Colours` 1024 (23 November 2026: each car's crew in its livery's colours on one motif, the coloured maps 1024 texels a side at most, `PORTING.md` "Team colours from the car's livery: one motif").
- **Skin programs** (`GfxProgDesc.skin`, `vk_prog_glsl.c` `vertex_glsl`): the vertex program of a crew material first turns the position and the normal by the palette. This body is the same as on the Vita (`shader_skin_body`, read from `game/shaders.c`). The palette holds 64 bones at most, three `vec4` per bone. It is copied into the frame's arena for each man (`gfx_prog_bones` → `vkg_prog_bones`) and read by its address, placed after the other members of the push block (`VkPush.p2`): no other program's block moves. The bones and the weights are the vertex's arrays 9 and 10, read on 4 normalised bytes (`prog_vertices`, `GFX_LAYOUT_ARRAYS` 11). A skin draw without a palette is not made. The null renderer (`Headless`) ignores the palette.
- **Licence**: `licenses/cgltf-LICENSE.txt` (MIT, the glTF reader of `game/third_party`) is copied beside `rfpc.exe`, like the notices of FFmpeg.
- **The pack** (23 November 2026): `platforms/pc/CMakeLists.txt` copies, after the link, every set of `packs/pitcrew` (`RFPC_REPO_DIR`) with its `crew.ini`, `crew.glb`, `crew_low.glb` and `CREDITS.txt`, and the pack's `LICENSE.md`, into `dist/rfpc/pitcrew` (52.2 MB; only the files that changed). The PC reads the full models (`~Pit Crew Low Model` 0). `PORTING.md`, "The crew pack in `pitcrew/`".

**Cost** (`prof pitcrew:`, Brianza_JR, `crew.glb`, 6 men, 87 bones): 12 draws, 205,057 triangles. The CPU takes 0.016 ms a frame for the poses and 0.004 ms for the draws. Loading from 120 to 145 ms. With `~Pit Crew CPU Skinning` 1, it would take 1.97 ms a frame.

**Checks**:
- Release without a warning;
- smoke `race drive log track=Brianza_JR walldrive simlog steps=1 nopad`, with and without `PitCrewDir`, `workers=0` and `workers=2`: identical byte for byte to `log_ref_current.txt`;
- pictures of the stop, the mirror, the stop/go alone and the stop without a set (outside the repositories).

**What the player sees**: with the pack beside `rfpc.exe` (the default) or another folder of sets in `PitCrewDir`, the player's crew comes out of the garage, follows the game's service (wheels, fuel, lollipop) and goes back into it. With `PitCrewDir=` (empty) or without a set, nothing changes.

## 35. Dynamic sky, weather sounds (24 November 2026)

A function of the port, not of the game: `PORTING.md`, "Dynamic sky, clouds, weathers and storms (the port's own)".
On the PC its choices are on: `~Dynamic Sky` 1, `~Sky Cloud Steps` 64, `~Sky Cloud Volume` 1 (since 25 November 2026:
the clouds' light read at their surface, lit sides and grey bases), `~Sky Scene Light` 1, `~Variable Weather` 1,
`~Weather Sounds` 1, `~Rain On Every Track` 1 (each at 0 gives the game's picture and sound).

- **Rendering**: the program `f.sky` (§8.6) on each track's `SKY` dome; the noise atlas (528 × 600 RGBA8, one level,
  clamped and filtered) made by rfvita at the first track.
- **The weather's sounds**: the build copies `packs/weather/` (its 14 WAV files and `LICENSE.md`: recorded by the
  project's author, MPL-2.0) to `dist/rfpc/weather`, the default of `WeatherDir` (`rfpc.ini`, `--WeatherDir`;
  `plat_weather_dir`, `plat_pc.c`), as `pitcrew/` (§34). The rain's loop plays through the ambient stream, the thunders
  through the ambient bus.
- **Cost** (RTX 4090, 3,440 × 1,440, 8 samples, Brianza at 13:00, Sunny, the view raised 25°): GPU 1.65 to 1.73 ms a
  frame against 0.63 to 0.70 ms with `~Dynamic Sky` and `~Sky Scene Light` at 0, about 1.0 ms for the sky; the
  processor 0.004 to 0.009 ms a frame.
- **Checks**: PC smoke at 0 and 2 workers, `sim` lines identical to each other and to the reference; Debug, validation
  layer: 0 errors, 0 warnings.

## 36. Dynamic sun shadows, cloud shadows, rain and drops (24 November 2026)

A function of the port, not of the game: `PORTING.md`, "Dynamic sun shadows, cloud shadows and raindrops (the port's own)". On the PC its choices are on: `~Dynamic Shadows` 1,
`~Dynamic Shadow Map Size` 4096, `~Dynamic Shadow Range` 800, `~Dynamic Shadow Sun Size` 0.53, `~Dynamic Shadow Filter`
0.85, `~Dynamic Shadows Fade Lightmaps` 1, `~Cloud Shadows` 1,
`~Rain Streaks` 1, `~Wet Track Look` 1, `~Raindrops On Screen` 1.

- **The cascades** (`vk_frame_shadows.c` `vkg_sun_shadow_make`, `vkg_sun_cascade_begin` / `_end`, `sun_draw_prepare`): one
  `D32_SFLOAT` image of five layers (4,096 × 4,096: 320 MiB; four before 25 November 2026), cleared to the far depth
  when made; each layer drawn at every frame in a pass of its own (dynamic rendering, no colour, cleared), recorded
  straight into the frame's command buffer (never cut for the recording threads), the layer's barrier from the reads of
  the frames before to the depth written and back to the shader's reads; viewport the whole layer, both faces, depth
  "<=", a slope-scaled bias (constant 1, slope 1.75), the depth clamp (`VkCore.depth_clamp`, the device's `depthClamp`
  asked when it has it). A draw in a cascade's pass takes a depth program (`vk_prog_glsl.c` `depth_vertex_glsl`,
  `depth_fragment_glsl`: four vertex variants, tested and with skin; a fragment only to cut by the base map's alpha on
  unit 0), its pipeline key `depth` 2 and `prog` `VK_DEPTH_PROG` | the variant (no colour attachment, one stage when not
  tested; never made ahead), the bound program's model-view and vertex position (a mod's program its model-view too,
  `shader_caster_pass`), the cascade's projection in a frame block of its own.
- **The reading**: the table's binding 3 is the layers' array view (`vk_tex_sun_view`), binding 4 a comparing sampler
  (linear, "<=", white beyond the edges); the blockers are gathered through the table's sampler 0 (`textureGather`, four
  depths a reading). The frame's block of every program (`FrameP`, 176 bytes) points to a block of 1,200 bytes (1,328
  since 26 November 2026: the lamps' pairs' second lamps `lq` after `sf`, §38; 1,376 with the cars' cover map, §41) (`SunP`,
  `SUN_BLOCK`: the five cascades' matrices from eye space, their reaches and depth ranges (eight places each), the
  penumbra, the strength, the clouds' map's matrix and texture word, the lightmaps' fade, the wet look's wetness, rain
  and clock, the eye's place, the sun's colour, the reflections', puddles' and lamps' words, the smallest filter `sf`),
  written into the frame's arena by `vkg_sun_shadow_set` for the main view and a block that reads nothing for any other;
  a mod's wrapper reads the same as 35 pixel rows (`vk_sun_rows`, `RFV_SUN_ROWS`). A lit program (`sun_reads`: made
  while one of the choices is on) computes `SUNV` first (`sun_term`, its text in `k_sun_funcs`), its `fDif` and `fSpc`
  macros multiplied by it; a DX7 program lit per vertex takes `mix(vColS, vCol, SUNV)` (location 10 from `shaders.c`
  `shader_vertex_shade_body`) and its eye-space point at location 9; the lightmaps fade (`lightmap_stage`); the wet look
  after the pixel shader's text (`sun_wet`).
- **The sky's family** (`vk_prog_glsl.c` `sky_vertex_glsl`, `sky_fragment_glsl`): kinds 2 (the clouds' shadow map) and 3 (the
  drops on the screen) draw a quad at its corners (no projection), kind 4 (the rain) a cylinder through the model-view
  and the frame's projection; their pixel text is the common code's (`sky_program_text` parts 2 to 4). `GfxProg.mp` holds the
  block's 24 rows.
- **The screen's copy** (`vkg_screen_copy`): the screen's pass ended, its picture resolved (8 samples) or copied into a
  single-sample image registered in the table, the screen's next pass loading it again.
- **The cascades kept** (28 November 2026; `PORTING.md`, "The cascades kept and the reading once a visible pixel"):
  the image's layers are a sixteenth wider than the cascades' side (`track_sun.c` `SUN_MARGIN`: 4,352 for 4,096, 361 MiB;
  the launcher counts 17/16 of the side, `settings.c` `mem_sun`). `vkg_sun_cascade_begin(k, proj, keep)` loads the
  layer (`VK_ATTACHMENT_LOAD_OP_LOAD`) when asked and when its last pass drew it (`vk_sun.held`, cleared when the images
  are made again); `vkg_sun_cascade_clear` clears rectangles of it (`vkCmdClearAttachments`, sixteen a call),
  `vkg_sun_cascade_scissor` keeps the next draws in one. The programs read the margin apart: `SunP` `sf.y` the texels a
  cascade's reach spans (a texel is 2 rad / sf.y), `w.y` the map's side (the readings' steps), a mod's rows 34.w
  (`vk_sun_rows`, `vk_hlsl.c` `rfv_at`, `rfv_part`).
- **The reading at the map's level**: `sun_pcf`'s readings are `textureLod(sampler2DArrayShadow, ..., 0.0)`
  (`GL_EXT_texture_shadow_lod`, declared by the programs' prelude), the image's one level as `textureGrad` with null
  gradients read it (the same texels and weights), three times cheaper: on the 4090 the main view of a driving view
  at Bryce Canyon 0.6 to 0.85 ms in place of 1.8 to 2.4.
- **The depth prepass** (`vk_frame_prepass.c` `vk_prepass`; option `DepthPrepass`, 1 by default, 0 none): with the cascades made and
  the screen at one sample, a screen's pass is kept in the list (`rendering_begin`, even without recording threads: one
  piece played at its end), and from its 3D view on (`vkg_view_3d`, `pre_arm`) its commands are mirrored into a second
  list (`pre_mirror`: the viewport, scissors, faces, depth test, write, function and bias, the buffers, the depth
  clears; for each plain opaque draw writing the depth, `pre_draw`: the depth program of its vertex, key `depth` 3,
  `VK_DEPTH_PROG`, its model-view and frame block, the skin's palette). At the pass's end (`pre_pass`, before
  `rc_pass_end` begins it) that list is played into an image of the screen's depth format (`vk_prepass.image`, registered in
  the table: 14 MiB at 2,560 × 1,440), cleared, and the image goes to the shaders' reads. A lit draw of the pass whose
  depth test is "<", "<=" or "==" without bias, before the prepass stopped or was barred, takes a copy of the views'
  block with the image's word in `w.w` (`vk_prepass.addr`); `sun_term` then compares `gl_FragCoord.z` with the image's depth
  at its pixel (`texelFetch`) and leaves the cascades unread past it by 2^-20 (`sun_hid`, which `sun_wet` honours too).
  A blended draw writing the depth stops the prepass (`vk_prepass.stopped`); a depth clear after that, or a draw writing the
  depth with another function, bars the skip (`vk_prepass.barrier`). The prepass's time is its own zone (`GFX_ZONE_PREPASS`,
  its marks kept at its pass's start).
- **The probe of the reading** (`vk_prog.c` `vk_probe_pipeline`, `vk_frame_prepass.c` `probe_pass`): every 2 s on a frame of the
  zones' sample, right after the prepass, a triangle over the screen reads the cascades once for each pixel of the
  prepass's image (its point through the projection's inverse `ip`, its normal from the point's derivatives, the views'
  block without the prepass's word), into an R8 image never shown (3.5 MiB); its time is `GFX_ZONE_SUN_READ`, given per
  pass (`GfxGpuTimes.read_ns`, `reads`) and left out of the other zones.
- **The device lost**: the cascades are made again at their size (their layers no longer held: the next pass of each
  draws it whole), the copy, the prepass's and the probe's images when asked again.
- **Cost**: `PORTING.md`, the section above. **Checks**: the Debug build's validation layer, 0 errors (sunny with
  shadows, a monsoon with rain, drops and bolts).

## 37. A sky per session, storms, puddles, reflections, lamps in the rain, splashes, mods' shadows (24 November 2026)

A function of the port, not of the game: `PORTING.md`, "A sky per session: regimes and layers (the port's own)" and
"Puddles, reflections, lamps in the rain and splashes (the port's own)". On the PC its choices are on: `~Sky Variety` 1,
`~Wet Reflections` 1, `~Puddles` 1, `~Headlights In Rain` 1, `~Rain Splashes` 1, `~Mod Shader Shadows` 1.

- **The sky's block** (`GFX_SKY_ROWS` 32, `GfxProg.mp` 128 floats; 48 and 192 since 26 November 2026, §38): rows 24 to
  30 the middle and high layers, their winds' offsets, the high wind's direction, the storm's share, the 2D layers'
  quantiles; the rain's rows 1 to 19 the lamps and the cylinder's axes (rows 32 to 39 a pair's second lamp since §38's
  lamps' pairs, the splashes' veil's too). A fifth kind of the sky's family (`vk_prog_glsl.c` `sky_vertex_glsl` kind 5): the
  splashes' and the spray's quads through the model-view; since 25 November 2026 (`game/splash.c`) a vertex of 60 bytes,
  its corner's uv and its time to the pixel, its numbers (the normal's y and z, the uv pairs 1 to 3: four uv sets in the
  program's key) and its light (the colour) passed flat, read `.zyxw` as every vertex colour of `gfx.h` (blue, green,
  red, alpha: until 27 November 2026 read as it came, the splashes' and the spray's red and blue swapped; `PORTING.md`,
  "The cars' spray: drops thrown by the wheels (port choice)"). A seventh kind, the splashes' veil (`PORTING.md`, "The
  rain's splashes: the impacts, the distance and the veil (port choices)"): a quad over the main view, the depth copied just
  before read at the pixel (`SKY_DEPTH_HERE`: `texelFetch` at `gl_FragCoord`, the copy being the whole screen's), the
  water's map (`SKY_WATER`: `sky_water`, the wet look's reading without its edges' noise), `ddx` and `ddy` as `dFdx` and
  `dFdy`. The drops' quad (kind 3) at the depth of its row 21: a closed car's cabin (`sky_weather.c` `sky_cabin`), the quad
  tested against the view's depth so that the drops show only through the glass.
- **The views' block** (`SunP`, 1,024 bytes, `SUN_BLOCK`; 1,088 since §39; 1,328 since §38's lamps' pairs): after the
  sun's and the clouds' parts, the projection's inverse (`ip`), the reprojection of the last frame (`rp`), the
  reflections' rows (`rf`, `rv`), the puddles' (`pd`), the copies' texture words and the lamps' count (`hw`), the lamps
  (`lp`, `lc`, `ld`; `lq` a pair's second lamp, w 1, since §38). `sun_wet` (`k_sun_funcs`) marches the last frame's
  depth (`ssr_trace`, `ssr_sky`), reads the puddles (`wt_at`: `sky_weather.c` `sky_puddle_at`, integer hashes) and the lamps.
- **The depth's copy** (`vkg_screen_depth_copy`, `gfx.h` `gfx_screen_depth_copy`): an image of the depth's format, one
  sample, sampled and attachment; with 8 samples the screen's depth is resolved into it by an empty pass (dynamic
  rendering, the depth attachment's resolve `VK_RESOLVE_MODE_SAMPLE_ZERO_BIT`), with one it is copied; the barriers take
  it from the shaders' reads of the frame before to the attachment's (or the transfer's) write and back. With the
  picture's copy (`vkg_screen_copy`, resolved) after the main view, once a frame while the ground is wet. The device
  lost: both copies are let go of with it and made again when next asked (`copies_drop`, §30.5).
- **The mods' shadows** (`vk_hlsl.c`): the mods' pipeline layout takes the bindless table as its set 1 (`RcSet.set1`,
  bound with the mod's set 0); a mod's pixel text gets the port's declarations (`[[vk::binding(n, 1)]]` cascades,
  comparing sampler, maps, samplers; `rfv_sun`, 30 rows from c34, placed past the mod's registers, `HLSL_PS_SUN`) and an
  entry around its own (`rfv_sun_ps`, the pixel's place `SV_Position`); the globals of its c1 and c3 made statics. At each
  draw (`vk_hlsl_set`) the rows (`vk_frame_shadows.c` `vk_sun_rows`: the views' block and the draw's viewport) go into its pixel
  registers when they changed. glslang's HLSL front end in its Direct3D 9 mode takes the Direct3D 10 objects as well.
- **The white edges** (2 December 2026, `PORTING.md`, "White squares on a map of the ground, white edges at the
  corridor's"): `sun_wet` reads `~Dry Line`'s surface as R / A (`wt_surf`), R now weighted by A in its texels (`water.c`
  `water_surface_texels`: 0 on a cell without a ground) and the reading held to 1; it rose past 1 beside the cells
  without a ground (the corridor's edges, the cells under two levels of a map of the ground), the wet look's mirror
  multiplied by it.
- **The GLSL writer** (`vk_prog_glsl.c` `glsl_put`): a text longer than the buffer's spare room (the sun's functions, about 9
  KiB) makes the buffer grow and is written again (before, it was cut and the lit programs did not compile).
- **Cost**: `PORTING.md`, the sections above. **Checks**: the Debug build's validation layer, 0 errors (a monsoon by
  day and at night with the lamps, a closed car, RallyWorld's CrimsonRoad at one sample); with the test word
  `coreasmod` 5 errors, the same with `~Mod Shader Shadows` 0 (a core shader's register array over another register, a
  varying its vertex shader does not write): not the wrapper's.

## 38. Headlight beams as light, the beams in the air (24 November 2026)

A choice of the port, not the game's rule: `PORTING.md`, "Headlight beams as light (port choice)". On the PC its
choices are on: `~Beam Light` 20000 (each lamp's peak, cd), `~Beam In Air` 1.

- **The beam as a light** (`vk_prog_glsl.c` `proj_light_prelude`, `proj_light_vertex_glsl`, `proj_light_fragment_glsl`:
  `gfx.h` `GfxProgFeat.proj` 2): the frame's block with the views' block (`SunP`: the wet look's wetness, the puddles,
  the eye's place), the projector's block `ProjP` of 176 bytes (after the game's `T`, `L`, `k`: `lamp`, `up`, `fwd`,
  `col`, `dif`; `vk_frame_draw.c` `vkg_prog_projector`), 192 since 26 November 2026 (`lamp2`: each side's lamp; the first
  lamp's offset in the stencil's coordinates in `fwd.w`, `col.w`; the car's colour in `col`); the vertex gives the
  eye-space point, the normal and the scene's fog fraction (linear on the radial distance, as the materials' programs),
  the stencil's coordinates divided per vertex; the pixel runs the common text (`shader_proj_light_text`, which reads the
  stencil through `PROJ_T1(uv)`, `tex2` on its unit: once for each lamp, at its offset), then, on a wet ground as
  `sun_wet` finds it (a surface facing up, the wetness, `wt_at`), darkens the light as the wet look darkens the surface
  and adds the water's reflection of each lamp (Schlick's Fresnel of water, a normalized Blinn-Phong lobe from 60 on
  rough asphalt to 2,000 in a puddle).
  Drawn added (`ONE, ONE`; `SRCALPHA, ONE` on a blended receiver) in the game's pass of the beams.
- **The beams in the air**: the sky's sixth kind (`sky_vertex_glsl`: the quad over the view, its corners -1..1), its
  text the common code's (`lights_air_text`), the depth's copy (`vkg_screen_depth_copy`) on its unit 0, taken after the main
  view and before the reflections' copy (which copies the same depth again); drawn added. Since 26 November 2026 four
  rows a car (its two lamps, its forward, its up axis: rows 0 to 31 for 8 cars), the pass's own in rows 32 to 37, the
  cars' colours in rows 38 to 45 (`GFX_SKY_ROWS` 48, `GfxProg.mp` 192 floats).
- **Cost and checks**: `PORTING.md`, the section above. The Release build's validation layer (`--Validation 1`, a
  night in the rain, the air drawn): 0 errors, 0 warnings; with the test word `coreasmod` 3 errors, the same with
  `~Beam Light` 0 (a core shader through the mods' path): not the beams'. Again with each lamp's place, the stencil's
  copy and the mod's colour (26 November 2026: `ProjP` 192 bytes, `SunP` 1,328, the sky's 48 rows; a monsoon at 22:00,
  the Panoz GT2 and 5 AI cars, 8 beams and 12 lamps in the air a frame): 0 errors, 0 warnings.

## 39. Standing water, puddles, aquaplaning, roofs (24 November 2026)

A choice of the port, not the game's rule: `PORTING.md`, "Standing water, puddles and aquaplaning (port choices)".
On the PC its choices are on: `~Standing Water` 0.5 (the map's cell, m), `~Aquaplaning` 1, `~Rain Shelter` 1,
`~Puddles` 1 (now drawn from the map).

- **The views' block** (`SunP`, 1,088 bytes, `SUN_BLOCK`): after the lamps, `wm` (the map's corner x and z, 1 / its
  cell, the atlas's slots a row), `wm2` (the atlas's width and height, the table's width and height in tiles), `wr`
  (the roofs read, their base height, their unit of 5 cm), `ww` (the bindless words of the map's two textures: the
  table, a texel a tile, and the atlas of the tiles' slots; `vk_frame_shadows.c` `vk_sun_rows`, `gfx.h` `GfxSunShadow` `wmap`, `wmap2`, `wroof`, `water_tex`). The textures are
  the common code's (`track_water.c` `water_gpu_params`, RGBA8 through `gfx_tex_face` and `gfx_tex_write_rect`); the table and the
  roofs' bytes are read unfiltered (`texelFetch`), the depth bilinear within a tile's slot of 18 x 18 texels (its
  border the neighbours').
- **The water** (`vk_prog_glsl.c` `wt_at`, in `k_sun_funcs`): the depth under a point (R, tenths of a millimetre), the
  puddle where it rises above the road's texture (`pd.y`) with its rim moved by the fixed value noise (`pd.z` mm,
  `pd.w` m; the same integer hashes as `sky_weather.c` `sky_puddle_at`), the film below it as a wetness, the paved cells (G).
  `sun_wet` and the beams' `proj_light_fragment_glsl` take the larger of the game's wetness and the film's, the puddle
  from the map (in place of the noise pattern of §37).
- **The roofs** (`K_SHELTER`: `wt_open_cell`, `wt_open`): the roof's code of a cell (B and A, 1 + its height over
  `wr.y` in `wr.z`), 0 under it and 1 above it or in the open, bilinear between the cells' centres (a soft edge). The
  wet look's wetness, its puddles and its rings times it; the sky's programs define `SKY_SHELTER(p)` as `wt_open(p)`
  (`game/sky.h`), and the rain's streaks (kind 0) are faded by it at their point in the world (the eye's place in
  the sky's row 24 plus the streak's offset); the sky's frame block takes the views' block (`FrameP.sh`).
- **A map without the AIW's corridor** (`PORTING.md`, "Standing water, puddles and aquaplaning (port choices)", the
  ponds of a map of the ground; 2 December 2026): a depression deeper than 25.5 mm is the ground's mesh, no pond; with
  cells wider than the choice's (Metropolitan Express: 1.53 m) no pond at all, since `wt_above` cuts a puddle over the
  four cells about a point (a square two cells wide); the runoff and `~Dry Line` stay. `WATER_VERSION` 6.
- **Cost and checks**: `PORTING.md`, the section above. The Debug build's validation layer (`--Validation 1`):
  0 errors, 0 warnings (Brianza_JR at 22:00 in a monsoon, Panoz cars with their headlights, 356 s from the cockpit).

## 40. Installer and launcher (26 November 2026)

The user's request (26 November 2026): an installer that asks for the rFactor 1 folder, then where to put
Open-rFactor, makes a copy of the game there and adds the port, its programs and a launcher; a launcher that does what
`rF Config.exe` did (resolution, VSync...), shows the port's own options and starts the game. And: "it does not change
the original installation; the installation copied into a new folder, on the other hand, may be changed by the port, for
example to install the rain tyres there". Then (the same day): one program, `Open-rFactor.exe`, whose first start is the
installation (the player finds the game, the program makes Open-rFactor's copy of it) and whose next starts are the
launcher; a window drawn like the project's site, with Slint; every text in the player's language. Then (the same
day): the launcher shows nothing that changes the simulation or the race, what could make two players differ online,
and has no "as the real game" button (§40.5).

Code: `Open-rFactor.exe` is a separate program, closed: its sources are not in this repository, and its sections
below are kept by title only. What `rfpc` shares with it is here, in `platforms/pc/shared/`: the game's list of display
modes (`orf_vidmode.c`), the `Config.ini` the game writes when it has none (`orf_config.c`), the wheels pack's reader
(`orf_wheels.c`) and the wheel's calibration (`orf_ffbcal.c`, `orf_ffbtune.c`); `rfpc`'s side of the copy is §40.1.

### 40.1 The rule: the player's installation and Open-rFactor's copy

- **The player's installation is never modified.** The program only reads it; `rfpc` run in it (or given it by
  `GameRoot` / `--root`) keeps its behaviour: read only, everything it writes under `RunDir` (§6.2).
- **The copy made by the installation belongs to Open-rFactor**: the program and the port may write in it. It is marked:
  `OpenRFactor.install` at its root (`Version`, `Original` the folder it was copied from, `State`, `Date`, the shortcuts
  it made). **Only a marked folder may be written**: the rain tyres (`rain_stock_apply`, `rain_add`, `rain_remove`
  refuse a folder without the mark), `Config.ini` by the launcher, the uninstallation (which removes a marked folder
  only).
- `rfpc` reads the mark at its start (`plat_pc_fs.c` `pc_copy_mark`) and says so: `rfpc: game <copy> (Open-rFactor's
  copy, OpenRFactor.install: version 0.1 (0c8e2bd), copied from <rFactor>, complete; its installer, launcher and port
  may write in it)`, or as before `rfpc: game <rFactor> (read-only)`. In a copy, `rfpc` uses the copy's own `UserData`,
  `ReplayFridge` and the folders its `Config.ini` names, as the game, and keeps only its own files in `RunDir` (§6.2,
  since 27 November 2026; before, it wrote only under `RunDir` there too).

### 40.2 The installation: the program's first start

The part of `Open-rFactor.exe`, the installer and launcher (a closed program): not in this repository.

### 40.3 Rain tyres in the copy

The part of `Open-rFactor.exe`, the installer and launcher (a closed program): not in this repository. What the port reads of a car's rain tyres and treads: `docs/MODDING_RAIN_TYRES.md`.

### 40.4 The tyres manager

The part of `Open-rFactor.exe`, the installer and launcher (a closed program): not in this repository.

### 40.5 The launcher

The part of `Open-rFactor.exe`, the installer and launcher (a closed program): not in this repository.

### 40.6 The window and the languages

The part of `Open-rFactor.exe`, the installer and launcher (a closed program): not in this repository.

### 40.7 Build

The part of `Open-rFactor.exe`, the installer and launcher (a closed program): not in this repository.

### 40.8 Checks (26 November 2026)

The part of `Open-rFactor.exe`, the installer and launcher (a closed program): not in this repository.

### 40.9 The PS Vita's folder (26 November 2026)

The PS Vita's version is in progress and comes soon: its folder, made by `Open-rFactor.exe`, is not in this repository.

### 40.10 The Mods page (28 November 2026)

The part of `Open-rFactor.exe`, the installer and launcher (a closed program): not in this repository.

### 40.11 Rain treads in the copy (28 November 2026)

The part of `Open-rFactor.exe`, the installer and launcher (a closed program): not in this repository. What the port reads of a car's rain tyres and treads: `docs/MODDING_RAIN_TYRES.md`.

### 40.12 Mods installed loose (3 December 2026)

The part of `Open-rFactor.exe`, the installer and launcher (a closed program): not in this repository.


### 40.13 The Tools and Debug pages (3 December 2026)

The part of `Open-rFactor.exe`, the installer and launcher (a closed program): not in this repository.

### 40.14 The Mods page: a mod as a folder (4 December 2026)

The user's wish of 4 December 2026: a mod read from a folder of `Mods` (`Mods\<name>\`), for modders, offline only
(`PORTING.md`, "A folder of Mods as a mod"; for players and modders `docs/MODS.md`, "A mod as a folder (for modders)").
The page shows the folders as `rfpc` mounts them and turns a mod from one form into the other (`mods_folders.c`,
`settings_pages.c` `page_mods`):

- **What the page reads.** `orf_modview.c` follows `modfs.c`'s rules: a folder at the top of `Mods` is walked as an
  archive's directory (`mv_dir_list`: a folder whose name starts with a dot left out, the folder `Set aside` and
  `Downloading` not mods), ordered as `<name>.zip` just before an archive of that name, and an archive whose name without
  its extension is a mounted folder's is not read (`twin_of`). A folder's row says "folder" where an archive's says
  "zip" or "7z"; the archive left for a folder is greyed, with the note "Not read: the folder X of the same name is read
  in its place, offline. Online, the multiplayer reads this archive." The online view (`mv_open_online`) is the same
  without the folders: what the multiplayer and the dedicated server mount.
- **Unpack to edit** (on an archive the port reads, a zip or a 7z, not the launcher's own `~Open-rFactor ...` archives,
  not one left for a folder) and **Repack** (on a folder), in an Open-rFactor copy only, each with its question first:
  what is written, its size, the disc's free space, and where the original goes. The free space is checked before the
  question (the bytes written, 256 bytes a file and 64 MiB); a name already in `Mods` (the folder, or `<name>.zip`) is
  refused before anything is written. Nothing is written before the answer yes. The progress bar and Stop are the
  packing's (§40.10); a stop or a failure leaves `Mods` as it was.
  - Unpack: the members written under `Mods\.<stem>.part` (a name starting with a dot: never a mod, for the port nor for
    the page), each one's SHA-256 kept as it is written, its date the member's; then every file read back and compared,
    and the folder's content found where the archive's is (the same mounts: `arc_mounts`). Only then is the archive
    moved to `Mods\Set aside` (`aside_path`: `name (2).zip` when the name is taken) and the folder renamed `Mods\<stem>`;
    if that rename fails, the archive is put back. (Since 8 December 2026 the launcher deletes `Mods\Set aside` once the result is checked, and at each start: MODS.md, "The Mods folder repaired at the start".) A failure or a stop removes the `.part` folder, which holds only what
    the job wrote (a link in it is removed alone, never followed).
  - Repack: the folder's files (a folder starting with a dot left out, as the port does) into `Mods\<name>.zip.tmp`,
    the MAS files stored (read in place by the port), the others deflated; the zip read back whole by the port's reader
    (each member's CRC), each file at its size and the content where the folder's was; then the folder moved to `Set
    aside` and the zip renamed `Mods\<name>.zip`, in the folder's place in the archives' order. A failure removes the
    `.tmp` file only.
  - Command line (tests): `--mods-unpack <archive>`, `--mods-repack <folder>` (by the name in `Mods`), with
    `--mods-yes`; without it the question is printed and nothing is written.
- **The dedicated server's page** reads the online view: a series that only a folder holds is not in its list, and the
  saved series of a server that only a folder holds shows "This mod is a folder: Repack it on the Mods page to play
  online." under the series, and Start is refused with the same text (`dedicated.c` `series_folder`).
- Texts in the 27 languages. Pictures of the page (`--shot`): `mods_unpack_question`, `mods_repack_question`,
  `mods_unpack_busy`, and the page whole.

Verified on 4 December 2026 in a marked test copy, its `Mods` holding a part of a large mod as a folder (1,660 files,
73.4 MiB): `--mods-repack` wrote `SSTR mini.zip` (its 17 MAS files stored), checked it and set the folder aside in
1,093 ms; `--mods-unpack` of that zip unpacked, checked and set the zip aside in 547 ms; the port then read the folder
(`PORTING.md`, "A folder of Mods as a mod", its checks). The folder beside its zip: the zip greyed with its note, the
series' cars listed once; the series only in the folder: the dedicated page's note and its Start refused.

### 40.15 The Mods page: the showrooms (4 December 2026)

The user's wish of 4 December 2026: showrooms as packs of their own folder, one picked and shown in every series
(`PORTING.md`, "The showroom picked (port choice)"; for players `docs/MODS.md`, "Showrooms"). The launcher's part
(`app.c`, `mods_showrooms.c`, `settings_pages.c` `showrooms_card`):

- **The folder.** At each start (not in the tests without a window) the launcher makes `Mods\Showrooms` in each of its
  copies that is still a copy (`showrooms_make`); never in the player's own installation, where the card's button says
  **Create** greyed as the Mods folder's does. `orf_modview.c` `mv_own_folder` names it with `Set aside` and
  `Downloading`: the page, the copy's view of `rfpc` and the online view never take it for a mod.
- **The packs** (`mods_showrooms.c` `rooms_scan`, on the scan's thread after the archives): each folder (a name starting with a dot
  left out) and each zip, 7z or RAR of `Mods\Showrooms`, ordered by name without case, a folder before an archive of its
  name (that archive then left, as `rfpc` leaves it). A pack's `Vview.scn` is found as `rfpc` finds it (the shallowest,
  without case; a folder walked at most 16 folders down); none, a RAR, an archive that cannot be read: the row greyed with
  why. Its picture, when it brings one: the first PNG, JPEG or BMP by name in its `Vview.scn`'s folder; an archive's (at
  most 16 MiB) unpacked once into `%TEMP%\Open-rFactor\showrooms`, named by the archive's path, size and the member's
  CRC, so that a changed archive gets a new one. Read only.
- **The card "Showrooms"**, after the Mods folder's card: a note, "The mod's showroom (default)" ("Each series shows its
  own showroom, as rFactor does."), then each pack by its name ("Shown in the menus of every series.") with its picture
  under it (`RowData.picture`, at most 180 x 320 pixels since 8 December 2026), one switch ticked at a time; "No showroom in
  Mods\Showrooms yet." when there is none; a pack ticked that is gone: its note ("... the menus show each mod's own
  showroom until it is back."); the button **Open the folder**. The choice is `rfpc.ini`'s `Showroom=<name>` (no line:
  the default), saved with the page's other settings, one per copy, reset by **Defaults**.
- **A showroom at the top of `Mods`** (`mods.c` `mods_info`: a `Vview.scn` among its members, no VEH, GDB or rFm): its row
  says "This mod seems to be a showroom: put it in Mods\Showrooms to choose it." in place of the reason it brings
  nothing. Nothing is moved.
- Command line (tests): `--gui-showrooms` (each pack, its picture or why, the one ticked), `--gui-showroom <name>|0` then
  `--gui-save`.

Verified on 4 December 2026 in a marked test copy: the folder made at the start; the turbine 7z and a folder pack listed,
the folder's picture shown; a pack ticked and saved (`Showroom=` in the copy's `rfpc.ini`), `rfpc` then showing it in
two series (`PORTING.md`, "The showroom picked (port choice)", its checks); the same 7z at the top of `Mods` with its
note. Pictures (`--shot`): `page_07` and `page_07_whole`.

### 40.16 The cards folded (4 December 2026)

The user's wish of 4 December 2026: every card of every page folds and unfolds, remembered from one opening to the next.
Done once for all the pages, in the common card (`ui/ui/controls.slint` `Card`, `CardHead`) and the C model of the
pages (`settings_rows.c` `cards_fold`, `app.c`), not card by card:

- **Which cards.** The cards of the pages of settings (`app_rows`: Dedicated server, Display, Graphics,
  Controls, Sound, Mods, Tools, Advanced, Debug, PS Vita, About). A page of one card keeps it open, without an arrow. The
  home page's and the copies' page's own panels (a copy's card is the copy) and the windows of the tyres, the steering
  and the installation are not pages of cards.
- **The model.** `cards_fold` runs after a page's rows are made: each card is known by its page and its title in English
  (`orf_tr_english`: the key of the text `TR` gave), `mods/Showrooms`, a second card of that title on its page
  `#2` after it; a folded card keeps its title row and its rows are left out, so the window and the tests see the page as
  it is shown. Until the player chooses, a page's first card is open and the others folded.
  His choice is kept in the program's own settings (`Open-rFactor.ini`, one `Card=1 mods/Showrooms` line a card he has
  touched: `app_card_state`, `app_card_set`), whatever the copy, and written at once.
- **The window.** A card that folds has its title as a button with an arrow after it (before it in a language written
  right to left): down when open, towards the text's end when folded. A click on the title's line, Space or Enter with
  the keyboard on it (Tab reaches it as the other controls, its focus ring the same), the right arrow (left, right to
  left) unfolds and the other folds; for a screen reader the title is an expandable button, its state given
  (`accessible-expandable`, `accessible-expanded`, its default and expand actions). The launcher reads no game pad of its
  own: its controls are the keyboard's and the mouse's, as everywhere else in it. Over the cards, under the page's
  title, **Expand all** and **Collapse all**. A fold changes only the rows of that card (`lib.rs` `same_cards`: the same
  cards, the elements of the others kept), so that the page does not jump and the focus stays.
- **A way to a setting unfolds its card.** The launcher has no search; its ways to a setting are the home page's chips
  (the display, vertical sync, the rain tyres): a chip names its row (`ChipData.row`, `app_home_chip_row`), whose card is
  unfolded (`app_card_reveal`) before its page is shown.
- **Tests.** The tests without a screen show every card open (`app_cards_all_open`), so that every row stays reachable;
  `--cards-player` shows them as the player would. Command line: `--gui-cards <page>` (each card's key, folded or open),
  `--gui-card <page>:<n>=0|1`, `--gui-cards-all <page>=0|1`, `--gui-chip <n>`. Pictures (`--shot`): `page_07_folded`
  (the Mods page as the player sees it).

Verified on 4 December 2026 with the test copy's settings: the Mods page's first card open and the others folded, then
Collapse all, the state read back after a new start, one card unfolded by its index, the chip of the display unfolding
the Display page's card "Screen" before showing it; every text in the 27 languages (`gen_ui_data --check`: 0 to
translate).

### 40.17 Car Tool, a closed program of its own (5 December 2026)

The author's decision of 5 December 2026: the tools are part of the project's own creation, to be used with its
launcher, their sources not given. Car Tool (`docs/CAR_TOOL.md`; `PORTING.md`, "Car Tool (the port's own)") is
`cartool.exe`, a closed program of Open-rFactor's releases beside `rfpc.exe` (`dist\rfpc`, a copy's `rfpc` folder),
under the launcher's licence; the launcher's Tools page opens it. `rfpc.exe` is exactly what the public sources build:
it links `game/cartool_public.c` (`cmake/sources.cmake` `RFV_SOURCES_CARTOOL_PUBLIC`), where `+cartool` and
`+wipertool` say once in the log that Car Tool comes with the releases, and the game goes on as without them.


### 40.18 The Themes page (8 December 2026)

The user's wish of 8 December 2026: "put the themes in a theme section of the launcher, with the settings that change
or not the menus with the mods', and a preview of each Lua theme we made". The launcher's part (`settings_pages.c`
`page_themes`, `themes_card`; the menu themes: `docs/MODDING_THEMES.md`):

- **The page** `themes` after Mods (`app.h` `PAGE_THEMES`; its icon a painter's palette, `icons.slint` `theme`): the
  card "The menus" with `~Mod Menus` ("Mod menus"), then the card "Menu theme": "The game's menus (original)" ("The
  menus as rFactor draws them.") and each theme of the themes' folder by its name, its author and version and its
  description, with the picture its `theme.ini`'s `Preview` names (a file of its folder: `theme_preview`) under it, one
  ticked at a time as the showrooms' (`R_THEME` + 0 the game's menus, + 1 + a theme's index); greyed, with the note
  "Off while the mod menus are on...", while `~Mod Menus` is 1, since `rfpc` then draws no theme (`game/theme.c`);
  then `~Theme Screens`. `choices.txt` gives both choices `section = themes`; the Mods page keeps the Mods folder's.
  The pictures of the rows are at most 180 x 320 pixels (`rows.slint`): a 16:9 preview 320 x 180. `rfpc.ini` is
  written as before (`themes_save`); `--gui-theme <folder>|0` ticks the same rows.
- **The pages written once** (`settings.c` `k_page_key`, `app_page_of`, `app_page_count`): the command line's
  `--gui-cards`, `--gui-card` and `--gui-cards-all`, the start's `--page` (`app.c` `start_page`), the window's numbers
  (`ui/src/lib.rs` `set_pages`, `page_of`; the Launcher global's `page-*` given at the start) and the pictures of
  `--shot` (`ui/src/shots.rs`) read the one list. Before, `lib.rs` and `shots.rs` kept numbers of their own, one page off
  since the Weather page left (7 December 2026): "Your copies" after an update or an installation opened the PS Vita's
  page, the Mods page's note opened Tools.
- **Verified** (8 December 2026, a scratch folder with the branch's `distfpc`, its own `Open-rFactor.ini`, no
  copy): the branch's build, no warning; `--shot` in French: the page `page_07` with its palette in the side bar, the
  two cards, the seven themes with their pictures; `gen_ui_data --check`: 0 to translate or to update (the 4 new texts
  and `~Mod Menus`' long description in the 26 languages).

## 41. The cars' cover map: no rain under a car's own body (26 November 2026)

A choice of the port, not the game's rule: `PORTING.md`, "Puddles, reflections, lamps in the rain and splashes (the
port's own)", `~Rain Car Shelter` (PC 48: the map's reach about the eye, m).

- **The maps** (`vk_frame_shadows.c` `vkg_car_cover_make`, `vkg_car_cover_begin` / `_end`, `vkg_car_cover_tex`; `gfx.h`
  `gfx_car_cover_*`, `GFX_COVER_MAPS`): three since 27 November 2026 (the eye's own and two rings, 4 and 16 times its
  reach and texel), each one `D32_SFLOAT` image of 3,072 × 3,072 (36 MiB; 3.125 cm a texel at 48 m), cleared to the far
  depth when made, registered in the bindless table and read by the programs as a value (`texelFetch`). Its pass is a
  cascade's (§36: dynamic rendering, no colour, cleared, recorded straight into the frame's command buffer; `vk_sun.pass`
  -1 while it is open, so that the draws take the depth programs and nothing flushes inside it), every face, "<=", no
  bias, the depth clamp. A blended draw is cut by its base map's alpha at 10/255 (`sun_draw_prepare`: the tested depth
  variant with a block of its own holding that reference; the basic program's the same way). The device lost: the map
  is let go of with it (`cover_free`) and made again when next asked.
- **The views' block** (`SunP`, `SUN_BLOCK` 1,504 bytes since 27 November 2026): after `lq`, `cv` (the map's centre x
  and z, 1 / its span), `cy` (its top, its depth range, its texel, its side) and `cw` (its word in the table; `gfx.h`
  `GfxSunShadow` `cover`, `cover_y`, `cover_tex`); after `dw`, the rings' `cv1`, `cy1`, `cw1` and `cv2`, `cy2`, `cw2`. **The material's block** (`MatP.kr.w`, `vkg_prog_material`: `GfxMatParams.car`): 1 for a
  car's draw.
- **The programs** (`vk_prog.c`): `K_CAR_SHELTER` (`car_open`: the first map whose box holds a world point read there,
  the highest car surface over it against the point's height less a margin and the point's slope over that map's
  texel) in the lit programs' functions (`k_sun_funcs`) and in the sky's
  family; `sun_wet` takes the draw's `car`; the sky's programs define `SKY_SHELTER(p)` as `wt_open(p) * car_open(p,
  0.05)` (the rain's streaks, the splashes' veil).
- **Cost and checks**: `PORTING.md`, the section above.

## 42. Controllers kept in their slots (port choice `~Controllers Keep Their Slots`) (27 November 2026)

The user's request (27 November 2026): the game gives JOY1, JOY2, JOY3 in DirectInput's order of the devices plugged in, and the profile's controller file names an element by its slot alone (spec `spec_pc_entrees.md` §1.4: the file keeps no identity of a device); plug a pad in before the wheel and every binding of the wheel lands on the pad. He wants his devices always recognised. A **port choice**, `~Controllers Keep Their Slots` (`port.h` `PORT_KEEP_CONTROLLER_SLOTS`; PC 1, Vita 0: the Vita has one pad), **hidden in the launcher** (`choices.txt`, `section = hidden`: the user wants no switch for it); `~Controllers Keep Their Slots="0"` in a profile's `rfvita_options.ini` gives the game's order exactly (the tests, the bench). Common part: `PORTING.md`, "Commands: the controllers kept in their slots (port choice)"; spec §19.

**42.1 The memory** (`plat.h` `plat_joy_memory`, `plat_joy_memory_save`; `plat_pc_dinput.c`). A file beside the profile's controller file, in the `UserData` the port uses only (`run/UserData/<profile>/Controller.slots` for `Controller.ini` with the player's installation, whose `UserData` is never written; the copy's own `UserData` in an Open-rFactor copy), one section per slot remembered:

```
[JOY1]
Name=CAMMUS DDWB Wheel Base
Instance={...}
Product={...}
// vendor 3416 product 1001
```

- `Instance` is DirectInput's `guidInstance`, `Product` its `guidProduct` (a HID device's USB vendor and product), `Name` its `tszProductName` in UTF-8 (an XInput pad's DirectInput name, not the port's "Xbox Controller (XInput)"). The controller file keeps the game's codes: the real game still reads it, in its own order. Deleting the file forgets the devices.
- **Read** at each load of the profile (`controls.c` `game_load`). A profile without one (its first load with the choice): the slots as they are then are remembered and the file written ("the order of the moment"; at the program's start, DirectInput's).
- **Updated** at each write of the profile's controller file (`controls.c` `slots_save`): its saves (the profile's save, the options pages' keys), a binding captured or unbound in the controls page (the capture writes the file), a preset loaded into it, the file made at a first load. Each slot holding a device is remembered with it (the same device remembered in another slot is forgotten there); **a slot left empty keeps its device** (away today, not forgotten). Written only when it changes. A device without a DirectInput identity (the simulated XInput pad of `xpad on`) is not remembered.

**42.2 The placing** (`place`), at each enumeration: the start, the game's re-enumerations (`plat_joy_enumerate`), the profile's load when its memory puts the devices elsewhere than they are (the start's enumeration comes before any profile: `ffb_enumerate` again, the effects freed and made again by the load's `ffb_reset`), and the arrivals of `ControllerHotPlug`:
1. each remembered slot takes **the same device** (its instance);
2. the slots still waiting take **the same model** (product and name), each the first one left in DirectInput's order: identical models in their remembered order, and a device plugged into another USB port (DirectInput then gives it another instance) back in its slot;
3. the **new** devices, in DirectInput's order, take the **free** slots (those the memory keeps for no device), the lowest first;
4. with no free slot left (the game's three with `~All Game Controllers` 0, or the sixteen), they take the slots of the remembered devices that are **away**; otherwise such a slot stays empty, and the bindings to it read nothing (spec §1.3) rather than another device's.
- **XInput pads**: their DirectInput place is placed so (DirectInput lists them), then read through XInput (§6.9).
- **Force feedback**: `ffb.c` makes the effects on the slot of their binding (spec §5.2), the springs and `FFB Ignore Controllers` per slot: the slot keeping its device, the effects follow it.
- **`ControllerHotPlug`**: a device that arrives goes to its remembered slot, a new one to a free slot; the slot of a lost device whose device is no longer listed goes to the same model (another port), its effects freed first (made again at the next Reset FFB, as for a device that came back).
- **The choice off** (or a profile whose `rfvita_options.ini` turns it off): DirectInput's order, nothing read or written; slots that a memory had placed go back to DirectInput's order at the profile's load.
- The controls page still shows "JOY1 B18" as the game; nothing else changes on the screen.

**42.3 Journal.** At a profile's load: `rfpc: slots: the profile's memory read from …/UserData/xfg/Controller.slots: JOY1 "SIM Wheel Base", JOY2 "SIM Pedals", JOY3 "SIM Shifter"` (or `no memory yet for this profile: the slots as they are now remembered in …`), then, when it places the devices elsewhere, `the profile's slots differ from those in use: the game controllers enumerated again`. At each enumeration with a memory, the lines `rfpc: JOYn "<name>" (DirectInput, …)` of §6.7, then one line per slot remembered or filled, with why (from the tests of §42.5):

```
rfpc: slots enumerated by the profile's memory (~Controllers Keep Their Slots, …/UserData/xfg/Controller.slots): 4 game controllers listed, 3 slots remembered
rfpc: slots: JOY1 "SIM Wheel Base" (vendor 1234 product 0001): remembered there (the same device), listed 4 of 4
rfpc: slots: JOY4 "SIM Pad" (vendor 1234 product 0004): new, in the first free slot, listed 1 of 4
rfpc: slots: JOY1 left empty: "SIM Wheel Base" (vendor 1234 product 0001), remembered there, is not plugged in
rfpc: slots: JOY2 "SIM Pedals" (vendor 1234 product 0002): remembered there (the same product and name, another instance: another USB port, or its twin), listed 3 of 3
rfpc: slots: JOY2 "SIM Button Box" (vendor 1234 product 0005): new, listed 1 of 4; no free slot left: in the slot of "SIM Pad" (vendor 1234 product 0004), remembered there and away
rfpc: slots: "SIM Handbrake" (listed 3 of 4) left out: no slot left
```

Also: `the slots remembered again in …: JOY1 "…", JOY2 "…"` (a save that changed the memory), `ControllerHotPlug: JOY2 "SIM Pedals": remembered there (the same product and name, another instance)`, `~Controllers Keep Their Slots 0 for this profile: the slots in DirectInput's order of the devices (the game's), nothing remembered`; before any profile, `slots in DirectInput's order: no profile's memory yet`.

**42.4 Test words** (`window.txt`, §7.6; also without a window; and `joysim.txt` in the run folder of a test run, its `dev` and `list` lines read at the start, before the first enumeration): `joysim dev ID N VVVV:PPPP [ffb] NAME` (a game controller of the tests: instance N, a number or a `{GUID}`; DirectInput's product of that USB vendor and product; its product name; the format's 8 axes at 32,767, 32 buttons, a hat, force feedback on X with `ffb`, its effects only written in the journal), `joysim list ID…` (DirectInput lists these, in this order, instead of the machine's devices), `joysim plug ID` / `unplug ID` (listed last with an arrival / no longer listed: its slot is lost), `joysim press ID B` / `release ID B`, `joysim axis ID A V`, `joysim enum` (the game's re-enumeration: `ffb_enumerate`, `ffb_reset`), `joysim slots`, `joysim save` (`controls_save`), `joysim capture NAME` (the controls page's wait for a command), `joysim off`. With `command NAME V` (§6.9.7), each command is checked on its device.

**42.5 Checks** (27 November 2026, Release, test folders outside the repository, a copy of a frozen profile, `autotest.txt` at each run, sound at 2 %, menus held; the journals of every run kept outside the repository):
- **Simulated devices** (`joysim`), each command checked on its device with `command NAME V` (26 checks, 0 failed):
  - first load (wheel, pedals, shifter in that order): no memory, the slots as they are remembered; Steer Left captured on the wheel's X− (1, 2), Throttle on the pedals' Y− (1, 33), Shift Up on the shifter's B1 (1, 122); each reads 1 on its device;
  - next start in another order (a new pad first, then shifter, pedals, wheel): DirectInput's order at the start, then the profile's memory: enumerated again, JOY1 wheel, JOY2 pedals, JOY3 shifter (the same devices), JOY4 the pad (new); the pad's X, Y and B1 move nothing, each command reads 1 on its device; the force feedback's device prepared and its steering, friction, damper and spring effects made on JOY1, the wheel's (with the choice at 0, below, Steer Left on the pad in JOY1: no effect at all, the pad having none);
  - `ControllerHotPlug`: the pedals unplugged (JOY2 lost) then plugged into "another port" (another instance): JOY2 again (the same product and name), Throttle 1 on it;
  - the wheel away and the game's re-enumeration: JOY1 left empty, the pad in JOY4, Steer Left 0 when the pad's X moves; a save remembers the pedals' new instance and the pad, JOY1 kept for the wheel; the wheel back, plugged in last: JOY1 again, Steer Left 1 on it;
  - `~Controllers Keep Their Slots="0"`: DirectInput's order, the pad in JOY1, Steer Left 1 on the pad's X: the game's rule, the user's report;
  - three slots (`~All Game Controllers="0"`), two identical pads and the wheel: Shift Up on the first pad, Shift Down on the second; both pads on "other ports" (two new instances) listed after the wheel: JOY1 and JOY2 to the pads in DirectInput's order, the wheel in JOY3; the second pad away, a new button box and a new handbrake: the box in the second pad's slot (no free slot left: Shift Down reads it, the exception the user allows), the handbrake left out.
- **The machine's own devices** (Cammus LC100 pedals, Oddor handbrake, Cammus DDWB wheel base, Fanatec shifter; force feedback level 0 in the profile, nothing sent to the wheel): first load in DirectInput's order (JOY1 pedals, JOY2 handbrake, JOY3 wheel base, JOY4 shifter), remembered; the memory rewritten by hand in another order with the pedals under another instance and an absent pad in JOY5: JOY1 wheel base, JOY2 pedals (the same product and name), JOY3 shifter, JOY4 handbrake (the same devices), JOY5 left empty; with the choice at 0, DirectInput's order again.
- The test words of the inputs: `padcodes` (0 failed), `capturetest` (0 failed), `ffblog=LogitechG27` (0 failed).
- **Not checked here**: a real device plugged in another order or into another port, an XInput pad (none on the machine), the forces felt (the user's test).

## 43. The performance lines of the journal (28 November 2026)

A tester's `log.txt` (the 27 November one: an RTX 3060 at 2,560 × 1,440, a very large mod, 17 frames a second) says
where the frames go without any test word. Three lines, one per period, in the normal log, on both machines (the Vita
writes them too, without the graphics card's time):

- **`perf drive:`** with each block of measures of the driving frames (every 5 s in the car; the block's other lines,
  `perf:` and the `prof …` lines, were already in the normal log and stay as they were);
- **`perf monitor:`** every 5 s at the monitor of a session: nothing was measured there before;
- **`perf menu:`** every 5 s in the menus, as before, with the loop's sleep and the graphics card's time added.

A real line (an RTX 4090 at 2,560 × 1,440, Brianza_JR, the smoke's series with 9 AI cars, `FSAA=16` (none on that
card), `~Dynamic Shadow Map Size="8192"`, `~Sky Cloud Steps="128"`, the tester's settings):

```
perf drive: 202.9 fps, a frame 4.93 ms (longest 5.7); the steps 0.10 ms (player 0.03, AI 0.05, 9 AI cars); the drawing 4.64 ms on the processor, the swap 0.16 ms, the loop's sleep 0.00 ms (0% of the frames without the focus); the graphics card 4.91 ms (longest 5.4): sun shadows 3.12, sky and clouds 0.86, rear view 0.01, reflections 0.00, the rest 0.91; drawn a frame: 77.0 cars, 1469 track batches, 1400 draw calls
```

With the PC's defaults (4,096 and 64) the same view's card takes 1.0 ms a frame: the sun shadows 0.30, the sky 0.38.

What each field says (times in milliseconds, means per frame over the period):

| Field | What it is | Where it comes from |
|---|---|---|
| `fps`, `a frame`, `longest` | frames per second of the period, its mean frame, its longest frame end to end | the frames' clock (`thread_now_us`) |
| `the steps` | the 60 Hz steps run in the frame (the player's physics, the AI, the race's rules, the sounds' requests), whichever core runs them; `player` the player's car's physics, `AI` the whole AI update, then the AI count | the block's own sum (`perf:`'s `update`), `prof.h` `PROF_PLAYER`, `PROF_AI` |
| `the drawing … on the processor` | the main thread's own time preparing the views, recording their commands, the HUD (the monitor: `the menus and the drawing`, the frame without its steps and its swap); `of which its wait for the graphics card`: its time in `vkWaitForFences` (since 28 November 2026, §43.2) | the block's `draw`, `GfxGpuTimes.wait_us` |
| `the swap` | the frame's end: Max Framerate's limiter, the vertical sync, the presentation | `display_limit`, `glview_swap` |
| `the loop's sleep` | the game's own sleep of each frame, Active Sleep Time, or Inactive Sleep Time while the window is in the background (25 ms by default: the game's rule), and the share of the frames without the focus | `display_loop_sleep` |
| `the graphics card` | its time a frame and its longest frame, between a timestamp at the frame's start and one at its end, then by zone: `sun shadows` the cascades one by one and the cars' cover maps (§36, §41), `the main view` its 3D with its depth prepass, its ambient occlusion (§59) and the shadows' reading in it (§43.2), `sky and clouds` the dynamic sky's dome and the clouds' shadow map (§35, §36), `rear view` the mirror's view (its sky counted with the sky), `reflections` the game's reflection maps (§31), `the tone curve` the pass of `~Tone Mapping` (§58: the HDR picture's resolve and the curve), `the rest` everything else (the HUD, the effects past the main view, the resolve and the copy to the screen); `not timed` without timestamps (the Vita, `Headless`) | Vulkan timestamps (below) |
| `drawn a frame` | the cars drawn in every view (main, mirror, cascades), the track's batches, the draw calls | `PROFC_CARS`, `PROFC_TRACK_DRAWS`, `glview_count_draw` |

**Reading it.** When the card is the bottleneck its wait shows in `the drawing`, not in `the swap`: the frame's first
command waits for the frame two before it to end (`frame_open`), so `the graphics card` is then close to `a frame`
and `the drawing` with it. The zone that takes most of the card's time is the setting to lower first.

**How the card's time is measured** (`vk_frame.c`). Each frame's slot has 128 timestamp queries: its start
(`TOP_OF_PIPE` at its first command) and its end (`ALL_COMMANDS` after the copy to the screen), as before, and up to
126 marks, one where the zone of the commands changes (`gfx_gpu_zone`: `track.c` around the sky's dome and the
reflection maps, `sky.c` around the clouds' shadow map, `race.c` around the rear view, the backend itself around each
cascade's and each cover map's pass). The marks are written on a sample of the frames only: a frame 250 ms at least
after the last one marked (four frames a second at most): a mark waits for the work before it, and with marks on
every frame a GPU-bound frame at 700 frames a second took 0.15 ms more of the card (1.32 against 1.48 to 1.50 ms, §43.1).
A mark goes on the frame's command buffer between passes and in a cascade's pass, and into the pass's list when its
commands are recorded by several threads (`RC_TS`: it keeps its place among them, in a secondary command buffer). The
slot's queries are reset with its start and read with `vkGetQueryPoolResults` without waiting once its fence is
reached, which `frame_open` waits for anyway before it records the slot again: the time between two marks is the
zone's the first one opened. The card's time a frame is every frame's; the zones share it as the frames of the sample
(about twenty in a block of 5 s) share theirs, so they add up to it (the sample's own means would follow a few odd
frames: a block with a session's load showed 6.2 ms of zones for a card's 0.8 ms a frame). At most 126 zone
changes a frame (a frame in the cockpit makes about 18: two for each of the five cascades, two for the sky, two for
the rear view and two for its sky, two for the clouds' map); more, and the last zone keeps the rest of the frame
(said once in the log). The other figures were measured already: each frame hands what was summed since the frame
before to its place's totals (`perf_take`: `gfx_gpu_take`, `prof_take`, `glview_draws_take`, `display_sleep_take`), so
a line counts only its own frames; nothing allocates. The Khronos validation layer with its synchronisation checks
reports nothing (0 errors, 0 warnings, a race in a window).

**Cost** (Release, RTX 4090): a full-load race in a window of 1,920 × 1,080
(the smoke's series, 9 AI cars, the cockpit and its mirror, the PC's defaults) and the smoke itself, `main` and the
branch alternated, several passes; the difference stays inside the passes' spread (the figures in §43.1).

**The log's size.** One line per period: `perf drive:` about 420 bytes every 5 s in the car (0.30 MB an hour),
`perf monitor:` about 430 bytes every 5 s at the monitor (0.31 MB an hour), `perf menu:` about 190 bytes every 5 s in
the menus (0.14 MB an hour). The block of measures of the driving frames, already written before (its `perf:`, `cmd`
and `prof` lines, about 12 KB a block), stays the bulk: some 9 MB for an hour in the car (the user's own log of 26
November: 4.8 MB for 392 blocks).

**The tester's log of 27 November.** It has no `perf:` line at all: the block of measures is written after 5 s of
driving, so the sessions (the session's clock ran 92 s in the first) were spent at the monitor, or less than 5 s in the
car at a time; the monitor had no line. After each session the menus ran at 37 frames a second, a frame of 27 ms, then
at 250 again once keys were pressed in the window: Inactive Sleep Time (25 ms a frame while the window is in the
background, the game's rule), not a slowdown; the new `the loop's sleep` field says so. With the new lines the
monitor's 17 frames a second would have been told apart: the same settings on a 4090 take 4.9 ms of the card a frame at
Brianza_JR, 3.1 of them the sun shadows at 8,192 (0.3 at 4,096); an RTX 3060 has about a quarter of a 4090's speed
for this work, and a much larger scene multiplies the cascades' draws.

### 43.1 Checks

- The lines in the car, at the monitor and in the menus (Brianza_JR, the smoke's profile, windows of 1,920 × 1,080 and
  2,560 × 1,440): the zones add up to the card's time; the rear view's zone takes its view, its sky goes to the sky;
  with `FSAA=16` on the 4090 the line counts one sample, as the screen has.
- The simulation does not change: the harness in float and in double identical to `main` (walls −222.82 and −222.27),
  the smoke's `sim` lines identical to `log_ref_current.txt` at 0 and 2 workers, the smoke in the rain identical to
  `main`'s `rfpc.exe`.
- Cost, frames per second (median of the passes; each pass the mean of its blocks after the first three):
  - a full-load race in a window of 1,920 × 1,080 (the smoke's series, 9 AI cars, the cockpit and its mirror, the PC's
    defaults; 40,000 frames, 6 passes each): `main` 710.3 (669.7 to 737.7), the branch 723.9 (568.7 to 798.3); the
    card 1.382 against 1.391 ms a frame;
  - the same with the tester's settings (`~Dynamic Shadow Map Size="8192"`, `~Sky Cloud Steps="128"`; 20,000 frames,
    4 passes each): `main` 218.1 (204.7 to 223.3), the branch 214.0 (208.3 to 216.4); the card 4.597 (4.476 to 4.790)
    against 4.675 ms (4.607 to 4.764);
  - the smoke (`Headless`, `steps=1`, 20,000 frames, 5 passes each): 14.3 against 14.4 s (14.2 to 14.5, 14.3 to 14.6),
    its second block 1,962.7 (1,904.3 to 1,986.0) against 1,930.7 frames a second (1,901.6 to 1,970.0); its `sim` lines
    identical in every pass;
  - before the sample, with the marks on every frame (the race, 2 passes): 738.2 against 636.2 and 657.1, the card
    1.318 against 1.475 and 1.501 ms: hence the sample.


### 43.2 The sun shadows' measures (28 November 2026)

A tester's RTX 3060 at 2,560 × 1,440 ran Bryce Canyon at 36 to 50 frames a second, 500 without `~Dynamic Shadows`
(`PORTING.md`, "The cascades kept and the reading once a visible pixel"). The lines now say where the shadows' time
goes, without any test word (the RTX 4090 at 2,560 × 1,440, the tester's session at the monitor, 19:00, time scale 10):

```
perf monitor: 856.4 fps, a frame 1.17 ms (longest 1.8); the steps 0.00 ms (player 0.00, AI 0.00, 0 AI cars); the menus and the drawing 1.01 ms on the processor (of which its wait for the graphics card 0.01), the swap 0.16 ms, the loop's sleep 0.00 ms (0% of the frames without the focus); the graphics card 0.81 ms (longest 1.6): sun shadows 0.14 (cascades 0.06 0.02 0.02 0.01 0.02, the cars' cover maps 0.00), the main view 0.18 (its depth prepass 0.03; the shadows' reading in it 0.06, its probe's 3 pass(es)), sky and clouds 0.43, rear view 0.01, reflections 0.00, the rest 0.05; drawn a frame: 7.0 cars, 1035 track batches, 1606 draw calls
```

- **`sun shadows`**: the cascades one by one (`GFX_ZONE_CASCADE0` + k, the backend's zone of each cascade's pass: a
  cascade drawn whole costs its fixed casters, a kept one only what moved), then the cars' cover maps (`GFX_ZONE_COVER`,
  the rain's);
- **`the main view`**: its 3D (`race_draw.c` `view_draw`, `GFX_ZONE_VIEW`; its sky goes to the sky) with its depth prepass
  (`GFX_ZONE_PREPASS`); **`the shadows' reading in it`**: the time of the probe (`vk_frame_prepass.c` `probe_pass`, every 2 s on a
  frame of the zones' sample: a pass of its own reads the cascades once for each pixel the prepass holds, as the lit
  programs do), per pass, and how many passes the period had (0: none, the prepass not made: multisampled screen,
  `DepthPrepass=0`, the sun under the horizon); the lit programs' own reading costs that and the covered fragments the
  prepass cannot tell (an alpha-tested or blended draw's);
- **`of which its wait for the graphics card`**: the processor's time in `vkWaitForFences` (a frame's slot two frames
  back, a flush), inside its drawing's time: the drawing less it is the processor's own work;
- **`prof vk: the depth prepass: ...`** (with the other `prof vk` lines): the screen passes with a 3D view, how many had
  their prepass drawn and its draws on average, how many a blended draw writing the depth stopped, the lit draws of
  those passes and how many of them took the prepass's word (Bryce Canyon at the monitor, a run of the measures: 2,103
  passes, 2,103 drawn, 156 draws each, none stopped; 596,283 of 602,259 lit draws reading it).

The test tools of these measures (port tools; nothing changes without them):
- `perfspan=T0,T1,...` and `perfquit` (`main_perf.c` `perf_span_take`): a `perf span` line for the driving and monitor frames
  whose session clock is in each span (with `steps=1` the same frames in every run; the zones of every frame with
  rfpc's test option `ZoneEveryFrame=1`), the program ended after the last;
- `camseq=T:V,...`: the camera V (`camfix`'s numbers) at the session's clock T, in the car or at the monitor
  (`tomonitor=T`: the car in its garage, the tester's case);
- `sunread=0`: the cascades drawn but not read (the reading's cost by difference);
- `opt=Dynamic_Shadows=0`: the frame without them.

With `steps=1` the game's time goes 1/60 s a frame whatever the frame rate, so the sun turns as at 60 frames a second
and the kept cascades are called back as often as for a player at 60 frames a second (more often than at a higher rate).

### 43.3 The measure of the passes (8 December 2026)

The main view's line now names its parts, the card's time of each (the `perf drive`, `perf monitor` and `perf span`
lines; the zones of `gfx.h`, `GFX_ZONE_V_*`, opened around their draws in `track_draw.c` and `splash.c`, never in the
mirror, a reflection's view or the wet ground's own view of the scene; the RTX 4090, the bench's rain in the cockpit at
1,920 × 1,080):

```
the main view 1.19 (its depth prepass 0.03, its ambient occlusion 0.23; the shadows' reading in it 0.07, its probe's 2 pass(es); its opaque scene 0.33, its cars 0.22, its blended 0.13, the splashes' veil 0.06, the splashes 0.00, the spray 0.07, the rain's streaks 0.11, the drips 0.00, its other draws 0.00)
```

- **`its opaque scene`**: the track's and the crews' opaque draws (in the rain the wet ground's reflections march in
  them, `~Wet Reflections`); **`its cars`**: the cars' draws past the scene; **`its blended`**: the scene's blended
  draws (glass, fences, the track's alpha);
- **`the splashes' veil`** (`~Rain Splash Veil`: its depth copy and its quad), **`the splashes`** (the crowns and
  their mist about the camera, `~Rain Splashes`), **`the spray`** (the cars' drops, `~Spray Drops`), **`the rain's
  streaks`** (`~Rain Streaks`), **`the drips`** (`~Rain Car Drips`);
- **`its other draws`**: what the main view's zone holds past those (its other passes).

The parts and the main view's prepass, ambient occlusion and other draws add up to `the main view`.

**The bench** (`tools/perf_bench.py`, its docstring): one race at Brianza_JR for each scene (`dry`: `weather=0
wseed=3`; `rain`: `wsteps=0.88 wseed=7`; `night`: `weather=0 starttime=1320 wseed=3`: the sky's seed fixed, the same
clouds in every run), each run on a fresh copy of a frozen profile (the port's caches empty: a first visit), `steps=1` (the same frames in every run), the test pilot driving the player's car
among the series' AI cars, three views in turn (`camseq`: the cockpit, the TV cockpit, the trackside cameras following
the car closely among the others and their spray), a `perf span` line for each (`perfspan`, `ZoneEveryFrame=1`: the
zones of every frame), then `perfquit`. The window stays at 1,280 × 720 and the definitions measured are drawn by the
render scale (§43.4): 1.5 is 1,920 × 1,080, 2 is 2,560 × 1,440, 3 is 3,840 × 2,160; `FSAA` 0, 4 and 8 samples. The
table gives each run's and view's frames a second, its frame, the processor's part (the frame less its wait for the
card), the card's time and every pass, then the longest frame of the driving (each `perf drive` block's, the first
visit's pipelines included) and the `prof vk: pipelines:` line. The copied profile's `Inactive Sleep Time` is `-1`:
a window without the focus does not sleep 25 ms a frame (the game's rule), and its clocks stay up.

The timestamps are written outside `Headless` too: every bench run is a window, its spans carry the card's zones.

**Test options** (rfpc's, nothing changes without them):

- `ColdShaders=1` (`vk_prog.c`): every shader module carries a word of the run (an `OpSourceExtension` before its
  debug instructions, SPIR-V's logical layout), which changes nothing it computes: the driver's own cache of compiled
  shaders then knows none of them, and each pipeline is compiled as on a player's first visit with a new driver
  (`perf_bench.py --cold`);
- the processors' mask: `perf_bench.py --affinity 0xF0000` starts rfpc through `start /affinity` (four E-cores of the
  i9-13900KS); the game's worker threads then count the processors of its mask (`thread_core_count`), not the
  machine's;
- `PipelineLog=1` (`vk_prog.c`): each program compiled from its GLSL and each pipeline a draw waited for (made by the
  draw itself, taken back from the threads' queue, or waited for while a thread made it), with its time, its
  program's signature and its key, in the log (what a stutter of the first visit was);
- `perf_bench.py --opt Name=V` (a port choice, `~Name`, through `rfvita_options.ini`), `--ini Name=V` (an rfpc option,
  `--Name V`), `--shots` (one screenshot of each view at a fixed frame, the test word `shotat=<frame>`, copied beside
  the results: the pictures of a choice compared at the same instant).

**The cost model** (`tools/perf_model.py`, its docstring: the method, every figure and its source). It takes the
passes measured on the RTX 4090 and predicts them for an RTX 5070 (4K, 8 samples, from the 4K runs) and for the
smallest Vulkan 1.3 iGPU, the Intel UHD Graphics 610 of the 15 W Celeron and Pentium of 2018 to 2020 (1,080p at render
scales 1, 0.75 and 0.5, from the 1,080p runs): each pass has its limiter (compute, fill, texture or bandwidth) and
the ratio of the two cards' published peaks for it, or the ratio of a published bench's scores (3DMark Time Spy
Graphics, Time Spy Extreme Graphics) when that is larger, times a written margin (1.10 for the 5070, 1.25 for the
iGPU). The processor's part is predicted from a run on four E-cores times the published single-thread ratio of the
target's processor (Celeron 4205U). Its figures are predictions, never measures: `perf_bench.py --out <folder>
--again --model` prints them after the measures.

### 43.4 The render scale (8 December 2026)

`RenderScale` (rfpc.ini or `--RenderScale`; `plat_pc_input.c` `pc_render_scale`): the surface the game draws on is
the window's pixels times this scale, 0.25 to 4 (1 by default: the window's pixels, as before; the launcher's
Graphics page sets it from 0.5 to 2 with its presets, §73); the frame is copied to
the window with a linear filter when the sizes differ (`vk_frame.c` `swapchain_blit`, nearest when they are equal),
and the mouse's positions and motions follow the surface's pixels. Above 1 it draws a larger definition than the
window (the bench's 1,080p, 1,440p and 4K in a window of 1,280 × 720; a supersampled picture for a player); below 1 a
smaller one, scaled up to the window (a small graphics card at a large screen's definition). The log says the scale
when it is not 1.

### 43.5 Ambient occlusion at half definition (8 December 2026)

Port choice `~Ambient Occlusion Half` (PC 1, the Vita has no ambient occlusion: `vk_frame_prepass.c`, `vk_prog.c`'s
two passes): the occlusion's measure, its costly pass (the horizons searched about each pixel, `~Ambient Occlusion`),
runs over the screen's size halved on each side, each of its pixels measuring at the screen's pixel twice its own;
its blur, at every pixel of the screen, takes the 4 × 4 measures about its own place, each weighted by how near the
point it was measured at lies to the pixel's plane (a bilateral upsampling by the depths: Bavoil and Sainz,
"Image-Space Horizon-Based Ambient Occlusion", ShaderX7, 2009; McGuire, Mara and Luebke, "Scalable Ambient
Obscurance", HPG 2012). An edge keeps its side: no halo crosses it. At 0 both passes are the screen's, as before.

The RTX 4090, the bench at 1,280 × 720 (`perf_bench.py --shots`, `--opt Ambient_Occlusion_Half=0` then 1): the
occlusion's time 0.13, 0.12 and 0.10 ms in the dry (cockpit, TV, trackside), 0.04, 0.08 and 0.05 ms at half; in the
rain 0.11, 0.13, 0.09 ms, then 0.06, 0.06, 0.04 ms; at 1,920 × 1,080 in the rain 0.23 ms, then 0.10 ms. The pictures
at the same frame differ by 0.3 to 0.8 of 255 on average (the JPEG's own noise), a few pixels of the suspension's arms
by up to 34: nothing seen side by side, so the PC's value is the new one.

### 43.6 Every pipeline prepared at the load (8 December 2026)

A pipeline (a program with its blending, its depth, its samples, its picture's format and its vertex) is compiled by
the driver the first time a draw needs it: on the RTX 4090 a track's program takes 300 to 340 ms, the rain's effects
40 to 100 ms. Before, the background threads (`PipelinesAhead`, §32) made at a load only the keys a former run had
seen (`run/cache/pipekeys.bin`, by program signature), and wrote those keys only at the program's end. The tester's
logs of 7 December showed why the first visit of a track or of the rain paid everything during the race: `log_2`
(Brianza Oval in the rain, first visit) was ended without its shutdown, so its 58 new keys were never written; `log_1`
(Montréal in the rain) started with 50 keys known, all of programs of other tracks and of the dry look (another
signature each), so none of them was a program it loaded, and its 67 pipelines (4.9 s) were made by the draws, one
frame of 4 s. The line's "keys known" counts the file's keys and those learnt during the run.

Now:

- **each material gives its pipelines while it loads** (`shaders.c` `material_prepare`, at its program's resolution;
  `gfx_prog_prepare`): its program, its program with the omni lights and its headlights' projection when `~Beam Light`
  draws it, with its layout and its own blending, for the two pictures the world is drawn into (the screen's, with its
  samples and the HDR format of `~Tone Mapping`; the world's target of one sample, the rear view's and the wet look's
  view); a car's skinned program likewise (`shader_skin_ready`); the sky's dome too, its dynamic sky's or light sky's
  program with the dome's arrays (`track_sky.c`, `shaders.c` `shader_sky_dome_prepare`);
- **the windscreen's water** (`~Rain Windscreen`, `vk_frame_rain.c` `glass_over_prepare`): its programs compiled and
  its key given for both pictures at each load's end (`vkg_prog_prepared_wait`), before the rain's first glass;
- **the effects' programs** (the rain, the splashes and spray, the beams in the air, the veil, the drops on the lens,
  on the mirror and leaving the cars) give theirs with their three blendings (`shaders_effects_prepare`);
- **the threads are the processor's less one**, eight at most (they were one); the track's load and the field's
  (`main.c` after the track and its first session, `spin_load.c` after planting the field) wait for them at their end
  (`gfx_prog_prepared_wait`): the load is a little longer, the race has nothing left to compile;
- **the keys and the pipeline cache are written during the run**, 2 s after the last pipeline a draw made
  (`vk_prog_frame_end`): a run ended without its shutdown keeps what it learnt;
- the line `prof vk: pipelines:` says the pipelines the loads gave, the threads and the time the loads' ends waited.

Nothing drawn changes: the same pipelines, made earlier. The Vita has no pipeline (vitaGL): its `gfx_prog_prepare`
does nothing.

The bench's first visit (`perf_bench.py`, caches empty, `ColdShaders=1` not needed: each program's SPIR-V was new to
the driver; `PipelineLog=1`), the longest frame of the driving, RTX 4090 at 1,920 × 1,080: dry 3,223 ms before,
29.4 ms after; rain 418 ms, 33.6 ms; night 3,832 ms, 24.3 ms. What stays is the race's first frames' own work (the
steps' first frame, the card's first frame of the lights); the pipelines a draw still makes (13 or 14 in a run,
57 to 94 ms in all, none above 37 ms: the sun cascades' cut depth, the 2D screens', a few blended materials) are made
before the driving or inside frames under 50 ms; the loads' ends wait 0.1 to 0.2 s for the threads.

### 43.7 The cards refused, explained (8 December 2026)

A card the renderer cannot use is said in `log.txt` with its name, its Vulkan version and its driver's number, the
reason, and what to do (`vk_core.c` `card_refused`, `features_needed`):

- its driver gives Vulkan 1.2 or older: update the graphics driver; a card whose maker gives no Vulkan 1.3 driver
  cannot run the PC version;
- no `VK_KHR_swapchain`, or no queue that both draws and shows on the window (a screen plugged into another card);
- a feature the renderer needs, each one it lacks by its Vulkan name (`textureCompressionBC`, `samplerAnisotropy`,
  `bufferDeviceAddress`, `descriptorIndexing` and its three bindings, `dynamicRendering`, `synchronization2`);
- no Vulkan loader (`vulkan-1.dll`), or a loader older than 1.3: install or update the graphics driver.

The message box says it in one sentence (`pc_gfx_refusal`), then "Update the graphics driver, then start again.
run/log.txt says more." (it was "Vulkan could not be initialised (see run/log.txt).").

### 43.8 The track's merged draws grow with the frame (8 December 2026)

The track's visible stretches of the lots of one material are copied one after the other into a list of indices and
drawn by one draw (`track_draw.c` `run_reserve`; three lists in turn, the card reading the two others). The list had
the Vita's fixed room, 160 Ki indices, and a stretch past it is drawn on its own. At Brianza_JR with the bench's field
a frame asks up to 1.23 million indices: on `main` the list was full at every frame (the `prof track` line: "run list
peak 163839 of 163840"), and 42,000 to 275,000 stretches a measure were drawn one by one.

Port choice `~Lot Run List` (Vita 160: the fixed room, in thousands of indices; PC 0): at 0 the list a frame starts
with is made as large as the most a frame asked for, a quarter more, in whole 64 Ki indices (`run_room_fit`: the slot
coming round takes a new block, its old one freed once the card is done with it, three frames back); the `prof track`
line says what a frame asked at most. The same triangles in the same order, in fewer draws: the bench's pictures at
the same frame are the same as `main`'s (0 pixels in the dry and at night; the rain's few pixels at one level are its
own noise, `main` against itself gives as many). On the bench (RTX 4090, 1,280 × 720, FSAA 8, `--shots`) the list
grows to 1.0 to 1.5 million indices in the first frames and is never full after them; the draw calls a frame fall from
3,365 to 3,175 in the dry's cockpit (from 5,248 to 4,975 in the rain's), the processor's time a frame from 2.87 to
2.76 ms (the rain's from 4.77 to 4.72 ms). A growth costs no long frame: the bench's longest frames are the same with
the list held at 160 (`--opt Lot_Run_List=160`: 41.7 and 40.6 ms in the rain's first seconds, 37.9 and 44.9 ms grown,
`main` 39.0 and 38.8 ms: the race's first frames' own work).

### 43.9 The sky after the scene (8 December 2026)

The game draws the sky first, under everything. The port's dynamic sky marches its clouds at each of its pixels, so on
`main` the march ran over the whole view, the cockpit and the cars included: at 3,440 × 1,440 with FSAA 8 its pass
took 0.9 to 1.4 ms at the PC's values and 2.1 to 2.9 ms at 256 steps (`~Sky Cloud Steps`). Port choice `~Sky After The
Scene` (PC 1; Vita 0, whose tiles already leave out what their own draws cover): the sky's buckets (the dome, the
clouds' layers, the horizon's scenery) are drawn after the opaque scene and the cars, in the state the view gave them
first (no light, no depth written, no culling, no blending, the test "less or equal"), each of their pixels at the far
plane (`gfx_depth_far`: the viewport's depth range held at 1, `vk_state.depth_far`, the Vita's `glDepthRangef`; the
next `gfx_view_3d` ends it). They land on the samples nothing covered, where they were seen before; an opaque draw
never blends with what is under it, so the picture is the same, and the clouds' march runs only where the sky shows
(`track_draw.c` `sky_after_scene`). At 0 the sky is drawn first, as the game.

The RTX 4090 at 3,440 × 1,440, FSAA 8, the PC's values (`perf_bench.py --window 1280x536 --scales 2.6875`), the sky's
pass in the dry 0.20, 0.92 and 1.12 ms (cockpit, TV, trackside) before, 0.06, 0.41 and 0.44 ms after; in the rain
1.40, 1.02 and 1.36 ms, then 0.32, 0.31 and 0.34 ms. The pictures at 1,280 × 720 are the same as `main`'s (0 pixels
in the dry and at night, the rain's own noise of a level in 0.05 to 0.07 % of its pixels).

### 43.10 The clouds' shadow map prepared at the load (8 December 2026)

After "Every pipeline prepared at the load", the costliest pipeline a draw still made in the bench's races was the
clouds' shadow map's (`~Cloud Shadows`: the sky's kind 2 drawn into a render target of one sample and no depth, its
format the target's), 36 to 39 ms on the RTX 4090 in the first second of the driving, a frame of 50 ms in the dry at
3,440 × 1,440. `gfx_prog_prepare_target` (new in `gfx.h`) gives a program's pipeline for its draws into a render
target of `gfx_target_create`'s flags (`vkg_prog_prepare_target`: one sample, the target's colour format, its depth or
none); the track's load gives the map's (`sky_weather.c` `sky_cloud_shadow_prepare`, `shaders.c`
`shader_sky_target_prepare`) after the dome's. The Vita and the null renderer have no pipeline: theirs does nothing.

The bench's first visit (caches empty) at 3,440 × 1,440, FSAA 8: the pipelines made by the draws 15 (87.5 to 90.7 ms on
the main thread) before, 14 (43 to 53 ms) after, none above 11 ms; the longest frame of the driving at the PC's
values 50.1 ms in the dry before, 41.5 ms after. What stays in the first frames is the race's own first work (about
40 ms at 1,280 × 720 on `main` as on the branch).

### 43.11 The rain's part words kept by the processor (8 December 2026)

The rain over a car's parts (`~Rain Car Wetness`, `~Rain Windscreen`) gives each part a block of twelve words in the
frame's arena (`vk_frame_rain.c` `vkg_rain_part`, `vkg_rain_part_cover`, `vkg_rain_glass_part`), which the card reads.
The arena is the card's memory mapped for the processor (resizable BAR, write-combined): written fast, read slowly,
each read waiting for the bus. The draws after a car's part read the block's flags back (`glass_over_arm`,
`rain_over_arm`): a sampling of the main thread in the rain found 3.6 to 3.8 % of its time in `glass_over_arm` alone.
The words are now kept in a copy as they are written (`rain_part_word`) and read there; the card gets the same words.

At Maximum, 3,440 × 1,440, FSAA 8, in the rain (the same build without the copy, then with it): the processor's time
a frame 5.85 → 5.57 ms in the cockpit, 4.51 → 4.49 ms in the TV cockpit, 3.56 → 3.58 ms trackside. The frames a second
stay within the runs' own spread (the card's time moves by as much from one run to the next): a small gain, where the
cars' parts fill the view.

### 43.12 The cheaper versions of the effects (8 December 2026)

Three port choices give the launcher's lower presets cheaper versions of the costliest effects, each from a published
technique. Their PC value is the full effect, the picture of `main`; the Vita keeps its drawing as it was.

- **`~Sky Cloud Definition`** (1 full, 2 half, 4 a quarter; PC 1, Vita 1: the Vita has no march; `sky_picture.c`):
  the dynamic sky's march (its program unchanged: the same volumetric clouds, the same atmosphere) made at half or a
  quarter of the main view's width and height, in a picture of its own drawn before the view (`track_draw.c`
  `sky_picture_view`: the view's lens, camera and fog, the dome alone), then laid on the dome by the dome's own meshes
  (the sky's kind 15), each pixel the bilinear mean of the four texels about it. The dome is drawn after the scene
  (`~Sky After The Scene`), so the scene's edges keep the screen's definition: only the sky inside them is softer
  (Schneider and Vos, "The real-time volumetric cloudscapes of Horizon: Zero Dawn", SIGGRAPH 2015: clouds at a
  quarter of the resolution). The picture covers the whole view: in a cockpit the march also runs over sky the scene
  hides, at a quarter or a sixteenth of the pixels.
- **`~Rain Splash Definition`** (1 full, 2 half; PC 1, Vita 1: drawn as 1; `splash_half.c`): the splashes, the spray
  and their veil drawn into a picture of half the main view's width and height with one sample, cleared to nothing,
  their light premultiplied by their coverage, each quad tested against the screen's depth at the pixel its texel
  stands for (the sky's kinds 12 and 13), then laid over the view (kind 14): each pixel takes the four texels about it
  by their bilinear weights when their depths are all near its own (a tenth of its distance), else the one whose depth
  is nearest, so that a car's or a wall's edge keeps the splashes on its own side (Cantlay, "High-Speed, Off-Screen
  Particles", GPU Gems 3, 2007, chapter 23; Jansen and Bavoil, "Fast rendering of opacity-mapped particles using
  DirectX 11 tessellation and mixed resolutions", NVIDIA, 2011).
- **`~Wet Reflection Steps`** (28 full, 14 half, 7 a quarter, 0 the full march; PC 28, Vita 0: the Vita has no march;
  `vk_prog_glsl.c` `put_wet_march`): the wet ground's march along the reflected ray in the last picture (`~Wet
  Reflections`, 28 steps whose length grows by a fixed ratio g) takes every second or fourth of the same steps (the
  k-th step's place t' = g^k t + a (g^k − 1) / (g − 1)): as far, coarser, its bisection at the hit kept; `~Wet Mirror
  View`'s 24 steps likewise (12, 6).

Each is a row of the launcher's Graphics page (`choices.txt`, the groups "Sky and clouds", "Splashes" and "Rain on the
track"), translated in the 26 languages.

What was measured (RTX 4090, `perf_bench.py`, Brianza_JR, the rain, cockpit, TV cockpit and trackside): at the PC's
values the bench's pictures at 1,280 × 720 are `main`'s (the rain's own noise of one level aside). The presets were
measured as whole sets, at 3,440 × 1,440 and FSAA 8: the card's time a frame 4.70, 4.22 and 4.62 ms at the PC's values;
3.71, 3.25 and 3.54 ms with the medium set (render scale 0.85, `~Sky Cloud Definition` 2 and `~Wet Reflection Steps`
14 among its other values); 2.52, 2.24 and 2.27 ms with the low set (render scale 0.67, the three at 2, 2 and 7). The
very low set (render scale 0.5, FSAA 0, the three at 4, 2 and 7): 1.54, 1.36 and 1.36 ms, the processor's 4.05, 3.15
and 2.72 ms then setting the frame. Not measured: each choice's own cost alone (no run of one choice at a time was
made), and its pictures at 2, 4, 14 or 7 against a reference.

### 43.13 The monsoon, a mixed field and the loads in the bench (8 December 2026)

The author's journal of 8 December (the RTX 4090 at 3,440 × 1,440, FSAA 8, Maximum, the monsoon, 9 AI cars) showed
115 frames a second where the bench's rain gave 155: the spray up to 7.2 ms of the card a frame (4.2 to 4.5 ms in most
blocks), the processor's drawing 4.2 ms, and the longest frames of 143 ms to 1.57 s each time an opponent's sounds were
read during the session (§43.14). The bench (`tools/perf_bench.py`, its docstring) measures that weather and that
kind of field too:

- the scene **`monsoon`** (`weather=3 wseed=7`: the game's Monsoon from the start, the rain at 0.80, the same clouds in
  every run);
- **`--opponents N`** (the race's AI cars), **`--rfm FILE`** (the series), **`--veh FILE`** (the player's car in it):
  `--rfm ANY_DEV_ONLY.rfm --opponents 19` is a field of 19 cars of 9 sound banks, each with its own models;
- the table's line **`loads:`**: the track's load, the cars' models' (the `texture cache:` line), the sound banks read
  before the first driving block and after it, and the frames above 50 ms of the driving;
- the journal's line **`perf long:`** (`main_drive.c` `drive_long_frame`, three a block at most): a driving frame
  above 50 ms end to end, with the session's clock and its parts (the time before its steps, the steps, the drawing,
  the swap), so that a stutter is named where it happened.

The cost model (`tools/perf_model.py`, model version 2) also predicts the **Radeon 780M** of the ROG Ally X at 1,080p,
from the bench's runs at render scale 1.5 without anti-aliasing (the presets' values run on the RTX 4090): 4.15 TFLOPS,
86.4 Gpixel/s, 129.6 Gtexel/s, 120 GB/s shared with the processor, Time Spy Graphics 2,800 in the Ally X's
"Performance" mode, a margin of 1.25 (its docstring: every figure and its source). Its card's part only: the
processor's is not predicted (no published ratio of the Z1 Extreme to the i9-13900KS was taken).

### 43.14 No load during the race (8 December 2026)

The game reads an AI car's sounds (its bank, `.sfx`, and the WAV files it names) the first time that car sounds: in a
race on the grid at its first frame, in a practice or a qualifying when it leaves its garage. The files are read and
decoded on the main thread (`sound.c` `veh_load`, `audio.c` `audio_sample`), each bank tens of MiB: in the author's
journal a frame of 231 ms for a bank of 37 MiB, 143 ms for 23 MiB, 599 ms for 34 MiB, 1.57 s for another, each in the
middle of the session.

**`~Opponent Sounds At The Load`** (PC 1, Vita 0; `port.h`): when the session's field is set (`race.c` `start_field`,
`race_sound.c` `field_sounds_prepare`), each AI car's bank is read as the car's first sound will read it, on copies of
the game's distance groups and of `default.sfx`'s tables (`sound.c` `sound_other_prepare`: nothing of the run's state
changes); the files its views name (the inside view's left out with `~Lazy Inside Sounds`), less those already in the
sound system's cache, are decoded at once on the worker threads (the processor's less one, eight at most:
`sound_others_read`; `audio.c` `audio_samples_read`), then taken into the cache in the list's order. The banks are
still made when each car first sounds, in the same order as before, and find their files in the cache: the same
samples, the same tables, the same voices. With `~Opponent Sound Banks` above 0 (the Vita's one bank) nothing is read
ahead: that choice keeps only the banks that sound. The line:

```
sound: the field's sounds read with the session (~Opponent Sounds At The Load): 19 car(s), 178 samples read (77110 KiB, 0 not read) in 10 ms on 9 thread(s)
```

Measured (the bench's mixed field, 19 AI cars of 9 banks, the files in the system's cache): the 178 samples (75 MiB)
in 10 ms on 9 threads at the field's load; before, the 9 banks were read on the main thread at the race's first frame,
one after the other. A race on the grid hid it (every car sounds at once, before the presentation); a practice paid it
in the middle of the driving, as in the author's journal: there nothing is read any more once the session runs.

What stays above 50 ms in the bench: the first frames of the pre-race presentation at a first visit (the session's
clock 0.05 to 0.08 s, the drawing 55 to 170 ms on the processor, on `main` as on the branch; no pipeline made there:
`PipelineLog=1` shows them all in 0.0 ms). Not named yet (ROADMAP, "The drawing's remaining costs").

### 43.15 The splashes in a picture of one sample (8 December 2026)

At FSAA 8 each layer of the splashes, the spray and their veil is blended into the screen's eight samples a pixel. A
soft mist needs no anti-aliasing: **`~Rain Splash One Sample`** (`splash_half.c`; PC 0, Vita 0: the Vita has one
sample) draws them, at `~Rain Splash Definition` 1 on a screen of several samples (`gfx_screen_samples`), into the
picture of `~Rain Splash Definition` 2 (§43.12) at the view's own width and height and one sample, tested against the
screen's depth, then laid over the view once a pixel (each pixel its own texel: the kind 14's nearest path), the
technique of the off-screen particles at full definition (Cantlay, "High-Speed, Off-Screen Particles", GPU Gems 3,
2007, chapter 23).

It is left off on the PC: its picture is not the screen's, nor faster.

- **The picture** (the bench's shots at 1,280 × 720, FSAA 8, Maximum, the same frame of each run; `main` against
  the choice on; `wt/perf2_work/sbs_onesample`): in the dry 0 to 2 % of the pixels differ by one level of 255; in the
  rain and the monsoon 23 to 78 %, most by one or two levels (their means 1.05 to 1.74), up to 61 levels in the
  cockpit's spray of the car ahead and 18 in the TV view's, every difference above 8 levels (0 to 1.4 % of the
  pixels) brighter. The dense mist is brighter: its many faint layers are summed in the picture's RGBA16F (10 bits of
  mantissa), in the screen's R11G11B10F (6 bits) without it, where each faint layer's light is rounded away. The same
  rounding cannot be had in a picture summed from nothing.
- **The time** (3,440 × 1,440, FSAA 8, Maximum, the monsoon, the card's time a frame, cockpit, TV cockpit, trackside):
  6.60, 6.35 and 5.57 ms on `main`, 6.71, 6.51 and 5.35 ms with the choice; the spray 0.36, 0.38, 0.69 ms then 0.36,
  0.41, 0.38 ms, the splashes (with the picture's laying) 0.09, 0.32, 0.00 then 0.21, 0.41, 0.07 ms.

**Tried and left too, the splashes worked out ahead**: the main view's lanes of the splashes' work (`splash.c`) put to
the worker threads at the view's start, with a copy of what the rain's drawing gives them, while the drawing thread
draws the scene, merged when the frame is the same. The pictures were `main`'s (0 to 0.08 % of the pixels by one
level, the rain's own noise from one run to the next), but the processor's time a frame grew (cockpit, TV, trackside:
5.97, 5.12 and 3.61 ms on `main`, 6.16, 5.45 and 4.01 ms with it): the threads woke later than the drawing reached the
splashes, which then waited for them.

### 43.16 The rest and its other draws named (8 December 2026)

The `perf drive` line's `the rest` and the main view's `its other draws` held what no zone named. Three zones more
(`gfx.h`):

- **`its headlights' beams`** (`GFX_ZONE_V_BEAMS`, `track_draw.c` `view_beams`): the headlights' beams on the view's
  surfaces (`lights.c` `lights_view_pass`), a part of the main view;
- **`the beams in the air and the copies`** (`GFX_ZONE_COPIES`, `race_draw.c` after the views): the beams in the air
  (`~Beam In Air`), the view's copies for the next frame's wet reflections and the drops on the screen;
- **`the interface`** (`GFX_ZONE_HUD`, after the world's picture): the HUD, the virtual mirrors, the dials' 2D, to the
  frame's end.

`the rest` is now only what a frame draws before its first zone (`vk_frame.c` `frame_open`: each frame starts in it;
the zone of the frame before stayed open there before): its uploads, the game's shadows' maps, the clears; `its other
draws`, the view's clear and the occlusion's tests. The rear view's column held the copies before: at Maximum in the
monsoon's cockpit (3,440 × 1,440, FSAA 8) 0.11 ms before, 0.03 ms now, with the copies 0.15 ms and the interface
0.07 ms beside it; `the rest` 0.30 ms before, 0.20 ms now.

A zone's mark waits for the work before it (§43.3): in play only one frame in 0.25 s carries marks; the bench's
`ZoneEveryFrame=1` puts them in every frame, where the three zones more cost the card up to 0.15 ms a frame at
Maximum. Without them (`--ini ZoneEveryFrame=0`, 3,440 × 1,440, FSAA 8, Maximum, the monsoon) `main` and the branch
draw alike: 146.2, 152.8 and 173.4 frames a second on `main` (cockpit, TV cockpit, trackside), 145.8, 151.8 and 173.6
on the branch.

### 43.17 The processor's time by function (8 December 2026)

The `perf` lines say how long the drawing takes on the processor, not where. **`SampleEvery=N`** (an `rfpc.ini` test
option, milliseconds; off by default; `plat_pc_sample.c`) starts a thread that, every N ms, stops the main thread and
each thread made by `thread_create` (`SuspendThread`), reads where it is and unwinds the calls that led there with the
x64 unwind tables every module carries (`RtlLookupFunctionEntry`, `RtlVirtualUnwind`: no frame pointer needed), then
lets it go on; nothing that takes a lock runs while a thread is stopped. Each sample is counted for the perf span then
open (`plat.h` `plat_profile_span`, given by `main_perf.c` at each span of the test word `perfspan`) and for the
thread's name: each function's own samples (the thread was in it), its total (in it or in a function it called) and
its "charged" samples (the first function of `rfpc.exe` on the stack: a system or driver call charged to the port's
caller). At the program's end the counts are written to `log.txt` by span and by thread, each address named by the
build's `rfpc.pdb` through the system's `dbghelp.dll`:

```
sample: span 13.00-23.00 s, main: 3270 samples (every 1 ms); by function, its total (with its calls) and its own time, in % of the samples:
sample:   total  24.4  own   0.2  frame_open
sample:   total  19.2  own   0.2  splash_draw
```

The bench takes it as `--ini SampleEvery=1`; a sampled run is a little slower (the stops), never used for the frame
rates. The Vita's `plat_profile_span` does nothing.

What it named in the author's monsoon (GTPC v1 by Virtua LM, Barcelona_GP, 9 AI cars, the RTX 4090 and an i9-13900KS
at 3,440 × 1,440, FSAA 8, Maximum, the cockpit; `main` 94567ebb, the processor 10.1 ms a frame): `splash_draw` 30 % of
the main thread, of which 22.7 % waiting in `jobs_run` for the splashes' lanes (§43.18); the cars' drawing 20.5 %; the
sun's shadows 17.4 %; the headlights' beams on the surfaces 12.8 %; the wait for the card in `frame_open` 11.3 %; own
time spread thin: the clock `thread_now_us` 5.3 % (§43.20), `memcpy` 6.3 %, the pipelines' table `slot_of` 2.8 %. At
the race's start (the session's clock 0 to 0.5 s): the safety car's model loaded at the first tick of the race
(`ai_formation.c` `sc_setup`, `spin_load_body`, with its rain exposure: 38 % of 3.9 s) and the field's vehicles found
folder by folder (`ai_field.c` `bot_make`, `veh_for`, `fsutil.c` `find_ci`: 16 %), before the presentation.

### 43.18 The splashes' work on every core (8 December 2026)

`~Rain Splash Workers` -1 gave the splashes (`splash.c` `splash_field`) the caller and four workers at most, each a
fixed share of the field's 128 units (32 bands of diameters, 4 slices of each band's rows: unit k to lane k modulo
the lanes), the same partition at every frame so that the quads, their order and the caches' notes are the same
whatever the count. On the author's machine (32 logical processors) the drawing thread waited for its four workers 2.3
ms a frame in the monsoon's cockpit: the shares are uneven (the units near the camera hold most impacts).

Now the units are **taken as the threads come** (`jobs.c` `jobs_run_lanes`: the items handed out in their order, each
thread told its lane, so that a thread's items come in increasing order), by the machine's cores but one, twelve at
most (`SP_LANES`), and their results are put back **in the order of the fixed shares** (the canonical order: the
units of lane 0, then those of lane 1..., the lanes of the old partition: the caller and, with -1, the cores but one,
four at most, else the count, eight at most):

- each unit's quads are noted with their lane and place (`SpUnit`) and copied into the frame's buffer in that order,
  up to the budget (`~Rain Splash Budget`): a lane that reaches the budget misses only units that come after it in
  that order too;
- the caches' cells a unit found missing (the ground's and the water's: the lanes read the caches only) are noted per
  unit, as read (`tc_get`, `pond_near`: the value, not only the place), and kept by the drawing thread after the lanes
  in the same order, each canonical share's first `SP_MISS` notes, a cell noted twice in a row once (`caches_fill`):
  the caches hold what the fixed shares left there, so the next frame reads the same cells;
- the spray's parcels (`spray_drops`) are cut into 64 shares at most, four a thread, taken as they come, each share's
  quads written at its parcels' place.

The pictures: the bench's shots (1,280 × 720, FSAA 8, Maximum, the same frame of each run) are `main`'s in the
trackside views of the rain and the monsoon (0 pixels differ), their TV cockpit views within one level on 184 and 412
pixels (between two runs of `main`: 0 and 412); the cockpit differs where the windscreen's water and an animated
billboard step with the frame's time (`rainfx_glass_frame`: a faster frame rate, other steps; 1.2 % to 1.9 % of the
pixels, two runs of `main` 0.4 %), not the splashes. The time, the author's monsoon (3,440 × 1,440, FSAA 8, Maximum, 9
AI cars; cockpit, TV cockpit, trackside): the processor 10.14, 8.44 and 8.16 ms a frame on `main`, 8.40, 7.56 and 7.72
ms with this change alone; `splash_draw` 30 % of the main thread before, 19.2 % after (its wait in `jobs_run_lanes`
9.7 %).

### 43.19 The rain's exposure of a car on every core (8 December 2026)

`~Rain Car Wetness`'s exposure of a car's model (`rainfx_expo.c`: 256 directions, a 2,048² depth map of the occluding
parts for each, every vertex tried against it; computed at the model's first load, then read from the cache
`rainexp`) took 2.0 to 2.6 s a model of the author's series: its directions were cut into 8 fixed chunks. Now each
direction is one item taken as the threads come (`jobs_run_lanes`), by the machine's cores, 16 at most (`RX_LANES`,
each holding its own map of 16 MiB and its own counts); a vertex's count is a sum over the directions, the same
whichever thread tried which. A triangle's texel computes its barycentric weights only once the signs of their
numerators say it is inside (`rx_tri`: a weight is negative exactly when its numerator's sign is the area's opposite,
none of these quotients being small enough to round to zero): the same texels, the same heights. The caches written
are the same bytes as `main`'s (compared file by file).

Measured (the author's series, the first load of each model): 2.0 to 2.6 s a model on `main`, 1.3 to 1.7 s now; 22
models (19 AI cars) 67.3 s on `main`, 50.6 s now. The safety car's, loaded at the race's first tick (§43.17), 2.5 s
then 1.7 s.

### 43.20 Two small costs of the drawing thread (8 December 2026)

- **The clock** (`plat_pc.c` `thread_now_us`, read thousands of times a frame by the parts' costs of the `prof`
  lines): at the counter's usual 10 MHz its two divisions by the frequency come to one by 10, the same figure (d = q f
  + r gives q 10^6 + r / 10), which the compiler makes a multiplication; other frequencies keep the two divisions.
  Charged to it, 5.3 % of the main thread before, 2.8 % after (the counter's own read stays).
- **The last pipeline** (`vk_prog.c` `vk_pipeline`): most draws ask for the pipeline the draw before them did; its key
  and pipeline are kept and compared first (let go of with the pipelines, `prog_free_gpu`), before the table's hash
  (`slot_of`: 2.8 % of the main thread before, 1.5 % after).

Together with the exposure's divisions (§43.19), the processor's frame in the author's monsoon (9 AI cars; cockpit,
TV cockpit, trackside) 8.41, 7.41 and 7.41 ms before them, 8.06, 6.99 and 7.20 ms after.

### 43.21 The race's first frame: its passes made at the load (8 December 2026)

§43.6 made each material's pipelines at the load. The bench's first visit of the author's monsoon still made 18
pipelines in the race's first frames (203 to 208 ms on the main thread), and the sampling (§43.17) named them: passes
made by their first frame, not by a load:

- **the rain over the parts** of a mod's own shader or of a program lit by no light (`~Rain Car Wetness`,
  `vk_frame_rain.c` `rain_over_arm`): its key (the rain's program, the part's position and its base map's uv pair)
  was first asked by the race's first car drawn wet. Now each material's preparation (`vk_frame_draw.c`
  `vkg_prog_prepare`) gives with its own keys those of the rain over its parts (`rain_over_prepare`: one key for each
  uv pair of its layout and one without, in both pictures; the keys do not name the part's program, so most materials
  give keys already made);
- **the sky's effects** (`~Sky Haze`, `~Lens Flare`, `~Auto Exposure`, `~Sky Grading`, `~Bloom`, `~Glare`): their
  passes (the air, the measure, the exposure, the bloom's pyramid, the glare, and the tone pass that ends them at the
  screen's samples) were made by the first frame with the effects. Now the track's load ends with them
  (`gfx.h` `gfx_post_prepare`, given by `sky_post.c` `sky_post_prepare` with the switches `sky_post_frame` reads;
  `vk_post.c` `vk_post_prepare`, `vk_tone.c` `vk_tone_post_prepare`; the Vita's backend and the null renderer do
  nothing);
- **the windscreen's water** (`~Rain Windscreen`): its passes' programs and pipelines (`vk_glass.c`
  `vk_glass_prepare`) are made at each load's end with its own key (§43.6); its pictures are still made by the first
  frame with water on the glass.

The same pipelines, made earlier: nothing drawn changes. Measured (the first visit, caches empty, `PipelineLog=1`):
the pipelines made by the draws, 18 in 203.5 ms on the main thread before, 12 to 16 in 25.5 to 37.5 ms after (the sun
cascades' cut depth, the basic program's 2D draws, a blended material: none above 8 ms). What stays: the race's first
frame at the session's clock 0.05 s varies from one cold run to the next (16.1 ms in one, 175.7 ms in another, both of
this branch; 127.4 ms on `main`), its drawing waiting for the card's first frames (the card's longest frame of the
first block 368 to 536 ms, on `main` as on the branch); before it, the safety car's model and the field's vehicles
found at the race's first tick (§43.17).

### 43.22 The author's monsoon after this pass (8 December 2026)

The author's scene (GTPC v1 by Virtua LM, `VLM_PTC.rfm`, `LM1983_JollyClub63.veh`; the bench's `--rfm`, `--veh`,
`--pack` on Barcelona_GP, C1_outer apart; 3,440 × 1,440 as a window of 1,280 × 536 at a render scale of 2.6875, FSAA
8, Maximum with the sun's maps of 4,096; the RTX 4090 and an i9-13900KS), frames a second (cockpit, TV cockpit,
trackside), the processor and the card a frame:

| | `main` | this pass |
|---|---|---|
| 9 AI cars | 88.8, 100.6, 81.8; CPU 10.14, 8.44, 8.16 ms; GPU 10.96, 9.91, 12.21 ms | 94.4, 103.6, 84.0; CPU 7.94, 6.84, 7.09 ms; GPU 10.58, 9.64, 11.89 ms |
| 19 AI cars | 69.4, 83.1, 65.3; CPU 14.40, 11.13, 13.79 ms | 77.2, 87.9, 69.7; CPU 12.75, 9.67, 12.71 ms |
| C1_outer, 9 AI cars | 203.8, 216.0, 168.7 | 210.7, 223.8, 173.6 |
| High | 99.9, 104.6, 88.9 | 105.9, 110.5, 89.1 |
| Very low | 153.6, 166.7, 159.8 | 170.7, 193.7, 167.7 |

(19 AI cars, C1_outer, High and Very low measured on the branch before §43.21, which changes only the loads' ends.)

The 165 frames a second asked (6.06 ms for the card and the processor) are not reached at Barcelona: the card's main
view alone takes 6.5 to 9.3 ms there, of which the spray 0.7 to 3.6 ms, the headlights' beams on the surfaces 1.1 to
1.6 ms, the blended draws 0.9 to 1.2 ms. **Tried and left**:

- **the fragments that change nothing discarded** (a blended fragment whose blending leaves the picture as it was:
  alpha 0 over, or no light added) in the splashes' mist and spray, the veil, the headlights' beams on the surfaces
  and in the air, at the programs' end (their derivatives kept): the spray 2.39 then 2.25 ms in the cockpit, 3.62
  then 3.63 ms trackside, within the runs' noise; the pictures the same; the code back to `main`'s;
- the spray in a picture of one sample was measured before (§43.15): 2.61, 0.55 and 2.85 ms with it, the same cost
  as the screen's eight samples: the spray's cost is its program over pixels covered many times, not the samples.

### 43.23 The spray's cost, shape by shape (8 December 2026)

The spray of `~Spray Drops` (`splash.c` `spray_drops`) cost 2.3, 0.7 and 3.6 ms of the card in the author's monsoon
(cockpit, TV cockpit, trackside; 3,440 × 1,440, FSAA 8, Maximum, 9 AI cars). Each of its three shapes left out in
turn (a test switch, not kept), the spray's time:

| | cockpit | TV cockpit | trackside |
|---|---|---|---|
| all three shapes | 2.27 | 0.67 | 3.63 |
| without the few drops (8) | 2.41 | 0.68 | 3.76 |
| without the mist near the eye drawn as streaks (10) | 1.85 | 0.67 | 3.51 |
| without the even cloud of mist (9) | 0.46 | 0.01 | 0.18 |
| shape 9 with its coverage without the noise and exponentials | 2.25 | 0.69 | 4.48 |
| shape 9 with every fragment discarded (nothing covered) | 1.71 | 0.33 | 2.11 |

The mist's even clouds (shape 9) are almost the whole cost, and not by their program: its arithmetic and its four
reads of the noise taken away change nothing, nor did the spray in a program of its own without the splashes' shapes
(the sky's kinds 16 and 17 for a run: 2.29, 0.68, 3.64 ms, its registers no longer the splashes'). Half or more is the
clouds' fragments run and depth tested even with nothing to blend (the discarded line); the rest is the blending of
those they cover. A fragment left with no coverage costs no more discarded than blended (§43.22), and the
samples do not count (a picture of one sample cost the same, §43.15): the cost is the fragments the clouds' quads
cover, layer over layer.

**The faint fragments left out.** Shape 9's fragments discarded when their coverage times the drop's opacity falls below
1/1,024 (a test switch, not kept): the spray 1.92, 0.45 and 2.17 ms instead of 2.29, 0.68 and 3.69. The picture is
not the same: at 1,280 × 720 in the monsoon, trackside, where two runs of `main` give the same picture to the pixel,
14,162 pixels differ (1.5 %), most by one level, 19 by more than eight (15 at most): the faint mist adds up over many
layers. Left: Maximum keeps every fragment, and the lower presets, with fewer drops (`~Spray Drops`), would gain
little from a choice of their own.

**The quads cut to the clouds' shape** were estimated, not made: shape 9's fragments run with nothing to blend cost
1.25, 0.32 and 1.93 ms (the table's discarded line less the spray without shape 9); an octagon around the round
cloud instead of its square leaves out 17 % of the area, about 0.2 and 0.3 ms at most, for twice the vertices and an
index buffer beyond 16 bits (16,000 parcels of 8 corners). **The spray at a lower definition** (its own picture at
half the screen's size, then laid over it) would cut the fragments by four, but the mist's edges against the cars
would change at Maximum: a lower preset's choice, not made in this pass.

### 43.24 The safety car with the field, the field's folders read once (8 December 2026)

Before the pre-race presentation, the race's first tick loaded the safety car's model (`ai_formation.c` `sc_setup`,
`spin_load_body`: 1.0 to 1.7 s with its rain exposure in the author's series), and every session's field searched
the same folders car after car (`ai_field.c` `bot_make`, `veh_for`, `fsutil.c` `find_ci`; §43.17).

- **The safety car's model with the field's.** When a race's field is planted (`ai_start`, under the loading screen;
  an AI car at least, as the first tick asks), `sc_preload` loads the rFm's safety car's model (`apps_safety_car`,
  `spin_load_body`) with the field's models; the first tick still makes the car (`sc_setup`: its vehicle, its draws of
  `game_rand`, at the same moment) and takes that model instead of loading it. The model is the one the first tick
  loaded, its place among the bodies after the field's; `form_reset` forgets it with the session.
- **The field's folders read once.** `ai_start` keeps the folders' listings it reads (`fsutil.c` `fs_cache_begin`,
  unless its caller keeps them already: `fs_cache_on`) until the field is planted: `find_ci`, `veh_ref_find` and the
  listings answer from them, the same answers (nothing is written into the game's folders meanwhile).

Measured (the sampling of §43.17 over the session's clock 0 to 0.5 s of the race, the first visit, Maximum, 9 AI
cars): the race's first frames on `main` spent 1.43 s of the main thread in `drive_frame` (46 % of the span's 3.1 s),
0.98 s of them loading the safety car's model at its first tick (`sc_setup`); on the branch that model loads in
`ai_start` under the loading screen (`sc_preload`, 0.95 s), and `drive_frame` is no longer among the functions the
span lists (11 % and more). The field's vehicles found: `find_ci` 0.59 s on `main`, 0.44 s with the listings kept
(what is left: the first listing of each car's own folders).

### 43.25 The card awake for the first frames (8 December 2026)

What stayed above 50 ms at the race's start (§43.21) was the card's own time: its first frames took 90 to 350 ms on
the card, each pass slower in the same way, the copies and the beams' blending (the memory) the most. `nvidia-smi`'s
clocks read beside the bench named it: during a load the card has little to do and its driver lowers its clocks (210
to 390 MHz for its cores and 405 MHz for its memory, state P8, against 2,610 and 10,501 MHz while racing); the first
frames after the load ran at those clocks until the driver raised them, a few frames later. A track's load and its
field take seconds of the processor (the cars' models 33 s in the author's series at a first visit), the card waiting.

**`gfx_warm_up`** (`gfx.h`; `vk_frame.c` `vkg_warm_up`; the Vita's backend and the null renderer do nothing), called
once the field is planted (`spin_load.c`, after `gfx_prog_prepared_wait`: every session's start, the race's included,
so that nothing slow comes between it and the first frame): the frame's work so far run first, then rounds of copies
within a scratch buffer of the device (64 copies of 8 MiB a round, a barrier between two: 1.1 ms of the author's card
at its working clocks), each round timed by the card's own clock (two timestamps), until the card is awake: a round
within a quarter of the run's fastest so far (one round when the card was already working), or, at the run's first
warm-up, a round three times faster than the first and the next as fast again; 300 ms at most. The rounds have their
own command pool, buffer and timestamps, made and freed with the warm-up: the frame's command buffers are counted (64
a frame), and the first version, which took one of them a round, used them up at the second session's start, so that
the next warm-ups did nothing. Nothing is drawn or kept, and the open frame's clock starts again after it (its first
timestamp, its zones), so that the frames' timings leave it out. The line:

```
vulkan: the card awake at the load's end: 17 round(s) in 212.7 ms (the first 29.35 ms, the last 1.40 ms, the run's fastest 1.11 ms, the card's clock)
```

Measured: the frames above 50 ms in the race (the bench's first visit, the author's monsoon, §43.27): on `main`
the race's first frame took 218 ms at Maximum with 9 AI cars, 218 ms with 19, 62 ms at C1_outer, 192 ms at High,
84 ms at Very low; at 1,080p, High, 99, 77 and 66 ms in the rain and 137 and 61 ms in the monsoon. On the branch
none: the longest driving frame 10 to 39 ms. The warm-ups took 0.2 to 0.3 s at a session's start after the card had
fallen asleep (the first, the second and the fourth of the bench's five), 1.4 to 3.4 ms when it was awake (the
race's, in every run): about 0.7 s a run. A first version timed the rounds on the processor, the fence's wait
included: at working clocks its rounds took 2.3 to 3.2 ms by turns against the card's 1.1, and it never stopped
before its bound; the card's timestamps put them at 1.11 to 1.14 ms.

### 43.26 The port's choices read without the settings' table (8 December 2026)

The drawing reads some port choices thousands of times a frame (`~Beam Light` at every receiver of a beam,
`shaders.c` `proj_program`; the splashes' and the rain's switches), and each read went through the settings' table
(`settings_value`: the key's hash, its comparison without the case): 2.5 % of the main thread in the author's monsoon
(§43.17). `port_value` now keeps each choice's value with the settings' number it was read at (`settings.h`
`settings_serial`), and reads the table again only when the number has moved: every write of a value (a file read, the
menus, a season's, a test word's) and every choice replaced for the run (`port_override`) moves it
(`settings_touch`). One 64-bit word a choice (the number, the value's bits), read and written whole, so that a worker
thread finds a whole entry or reads the table. The values are the same; the physics harness's stubs (its values from
the environment, changed during a run) move the number at every read.

Measured (the sampling of §43.17, the author's monsoon at Maximum): `settings_value` charged 2.3, 1.8 and 1.5 % of the
main thread (cockpit, TV cockpit, trackside) on `main`; on the branch neither it nor `port_value` reaches the list's
0.4 %.

### 43.27 The author's monsoon after the fifth pass (8 December 2026)

The author's scene as in §43.22 (the bench's first visit, its caches empty), frames a second (cockpit, TV cockpit,
trackside), the processor and the card a frame, the longest driving frame:

| | `main` 5caf8870 | this pass |
|---|---|---|
| 9 AI cars | 93.9, 101.0, 83.0; CPU 8.24, 7.43, 7.40 ms; GPU 10.64, 9.88, 12.04 ms; 218 ms | 93.0, 98.9, 82.4; CPU 8.01, 7.12, 7.40 ms; GPU 10.73, 10.10, 12.12 ms; 17 ms |
| 19 AI cars | 73.9, 85.1, 69.2; CPU 13.35, 10.38, 12.93 ms; 218 ms | 78.7, 87.0, 70.5; CPU 12.34, 9.75, 12.44 ms; 39 ms |
| C1_outer, 9 AI cars | 207.2, 221.0, 177.0 (three runs: 205.1 to 208.9, 219.4 to 223.2, 175.3 to 178.6); 62 to 69 ms | 206.1, 221.8, 174.1 (203.0 to 208.5, 220.3 to 222.7, 173.0 to 176.3); 20 to 38 ms |
| High | 102.5, 106.3, 90.0; 192 ms | 101.9, 105.1, 89.0; 17 ms |
| Very low | 173.0, 188.6, 182.6; 84 ms | 181.4, 203.7, 185.0; 10 ms |
| High at 1,080p, no FSAA, rain | 158.8, 188.8, 132.6; 99 ms | 162.8, 195.1, 132.3; 15 ms |
| High at 1,080p, no FSAA, monsoon | 153.8, 173.2, 155.5; 137 ms | 158.9, 181.8, 161.4; 13 ms |

The card draws the same (the passes' times within 0.1 to 0.2 ms from run to run, the same draws); the processor gains
where it sets the pace (19 AI cars, Very low, 1,080p: 2 to 8 %), and no frame of the race takes 50 ms any more. The
pictures (`--shots`, 1,280 × 720, FSAA 8, Maximum: dry, rain, monsoon, night with the headlights): trackside the same
to the pixel in the rain, the monsoon and the night; in the dry, the TV cockpit's and trackside's differ by one level
on 0.7 to 2.2 % of their pixels, as two runs of `main` do (the same 20,584 pixels of the TV cockpit between `main`'s
two runs); the cockpit's differ as two runs of `main` do too (its animations: 20, 32 and 203 levels at most between
two runs of `main` in the monsoon, the night and the dry; 20, 14 and 80 against the branch).

The cost model's ROG Ally X (`tools/perf_model.py`, High at 1,080p; predictions, never measures, the model known to be
far from the Ally X's 55 to 60 frames a second: "The drawing's remaining costs"): 12.4, 13.6, 11.7 frames a second in
the rain and 11.9, 13.0, 11.8 in the monsoon on `main`; 12.5, 13.6, 11.6 and 12.2, 13.0, 12.3 on the branch.

**Tried and left**, with the spray's (§43.23):

- **the headlights' beams on the surfaces in one pass per receiver** (1.1 to 1.6 ms, a pass per beam and receiver):
  each beam adds its own light through its own projected texture with a response that is not linear
  (`1 − exp(−b·S)` per beam), so one pass needs every beam's texture and parameters at once and each receiver's
  program written again for a list of beams; tiled lists of the beams need the receivers' depth and normal
  first (a G-buffer the forward drawing does not have). Not made in this pass;
- **the frame recorded on more threads** (`RecordThreads`, §32: one worker by default; 4 or 8 slower, a frame of
  165 ms): the threads record only Vulkan commands already resolved; the drawing's logic (what is drawn, its program, its states: `glview.c`, `spin*.c`,
  `track*.c`) stays on the main thread in the common code, and it is that logic, not the commands, that costs the
  main thread. Recording on the threads needs the drawing's logic itself split by pass, in the common code of both
  machines: a pass of its own;
- **instancing and fewer state changes**, not attempted: the track's batches are merged already (§43.8) and a car's
  parts each have their own material, matrix and deformation (6,700 to 8,800 draws and 2,300 to 2,700 pipeline binds
  a frame here); the sampling charges the driver's own time to no single call, so their share was not measured.

## 44. The launcher's limits from the graphics card (28 November 2026)

The part of `Open-rFactor.exe`, the installer and launcher (a closed program): not in this repository.

### 44.1 Checks

The part of `Open-rFactor.exe`, the installer and launcher (a closed program): not in this repository.

## 45. The port's force feedback on the PC (29 November 2026)

The steering's force of `rfpc` was the port's model (manual, "Force feedback: the port's model"; port choice `~Force
Feedback Model` 1); since 1 December 2026 the PC's default is Real Feel (§56, `~Force Feedback Model` 2), this model chosen
in the launcher's row "Force feedback model". What is the PC's own:

- **DirectInput** (`plat_pc_dinput.c`, unchanged): effect 0 is the game's constant force (`GUID_ConstantForce`, the
  steering's axis and direction of spec §5.2), made with the others at each reset; its level is sent by the model's
  thread (`ffb.c`, `out_thread`, every 2.5 ms: `DIEP_TYPESPECIFICPARAMS | DIEP_NORESTART | DIEP_DIRECTION`, only when the
  level changed). Since 29 November 2026 the thread also reads the wheel at each tick (`controls_sample_steer`:
  `plat_joy_sample` on the steering's controller, under the slots' lock, as the input thread of Fixed Rate Inputs) and
  closes the loop there (manual, "Force feedback: the wheel let go, the loop closed at the device"). Two locks: the
  player's (the steps' queue, held by the frame and the thread for their arithmetic only) and the devices' (every call
  of the force feedback: the thread's level, the frame's effects, the pause's actuators, the G27's lights), so that no
  two calls reach DirectInput at once and the frame never waits for the thread's USB write to queue its steps; the
  thread stops before the effects are freed (a reset, an enumeration, the program's end). With `nopad` nothing is sent
  and nothing read (the virtual wheel of the test words: the steps' torque as it is), as before.
- **The launcher** (`choices.txt`, Controls page, card "Force feedback"): `~FFB Wheel Strength` ("Wheel force", 10 to 100 % of the wheel's own maximum, §48.4; from 29 to 30 November 2026 also
  `~FFB Car Force`, "Force per car", §48.3, removed; before 29 November 2026 `~FFB Wheel Torque`, the direct drive's peak in N m, now hidden), `~FFB Minimum Force` and `~FFB Friction Compensation` (0 to 30 %), `~FFB Clipping Shown`
  ("FFB CLIP" at the top right while the torque asked is past the range), `~FFB Damping` (the steering column's
  damping, 0 to 300 % of the controller file's `FFB steer damper coefficient`, 100 % by default); in the 26 languages.
  Hidden, the wheel's calibration's (§46): `~FFB Wheel Rotation`, `~FFB Wheel Acceleration`, `~FFB Wheel Latency`, the
  wheel the loop is made for and the rotation the torque works through, and `~FFB Wheel Vendor` / `~FFB Wheel Product`,
  the wheel they belong to; 0 (not measured): 400 rad/s², 8 ms and `Steering Wheel Range`. The card's row "Wheel
  calibration" measures the wheel and sets them with the card's settings (§46).
- **Trying it with a wheel** (the user's checklist; nothing was sent to a device in the port's own tests):
  1. Strength (the game's slider) at 100 %, its sign right (a negative slider reverses), `FFB Effects Level` 4 or 5,
     the controller file's `FFB steer force output max` at 1 (1.8 in the game's G27 file: stronger, more clipping; a
     profile set for RealFeel has 0 there, taken as 1, and often a negative `input max`: the slider then shows a negative
     strength, which reverses the force).
  2. The card's "Calibrate…" (§46) sets what follows for the wheel it measures, its rotation with it. By hand, a gear
     or belt wheel: `~FFB Minimum Force` raised by 0.01 until the wheel moves at the
     centre on a straight, no further; `~FFB Friction Compensation` until the wheel turns as freely as it does switched
     off, no further (beyond, it pushes on its own). A direct drive wheel: `Steering Wheel Range` and the driver's rotation the same (for example 540 or 900), or
     the calibration's rotation; its torque from the calibration (its maker's figure, §48.4), "Force per car" Real for
     the cars' own newton metres.
  3. `~FFB Clipping Shown` on: lower the strength until "FFB CLIP" shows only at the hardest hits and at rest.
  4. What to feel: the wheel heavier as the corner tightens, then lighter as the front slides (most on the road
     cars, whose tyres have the longest trail); braking hard, a pull to the side of the wheel that locks; kerbs and grass
     in the wheel, a wall hit as a kick; in the pits, a heavy wheel at a standstill that loosens as the car rolls; a
     smooth force at any frame rate; the force letting go over a tenth of a second at a pause and in the menus.
  5. Let go at rest and on a straight, the wheel settles without a swing of its own at every effects level (the
     harness's closed loop, manual). If a wheel still swings: `~FFB Damping` up (150 %, 200 %) for a weave at speed;
     `~FFB Wheel Latency` up (12, 16 ms) for a buzz or a swing at rest (a wheel quicker or a driver slower than the loop
     is made for), or the calibration (§46), which measures them. In the wheel's own software: its rotation the same as
     `Steering Wheel Range` (or the calibration's), its own effects left as the player set them: the
     calibration reads its spring, damping, inertia and filter and adapts the force feedback to them (§49).
  6. Effects level 4 (Full) adds no vibration of the engine or the brakes to the steering (only to pedals with a
     motor, or with `FFB Throttle FX on steer axis` / `FFB Brake FX on steer axis` 1), and no level adds a centring
     spring to the steering: the levels change the column's friction (2 and more) and the steering's own vibration
     (`FFB steer vibe freq mult`, 0 by default).
- **Checks**: section 7 of the manual's chapter; the PC built without a warning, `Open-rFactor.exe --check-fit` 0 texts
  out of their box on 1,782 screens with a test copy (`--settings`, `--copy`).

## 46. The wheel's calibration (29 November 2026)

The user's request: "can't the launcher calibrate the force feedback by itself? A button, the launcher tests each
player's wheel and sets it up perfectly", so that the game's effects level **Full** feels right on that wheel: no swing
of its own, no stray vibration, each effect real and dosed for the wheel. His precision: from a profile left as it is
(his controller file has no `Steering Wheel Range`, the game takes 270), the calibration alone sets the rotation, the
torque, the damping and the minimum force, without the player touching the wheel's own software or a file, and what that
software adds that gets in the way (a centring spring, a filter) is found and said on the screen.

**1. Where.** The launcher's card "Force feedback" (Controls page): the row "Wheel calibration" (its button
"Calibrate…"; its sentence the wheel calibrated, the day and its rotation, `settings_ffb_status`) and, once it applied
settings, the row "Before the calibration" ("Put back"). The calibration's box (`calib.c`; the window's `CalibBox`, the
`Calib` global) goes through its steps: the rotation, let go, the countdown, the measures, the report; its texts are in
the 26 languages.

**2. The rotation and the wheel** (`OrfRot`, `platforms/pc/shared/orf_ffbcal.c`). No driver gives a wheel's rotation
through DirectInput (Logitech's, Fanatec's and Cammus's keep it in their own software). The player holds the wheel
straight, turns it by half a turn to the right (the top of the rim at the bottom) and holds it a second (since 30
November 2026, evening: presses a button of the wheel, or holds it still within 4 degrees for 1.5 s, §51.5). Meanwhile every
axis of every device with force feedback is read (DirectInput, not exclusive, no force), and the one that moved the most
is the steering, which names the device. Its travel u for 180° gives the rotation, 360 / u degrees, rounded to a wheel's
usual one within 6 % (180, 200, 240, 270, 360, 450, 540, 720, 900, 1080, 1440, 2520), else to 10°. A half turn judged
within 8° gives 900 and 1080 exactly (the harness's 28 tries out of 28). An axis that reaches its end before the half
turn (a rotation under 360°) asks for a quarter turn instead.

**3. The measures** (`OrfCal`, about 1 kHz, the device taken exclusively). `orf_cal_step` is given each sample of the
axis and returns the level to send, so the same code drives DirectInput and the harness's wheels:

- **rest** (0.5 s, up to 3 s while it still moves): where it rests, the axis's noise;
- **start**, each way: a level rising at 5 % a second until the wheel moves (the force that starts it: its dry friction
  at rest and a gear wheel's dead zone; 40 % at most), the way the axis goes for a + level (the force's sign), then
  braked to rest;
- **steps**: two levels each way over the start (the first a probe; the next aimed at 40 % of the angle limit in 0.2 s,
  made for the acceleration the probe showed), each followed by 0.12 s with the force off (the coast) and braked to
  rest; the way alternates, and a step that would go on farther is brought back first by a soft spring and damper made
  for the wheel;
- **the spring test**: the wheel held still on each side, then let go: a spring of its software moves it towards the
  centre;
- the brake is a damper on the axis's speed, its gain made for the acceleration found and a delay of 20 ms.

The fits (`orf_cal_result`) take the steps' positions against the motion of a unit acceleration from rest that arrives
after a delay τ, through a first order filter τ_f, against a damping β and a spring κ (a grid of τ, τ_f and β, then
finer; κ from the coasts and the spring test, then the fit again with it): each step's acceleration a. Each way, a = A
(|L| − d) / (1 − d) − A f over its two levels; the coasts and the spring test give the deceleration A f sgn(v) + A k u
(the sides' release moves towards the centre, the coasts away from it, which tells the spring from the friction). So:
the axis's acceleration A for a level 1 (units of the half range a second squared), the drive's dead zone d, the dry
friction f, the damping β / A and the spring k in levels, the delay and the filter.

Its safety: the player ticks that the wheel is free and no one touches it, then Start; a countdown of 5 s; the levels
small and rising slowly (the start at 5 % a second, the steps a few percent over it, 60 % at most); an angle limit of
40° from where it rests (a fifth of its half rotation at most) and a speed limit of about 200° a second, past which
every force is cut at once; a position that does not answer a force, a device that no longer answers (50 ms) or 45 s in
all stop it; Stop (the button, Escape, Space) at any moment, or the window closed; at the end or a stop the force is set
to 0, the effect stopped, unloaded and freed, `DISFFC_STOPALL` sent and the device let go. The game must be closed (it
holds the wheel): the box says so when DirectInput refuses the wheel.

**4. What it gives** (`orf_cal_settings`). The report shows each measure and each setting before anything is written;
Apply writes them (`settings_ffb_apply`):

- `~FFB Wheel Rotation`, the rotation the port's force feedback then works through instead of `Steering Wheel Range`
  (the torque at the rim is the car's through the wheel's own rotation, the virtual work of the axis's travel; the
  player's file is left as it is); `~FFB Wheel Acceleration`, A times the half rotation (rad/s² at the full force);
  `~FFB Wheel Latency`, τ + τ_f and the thread's own 2.5 ms, rounded up to 0.5 ms: the loop is made for that wheel
  (manual, "Force feedback: the wheel let go, the loop closed at the device"); `~FFB Wheel Vendor` and `~FFB Wheel
  Product`, the wheel they belong to (DirectInput's product identifier): another wheel on the steering gets the values
  of a wheel not measured, and the log says so;
- `~FFB Minimum Force`, the dead zone (the port's m tanh(y/m) + (1 − m) y gives back exactly what a drive whose output
  is (|L| − d) / (1 − d) takes off);
- `~FFB Friction Compensation`, its own friction, up to the controller file's friction coefficient: the wheel's friction
  and the game's effect add up to the game's coefficient, the column's;
- `~FFB Damping`, the share of the game's damper coefficient its own damping leaves (the two add up to the game's; the
  share is made for the wheel's whole range: for a light car on a strong direct drive, 5. below, its own damping weighs
  more, at most its own: 0.02 N m at a radian a second on the desk's 25 N m drive);
- `~FFB Wheel Torque`, its peak torque when known: its maker's for that very product (since 29 November 2026 never
  the player's setting, §48.4) (since 30 November 2026, evening: the wheels pack, §51; before, `orf_wheel_known_peak`: Cammus DDWB 15 N m, C5 5, C12 12; Simucube 2 Sport 17, Pro 25, Ultimate 32;
  Fanatec Podium DD1 20, DD2 25; Moza R5 5.5, R9 9, R12 12, R16 16, R21 21; PXN V12 Lite 6), else the automatic scale: never a value
  guessed;
- said on the screen: a centring spring of its software (more than 2 % of its force at a quarter turn), a delay past 7
  ms (a filter of its software, or its connection), and on a direct drive (no dead zone) its own damping or friction
  stronger than the game's column (a wheel with gears or a belt has them from its mechanism, with nothing in its
  software to lower: its damping share is then 0 and the friction effect what its own leaves).

What it replaced is kept beside `rfpc.ini` in `ffb_calibration.ini` (with the wheel, the day and what it measured): "Put
back" writes the settings back as they were and removes it.

**5. The column's friction and damping on a direct drive in newton metres** (`ffb.c`, `friction_share`; `ffbmodel.c`,
`ffbp_damping`). The game's coefficients are a share of the device's range: a light car on a strong wheel (the Formula
IS at the limit, 1.9 N m on 15) would feel the friction effect's 1.5 N m more than its own steering. With the port's
model in newton metres they are a share of the car's range on the wheel (its peak or twice the car's reference, the
smaller; the friction effect's coefficient is sent again when the car changes), the wheel's own friction (`~FFB Friction
Compensation`) taken off after: the two add up to the game's coefficient of the car's range.

**6. Checks** (the wheels on the desk, the profiles of `orf_ffbcal.h`; no device was moved, the user's wheel left
alone).

- The harness's `ffbcal` mode (the same code, a hand turning the wheel by half a turn and 3°; `ERR` the hand's error):
  the rotation right in the 28 tries (the seven wheels, the half turn 4° and 8° short or past); the acceleration within
  0.2 %; the friction within 0.002 of a level (0.006 with its software's spring, partly taken for friction) and the dead
  zone within 0.0013; the damping within 3 %, 13 % on the belt wheel and the 25 N m drive; the delay and the filter
  together within 0.25 ms (only their sum is used: the fit does not tell them apart), 3.2 ms for 5 with the spring; the
  spring found at 0.87 for 0.79 of a level per unit, and said; the filter of 6 ms said (8.2 ms in all), the delays of 2
  to 6 ms not; no warning on the gear and the belt wheels. Found (the model's):

| Wheel (the model) | rotation | A | friction | dead zone | damping | delay + filter | settings: latency, minimum force, friction compensation, damping |
|---|---|---|---|---|---|---|---|
| Gear wheel (a G29's kind), 2.2 N m, 900 degrees | 900 (900) | 8.0 (8.0) | 0.0544 (0.0545) | 0.0403 (0.0400) | 0.1434 (0.1428) | 4.2 ms (4.0) | 7.0 ms, 0.040, 0.054, 0 % |
| Belt wheel, 4 N m, 1080 degrees | 1080 (1080) | 8.5 (8.5) | 0.0220 (0.0200) | 0.0087 (0.0100) | 0.1024 (0.1178) | 6.2 ms (6.0) | 9.0 ms, 0.009, 0.022, 0 % |
| Direct drive, 8 N m, 900 degrees | 900 (900) | 33.9 (34.0) | 0.0026 (0.0025) | 0.0000 (0.0000) | 0.0097 (0.0098) | 2.0 ms (2.0) | 5.0 ms, 0.000, 0.003, 90 % |
| Direct drive, 15 N m, 900 degrees | 900 (900) | 42.4 (42.4) | 0.0019 (0.0020) | 0.0000 (0.0000) | 0.0103 (0.0105) | 5.0 ms (5.0) | 8.0 ms, 0.000, 0.002, 90 % |
| Direct drive, 25 N m, 1080 degrees | 1080 (1080) | 44.2 (44.2) | 0.0018 (0.0016) | 0.0000 (0.0000) | 0.0065 (0.0075) | 2.0 ms (2.0) | 4.5 ms, 0.000, 0.002, 93 % |
| Direct drive, 15 N m, 900 degrees, its software's centring spring on | 900 (900) | 42.5 (42.4) | 0.0076 (0.0020) | 0.0000 (0.0000) | 0.0102 (0.0105) | 3.2 ms (5.0) | 6.0 ms, 0.000, 0.008, 90 % |
| Direct drive, 25 N m, 1080 degrees, its software's force filter at 6 ms | 1080 (1080) | 44.2 (44.2) | 0.0016 (0.0016) | 0.0000 (0.0000) | 0.0075 (0.0075) | 8.2 ms (8.0) | 11.0 ms, 0.000, 0.002, 93 % |

- `Open-rFactor.exe --calibrate-test N [--calibrate-apply]` (the launcher's own code without its window, on the wheel N
  of the profiles, no device opened): every profile measured, its report; applied to a test copy's `rfpc.ini` and
  `ffb_calibration.ini`, then put back (`--calibrate-restore`) to the lines it found. The game with a test wheel of the
  platform's test words (`joysim`, CAMMUS DDWB Wheel Base, 3416:1001): the calibration of that wheel applied (its
  reference through 900°), another wheel's left aside.
- The closed loop at level Full (the harness's `ffbloop`, `FULL=1`, a hand turning the wheel by 10° in 0.3 s and letting
  it go, four seconds hands off), before (the blank profile: Steering Wheel Range 270, the automatic scale, 400 rad/s²
  and 8 ms, no minimum force nor compensation) and after the calibration (`CAL=1`; the direct drives' peak torque known,
  the gear and the belt wheels' not). Five wheels, three cars (the Panoz Esperante, the Panoz ALMS GT, the Formula IS;
  their reference torque at the rim through 900°: 26, 5.8 and 0.94 N m), at rest and at 30, 100 and 180 km/h; the
  friction is the effect and the wheel's own together:

| Wheel | car | friction, N m, before → after (the game's) | let go at rest, stops at | the motor at 100 km/h, N m | buzz, N m rms (the most of the four speeds) |
|---|---|---|---|---|---|
| gear, 2.2 N m, 900° | road car | 0.34 → 0.22 (0.22) | 9.9° → 9.9° | 0.01 → 0.10 | 0.000 → 0.005 |
| gear, 2.2 N m, 900° | GT | 0.34 → 0.22 (0.22) | 9.9° → −0.0° | 0.00 → 0.05 | 0.001 → 0.009 |
| gear, 2.2 N m, 900° | Formula IS | 0.34 → 0.22 (0.22) | 9.9° → 0.3° | 0.00 → 0.03 | 0.001 → 0.008 |
| belt, 4 N m, 1080° | road car | 0.48 → 0.39 (0.40) | 9.9° → 9.9° | 0.11 → 0.17 | 0.003 → 0.010 |
| belt, 4 N m, 1080° | GT | 0.48 → 0.39 (0.40) | 9.8° → 0.3° | 0.06 → 0.11 | 0.001 → 0.006 |
| belt, 4 N m, 1080° | Formula IS | 0.48 → 0.39 (0.40) | 8.0° → 0.4° | 0.04 → 0.09 | 0.003 → 0.009 |
| direct drive, 8 N m, 900° | road car | 0.82 → 0.80 (0.80) | 9.8° → 2.2° | 0.35 → 0.52 | 0.012 → 0.097 |
| direct drive, 8 N m, 900° | GT | 0.82 → 0.80 (0.80) | 5.8° → 1.1° | 0.23 → 0.39 | 0.007 → 0.021 |
| direct drive, 8 N m, 900° | Formula IS | 0.82 → 0.18 (0.19) | 5.0° → 0.5° | 0.19 → 0.05 | 0.006 → 0.005 |
| direct drive, 15 N m, 900° | road car | 1.53 → 1.50 (1.50) | 9.5° → 4.5° | 0.64 → 0.88 | 0.017 → 0.065 |
| direct drive, 15 N m, 900° | GT | 1.53 → 1.16 (1.16) | 5.9° → 2.0° | 0.42 → 0.38 | 0.009 → 0.016 |
| direct drive, 15 N m, 900° | Formula IS | 1.53 → 0.19 (0.19) | 5.2° → −0.3° | 0.35 → 0.05 | 0.012 → 0.005 |
| direct drive, 25 N m, 1080° | road car | 2.54 → 2.49 (2.50) | 9.3° → 8.6° | 0.85 → 1.69 | 0.038 → 0.093 |
| direct drive, 25 N m, 1080° | GT | 2.54 → 0.96 (0.97) | 7.4° → 1.5° | 0.57 → 0.28 | 0.020 → 0.031 |
| direct drive, 25 N m, 1080° | Formula IS | 2.54 → 0.15 (0.16) | 6.5° → −0.4° | 0.50 → 0.04 | 0.019 → 0.004 |

No case crosses the centre in the 120 runs: no swing of its own, before or after. The friction is now the game's
coefficient of the car's range on the wheel, within 0.01 N m (the gear wheel's own 0.12 N m and the game's 0.22 made
0.34 before; the 25 N m drive gave the Formula IS 2.5 N m of friction, more than three times its whole reference). Let
go at rest, the car's tyres bring the wheel back within 2° of the centre (5 to 10° before, held by that friction), but
for the road car (2.2 to 9.9°), whose effort at 10° is near its column's friction. At speed the wheel stays near 10°
before and after (10° of a 900 or 1080° wheel: the car's centring there is below the column's friction), the motor
giving the car's own torque: on the direct drives in newton metres, the road car's up to twice the automatic scale's,
the GT's half on the 25 N m drive, the Formula IS's a quarter to a twelfth (its 0.04 N m at 10° of a 1080° wheel is its
torque through the wheel's whole rotation: the rotation per car, the next request, gives it through its own); on the
gear wheel (the automatic scale, its peak unknown) the car's small torques now pass its dead zone: 0.03 to 0.10 N m at
100 km/h for 0 to 0.01 before. The buzz (what a 50 ms average does not hold) is at most 0.10 N m rms, the road car's at
30 km/h on a direct drive, in proportion to its torque.

- The launcher's texts: `gen_ui_data --check` 0 to translate in the 26 languages, `--check-fit` 0 out of their box on
  2,862 screens (each step of the box and every stop's reason among them).

**7. The first try on a real wheel** (the user's): close the game; Calibrate…; turn the wheel by half a turn and hold
it; put it back straight, let go, tick, Start; hands off for about 15 seconds; read the report, Apply. To report: the
report's lines (a picture of the box), the log's `ffb: the wheel's calibration` line at the next start, and how level
Full feels.

**8. For the steering's rotation per car** (the next request): `~FFB Wheel Rotation` is the wheel's own rotation,
measured, which a car's shorter lock can be set inside; the harness's wheels (`OrfWheel`) have their end stops, on which
a soft stop at a car's lock can be tried.

## 47. Steering per car (29 November 2026)

The user's request: each car with its own steering wheel rotation, the player's wheel and the drawn one turning as the
car's, and a power steering that lightens the steering but gives the force back as soon as a correction is needed; a
small file per car, made and adjusted from the launcher; and, his precision, nothing to set by hand: with his calibrated
wheel (a Cammus DDWB, 900° as its software turns it) everything works by default. The rule and its checks: manual, "The
steering wheel's rotation and the power steering of each car"; for modders, `docs/MODDING_STEERING.md`.

**1. What the PC does** (port choice `~Steering Per Car`, PC 1, hidden from the launcher's choices; 0: the game's rule):
at the player's car's load (`steering_car`) the port reads its rotation and power steering (the player's file, a
modder's, the steering pack's for a car of the game, the HDV's comment, else `Steering Wheel Range`); the steering's axis is scaled so that the car's full lock is
at its rotation inside the wheel's own (the calibration's for the wheel it measured, else `Steering Wheel Range`); the
force feedback stops the wheel there (a soft stop) and gives the car's torque through that rotation; the drawn wheel
turns 1 for 1 with the real one. Its log: `steering: <HDV>: the car's rotation ... (source), the wheel's ... : driven at
..., the axis x ...; power steering on/off`. The player's files are `Steering\<HDV path>.ini` beside `rfpc.exe`
(`plat_steering_dir`: in a copy, `<copy>\rfpc\Steering`; on the player's own installation, `rfpc`'s folder), never in
the game's or a mod's files.

**2. The launcher's page** (`steer_manager.c`; the window's `SteerScreen`, `steering.slint`): the Tools page's card "Steering per car"
("Open…"; until 3 December 2026 a row of Controls' card "Force feedback", §40.13). The cars of the copy as the tyres manager reads them (`orf_cars.c`: a car
is one HDV, every VEH that drives it; the mod archives of `Mods` as `rfpc` mounts them), on a thread, under their series
(the rFm), with a search; each car's badge its rotation and "power steering" when it has one (grey: the game's rule,
green: from its files, orange: set by the player); the head says how many cars have a rotation from their files, how
many the player set, and the wheel's rotation (the calibration's, or `Steering Wheel Range`). The car chosen, as the
settings' rows: "Steering wheel rotation" (a slider of 10°, 90° to 1440° or the wheel's rotation, its source said: "Set
by you", "From the car's steering file: <path>", "From the car's HDV, which says: <comment>", "The car's files give
none: your Steering Wheel Range (270°), the game's rule"; its default and "Reset" once changed), what it gives with the
wheel ("Driven at 270°: the car's full lock 135° each way, where the force feedback stops your wheel"), "Power steering"
(on or off, its source), "Assistance" (20 % to 90 %), "Less assistance at speed" (off, or the speed it halves at, to 250
km/h), "Back to the default". Each change writes the car's file at once (its `HDV=`, a VEH of it, its name, the values
with their sources, the day). "Generate for all cars" writes the file of every car with its defaults, the player's own
values kept. In the 26 languages.

**3. The command line** (tests): `--steer-list [filter]` (each car's lock, rotation, power steering and source),
`--steer-generate`, `--steer-set <HDV under VehiclesDir> <degrees> [--steer-ps <0|1> <assist> <km/h>]`, `--steer-default
<HDV>`.

**3b. The steering pack** (29 November 2026; manual, "The steering wheel's rotation and the power steering of each
car", 10.): the build copies `packs/steering/` into `dist\rfpc\steeringpack\` (`CMakeLists.txt`, the folder made again at
each build), the program carries it, and an installation, an update or a repair puts it in the copy's `rfpc` folder with
the port's other files (`install.files`; the player's `rfpc\Steering` neither written over nor removed, nor packed from a
build's folder). The page's sources say the real car: "Based on the real car: Dallara F305.", "No single real car
identified: taken as a rallycross hatchback.", the confidence in "Learn more"; the power steering "As in reality: ..."; a
car of the pack is green like a car with its own files; "Reset" and "Back to the default" return to the pack's values;
the summary counts the cars of the game with their real car's values. Checks: a copy installed by the previous version
(no `steeringpack`), its files generated and two cars set by the player, updated by this version: the pack's 33 files in
`rfpc\steeringpack`, the player's files byte for byte, `--steer-list` the real cars, the two player's settings still
first, the archive's Panoz at the game's rule.

**4. Checks**: the launcher on the installation of the tests (read only; the files written in the build's own
`dist\rfpc\Steering`): 1,683 cars, 501 with a rotation from their HDV's comment (the Shift Street mod), the base game's
at `Steering Wheel Range`; `--steer-set rTrainer\Trainer.hdv 360 --steer-ps 1 0.6 80` wrote its file, which the game
read (manual, 8.); `gen_ui_data --check` 0 to translate in the 26 languages; `--check-fit` 0 texts out of their box on
3,024 screens (the page loading, its list, a car chosen with every "Learn more" open, a car with a power steering); the
PC built without a warning.

**5. The first try** (the user's): nothing to set. Close the game; update the copy (the program's "Repair or update");
in the launcher, Tools, "Steering per car" shows the game's cars with their real cars' rotation
(the mods' cars 270° or their own files'), his wheel at the rotation the calibration measured. In the car, the wheel
stops at half the car's rotation each way, firm, without a rebound (the Formula IS 135°, the rF3 220°, the Cup cars
145°; the Panoz road car turns his whole 900°); the drawn wheel turns as his. To try: the Panoz road car (lighter, never
clipped), a GT-LM, a Cup car; a car's rotation or power steering changed in the page, then "Back to the default". To report:
how the stop feels (firm enough, soft, a rebound, a buzz while held), whether the drawn wheel matches, the log's
`steering:` line, and how the power steering feels (light at parking and in long corners, the force there when the rear
steps out).

**6. Every controller, not only a wheel** (1 December 2026, the user's report: "the steering wheel rotation and power
steering files do not seem to be taken into account outside a wheel; they must always be: with the pad plugin, the
wheel no longer took 900 degrees in the car"). The rotation a car is driven and drawn with was the car's inside the
wheel's own, and the wheel's own is `Steering Wheel Range` when no calibration measured one (270 by default, the user's
controller file has no such line): with his pad the Shift Street mod's Ferrari 360 Modena (900° from its HDV's comment)
was drawn at 270° (his log: `the wheel's 270 deg (Steering Wheel Range): driven at 270 deg`), and its power steering
(60 %, set in the launcher) reached only a wheel's force feedback. Now the port tells a real steering wheel from the
rest (`steering_real_wheel`, from the controller file and the calibration): the steering on one axis of a controller
(Steer Left and Steer Right its two halves) whose force feedback type is not the game's rumble pad (`FFB Device Type`
3, "Game Pad", the type the pad's column needs too), or a wheel the calibration measured. The keyboard, buttons, two
separate axes or a "Game Pad": no wheel. Without one nothing bounds the car's rotation: the drawn wheel turns through
the car's own (the Ferrari 360's 900°, in the cockpit and in the replays), the steering's axis is never scaled (the
stick or the keys fully over are the car's full lock, as in the game; before, a car whose rotation was under
`Steering Wheel Range` scaled a pad's stick as a wheel's) and the pad's steering column takes the car's rotation and its
power steering (§55.7). The log: `steering: Addons/Ferrari_360_Modena/360_Modena.hdv: the car's rotation 900 deg (...),
no steering wheel (FFB Device Type 3, a pad): driven and drawn at 900 deg, the axis x 1.00; power steering on`. With a
wheel nothing changes. A pad whose controller file says "Wheel", "Joystick" or "Off" is still taken for a wheel (the
game's own presets say "Wheel" even for the keyboard's: only "Game Pad" marks a pad, as for the column).

## 48. The force feedback's target response, the wheel's force, the force per car, the rotation (29 November 2026)

The user's requests of 29 November 2026, after the calibration (§46) and the steering per car (§47): every wheel brought to the same response, shown on a graph; a PXN client's "machine gun" found and fixed; the same feel from one car to another; the launcher's force gauge no longer in newton metres up to 30 but a share of the player's own wheel, never past it; the wheel's rotation read from its software when it can be, typed by the player else, the half turn a check. The rules (the target, the machine gun's cause, the game's `SteeringFFBMult` and the force per car): manual, "Force feedback: the same response on every wheel" and "Force feedback: the same force from one car to another". The proofs: the harness's modes `ffbcal` and `ffbloop` (`tools/simtest`) and the launcher's pictures (`--shot`).

### 48.1 The calibration against the target

The box's measures grew (`OrfCal`, `platforms/pc/shared/orf_ffbcal.c`; the safety of §46 kept: the same countdown, angle and speed limits, Stop, 45 s at most): the axis's noise and step at rest; the device's own friction effect tried at rest (the game's coefficient: does its firmware chatter on its noisy speed); twelve steps, six levels each way up to the speed limit (the force against the level: a curve when F = A x^p fits clearly better than the line); a step sent again every 5 ms (a firmware that loses force at each update); a sweep of small sines from 8 to 90 Hz (the motion aimed at ten times the noise, within a quarter of the speed limit, a fortieth of a rigid wheel's level first; a frequency whose motion passes a third of the speed limit is stopped at once and the frequency it rings at read). 15 to 25 s with the forces on the desk's wheels.

It writes, besides §46's (hidden choices, put back by "Put back" with the others): `~FFB Wheel Noise`, `~FFB Wheel Resolution` (the axis's noise and step), `~FFB Wheel Filter` (its software's filter, for the lead), `~FFB Wheel Resonance` and `~FFB Wheel Resonance Peak` (the notch), `~FFB Wheel Curve 10` to `60` (the curve's inverse), `~FFB Wheel Update` (the interval between levels), `~FFB Device Friction` (0: the thread plays the column's friction). A wheel whose steps the rigid model does not fit (play in its gears, a resonance: the PXN kinds) keeps a wheel's own loop defaults; its noise, updates, resonance and friction are still read and used.

The report (`calib.c`, the box's `CalibGraph`) adds the lines "Its axis's noise" (times a clean 16-bit axis's), "Its force against the level" (how far from a line), "A resonance", "Updates of its force", "The steering's friction played by", the warnings that say what the port does about each, and two graphs: its force against the level (0 to 60 %) and its response from 5 to 100 Hz (±12 dB, the target flat to 40 Hz): orange measured, grey the target, the same for every wheel, blue with the port's corrections. A wheel with play or a resonance gets no curves (its response is not a rigid wheel's) and the box says so.

The desk's twelve wheels (the harness's `ffbcal`, `ERR=3`; two with a drive's curve, `W_CURVE`): their reports and their graphs drawn from the harness's `CURVES` files (also the wheel's model through the corrections: what the wheel really gives). Found (the model's):

| Wheel (the model) | A | noise | curve (exponent) | resonance | update | friction by | loop |
|---|---|---|---|---|---|---|---|
| gear (a G29's kind), 2.2 N m | 8.0 (8.0) | clean | line | none | every tick | the wheel | measured |
| belt, 4 N m | 8.4 (8.5) | clean | line | none | every tick | the wheel | measured |
| direct drive 8, 15, 25 N m | 33.7, 42.5, 43.8 (34.0, 42.4, 44.2) | clean | line | none | every tick | the wheel | measured |
| 25 N m, its software's filter 6 ms | 46.7 (44.2) | clean | line | none | every tick | the wheel | measured, lead for 5.1 ms |
| 15 N m, its drive's force x^0.7 | 41.6 (42.4) | clean | 0.69 (0.70) | none | every tick | the wheel | measured |
| gear 2.2 N m, its drive's force x^1.4 | 8.0 (8.0) | clean | 1.39 (1.40) | none | every tick | the wheel | measured |
| PXN kind, gear 2 N m, play 1.2° | not read | 12-bit, noisy | not read | none read | every tick | the port | defaults |
| PXN kind, belt 4 N m | not read | noisy | not read | not swept (its updates) | 20 ms (its 1 ms cut) | the port | defaults |
| PXN kind, direct drive 6 N m | not read | noisy | not read | 31.5 Hz (35.7) | 12.5 ms (its 8 ms driver) | the port | defaults, notch |

Over six half turns (`ERR` −8 to 8°): the PXN kind direct drive's resonance found five times (27.6 to 31.5 Hz), its slow driver taken twice for one that loses force (12.5, 20 ms; harmless: it holds a level, it does not lose it); the belt's interval every time (12.5 to 20 ms), its resonance not swept (the sweep is left out on a wheel that loses force at frequent updates). On a wheel with a drive's curve the inverse straightens it (its model through the corrections on the target); on the 8 N m drive with x^0.7, whose speed limit lets the steps reach only 1.4 to 2.8 % of its range, the exponent is read 0.60. The old wheels' measures are the same as §46's (the gear and the belt wheels, the direct drives); none gets a correction it does not need (no curve, no notch, no rate filter, the device's friction): their loop is unchanged.

### 48.2 The machine gun, before and after

The harness's `ffbloop` (the GT, ALMS 2007, level Full, a wheel let go after 10° or held by a relaxed hand, at rest, 60 and 150 km/h; before: the morning's rule, `LEGACY 1`; cal: the calibration's settings), with the force per car real (as the morning's comparisons) and automatic (the PC's default). The most of the six cases each:

| Wheel | knocks a second, before → after | knock energy, mJ a second | buzz, N m rms | with the calibration: knocks, energy |
|---|---|---|---|---|
| gear (G29 kind), belt, DD 8 / 15 / 25, with a spring or a filter | 0 → 0 | 0 → 0 | the same | 0 → 0 |
| PXN kind, gear | 0.7 → 1.3 | 0.005 → 0.007 | 0.23 → 0.000 | 2.0 → 1.3, 0.147 → 0.008 |
| PXN kind, belt | 18.3 → 0 | 0.093 → 0 | 0.26 → 0.10 | 13.7 → 0, 0.058 → 0 |
| PXN kind, DD 6 N m | 36.3 → 2.7 | 10.5 → 0.016 | 0.18 → 0.02 | 72.3 → 8.3, 103,650 → 0.15 (automatic: 64.7 → 4.7, 391 → 0.07) |

The old wheels' runs are the same before and after to the third decimal (calibrated, the same but the filtered drive's lead: 0.005 → 0.006 N m rms): nothing was added on a clean axis. The few knocks left (the gear's play settling once let go, the entry direct drive's rim across its play at 0.02 rad/s, a hundredth to a thousandth of the energy) are its mechanism's.

### 48.3 The force per car

Since 30 November 2026 the car's real force only: the port choice `~FFB Car Force` ("Force per car", Automatic / Real; PC 1 from 29 November 2026) and its launcher row were removed, the automatic scale with them (the maintainer's decision after trying both on his direct drive wheel; manual, "Force feedback: the same force from one car to another"). The measures below are those of 29 November 2026. The forces at each car's reference on the desk's wheels (the reference through the steering pack's rotation and power steering, times `SteeringFFBMult`; "before" the morning's model, which did not read it):

| Wheel | Formula IS | rF3 | Panoz road | GT-LM (ALMS 2007) | NASCAR | heaviest / lightest |
|---|---|---|---|---|---|---|
| gear 2.2 N m (not known), before → automatic | 50 → 37 % | 50 → 41 % | 12 → 43 % | 40 → 51 % | 32 → 46 % | 5.0 → 1.77 |
| PXN kind DD 6 N m, before → automatic | 52 → 37 % | 34 → 41 % | 93 (clipped) → 43 % | 95 (clipped) → 51 % | 100 (clipped) → 46 % | 4.2 → 1.77 |
| DD 15 N m, before → automatic | 3.1 → 5.5 N m | 2.1 → 6.1 | 6.5 → 6.4 | 7.0 → 7.6 | 10.9 → 6.9 | 7.6 → 1.77 |
| DD 15 N m, real (× `SteeringFFBMult`) | 4.7 N m | 7.2 | 8.5 | 14.3 (clipped) | 11.8 | |

Automatic: every car between 33 and 58 % of the wheel's force at its reference, the lightest (the rTrainer) and the heaviest (the GTR-1) 1.77 apart, the rest past the soft clip's knee for the load transfer, the downforce and the kerbs; a car is never clipped at its reference. Real: the car's own newton metres times the game's multiplier, on the wheels whose torque is known.

### 48.4 The wheel's force (the gauge) and the old setting

The card's "Wheel force" (`~FFB Wheel Strength`, 10 to 100 %, 100 % by default) replaces "Direct drive wheel torque" (`~FFB Wheel Torque`, 0 to 30 N m, now hidden: the calibration writes it from the makers' table only). It is a share of the wheel's own maximum (100 % its motor and driver's most, never past it): the whole level sent is held under it (`ffb.c`, the level times the strength, clamped to it, before the curve's inverse), whatever the car, the effects level, the minimum force or the friction compensation add. The wheel's newton metres are known only from the calibration (its maker's figure for that very product, `orf_wheel_known_peak`; added: PXN V12 Lite, 6 N m, the figure of PXN's own shop as a search's summary gave it), never from the player: a wrong figure cannot push a wheel past its maximum, it only scales the real force per car. The card says which (its maker's figure, or not known).

The old setting at the launcher's first start (`settings_wheel.c`, `ffb_torque_take_over`): `~FFB Wheel Torque` W with a wheel whose maker's figure P is known (`ffb_calibration.ini`'s wheel): the strength min(1, W / P) to 5 %, the torque P (a 15 N m Cammus set at 15: 100 %, nothing changes; set at 10: 65 %); the same as P: nothing; a wheel not known: the setting dropped, the force per car automatic. The card says what was done.

No limit of a long held maximum: the port's force is a share of the wheel's maximum and the strength caps it, the motor's thermal protection is its own firmware's (every direct drive's and most belt wheels' cut or lower their torque when hot), and a held maximum is the car's own (a car parked with the wheel turned): a time limit would change the car's force where the game gives it. Port choice: none, said here.

### 48.5 The rotation

The box's first step (§46 2.) then a new step: the rotation the wheel's own software is set to. When Windows gives it (`Windows.Gaming.Input`, `RacingWheel.MaxWheelAngle`, the wheels Windows knows as racing wheels; read through `combase.dll`, nothing installed) the box shows it to check; else the player chooses the value his software shows among the usual ones (180 to 2520) or types another. The half turn checks it: within 15° of a half turn (`orf_rot_agrees`) it agrees; else the box says both values and asks to check the software and choose again, or to turn again; Continue only when they agree. What each maker offers (documented, public, nothing installed, nothing of theirs copied):

- **Windows** (any maker whose driver presents a racing wheel to Windows.Gaming.Input): `MaxWheelAngle`, read; whether it is the software's current setting or the wheel's most depends on the driver: the box asks to check it. Not tried on a real wheel (none moved here).
- **Logitech**: the rotation is readable through Logitech's own Steering Wheel SDK, a DLL of theirs under their licence (not used); Linux's `hid-logitech` driver sets it; nothing else documented on Windows was found.
- **Fanatec**: its SDK is given under an agreement (not public).
- **Moza**: its SDK is a DLL of theirs, with Pit House running (not used).
- **Simucube, Thrustmaster, Cammus, PXN**: no public interface found that reads it.
- Since 30 November 2026, evening: the makers' interfaces and their licences, §51.2; a model's default rotation from the
  wheels pack when Windows gives none, §51.3.
- Without a real wheel (a pad, the keyboard: §47 6.) none of this applies: the car is driven and drawn at its own
  rotation, whatever `Steering Wheel Range` or the calibration say (1 December 2026).

### 48.6 Checks

- PC built without a warning (Rust: `CARGO_HOME` / `RUSTUP_HOME` on F:), the Vita's VPK without a warning; `gen_ui_data --check` 0 to translate in the 26 languages (the 41 new texts and the two new choices'); `Open-rFactor.exe --check-fit` 0 out of their box at 100 % and 150 %.
- The launcher's pictures (`--shot`): the card before (main) and after, in English and French; the rotation step (Windows' value agreeing, a wrong value), the report of a 15 N m direct drive, a gear wheel, the PXN kind direct drive and a filtered drive, with their graphs.
- `tools/simtest`: `ffbcal` (the twelve wheels), `ffbloop` (480 runs before / after / calibrated), the force per car (`ffbloop`'s `MULT`; its `CARF`, the automatic scale, removed on 30 November 2026); the simulation unchanged (`verify_branch.sh`: harness 32/32, walls, smoke and rain references).

### 48.7 To try on a real wheel

The user's (a Cammus DDWB, 15 N m, 900°): close the game; the card shows "Wheel force" 100 % and, his old 15 N m taken over, "Your wheel gives 15 N m at most"; Calibrate…; the half turn, then the rotation his software shows (900): the box says they agree; let go, tick, Start, hands off about 20 seconds; the report's two graphs (a picture of the box); Apply. Then (29 November 2026, "Force per car" Automatic, removed on 30 November 2026: every car has its real force now) the Formula IS, the rF3, the Panoz road car, a GT and a NASCAR one after another. Let go at rest and on a straight: no knock, no buzz. To report: the pictures, the log's `ffb:` lines at the start (the wheel's calibration, a noisy axis if any).

The PXN client (his wheel's model and its software's version): the port of 29 November 2026; his software's rotation noted (nothing changed in it: the calibration adapts to it, §49); the calibration (it will likely say "its motion has play or a resonance" or "its axis is noisy": both expected); Apply; then at rest and at speed, hands off and held lightly: is the machine gun gone, is a buzz left. To send: a picture of the report, the log's `ffb:` lines, and whether his software has a firmware update (a firmware that cuts its force at each update is named in the report).

## 49. The calibration that adapts to the wheel's software (30 November 2026)

The user's requests of 29 November 2026, after his first calibration (a Cammus DDWB, 15 N m, calibrated without its rim, its software left as he likes it: 900°, Power 50 %, Natural Damping 4 %, Natural Friction 6 %, Natural Inertia 70 %, Idle Spring 0 %): the report said his software adds a centring spring (2 % of its force at a quarter turn) and asked to turn it off, though his Idle Spring is at 0; his own principle: "nothing should need changing in the wheel's software: people often have a setting they like and do not want to touch it, so the calibration should adapt to it". With it, the evening's requests: a calibration that sets many more of the port's settings from real driving scenarios, larger moves of the wheel while it measures, the real force per car bounded, a new calibration that starts from nothing, a slider for every setting it makes, the calibration's row first in the card, a tester's report that his PXN feels better at the game's force 10 % than 100 %, the clip counted, the rF3's weight, and the steering per car that a car's setting did not reach. The rules of the force feedback: manual, "Force feedback: the wheel's software taken as it is". Checked on the desk's wheels only (`OrfWheel`; no device was moved).

### 49.1 The false alarm and its cause

His calibration's record (`ffb_calibration.ini`): an acceleration of 134 units/s² at level 1, a delay of 5.1 ms, a damping of 0.45 level per unit a second (488 % of the game's column), a "spring" of 0.154 (3.1 % at a quarter turn), a "dead zone" of 2.9 % (written as a minimum force on a direct drive), a resonance at 33.9 Hz and an update every 5 ms. The spring test of 29 November 2026 held the wheel still at 20° each side, let it go 0.15 s and fitted the coasts and the two releases to `q sgn(v) + p u`: two angles only, and a threshold of 2 % of the force at a quarter turn, near the noise of such a fit. On a base without its rim (the rotor alone, light), whatever moves it from rest moves it a lot: the motor's cogging (a torque that changes with the angle, which a release from two angles reads as a pull towards one side) and the reaction of a simulated inertia when the hold's level drops. The steps' intercept (a software's smooth friction and a simulated inertia's lag bend the steps' forces) gave the dead zone.

The desk has his base now: `ORF_WHEEL_DD15_BARE` (`orf_ffbcal.h`: a 15 N m drive, the rotor 0.0035 kg m², its software's power 50 %, a simulated inertia of 0.0037 kg m² read through a 100 Hz low-pass of the acceleration its firmware takes every millisecond, a damping of 0.40 N m s/rad and a smooth friction of 0.10 N m, the motor's cogging 0.08 N m every 15°, the values the model's; `OrfWheel` has the software's effects: `sw_damp`, `sw_fric`, `sw_inertia`, `power`, `cogging`). The rule of 29 November 2026 on it (`main` 2145d52 with the same desk wheel): a spring of 0.206 level per unit (4.1 % at a quarter turn, the warning "turn it off"), a dead zone of 2.6 % (a minimum force of 0.026), a damping of 0.37 (the model's 0.44 at speed), the acceleration 42 % high. The false alarm is reproduced; below, it is gone.

### 49.2 The travel: the wheel turned a quarter turn each way at a watched speed

After the steps and the small sines (§46, §48), the calibration takes the wheel along a path (`OrfCal`, phase `ORF_PH_TRAVEL`): to one side, then across to the other and back at three speeds, then back where it rested. A servo made for the acceleration the steps found (6 rad/s, its speed read through the brake's two 16 ms filters so that a rim's or a belt's resonance is not driven, its level through a 10 ms first order and sent every 10 ms at most, as the ramps' are) follows the path; the level it needs at an angle and a speed is what holds the wheel back there. What small motions do not show is read: the force over a large part of the travel, the friction and the damping at the speeds a car turns the wheel, a spring, the cogging, the force changing its way at the ends.

- **Its limits** (the safety of §46 kept, adapted to these amplitudes): the turn 90° each way at most and 0.4 of the half rotation at most (at least 0.6 of the half rotation from the end stops: 360° from them on a 900° wheel, 81° on a 270° one), the angle's limit during the travel the turn and 15°, the stop at once past it; the speed limit unchanged (200°/s), the turns at 40, 80 and 120°/s, at most 0.6 of the limit and six times the speed's noise under it (an 8 ms line through a noisy axis), past 0.7 of the limit nothing pushes the wheel on (a damper holds it back); the level 0.6 at most, as every measure's; the travel 25 s at most (then back to rest from where it is), the whole calibration 70 s at most (45 before: the travel adds about 15 s on a direct drive); Stop, the window, a device lost: everything cut at once, as before. The player is warned by the box as before (hands off, a countdown).
- **Its fit** (`fit_travel`): for each speed, the level going up and coming down in 24 bins of the angle; (up + down) / 2 against the angle is a spring's slope (each side apart and together: a spring pulls both ways alike, a weight or a cogging does not), the rest around it the cogging; (up − down) / 2 the friction and the damping at that speed, the three speeds' line their friction at no speed and their damping. Each value's uncertainty: the spread of its estimates (the speeds, the sides) and the lines' own; a gear wheel's dead zone taken off its levels.

### 49.3 What is retained, and its margins

- **A spring** only past three times its uncertainty and past 0.5 % of the force at a quarter turn (nobody feels less); on his base: 0.000 ± 0.10 level per unit (none), on the desk's 15 N m drive with its software's spring (`ORF_WHEEL_DD15_SPRING`, 0.785): 0.792 ± 0.002 (0.872 before), no spring found on any other wheel (the noisy PXN kinds included).
- **A dead zone** only up to the level that started the wheel (1.3 times it and 0.002): a drive cannot move below its dead zone; past it, the steps' bias: none (his base's 2.6 % refused; the gear wheels' 4 % and 1 % kept).
- **The damping and the friction** from the travel (both ways, at speed) rather than the steps': his base 0.39 to 0.46 level per unit a second (the model's 0.44 at speed); a software damping of 0.3 N m s/rad on the 15 N m drive 0.171 (0.168); a software power of 50 % 0.0185 (0.0209; 0 before); a filter of 6 ms read 4.8 ms (1.9 before) from the sweep.
- **A simulated inertia**: the sweep's response rising steadily over the whole band (its logarithm on the frequency's a line, a slope past 0.25 and 80 % of it explained: a single high point is not that): his base about 64 % (the model's 51 %); on the other wheels none (three false readings of a first rule removed). A strong one with a slow filter makes a peak instead, which is cut as a resonance (the 15 N m drive with 0.03 kg m² behind a 30 Hz filter: 49 Hz).
- **The updates**: the step whose level is sent again every 5 ms, both ways now; a loss only when both ways lose (the smaller): the PXN kind's belt 16 % (its firmware's cut), the PXN kind's direct drive 0 (its slow driver holds the level: 10.4 % one way before), his base 2.4 % (none).
- **The power** of its software cannot be read: a level gives the force over the inertia, and a force and an inertia scale together. The card's "Your software's power" (`~FFB Software Power`, 100 % by default) takes the value the player reads in his software (a reading, nothing changed there): the real force per car's newton metres are the maker's figure times it.

### 49.4 What the port does about each, its software left as it is

`orf_cal_settings`, `software_effects`; the port: `ffbmodel.c` (`FfbWheelCal.sw_spring`, `damp_comp`), `ffb.c`.

- **Its spring cancelled**: an opposite spring on the axis's filtered position, `~FFB Software Spring` (level per unit of the axis), the found one less twice its uncertainty, and only as far as the loop's delay allows: a spring played τ late is a damping −k τ, at most a quarter of the damping left (its own and the column's). At the device's level whatever FFB Gain (its software's effects are not scaled by the game's gain), faded with the force.
- **Its damping**: the game's column played by the port goes to nothing first (its share, `~FFB Damping`, as before), then on a direct drive (no dead zone: a gear or a belt wheel's damping is its mechanism's) the part past the game's column taken off on the axis's filtered rate, `~FFB Software Damping`, at most half of its own: through the loop's delay a damping taken off is −b cos(ωτ), never more than b, and half of its own left keeps the loop damped at every frequency. His base: 0.39 found, 0.197 taken off (half), 0.20 left (the column's 0.1 twice: the report says the rest stays for the loop's steadiness).
- **A simulated inertia**: the loop is made where it works (5 to 20 Hz), where the steps read the wheel as its software makes it; it is not cancelled: an acceleration read from the axis at 400 Hz is too noisy (on a clean 16-bit axis 6 % of the force), and filtered enough it comes too late for the loop's margin.
- **The friction, the filter, the delay**: as before (`~FFB Friction Compensation`, the lead, the loop made for the delay), the friction read from the travel; a direct drive whose own friction passes the game's column: the port adds none.
- **The dead zone and the friction's compensation at any game's force**: both are in the wheel's force, after the device's gain (FFB Gain): the level that fills the dead zone and the compensation are divided by it (before, at 10 % they were a tenth of what the wheel needs).

### 49.5 The scenarios: many more of the port's settings, from driving

`platforms/pc/shared/orf_ffbtune.c`, run by the launcher once the wheel is measured and by the harness (`ffbtune`): the wheel's model from what was read (`orf_tune_model`: its inertia, delay, filter, frictions, damping, spring, simulated inertia, curve, noise, updates, resonance) and the port's own player (`game/ffbmodel.c`, linked into the launcher) replay eight scenarios on that model, never on the wheel: at rest (the hand turns the wheel by 30° and back: the parking effort), slow steering at 30 km/h, a long corner held by a relaxed hand, braking into a corner (the front's load up by three quarters), a drift's transition (the torque reverses in a quarter of a second), kerbs at 15 Hz, a knock, the wheel let go at 10° at 100 km/h. The car is in the player's units (a reference at 0.6 of the range, the force per car's heaviest; its stiffness 3 to 5 references per unit of the command rolling, its patches 25 references each at rest sliding at 10: the base game's cars in the harness, 2.7 to 5.7 at 100 km/h and 39 to 75 at rest). Each scenario's swing (half the wheel's span over the last second let go), crossings, buzz (the motor above 10 Hz under a relaxed hand), time past the range, peak asked, drift's lag, kerb's detail and parking effort.

The search: the target's order (no swing, no buzz, the clip rare, the parking effort within the soft clip's knee), then among the settings as good on those (2 %) the most faithful: the clip's margin from the peaks (below), the parking effort's cap when the car's own passes the knee (`~FFB Standstill Force` 0.6), the stiffest loop the wheel holds (`~FFB Loop Stiffness`, 2, 1.4, 1, 0.7, 0.5: the coupling's spring times it, its damper times its square root; never past 1 on a wheel whose steps could not be read), then the software's spring and damping taken off, the dead zone filled, the friction compensated: each kept whole, halved or dropped. About 15 runs, a second.

The desk's wheels (`ffbtune`; the scenarios' settings on the desk's own wheel, the true one the model stands for): the gear and belt wheels and the 8, 15 and 25 N m drives a loop stiffness of 2 and the parking effort held at 0.6 (it reached 0.96 to 1.0: the wheel's whole force a few degrees from the centre), their cost 1.0 to 1.4 → 0.2; the drives with a software spring or a 6 ms filter 0.7; the PXN kinds 1, 0.7, 1 (their models are guesses: never stiffer); his base 0.7, the parking effort 0.6, his damping taken off 0.197 (cost 0.33 → 0.09). No scenario swings or buzzes more after; table and logs in the captures.

### 49.6 The game's force at 10 % and at 100 % (the PXN tester's)

"At 10 % ffb I have better ffb than 100", "from responsiveness and feel of the wheel", at effects levels Full and low. The game's slider is the device's gain (`FFB Gain`, spec_pc_entrees §18: 10,000 × it on every effect), after the level's clip: the force asked, the soft clip and the clip are the same at 10 % and 100 %; what differed: the loop's terms are made the same at the rim whatever the gain (the coupling, the column's damping, the soft stop) while the car's torque scales with it, so at 100 % a stiff car (at rest, a car's aligning stiffness) passes what the loop renders crisply and the rim feels the coupling's spring and damper (heavy, slow), at 10 % the car is ten times softer and felt as it is; and the dead zone's fill and the friction's compensation were scaled by the gain (at 10 % a tenth of what the wheel needs, at 100 % all of it: on a PXN's gears the minimum force at 100 % pushes at the centre). Now: the fill and the compensation are the wheel's whatever the gain; the scenarios choose the loop's stiffness for the wheel and hold the parking effort within the knee; at 100 % the scenarios' drift is followed in 8 ms on the PXN kind's direct drive (24 ms at 10 %), the kerbs' detail 0.91 (0.94), no clip (peaks 0.40 of the range); on the 15 N m drive 20 ms (24), 0.98 (0.99).

### 49.7 The clip

The scenarios' normal driving (the corner, the braking, the drift, the kerbs; not a knock nor the parking) gives the highest force asked; past 0.95 of the range the cars are scaled down to it (`~FFB Clip Margin`, the force per car's share times it; real, the reference held under it, 49.8). The game's slider scales after the clip: the margin holds at any of its values. The report says "It would clip: from a game force of N % without the margin; never with it", N the game's force at which the unmargined peak would reach the wheel's maximum if the game's force scaled before the clip (the way most players read it), or "Never" (every desk wheel: its peaks 0.4 to 0.6 of the range with the cars at the automatic scale's heaviest).

### 49.8 The real force per car bounded

"Real": the car's newton metres times `SteeringFFBMult` on a wheel whose torque is known. An old mod's car made for the game's force gives 30 to 100 N m and more at its reference: its whole torque is now scaled down so that its reference is at most `FFB_REAL_MAX_NM` (15 N m: the heaviest efforts real race cars ask at their limit, 8 to 15 N m, Fanatec's comparison of real and simulated wheel torques, the steering pack's source) and at most the clip margin's 0.6 of the wheel's force (strength × its maker's figure × its software's power): one rule for every car, none named. 163 cars of the installation sampled (one per HDV folder; the harness, a known 15 N m wheel at 100 %, 540°): 122 had a reference past 9 N m (0.6 of that wheel), 83 past 15, up to 179.5 N m (a rally raid truck; the Shift Street mod's road cars 56 to 122 N m through their multipliers of 1.5 to 4): the wheel clipped at their reference before, they are at 9 N m now, their shape kept; the lighter ones unchanged.

### 49.9 A new calibration starts from nothing

Every value a calibration writes is computed from its own measures and the controller file's coefficients alone; at Apply, the previous calibration's lines are first put back as they were before the first one (the record's "Before" lines; a setting added since gets its line then), then the new ones written: nothing of the previous one stays, nothing adds up; "Put back" always brings back the settings from before the first calibration. The measures never go through the port (the game closed, the launcher's own forces). `Open-rFactor.exe --calibrate-test N` now runs in simulated time (`calib_sim_report`): the same wheel gives the same values. His base calibrated three times in a row with `--calibrate-apply`: the `~FFB` lines of `rfpc.ini` identical byte for byte (MD5 `ee906300…` each time); `--calibrate-restore`: the lines of before, identical.

### 49.10 The card

The row "Wheel calibration" first, then "Before the calibration" when there is one, then the player's settings (Wheel force, Your software's power, Steering damping, Minimum force, Friction compensation, Show clipping), then every setting the calibration makes, each with its slider to touch up by hand: Wheel rotation, Clipping margin, Force at a standstill, Loop stiffness, Software spring cancelled, Software damping taken off, Wheel acceleration, Loop delay, Wheel software filter, Wheel resonance and its height, Update interval, Axis noise and step, Friction by the wheel, the five points of the force curve; `~FFB Wheel Vendor` and `Product` stay hidden (the wheel's identity), `~FFB Wheel Torque` too (its maker's figure only). The report says what was found and what the port does ("cancelled by the game", "taken off by the game", "the game's loop is made for it"), never to change the wheel's software. Texts in the 26 languages (`gen_ui_data --check`: 0 to translate).

### 49.11 The evening's reports

- **The PXN tester**: a slight vibration at rest (the dead zone's fill and the friction's compensation were scaled by the game's force: now the wheel's own; the scenarios' buzz at rest none on the PXN kinds), cars very hard to turn at rest (the parking effort reached the wheel's whole force a few degrees from the centre: held at 0.6 of it by the calibration when the car's own passes the knee), some oscillation in a drift's transition (the scenario's drift: no crossing on any desk wheel, the PXN kinds' loop never made stiffer than the rule's).
- **The rF3** (his Cammus, "Real"): its tyre file has no `PneumaticTrail` (the game's own trail is 0 for it, as for the NSC06's): its steering torque is the caster's (9.6 mm of mechanical trail), the scrub radius's (28.4 mm) and the kingpin's inclination lifting the car (6°), which grows with the front's load (1,716 N static, 4,413 N at the harness's hard braking): light in a corner, heavier under braking; and his software's power at 50 % halved the "real" newton metres (15 N m taken for 7.5): the card's "Your software's power" now takes it. Not changed: a pneumatic trail given to a tyre whose file has none (the brush model's a/3 of the patch, for the force feedback only) would change the feel of every such car: proposed, for the user's decision.
- **Steering per car**: a car whose mod's rFm names its own `VehiclesDir` (the Shift Street mod's, `GameData\Vehicles\Shift_Street\`) was looked up by its path under that folder, while the launcher names every car's file by its path under the game's `GameData\Vehicles`: `Shift_Street_BMW_E30_325_87_Touring_E30_325_87_Touring.ini` written, `BMW_E30_325_87_Touring_E30_325_87_Touring.ini` read. `steering.c` now reads the launcher's key first (the path under each game root's `GameData/Vehicles`), then the mod's.

### 49.12 Checks

The harness (`ffbcal`, `ffbtune`, `ffbloop`; logs and tables in the captures): the desk's eleven wheels before (main with the same wheels) and after; five software settings on the 15 N m drive (a spring, a damping, a simulated inertia, a power of 50 %, a 6 ms filter); the closed loop at level Full, two cars, at rest and 100 km/h, let go and held, before and after: no swing of its own appears (crossings 0 → 0 on every rigid wheel), the buzz at most 0.008 N m rms. The simulation unchanged (`verify_branch.sh`). The PC (with Rust) and the VPK built without a warning; `gen_ui_data --check` 0 to translate; `--check-fit` 0 out of their box.

### 49.13 To try on his wheel (nothing to change in its software)

Close the game; the card shows "Wheel calibration" first; Calibrate…: the half turn, the rotation his software shows (900), let go, tick, Start: the wheel now turns by a quarter turn each way three times at a watched speed (about 35 s in all: hands, cables and anything else away from the rim); the report: "A centring spring of its software: None", "Its software's damping: … taken off by the game", "Its software's simulated inertia", "It would clip: Never"; Apply. Then "Your software's power" at 50 % (what his software shows): the rF3 at its real newton metres (every car's real force, the only one since 30 November 2026); the Formula IS, a GT, a NASCAR. To report: a picture of the report, the log's `ffb:` lines, how a parked car turns, whether a drift's transition swings, and a car of the Shift Street mod whose rotation he set in "Steering per car" (its `steering:` line names "the player's (launcher)").
## 50. The PXN tester's wheel: the steering's band, the game's slider, the passes (30 November 2026)

The PXN tester's report of 30 November 2026, after the force feedback of that morning (a direct drive; his calibration's report and his message in the coordinator's captures): "a bit of an improvement", "oscillations still happen, it's like the wheel forces itself to go the other way rapidly" (a drift's transition with the Shift Street mod's Nissan), "still 100 % strength feels way lighter than 10 %" (the game's force slider); his report read a delay of 22.0 ms, 1,791 rad/s² at full force, a friction of 2.2 %, "17.9 % from a straight line", "a resonance: 8 Hz, cut by the port", its peak torque "Automatic (not known)", and the loop made for 1,791 rad/s² and 24.5 ms. The same evening: "it reads wrong degrees too, sometimes: it asks me to turn the wheel right, and it says 1058 degrees" (his wheel is set to 900). The user's requests with it: a calibration that replays real scenarios with real forces and detects more by itself, in several passes that refine their result, and that finds the peak torque or asks for it. The rules: manual, "Force feedback: the game's slider, the steering's band and the passes". Everything below is the harness's (no device was moved).

### 50.1 His wheel on the desk

`ORF_WHEEL_PXN_TESTER` (`orf_ffbcal.h`): a light rim (1,980 rad/s² at full force), its force 16 ms late through its firmware and a 2 ms smoothing, x^1.25 of the level (less force at small levels), a dry friction of 2 % and a little damping, the motor's cogging, a clean 16-bit axis, every update taken; his controller file has no damper nor friction (the harness's `CDAMP 0`, `CFRIC 0`, `DAMP 0`, `FRIC 0`). Its peak torque is not known: 10 N m is the model's. Main's calibration (main 72e3ee0, `ERR 9`: the half turn 9 degrees past, his 856) reads on it what it read on his:

| | his report | the desk, main |
|---|---|---|
| delay of its force | 22.0 ms | 21.8 ms |
| acceleration | 1,791 rad/s² | 1,702 rad/s² (the model's 1,980) |
| the loop made for | 1,791 rad/s², 24.5 ms | 1,702 rad/s², 24.5 ms |
| a resonance | 8 Hz, cut | 7.9 Hz, cut (x 8) |
| its response 5 to 100 Hz | a dip from 8 to 30 Hz | 16 Hz 1.66, 23 Hz 1.01, 45 to 91 Hz 0.83 to 0.94; 8 and 11 Hz stopped |
| its friction, travel | 2.2 %, read | 1.1 %, read |
| its curve | 17.9 % from a line | a dead zone of 4.7 % (the same lack of force at small levels, read as a dead zone) |
| loop stiffness (the scenarios) | (the line under the box's edge) | 2.00 |

### 50.2 The "8 Hz": no resonance, and no cut in the steering's band

The sweep's sines run on the wheel at rest, their level a probe of a fortieth of a rigid wheel's level plus the start's friction (0.05 of a level on his wheel). Under it the wheel stuck, then broke free past a third of the speed limit; a frequency stopped on its speed was taken for a resonance at the frequency its motion crossed its mean: the sweep's own first frequency, 8 Hz (the trace: the 8 Hz probe held the wheel still for 0.05 s, then 0.18 units a second). Its "rise" over a rigid wheel at the level sent was under 2. Now (`HOT_RISE` 3): a stopped frequency is a resonance only past three times a rigid wheel's speed at the level sent; a frequency whose sine's level was under three times the start's friction is left out (its friction's response: the dip). On his desk wheel: no resonance; the points kept 16, 23 and 91 Hz.

Its cut cost the steering: a notch's lag at low frequencies is about 2 (0.6 − 1 / (2 peak)) / (2π f), 21 ms at 8 Hz, in the band where the loop crosses over and where a drift's transition plays. The loop was made for 44.2 ms (24.5 and the notch's) and the scenarios on a model with an 8 Hz resonance chose the stiffness 2. `ORF_NOTCH_MIN` / `FFB_NOTCH_MIN` 20 Hz: nothing is cut under it (the report: "A resonance: N Hz: in the steering's band, not cut", and a note). The desk's other resonances are past it (the PXN kind direct drive's 27.6 Hz, cut as before).

### 50.3 The oscillation in a drift's transition

The harness's `ffbloop` scenario `drift` (`SCEN drift`): the car at 60 km/h, a firm hand turns the wheel to a quarter of the lock in 1 s and holds it 1 s, the handbrake and full throttle 0.25 s, then a light hand (3 N m/rad) for 1.5 s and the wheel let go 3.25 s; measured from the light hand on: the motor's 3 to 20 Hz and the wheel's fastest. The SP Mod 180SX on his desk wheel, calibrated as he did, the game's force 100 %: main, the motor's 3 to 20 Hz 0.174 N m rms, 302 degrees a second, three swings at about 4 Hz after the hand relaxed ("the wheel forces itself to go the other way"); the same calibration without its notch 0.091; this branch (no resonance, loop stiffness 1, passes) 0.095 N m rms, 253 degrees a second, one swing. The same wheel 2 ms late instead of 18 (the harness): no swing; what is left on his is his wheel's delay, which the loop is made for. Graphs in the captures (`drift_*.png`).

### 50.4 The game's force at 10, 25, 50 and 100 %

The harness's `corner` (60 km/h, a quarter of the lock held by a firm hand: the motor's mean), `park` (at rest, 30 degrees: the motor's mean), `grip` at rest (a relaxed hand: the motor's 10 to 100 Hz) and `drift`, his desk wheel, the 180SX:

| The game's force | corner 60 km/h, the motor's mean (N m) | parking 30°, the motor's mean (N m) | at rest, a relaxed hand: 10 to 100 Hz (N m rms) | drift: the motor's 3 to 20 Hz (N m rms), the wheel's fastest |
|---|---|---|---|---|
| 10 % | 0.34 → 0.23 | 0.27 → 0.16 | 0.000 → 0.000 | 0.003 → 0.014, 2 → 13°/s (the wheel held by its friction) |
| 25 % | 0.66 → 0.47 | 0.33 → 0.20 | 0.000 → 0.000 | 0.024 → 0.045, 134 → 69°/s |
| 50 % | 1.06 → 0.92 | 0.37 → 0.27 | 0.000 → 0.000 | 0.069 → 0.072, 144 → 118°/s |
| 100 % | 1.56 → 1.95 | 0.40 → 0.42 | 0.000 → 0.000 | 0.174 → 0.095, 302 → 253°/s |

From 10 to 100 %, main 4.5 times in the corner and 1.5 times parked; now 8.4 and 2.6, and 100 % a quarter stronger than main's in the corner. The scenarios that choose the loop run at the game's full force whatever the slider is at the calibration (its worst case: the slider scales the loop after). Not ten: his wheel's own friction (0.2 N m) and the dead zone's fill are its own, whatever the slider (at 10 % they are most of what it gives), and at 100 % the car's stiffness passes the coupling's (manual, 5.).

The game's rule (spec_pc_entrees §18.2): the slider is the device's gain on every effect, so 10 % is a tenth of 100 % in everything. Main made the loop for the wheel at that gain (the same at the rim at any slider), which also set how much of the car's steady torque the coupling passed: at 100 % the car's stiffness was past the coupling's (a quarter of the 180SX's corner felt), at 10 % ten times softer and felt whole. Now the loop is made at the full force and the slider scales it with the rest (manual, "Force feedback: the game's slider, the steering's band and the passes", 1.). What does not scale on his wheel: its own friction (0.2 N m, 2 % of the model's 10 N m) and the dead zone's fill (the wheel's, after the gain): at 10 % the car's forces are near its friction.

### 50.5 Real forces, hands off: what a free wheel allows

The SP Mod cars on the harness (`ffb` corner, drift, kerb at 900 degrees; `spmod_forces.py`): the car's torque at the rim 19 to 32 N m at the grip's limit (their references 20.5 to 34.6 N m; `SteeringFFBMult` 2.5, the 180SX's 0 taken as 1), the level an unknown wheel gets 0.45 to 0.56 (the reference at half the range), a known 10 N m wheel in Real 0.54 to 0.67, changing at up to 8 to 13 levels a second; the kerbs 0.02 to 0.08.

A wheel let go holds no force: whatever its motor gives accelerates its rim, and a level L kept for the wheel's own delay τ (its force cannot be cut sooner) gives it a speed L A τ at least, A its acceleration at full force. Under the speed limit (200 degrees a second, unchanged): L at most v / (A τ). The desk's wheels: the gear and belt kinds, the 8, 15 and 25 N m drives any level (2 to 14 times the full force); the user's base without its rim 0.16; the PXN tester's 0.09. On his wheel no calibration can play a drift's 0.5 of its force with no hand on it without passing the speed limit at once, whatever its sequence: the forces of a drift are held by the driver's arms. So the calibration does not play the scenarios at their forces on the wheel; it measures what can be measured within the limits, says how far (the report's "Its force read up to"), never guesses past it (its curve's inverse in proportion past half again the highest force read, instead of a power law taken from a few percent up to 60 %), replays the scenarios on the wheel's model (§49.5), and refines its reading in passes (§50.6). The levels it sends are never more than the game will send (`orf_cal_set_cap`: the card's Wheel force, 0.6 at most); the limits of §46 and §49.2 are unchanged (angle, speed, Stop, Escape, Space, a device lost, 70 s a pass).

### 50.6 The passes

The user's: "several passes of tests, a result refined once data is in". `orf_cal_start_prior`: after the first pass, a pass planned from the best reading so far: its acceleration makes the brake, the returns, the sweep's probes and the steps' levels (the span the last steps tried, its top four fifths: a top step near the speed limit once may pass it the next time), no probe step, no travel (the first's is kept, `orf_cal_merge_travel`: 15 to 25 s of large turns read once). Until two in a row agree (`orf_cal_converged`: the acceleration within 10 %, the delay with its filter within 2 ms, the friction within a hundredth, the same resonance cut, the same loop stiffness) or three passes; the last when two agree, else the best (`orf_cal_better`: a rigid wheel's reading, then the smaller residual of the steps' fit); a later pass stopped by a limit (every force cut at once, as always) keeps the others. The report's first lines: "Passes: N: the last two agree; pass K kept" (or "stopped by a limit", or "they did not all agree"), the loop stiffness, the loop made for. A pass after the first takes 8 to 20 s on the desk's wheels.

The desk's twelve wheels (`ffbcal`, `ERR 3`; main → this branch):

| Wheel | main: acceleration, loop delay, resonance cut | this branch, each pass: acceleration (rad/s²), delay | kept: acceleration (the model's), loop delay, resonance cut |
|---|---|---|---|
| gear (a G29's kind) | 63, 7.0 ms, none | 63, 4.1 ms; 64, 4.1 ms | pass 2: 64 (63), 7.0 ms, none |
| belt | 79, 8.5 ms, none | 79, 5.9 ms; 80, 6.2 ms | pass 2: 80 (80), 9.0 ms, none |
| direct drive 8 N m | 265, 4.5 ms, none | 265, 2.0 ms; 265, 2.0 ms | pass 2: 265 (267), 5.0 ms, none |
| direct drive 15 N m | 334, 7.5 ms, none | 334, 5.0 ms; 334, 5.1 ms | pass 2: 334 (333), 8.0 ms, none |
| direct drive 25 N m | 413, 5.0 ms, none | 413, 2.0 ms; 411, 2.0 ms | pass 2: 411 (417), 4.5 ms, none |
| 15 N m, its software's spring | 329, 6.0 ms, none | 329, 3.5 ms; 154, 2.9 ms; 147, 2.7 ms | pass 1: 329 (333), 6.0 ms, none |
| 25 N m, its software's 6 ms filter | 440, 12.5 ms, none | 440, 10.0 ms; 412, 8.1 ms | pass 2: 412 (417), 11.0 ms, none |
| PXN kind, gear (play) | not read | not read twice | pass 1, not read (a wheel's defaults) |
| PXN kind, belt | not read | not read twice | pass 1, not read |
| PXN kind, direct drive | not read, 19.7 Hz cut | not read twice, 27.6 Hz | pass 1, 27.6 Hz cut (its model's 35.7) |
| 15 N m without its rim (the user's) | 1,517, 5.5 ms, none | 1,517, 3.0 ms; not read; 1,499, 1.7 ms | pass 1: 1,517 (4,286 with its simulated inertia), 5.5 ms, none |
| the PXN tester's | 2,166, 27.0 ms, 7.9 Hz cut | 2,166, 24.3 ms; 1,890, 22.7 ms; 1,863, 22.5 ms | pass 3: 1,863 (1,980), 25.5 ms, none |

A pass after the first takes 8 to 21 s. On the wheels read well the first time, the second agrees; on the spring's wheel and the bare base the later passes (their steps planned from a spring's or a strong simulated inertia's reading) read worse and the first is kept; on the PXN tester's the later ones come closer to the model (its delay 22.5 ms for the model's 18.2 and its 2 ms filter and the 2.5 ms tick). The closed loop with the calibration (`ffbloop`, every desk wheel, the GT and the 180SX let go at 100 km/h and held by a relaxed hand at 60 km/h, the 180SX's drift; 120 runs, main → this branch): the eight well-read wheels the same to the third decimal but the 6 ms filtered drive, whose second pass reads its filter (its loop 0.7 → 2: the motor 0.47 → 0.56 N m, no crossing, the buzz 0.003 both); the PXN kinds' buzz lower (direct drive: the GT held 0.034 → 0.018 N m rms, its let go 2 crossings → 0; belt 0.006 → 0.002); the PXN tester's drift 0.174 → 0.095 N m rms; no case crosses the centre more.

### 50.7 The peak torque

His report said "Automatic (its peak torque is not known)": the calibration knows a wheel's newton metres only from the makers' table, by the product's name DirectInput gives (`orf_wheel_known_peak`), and his wheel's was not in it (PXN's DirectInput names vary; only the V12 Lite was). The motion cannot tell it: a level gives the acceleration, torque over inertia, and neither is known alone (§49.3, the software's power likewise). A known weight hung on the rim (a known torque) would give it; not done (a weight, a lever and a procedure for the player). Now:

- PXN's VD6 (7 N m peak) and VD10 (12 N m) join the table, PXN's published figures as the retailers' listings of PXN's specifications give them (PXN's own page could not be read on 30 November 2026); the VD4 (5 N m in one summary only) is not taken;
- a wheel whose maker's figure is not known: the rotation's step asks for it ("Its peak torque in N m, on its box or in its manual (empty: not known)"); the report says "N N m (from its box: your figure)". It only scales the real force per car (§48.4): every level stays under the card's Wheel force, a share of the wheel's own maximum, so a wrong figure cannot push the wheel past its maximum.

### 50.8 The half turn: 1,058 degrees for 900

(Since 30 November 2026, evening, §51.5: a button takes it, or a hold within 4 degrees for 1.5 s; the rule below
restarted at a hand's tremor.) The half turn was read once the wheel had been still (under 0.03 of its half travel a second: 13.5 degrees a second on a 900 degree wheel) for 0.6 s: a hand that stopped on its way to change its grip, or still creeping to the end, was read there. The harness's hand (`HAND_PAUSE`, `HAND_PAUSE_S`): stopped 0.8 s at 153 degrees, main reads 1,059 degrees (his 1,058); at 120 degrees for 0.7 s, 1,349. Now: still under 0.01 of the half travel a second for 1.2 s, at the farthest it went (within 3 %): 900 in both. A hand 9 degrees past reads 857 in both (his 856: the hand's own error). The box asks to hold it still two seconds. The rotation kept is never the half turn's: Windows' or the one the player chooses wins (§48.5), the half turn checks it within 15 degrees.

### 50.9 What is measured, deduced, read or asked

| | how | why |
|---|---|---|
| rotation | read from Windows when its driver gives it, else asked (the value its software shows); the half turn checks it | an axis gives a share of its travel, never degrees |
| peak torque (N m) | the makers' table, else asked (its box, its manual) | a motion gives torque over inertia only |
| its software's power | asked (§49.3) | the same |
| acceleration, delay, filter | measured (the steps, in passes; the sweep's shape) | |
| friction, damping, spring, cogging | measured (the travel) | |
| dead zone, force curve | measured up to the level the limits allow, in proportion past it | the speed limit through its delay |
| simulated inertia, resonance | measured (the sweep: a rise; a cut only past 20 Hz) | |
| axis noise and step, updates, its friction effect's chatter | measured (at rest, the step sent every 5 ms) | |
| loop stiffness, clip margin, force at a standstill, the compensations | deduced (the scenarios on its model, §49.5) | |

### 50.10 At rest

His 29 November reports, a slight vibration at rest and cars very hard to turn at rest: on his desk wheel (the 180SX, no power steering in the mod: the engine running or not, the same), the motor's 10 to 100 Hz held at rest by a relaxed hand 0.000 N m rms before and after at every slider; parking 30 degrees, the motor's mean 0.40 → 0.42 N m at 100 % (0.27 → 0.16 at 10 %): light, the coupling a slow wheel can hold (no longer "very hard": the parking effort was capped on 30 November 2026, §49.11) (§50.4's table). A power steering (a car of the steering pack, §47) is driven by the engine since 30 November 2026: engine off, the parking effort is the manual one.

### 50.11 Not done

- The coordinator's idea, a monitor in the game that finds a sustained swing while driving and softens the loop (and offers to keep it): not made in this batch; the swing it would have caught (§50.3) had its cause in the calibration, now fixed. To decide.
- An integral in the coupling (the car's steady torque felt whole on a slow wheel): tried, the drift swung, removed (manual, 5.).
- The real wheel: the user's and the tester's.

### 50.12 Checks

- The harness: `ffbcal` (the twelve wheels, main and this branch: the table of §50.6), `ffbtune` (the PXN tester's: loop stiffness 2.00 → 1.00), `ffbloop` (120 runs, §50.6; the drift, corner, parking and rest at 10, 25, 50 and 100 %, §50.4), the half turn with a hand that stops on its way (§50.8), the SP Mod cars' forces (§50.5); logs, tables and graphs in the coordinator's captures (`ffb/pxn`).
- The launcher: `Open-rFactor.exe --calibrate-test 11` (the PXN tester's wheel, three passes, the report's first lines: the passes, the loop stiffness, the loop made for); `gen_ui_data --check` 0 to translate or to update (the 14 new texts in the 26 languages); `--check-fit` 0 out of their box (144,528 texts on 3,510 screens, 100 % and 150 %); the pictures (`--shot`): the rotation's step with the torque's question, the PXN tester's report.
- The simulation unchanged (`verify_branch.sh`): the harness 32/32 identical in float and on the PC, the walls −222.82 and −222.27; the smoke `f7f077e0a266` at 0 and 2 workers, as the reference; the rain smoke `701f7709247f` as main's `rfpc.exe`.
- The PC (with Rust) and the VPK built without a warning; `check_build --zlib` 115 sources compiled, none failed; `doc_refs` 0 broken; `site_stats --write` then `--check`; `make_public_release` 0 blocking.

### 50.13 To try

The PXN tester: the new port; close the game; Calibrate…: the half turn, held still two seconds at the half turn (it now waits for the wheel to be still at its farthest), the rotation his software shows (900), his wheel's peak torque from its box if the box asks for it (or empty), let go, tick, Start: up to three passes, about a minute and a half, hands off; the report: "Passes: … the last two agree", no "resonance at 8 Hz" expected, "Loop stiffness"; Apply. Then the 180SX (or his Nissan) at the game's force 100 % and 10 %: a drift's transition with the wheel held lightly then let go, a corner, parking. To send: a picture of the whole report (scrolled), the log's `ffb:` lines (the device's gain: "refused by the driver" or not), the DirectInput name the box shows (for the makers' table).

The user (his Cammus DDWB, 15 N m, without its rim at his first calibration): a new calibration (it starts from nothing, §49.9), with the rim on this time; the report's passes and loop; then a car of the Shift Street mod and the rF3 at 100 %: the force at 100 % should be ten times the force at 10 % (the slider now scales the whole loop, as in the game).
## 51. The wheels' makers (30 November 2026)

The user's question of 30 November 2026: is there not a driver for every wheel, "to implement every brand correctly in
the launcher"? There is none: DirectInput, the game's protocol and every wheel's on Windows, gives a share of an axis
and forces in a share of the device's range, never degrees nor newton metres; each maker keeps its wheel's rotation and
torque in its own program. His answer: "yes, add that, and everything that can help set every brand correctly". Then,
the same evening, his report on the calibration's half turn ("I turn it 90 degrees right and most of the time it does
not validate when I leave it there; I must start again several times") and his choice: validate it with a button.

### 51.1 The wheel recognised

The wheels pack (`packs/wheels/`, its `README.md` the rule, the sources and the confidence of each value; one INI file
per maker; read by `platforms/pc/shared/orf_wheels.c`): 64 models of 12 makers (Logitech, Thrustmaster, Fanatec, MOZA,
CAMMUS, Simagic, Simucube, VRS, Asetek, PXN, FFBeast, Turtle Beach). A device is the model whose USB identity (vendor and
product, from DirectInput's product GUID) it has and whose words (when it has any) its product name holds; else the
model of that identity without words (an identity several bases share: the Fanatec CSL DD, Gran Turismo DD Pro and
ClubSport DD; the MOZA R16 and R21; the Simagic Alpha series); else the model whose words are all in its name (a base
whose identity no source gives: the Simucube 2). The identity is the base's: a rim or a driver that changes the name
(Logitech's `G HUB` before it) does not change it. Data only: no model is named in the code.

What a model holds, each value only when a source gives it: its peak torque (its maker's figure; a second one when its
maker gives two for one identity: a power supply, a firmware, another page), its rotation (the most and the least its
program offers, its default), its drive (gears, belt, both, direct), its maker's program as Windows lists it, and the
traits of its firmware the port acts on (51.4). Sources: the makers' pages first (several refuse automated reading or
draw their figures by script: then as a search's summary of the page gave it, the page named); the USB identities from
Linux's drivers (the kernel's device table and `hid-lg4ff`, `new-lg4ff`, `hid-tmff2`, `hid-fanatecff`, `simagic-ff`:
numbers, read as facts, none of their code used) or from a log of the port with that base (the maintainer's CAMMUS DDWB
3416:1001, a tester's PXN VD6 36E6:400F and Logitech G29 046D:C24F). A value no source gives is left out: the
calibration measures it, or asks the player once.

The torque table of 29 November 2026 (`orf_wheel_known_peak`, names in the code) moved there; two of its values were
the CAMMUS C5's and C12's held torques: the pack has their peaks (7 and 15 N m), the force at a level of 1.

Who says what:

- **rfpc** (`plat_pc_dinput.c`), at a device with force feedback opened: `rfpc: the wheels pack: N models from M files`,
  then `rfpc: JOY1 "CAMMUS DDWB Wheel Base": the wheel recognised as CAMMUS DDWB (direct drive, its maker's peak 15 N m;
  packs/wheels cammus.ini), by its USB identity and its name`, or `... (VVVV:PPPP): a wheel the wheels pack does not
  name (not recognised: the calibration measures it all)`.
- **The launcher**, card "Force feedback", under "Wheel calibration": each wheel with force feedback plugged in
  (DirectInput's list only: no device opened, nothing sent), "CAMMUS DDWB Wheel Base: recognised as CAMMUS DDWB (Direct
  drive, 15 N m)." or "... (VVVV:PPPP): not in the port's list of wheels; the calibration measures it all.", and
  "Its maker's program (Pit House) was not found among the installed programs: its force feedback may need it." when
  Windows' list of installed programs (the uninstall keys' names, read in the registry) does not hold it (a model
  without a program to look for, or whose program runs without an installation, as Simucube True Drive, is not looked
  for). The calibration's box says the same under the device's name.

### 51.2 The makers' interfaces

| Maker | Interface | Licence | Used |
|---|---|---|---|
| MOZA | MOZA SDK (racing: its limit angle, torque limits; a C++ library built with MSVC 2022, and C#), through Pit House | none published on its page (`mozaracing.com/pages/sdk`: only its site's reservation of rights; its terms come inside its download, which was not taken) | no: a library the game must ship (Pit House does not install it), under terms not known; never shipped, and none on the player's machine to load |
| Logitech | Steering Wheel SDK (its own DLL, the game shipping it, G HUB running) | its own end user licence, inside the download; open projects that use it keep its DLL apart from their licence | no: its DLL is the program's to ship, not installed by G HUB; its licence not compatible as far as known |
| Fanatec | its SDK | given under an agreement (not public) | no |
| Thrustmaster, CAMMUS, PXN, Simagic, Simucube, VRS, Asetek | none public found | | |
| Windows | `Windows.Gaming.Input` (`RacingWheel.MaxWheelAngle`), Windows' own | Windows' | yes, since 29 November 2026 (§48.5): the rotation, when the driver gives it |

So no maker's library is loaded: the rule "loaded only if the player already has it, never shipped, read only" leaves
none that is both installed by the maker's program and under terms that allow it. The wheels pack takes their place
for what their makers publish; what neither gives is measured or asked.

### 51.3 What the calibration does with it

Each value says where it comes from, in the report:

| Value | Order | The report |
|---|---|---|
| rotation | Windows' (`MaxWheelAngle`), else its maker's default (the pack), else the half turn's; the player confirms the one his program shows, the half turn checks it (within 15 degrees); past its maker's most, the box says so | "Rotation: 900° (its maker's default; your half turn read 897°)", "from Windows", "chosen by you", "from your half turn" |
| peak torque | its maker's (the pack: one figure), else asked once: with its maker's two figures shown when it has two ("Its maker gives 5 N m or 8 N m (its power supply, its firmware): type yours above (empty: 5)"), else from its box or its manual (empty: not known) | "15 N m (CAMMUS DDWB)", "(from its box: your figure)" |
| drive | its maker's (the pack), else measured (a dead zone read: gears or belt; none: a direct drive) | "Its drive: Direct drive (its maker's)", "Gears or belt (measured)" |
| acceleration, delay, frictions, damping, spring, curve, resonance, noise, updates | measured (§46, §48, §49, §50) | as before |

The drive is a starting point the measures refine, used where they cannot tell: its own damping and friction past the
game's column are a direct drive's software (taken off, said) or a gear or belt wheel's mechanism (left), also on a wheel
whose steps could not be read (play in its gears: no dead zone read, which made a gear wheel a direct drive). The dead
zone itself stays the measured one (bounded by the level that started the wheel, §49.3). On the desk's wheels the
settings are the same with or without the maker's drive (`WDRIVE` 0, 1, 2 on `ffbcal` 0, 7, 8, 10, 11: their own damping
is under the game's column); it decides only on a wheel whose mechanism's damping passes the column without a dead zone
read.

### 51.4 The firmware's particularities

What Linux's drivers of these wheels document (described in words in `packs/wheels/README.md`; their code not used):
on Windows a wheel's force goes through its maker's driver or Windows' own HID force feedback driver, for which those
firmwares are made, and Linux's drivers correct where Linux's own force feedback code differs. What depends on what a
program sends is what the port can meet; the port choice `~Wheel Firmware Fixes` (PC 1, Vita 0, hidden; 0: DirectInput
as the game uses it) acts on it, for every wheel concerned, by a trait of the pack or by what the device answers, never
by a model's name:

- **Periodic effects only as sines** (Linux's universal-pidff for the PXN V10, V12, V12 Lite and the Lite Star GT987;
  simagic-ff for the Simagic bases): the game's periodic effects (the steering's vibration at effects level 4,
  `FFB steer vibe wave type` 1 to 4; the pedals') would be refused or played wrongly. The trait `sine_only`: a sine of
  the same period and magnitude; on any wheel, a periodic effect whose waveform the device refuses is made again as a
  sine, and its others with it (logged once).
- **A condition's direction along the wheel's axis** (universal-pidff fixes MOZA's conditions to the east, along X): the
  game's friction, damper and springs already have a direction along their axis (+1 or −1); the calibration's own
  friction effect had 0: now along its axis, as the game's.
- **The device's gain** (Linux's pidff sets it only when the device has one): a driver that refuses DirectInput's
  device gain left the game's force slider without effect: each effect then carries it (the effect's gain times the
  game's), the log says "refused by the driver: each effect carries it". Since 30 November 2026, evening, with the port's
  model the device's gain is asked at full and the game's is carried by the levels and the effects' own values (§52,
  manual "Force feedback: the game's slider carried by the levels"): this one serves the game's model.
- Not met (said in the pack's README): an infinite duration (the port asks `INFINITE`, which Windows' driver turns
  into the PID's own), a start delay (0, as the game's), a spring's centre offset ignored (Simagic, also on Windows: the
  game's springs have none), a flood of parameter updates (Simagic: the port sends the steering's level only when it
  changed, 400 times a second at most), the command rates of Logitech's, Thrustmaster's and Fanatec's drivers (2 ms,
  8 ms by default and 2 ms working, 2 ms: the port's 2.5 ms), the compatibility mode of Logitech's wheels without their
  driver (046D:C294, a Driving Force EX: recognised as such, 270 degrees at most, and its program said missing).

### 51.5 The half turn taken by a button

His report: the half turn (or the quarter turn) did not validate while he held the wheel there. Its rule (§50.8:
still under 0.01 of the half travel a second, 4.5 degrees a second on a 900 degree wheel, for 1.2 s, at 97 % of the
farthest point) restarted at a hand's smallest tremor and never ended for a hand that went past and came back a little.
Now (`orf_rot_press`, `orf_rot_step`, `calib.c`):

- **A button**: at the rotation's step, any button of the wheel (the device whose axis moved the most), of another
  DirectInput device plugged in (a button box), or Enter takes the turn where the wheel is: its readings of the 100 ms
  before the press averaged. A press is a button going down after the step started (one held from before does not
  count); it is ignored while the wheel has turned less than 0.05 of its axis or sits at its axis's end. Reading a
  wheel's buttons sends nothing to it.
- **The automatic reading, the fallback**: the readings within 4 degrees of the turn, peak to peak (the travel so far
  standing for the turn's degrees: half a turn or a quarter), for 1.5 s, where the hand stopped, its readings averaged
  over the hold; no condition on the farthest point. A held hand's tremor (a degree) passes; a grip changed on the way
  (the PXN tester's 0.8 s at 153 degrees, read 1,058 degrees on 30 November 2026) is shorter than the hold.
- The box: "Hold the wheel straight, then turn it half a turn to the right (the top of the rim at the bottom), then
  press any button of the wheel (or Enter), or hold it still two seconds." (and its quarter turn's), in the 26
  languages.

The harness's `ffbrot` (`tools/simtest/sim.c`: the hand of the calibration's tests, 180 degrees and its error of −9 to
9 degrees in 0.8 s, with or without a pause at 153 degrees for 0.8 s or at 120 degrees for 0.7 s, a tremor of 1 degree at
4 or 9 Hz, a turn 10 degrees past and back; 90 cases a wheel, read three ways; first time: taken within 6 s and agreeing
with the rotation):

| Wheel (the model) | main's rule of 30 November 2026 | the automatic rule | a button 0.4 s after the hand got there |
|---|---|---|---|
| gear (a G29's kind), 900° | 15 of 90 (75 never taken: every tremor, every turn past and back) | 90 of 90 | 90 of 90 |
| direct drive 15 N m, 900° | 15 of 90 | 90 of 90 | 90 of 90 |
| the PXN tester's, 900° | 15 of 90 | 90 of 90 | 90 of 90 |

No reading is wrong in any rule (the pauses are never taken: 0 of 270 cases); the readings 854 to 951 degrees for 900
are the hand's own error (171 to 189 degrees turned); taken 2.6 s (main), 3.0 s (automatic), 1.85 s (button) after the
turn's start. The calibrations of `ffbcal` start 0.3 s later after it (the hold): their readings move within their
spread from one start to another (the gear wheel's acceleration 64 → 62 rad/s², the 15 N m drive's loop 8.0 → 7.5 ms,
the PXN tester's kept pass 1,863 → 1,994 rad/s² for the model's 1,980).

### 51.6 Every brand: what helps to set it

For the player (the card, the box, the log say the wheel found; nothing to set in the maker's program for the port):

- **Logitech** (G25, G27, G29, G920, G923, PRO): G HUB installed (without it a G25 to G29 stays in its compatibility
  mode, a Driving Force EX of 270 degrees: the card says it); its rotation 900 by default (the box starts from it); its
  torque 2.3 N m (G29, G920, G923) and 11 (PRO), its maker's.
- **Thrustmaster** (T150, TMX, T300 RS, T248, TX, TS-XW, TS-PC, T-GT, T818): its drivers' package installed (its force
  feedback needs it); its rotation set in its control panel (the box asks it); a T-GT II shows a T300 RS's identity.
- **Fanatec** (CSL DD, Gran Turismo DD Pro, ClubSport DD, Podium DD1 and DD2, CSL Elite, ClubSport V2 and V2.5): its
  driver installed; the CSL DD and the GT DD Pro give 5 or 8 N m (the Boost Kit 180), the ClubSport DD 15 or 12 (its
  firmware): the box asks which; its own SDK is not public.
- **MOZA** (R3 to R21): Pit House; the R16 and R21 share an identity (their name tells them apart, else the torque is
  asked); its SDK is not used (51.2).
- **CAMMUS, Simagic, Simucube, VRS, Asetek, PXN**: their peak torques from their makers (the box asks the VRS's 9 or
  20); the Simagic and the PXN V10, V12 and V12 Lite get their periodic effects as sines.
- **Any other wheel**: recognised or not, the calibration measures it; its rotation is the one its program shows, its
  torque from its box. A model added to the pack (`packs/wheels/README.md`: its USB identity from the card's sentence
  or the log, a figure with its maker's page) is recognised by the next version.

### 51.7 Checks

- **rfpc** with test wheels of the platform's test words given identities of the pack (`joysim`, the smoke's frozen
  profile, effects level 4, the steering's vibration asked as a square): "PXN V12 Lite" 11FF:1112, "CAMMUS DDWB Wheel
  Base" 3416:1001, "Driving Force" 046D:C294, "Some Wheel" 1234:5678, "Logitech G HUB G29 Driving Force Racing Wheel
  USB" 046D:C24F, "PXN VD6" 36E6:400F, "FANATEC Wheel" 0EB7:0020: each recognised as its model (the Fanatec base as "CSL
  DD, Gran Turismo DD Pro or ClubSport DD" by its identity alone, the Driving Force as a Logitech wheel in its
  compatibility mode), the unknown one said not recognised; the PXN V12 Lite's steering vibration made as a sine, the
  CAMMUS's as the game's square; with `~Wheel Firmware Fixes=0`, the PXN's as the game's.
- **The machine's own controllers**, DirectInput's list only (no device created, nothing sent): the maintainer's CAMMUS
  DDWB Wheel Base 3416:1001 recognised as CAMMUS DDWB by its identity and its name; its pedals, handbrake, rim and
  shifter adapter (no force feedback) left aside.
- **The launcher**: `--calibrate-test N --calibrate-identity "<name>@VVVV:PPPP"` (the simulated wheels given the
  pack's identities; the half turn taken by a button pressed 0.4 s after the hand got there): the G29's report
  "Rotation: 900° (its maker's default; your half turn read 892°)", "Its drive: Gears (its maker's)", "Direct drive
  wheel torque: 2.3 N m (Logitech G29 Driving Force)", and under the device "Its maker's program (G HUB) was not found
  among the installed programs" (G HUB is not on the test machine); the CAMMUS's "Direct drive (its maker's)", 15 N m;
  the CSL DD's torque asked with its maker's two figures; an unknown wheel "Not in the port's list of wheels: everything
  is measured.", its drive measured. The pictures (`--shot`, English and French): the rotation's step with the button,
  the box's device and its model, the card's "CAMMUS DDWB Wheel Base: recognised as CAMMUS DDWB (Direct drive, 15
  N m).". `gen_ui_data --check`: 0 to translate or to update (the 26 new texts in the 26 languages, the 3 they replace
  removed); `--check-fit` 0 out of their box (145,556 texts on 3,510 screens: the 27 languages at 100 % and 150 %, the card with a recognised wheel and every step of the box among them).
- **The harness**: `ffbrot` (51.5); `ffbcal` with the maker's drive (`WDRIVE`); the calibrations of the desk's wheels
  as before within their spread.
- **The simulation unchanged** (`verify_branch.sh`): the harness 32/32 identical in float and on the PC, the walls −222.82 and −222.27; the smoke `f7f077e0a266` at 0 and 2 workers, as the reference; the rain smoke `701f7709247f` as main's `rfpc.exe`.
- The PC (with Rust) and the VPK built without a warning; `check_build --zlib` 115 sources compiled, none failed;
  `doc_refs` 0 broken; `site_stats --write` then `--check`; `make_public_release` 0 blocking (its list of packs taught the wheels pack: `.ini` and `.md` files only, as the steering pack's).

### 51.8 To try

The user (his CAMMUS DDWB): the card "Force feedback" says "CAMMUS DDWB Wheel Base: recognised as CAMMUS DDWB (Direct
drive, 15 N m)."; Calibrate…: turn the wheel half a turn, press a button of the wheel (or hold it still two seconds):
it is taken at once; the rotation his program shows; the report's "Its drive: Direct drive (its maker's)", "Rotation:
900° (chosen by you; your half turn read …°)". The log's `rfpc: JOY…: the wheel recognised as CAMMUS DDWB` line. The
PXN tester: the same; his VD6 recognised (7 N m, its maker's peak: no torque asked any more). To send: a picture of the
card's sentence (for a wheel not recognised: its USB identity, to add it to the pack).

## 52. The force feedback's recorder (30 November 2026)

The PXN tester's report of 30 November 2026, evening ("overall it is smooth, but it has force peaks that make it oscillate and knock violently"; "at 2 % it feels more violent than at 100 %") and the user's request: "a way to get logs out of it, to record everything that happens in his wheel". A recorder that a player or a tester switches on, then sends one file with his report; the tools that read it and replay it on the desk; and, found on the desk without waiting for his file, the cause of the slider "the wrong way round" and of the peaks, fixed (manual, "Force feedback: the game's slider carried by the levels").

### 52.1 Switching it on

- **The launcher**: the Debug page's card "Force feedback recorder" (Controls' card "Force feedback" until 3 December 2026, §40.13), the switch "Record the force feedback (for a report)", off by default; switched on, its rows "Mark key" (Scroll Lock by default; Pause, Insert, the keypad's * and /, F9 to F12, none), "Mark button on the wheel" (none by default, buttons 1 to 32 of the steering's wheel: one the game does not use) and "Force feedback recordings" (how many, where, "Open the folder"). Texts in the 26 languages.
- **rfpc.ini** (or the command line): `FFBRecord=1` (0 by default, an option off by default as the others), `FFBRecordMarkKey` (a DIK code: 70 Scroll Lock by default, 0 none), `FFBRecordMarkButton` (1 to 32, 0 none by default). `rfpc`'s options line at its start says `FFBRecord`.
- **A mark**: pressed while driving when the wheel knocks or swings, it is written into the recording ("mark n=3 by=key"), the log says it (`ffb: mark 3 in the force feedback's recording`) and the screen shows "FFB MARK 3" at the top right for 1.5 s, so that the driver knows it was taken.

### 52.2 The file

One file per session (from the track's load to its unload: `ffb_session_start`, `ffb_session_end`; at the program's end too, `plat_at_exit`), `<port folder>/ffbrec/ffb_<date>_<time>.ffbrec` (the port's folder is `run` beside `rfpc.exe`, `RunDir`); the folder keeps the ten newest, the oldest removed when a new one starts. Numbers only: no name of the player, no folder of his machine (the car is named by its path under the game's `Vehicles` folder, the wheel by the product name and USB identity DirectInput gives).

- **Its header** (text, `key=value`): the format, the program's revision (`rfpc 0.1 (<commit>)`, the launcher's `version.cmake` written for `rfpc` too), the marks' key and button; the wheel: its slot, product name, USB identity, axis and actuators, the wheels pack's model (maker, drive, its maker's peak torque, rotations), the device's gain asked and whether the driver took it, the gain each effect carries, sines only; the calibration (this wheel's, another's, none), the rotation and its source, the torque and its source; the model and how the game's gain reaches the wheel; the controller file's keys of the force feedback (`FFB Gain`, `FFB Effects Level`, the steering force's input and output max and exponent, the damper and the friction, the vibration, the rest); every port choice of the force feedback, the controllers and the steering per car; the car; the fields of each stream with their scale and unit.
- **The ticks** (each tick of the force feedback's thread, 400 a second): its time (under the player's lock) and its order number, its period, the wheel's reading's time and the level's sending's (DirectInput's call) time and result, sent or not, the level sent, the wheel read or not, the steps' clock played and its lag; the car as the player interpolates it (its torque with and without its patches' twist, its command, dT/du, dT/d(du/dt), its speed); the wheel (its command read, filtered, past the car's lock, its rate); the loop (the coupling's spring and damper and the rack's side, the coupling's torque, the column's damping and friction, the power steering's scale, their sum); every stage of the level (the model's at the game's full force and its clip, the fade, Mimic Steering, the soft stop, with the game's gain, its software's effects taken off, after its filter's lead and its resonance's cut, held under the wheel's force, its dead zone filled and its curve inverted: sent), the fill's width and the axis's noise; the tick's event (`FfbTrace`, `ffbmodel.h`: what the tick did, written at each tick as plain values).
- **The steps** (each step of the player's car, 360 a second): its clock, when the frame queued it and its order number, the torque and its parts (felt, total, trail, caster, scrub, load, other, twist, legs, bar, dynamic, base), the speed, the command, dT/du and dT/d(du/dt) with the command's rate, the power steering's assist lost, the level the frame made of it and its clip, each front patch's twist law (8 values each).
- **The frames** (each frame's ingestion): its time and order number, its last step's clock, the interval since the frame before, the player's aim (driving or not), Mimic Steering's level, the playback's depth.
- **The events** (text): `settings` and `wheelcal` (every setting the player was given, at the start and at each change: the car's reference, the scale, the loop, the calibration's corrections), `car` (its HDV, reference, multiplier, rotation), `reset` (the effects made again, the device's gain asked and taken), `drive on/off`, `pause on/off`, `focus lost/back`, `mark`, and from the ticks `clip_on/off` (the torque past the range), `peak` (the level sent changing by more than 0.2 within 10 ms, once in 50 ms at most), `lost`/`back` (the wheel's reading), `failed` (a sending refused, its HRESULT), `slow` (a tick four times late), and `end` (the records the rings could not hold).
- **The format**: `ffbrec.h` (and `tools/ffbrec.py`'s help): a header of 64 KiB, then slots of 64 KiB holding zlib chunks; a stream's records as columns, each value over its field's scale as an int32 difference from the one before (smooth signals compress 6 to 12 times). The first 32 slots hold the session's start, the next 224 are a ring: **16 MiB at most** (with the header 16.06 MiB). The sessions of 52.7 at real time: 13 to 17 KiB a second (a tick 14 bytes, a step 25, a frame 4: the test's virtual wheel; a wheel read adds its columns' changes): about the first 2 minutes and the last 14 to 18.

### 52.3 Its cost

Nothing in the force feedback's thread but copies: the tick's record (about 250 bytes) into a ring allocated at the first recording (20 s of ticks; the steps' and the frames' rings the same in the frame), with two atomic counters, no lock, nothing allocated, nothing written to the disk; the reading's and the sending's times are two more clock readings. The recorder's own thread drains the rings every 50 ms, packs and compresses them and writes each chunk where it goes (a slot's header after each), and its file is closed at the session's end and at the program's. The simulation reads nothing of it (the smokes and the harness unchanged, 52.7). Measured (`rfpc` headless, the test's virtual wheel, the model playing, 7,300 ticks each; the thread's sendings' times of `ffblog`): the thread's period 2.53 ms median, 3.03 at 99 %, 3.08 at most without the recorder; 2.55, 3.01, 3.05 with it; no record dropped. The frame's force feedback (`prof ffb`, dominated there by `ffblog`'s lines and six steps a frame at a thousand frames a second) 227 to 233 µs a frame without, 240 to 260 with.

### 52.4 The tools

- `tools/ffbrec.py summary <file>`: the header; the time recorded; the thread's period (mean, median, 99 %, late ticks), the wheel's readings and their time, the levels sent, the device's calls (time, refusals); the level and the clip; the marks, the events; the largest peaks of the level sent and the wheel's swings found (1 s windows where its rate turns back more than six times).
- `tools/ffbrec.py plot <file> <folder> [--span 4] [--peaks 5] [--at T]`: a PNG around each mark, each of the largest peaks and each time given: the car and the loop (N m), the levels (the model's, with the game's gain, sent), the wheel (its command, past the lock, the rack's side), its rate, the thread's period and the device's call; the events as lines.
- `tools/ffbrec.py csv <file> <ticks|steps|frames|events> <out.csv>`; `tools/ffbrec.py replay <file> <window.txt> [--at mark:N|peak:N|<s>] [--span 20]`: the window for the harness.
- **The harness's replay** (`tools/simtest`, `sim ffbreplay <window.txt> <csv>`): the player given the recorded settings, every recorded step queued and every frame ingested in the order the player's lock saw them (their order numbers); `OPEN=1` at the recorded ticks with the wheel where it was read (the check that the recording is whole: the levels sent come back), else on a desk wheel (`PROFILE`, the PXN tester's by default; `FW_GAIN`; `GAIN` the game's gain instead of the recording's) held by a hand on the path the recorded wheel took (`HK`, `HC`; 0 let go): the rim's force, its peaks and rebounds as `ffbloop`'s.

### 52.5 The desk's firmware and the scenarios

- `OrfWheel`'s `fw_gain`, `fw_gain_at` (`orf_ffbcal.h`): the gain a wheel's firmware is given (the device's or each effect's) and where it acts: on the level before its drive (the PID's rule, what the harness did before), on its force past its drive's curve, or not at all. `ffbloop`'s `FW_GAIN` 0, 1, 2.
- `ffbloop`'s `SCEN kerb`: at 80 km/h, Brianza's kerb (its `TDF` values) under the left wheels for 40 m from 10 m ahead, the wheel held straight by a relaxed hand.
- `ffbloop rim:` in every scenario from the release: the motor's mean, |mean|, rms and most; its largest change over 10 ms; its changes past `KNOCK` N m (0.5) over 10 ms a second (counted once each: the "knocks" a hand feels); the rim's rebounds a second (its speed reversing past 20 degrees a second each way).

### 52.6 The slider the wrong way round and the peaks, on the desk

The PXN tester's desk wheel (`ORF_WHEEL_PXN_TESTER`, 50.1), calibrated as his (three passes: a dead zone read 3.3 %, its curve's inverse 0.099 to 0.520, 1,898 rad/s², 25.5 ms), the SP Mod 180SX, his controller file (no damper nor friction), level Full; `main` 889723d, the game's gain 2, 5, 10, 25, 50 and 100 %. With the gain applied to the level (the PID's rule) the force follows the slider (the corner 0.039 N m at 2 %, 0.22 at 10 %, 1.45 at 100 %; no knock). With a firmware that does nothing with the gain:

| The game's gain | corner: the motor's \|mean\| (N m) | at rest, a relaxed hand: knocks a second, the largest change over 10 ms | kerb: knocks a second | drift: the wheel's fastest, its swing |
|---|---|---|---|---|
| 2 % | 5.22 | 35.0, 8.96 N m | 31.4 | 2,086 °/s, 16.3° rms |
| 5 % | 5.22 | 35.0, 8.96 N m | 31.4 | 2,086 °/s, 16.3° rms |
| 10 % | 3.83 | 34.3, 5.49 N m | 36.0 | 1,262 °/s, 6.6° rms |
| 25 % | 2.28 | 1.5, 1.41 N m | 37.7 | 377 °/s, 4.5° rms |
| 50 % | 1.77 | 0.75, 1.36 N m | 0 | 216 °/s, 4.3° rms |
| 100 % | 1.45 | 0, 0.12 N m | 0 | 178 °/s, 3.5° rms |

The cause (manual, "Force feedback: the game's slider carried by the levels"): the corrections of the wheel's own (its dead zone's fill, at 2 % half the wheel's force with the level's sign around the centre) divided by a gain the firmware never applied. With a firmware that applies it to its force past its drive's curve: no knock, but 2.6 times the force at 2 % (0.105 N m) and a buzz at rest from 5 to 25 % (0.21 to 0.25 N m). The recording's peaks at 100 % on his desk wheel: none (the drift's transition at 178 degrees a second, the largest change over 10 ms 0.33 N m).

After (the device's gain at full, the game's carried by the levels), on every firmware rule the forces of the PID's rule before. The twelve desk wheels, the five scenarios (corner, drift, park, kerb, held at rest), the game's gain 2, 10, 50 and 100 %, before → after, the most of the scenarios (`ffbloop`, 1,440 runs):

| Wheel | firmware ignoring the gain, at 2 %: \|force\|, 10 ms change, knocks a second | the same at 10 % | gain on the force past its curve, at 10 % | gain on the level (the PID's), every slider |
|---|---|---|---|---|
| gear (G29 kind) 2.2 N m | 1.53 N m, 1.55, 0.25 → 0.000, 0.000, 0 | 1.20, 1.31, 0.25 → 0.04, 0.003, 0 | 0.12 → 0.04 N m | unchanged |
| belt 4 N m | 2.77, 1.74, 0.5 → 0.02, 0.001, 0 | 2.04, 1.16, 0.5 → 0.17, 0.006, 0 | 0.21 → 0.17 | unchanged |
| direct drive 8 N m | 3.80, 4.65, 0.5 → 0.08, 0.011, 0 | 3.80, 0.56, 0.25 → 0.38, 0.056, 0 | 0.38 → 0.38 | unchanged |
| direct drive 15 N m | 7.03, 0.72, 0.71 → 0.14, 0.013, 0 | 7.03, 0.72, 0.86 → 0.71, 0.071, 0 | 0.71 → 0.71 | unchanged |
| direct drive 25 N m | 11.79, 1.48, 1.0 → 0.24, 0.027, 0 | 11.78, 1.48, 1.14 → 1.19, 0.148, 0 | 1.19 → 1.19 | unchanged |
| 15 N m, its software's spring | 4.40, 13.9, 0.5 → 0.12, 0.117, 0 | 1.82, 13.3, 0.25 → 0.22, 0.60, 0.25 | 0.23 → 0.22 | unchanged |
| 25 N m, its software's filter | 11.66, 1.32, 0.43 → 0.24, 0.019, 0 | 11.65, 1.26, 0.29 → 1.18, 0.098, 0 | 1.18 → 1.18 | unchanged |
| PXN kind, gear | 0.64, 0.48, 0 → 0.000, 0.000, 0 | 0.64, 0.48, 0 → 0.02, 0.023, 0 | 0.07 → 0.02 | unchanged |
| PXN kind, belt | 1.28, 2.41, 102.5 → 0.000, 0.000, 0 | 1.28, 2.41, 102.5 → 0.08, 0.22, 0 | 0.13 → 0.08 | unchanged (its firmware's cut at each update: 95 to 103 at 50 and 100 %, before and after) |
| PXN kind, direct drive 6 N m | 2.49, 6.50, 3.25 → 0.05, 0.12, 0 | 2.49, 6.50, 3.25 → 0.25, 0.48, 0 | 0.25 → 0.25 | unchanged |
| 15 N m without its rim (the user's) | 3.22, 9.52, 26.5 → 0.07, 0.074, 0 | 3.14, 6.88, 18.8 → 0.31, 0.26, 0 | 0.32 → 0.31 | unchanged |
| the PXN tester's | 5.22, 9.58, 35.0 → 0.04, 0.025, 0 | 3.83, 5.84, 36.0 → 0.24, 0.11, 0 | 0.40 → 0.24 | unchanged |

"Unchanged": the 240 runs of the PID's rule the same within 0.002 N m in their means (the knocks of the two PXN kinds with play, held at rest at 50 %, chaotic: 2.25 → 3.0 and 0.75 → 0.5 a second). At 100 % every rule gives the same as before. The corner against the slider now, any firmware: the direct drives and the user's base 2, 10, 50 %; the PXN tester's 2, 14, 51 %; the gear and belt wheels 0 to 1, 4 to 9, 47 to 49 % (their friction holds the smallest forces).

The replay of a recording (52.7) shows it end to end: a session of `rfpc` (the test's virtual wheel, `nopad`; the rTrainer at Brianza with `ffbdrive=corner`, the PXN tester's calibration given as `~FFB` options) replayed on his desk wheel held straight by a relaxed hand: main's model with a firmware ignoring the gain, at 2 % the motor 2.51 N m |mean|, 9.9 at most, 17.4 N m within 10 ms, 11.9 knocks a second; at 10 % 2.08 N m, 11.4 knocks; this branch 0.009 N m, 0.06 at most, no knock at 2 % (0.05 N m and 0.06 knocks a second at 10 %), the same as a firmware that applies the gain, before and after; at 100 % 0.27 N m, the same for every one.

### 52.7 Checks

- **The recordings** (`rfpc` with `nopad`, nothing sent nor read; the frozen profile of the smoke, `ffblog=LogitechG27` for the model to play; headless and in a window of 960 × 540, sound at 2 %): the file opened at the session's start and closed at the program's end (`end ... dropped_ticks=0 dropped_steps=0`); the marks sent by `window.txt`'s `key 70` taken ("FFB MARK"), at their times; the header without any folder of the machine; a headless run of 18.5 s (the simulation faster than real time: 6,300 steps a second) 3.6 MiB, real-time sessions of 16.1 and 18.0 s 274 and 368 KiB.
- **The replay's check** (`OPEN=1`): the levels sent come back within 0.0016 to 0.0032 rms (0.03 to 0.13 at most, at a level's jump of 2 within a tick: the steps' values rounded to their fields' scales) on three recordings, the steps' clock played within 24 µs.
- **The desk** (`ffbloop`, `FW_GAIN`, `SCEN kerb`, `ffbloop rim:`): the tables of 52.6; the harness built against main's model (`HARNESS_DEVICE_GAIN`) gives main's figures byte for byte.
- The simulation unchanged (`verify_branch.sh`): the harness 32/32 identical in float and on the PC, the walls −222.82 and −222.27; the smoke `f7f077e0a266` at 0 and 2 workers; the rain smoke `701f7709247f` as main's `rfpc.exe`.
- The PC (with Rust) and the VPK built without a warning; `check_build --zlib`; `doc_refs`; `site_stats --write` then `--check`; `make_public_release`; `gen_ui_data --check` 0 to translate or to update (the 15 new texts in the 26 languages); `--check-fit` 0 out of their box (146,256 texts on 3,510 screens, the 27 languages at 100 % and 150 %, the recorder's rows shown); the card's pictures (`--shot --more`, English and French).

### 52.8 For the tester

Switch on "Record the force feedback (for a report)" in the launcher's card "Force feedback" (choose a mark key, or a button of the wheel the game does not use); drive as usual, at the force he likes; each time the wheel knocks or swings, press the mark at once ("FFB MARK n" on the screen); quit; "Open the folder" in the card: send the newest `ffb_….ffbrec` file (zipped if the forum asks, 16 MiB at most) with the program's version (the card's About page, or the file's own header) and a word for each mark. Read with `python tools/ffbrec.py summary` and `plot`; a mark replayed on the desk with `ffbrec.py replay --at mark:N` and `sim ffbreplay`.

## 53. The PXN tester's recordings: the transitions (30 November 2026)

The PXN tester's eight recordings of 30 November 2026, evening (`rfpc` 1a77514; his PXN VD6, a direct drive of 7 N m, 900°; the Shift Street mod's Nissan 180SX, its level 1 for 78.1 N m of the car, in drifts; the game's force 10 to 50 %, the minimum force 1 % or 29 %; the coordinator's analysis and files in the captures, `ffb/tester_2026-11-30`): the loop's torque of the other sign than the car's, beyond it, and the level from one end to the other within 10 ms. The rule: manual, "Force feedback: the car's torque behind the coupling, bounded". Everything below is the harness's: the recordings replayed (`ffbrec.py replay`, `sim ffbreplay`), no device moved.

### 53.1 The replay, made whole

`tools/ffbrec.py replay` now puts the car's lines (its steps' band, `hop`) and the effects made again (`reset`) in the window, and `sim ffbreplay` starts a new player at a reset (as `ffb.c`'s thread does: `out_start`), takes the band and fades the force at a pause; its CSV has the loop's columns (the car, the torque, the stiffness, the rack's side, the wheel, the level). Main's model replayed so at the recorded wheel (`OPEN=1`) gives the recordings' own figures (below: the same to the tick), so the replay is the tester's session; on the desk his wheel (`ORF_WHEEL_PXN_TESTER`) is held by a hand on the path his took (`HK` 15 N m/rad, `HC` 0.3).

### 53.2 What the recordings show, and why

Measured over the driving time (`drive on` to `drive off`): the loop's torque of the other sign than the car's and more than 40 N m from it (the share of the time, its largest), the largest torque against the car's level 1 (78.1 N m), the level sent changing sign by more than 0.15 within 10 ms ("inversions", each counted once) and changing by more than 0.15 within 10 ms ("jumps"). The cause (manual, the section above, 1.): the car's tangent continued over the coupling's twist (the rack's side 0.3 to 1.1 of a command past the wheel, beyond the lock: 0.85 at 15.55 s of 23-07-51 while the wheel was at −0.10), a negative stiffness past the aligning moment's peak (the car's −42 N m given as −77), then a stiffness rising from 0 to 1,068 N m a command within 0.1 s as the front gripped again (+171 N m); at a standstill (23-27-30, 5.75 s) the rack behind the steps' command; after the effects' reset the axis read at its centre, then 0.78 of a command in a tick (1,410 N m).

### 53.3 Before and after, at the recorded wheel (open loop)

| Recording (the game's force, minimum force) | the other sign, % of the driving (largest N m) | largest \|torque\| / level 1 | inversions | jumps |
|---|---|---|---|---|
| 23-07-51 (48 %, 1 %, wheel force 70 %) | 7.97 (176) → 1.01 (34) | 2.26 → 0.93 | 21 → 1 | 26 → 10 |
| 23-11-40 (50 %, 1 %, 70 %) | 7.02 (105) → 1.12 (21) | 1.36 → 0.70 | 8 → 3 | 15 → 8 |
| 23-14-36 (75 % then 10 %, 29 %) | 4.62 (214) → 0.22 (24) | 2.74 → 0.74 | 19 → 14 | 13 → 8 |
| 23-16-07 (10 %, 29 %) | 7.38 (316) → 0.49 (18) | 4.05 → 0.89 | 12 → 0 | 13 → 0 |
| 23-24-43 (10 %, 1 %) | 8.77 (245) → 1.71 (38) | 3.14 → 0.95 | 3 → 0 | 3 → 0 |
| 23-25-59 (10 %, 1 %) | 6.98 (184) → 1.32 (33) | 2.36 → 0.95 | 2 → 0 | 2 → 0 |
| 23-27-30 (50 %, 1 %) | 10.06 (1,410) → 1.02 (68) | 18.05 → 0.87 | 46 → 2 | 58 → 25 |
| 23-29-39 (50 %, 1 %) | 5.38 (199) → 0.25 (4) | 2.54 → 0.73 | 29 → 3 | 35 → 18 |

The torque left of the other sign is the lead's (the car at the wheel's angle, ahead of the steps by the loop's delay), within the car's reference (46.9 N m), but 23-27-30's 68 N m: at its standstill after the reset, the wheel held at 0.55 to 0.78 of a command while the steps' command came from the centre to it in 0.1 s (the simulation turning its tyres there, their patches twisting: the car +55 to +77 N m), the patches of the loop twisting the other way with the rack (manual, 7.). The 14 inversions left in 23-14-36 are its 0.2 s at 75 % with the minimum force at 29 % (53.5). The jumps left at 50 % (no sign change) are the coupling's share K / (K + k) falling as the front grips (the torque from −45 to −38 N m within 10 ms, the car's at −42; through the lead of his wheel's 10.5 ms filter, which the wheel's own filter takes back): the price of the loop on his wheel, unchanged.

### 53.4 Before and after, on his desk wheel (closed loop)

His desk wheel (`ORF_WHEEL_PXN_TESTER`, the recording's calibration and settings) held by a hand on the path his took; over the driving time, as 53.3, and the rim's force: its largest change within 10 ms and its changes past 0.5 N m within 10 ms a second ("knocks"). The firmware's rule (`FW_GAIN` 0, 1, 2) changes nothing since the device's gain is asked at full (§52.6): the three give the same runs byte for byte (checked on the drift at 10 %).

| Recording | the other sign, % (largest N m) | largest \|torque\| / level 1 | inversions | the rim: largest change in 10 ms (N m), knocks a second |
|---|---|---|---|---|
| 23-07-51 | 6.76 (159) → 0.06 (5) | 2.03 → 0.92 | 18 → 0 | 3.78 → 1.67, 0.90 → 0.40 |
| 23-11-40 | 4.90 (82) → 0.06 (18) | 1.18 → 0.70 | 6 → 0 | 2.11 → 1.23, 0.67 → 0.32 |
| 23-14-36 | 4.29 (199) → 0.00 (0) | 2.54 → 0.74 | 14 → 9 | 4.75 → 4.75, 1.27 → 0.29 |
| 23-16-07 | 6.46 (208) → 0.12 (7) | 2.67 → 0.94 | 13 → 0 | 1.06 → 0.32, 1.43 → 0 |
| 23-24-43 | 7.97 (219) → 0.68 (32) | 2.81 → 0.96 | 4 → 0 | 1.06 → 0.34, 0.25 → 0 |
| 23-25-59 | 6.13 (170) → 0.39 (26) | 2.17 → 0.96 | 1 → 0 | 0.97 → 0.27, 0.19 → 0 |
| 23-27-30 | 7.92 (167) → 0.55 (105) | 2.14 → 1.35 | 52 → 8 | 8.13 → 7.30, 2.24 → 1.56 |
| 23-29-39 | 4.83 (188) → 0.13 (4) | 2.40 → 0.74 | 28 → 0 | 6.97 → 2.33, 2.00 → 0.97 |

23-14-36's 4.75 N m and 9 inversions are its 0.2 s at 75 % with the minimum force at 29 % (53.5). 23-27-30's 7.3 N m, 105 N m and 8 inversions are all at its two standstills after the resets (5.70 to 5.78 s, 6.86 to 6.98 s), where the desk's hand drags the wheel by 90 to 180 degrees within tens of milliseconds towards the recorded reading's jump (an aim no hand follows) and the patches twist as the desk wheel turns, not as his did; outside them its largest change is 2.6 N m. The knocks left at 50 % (1.0 to 1.6 a second, 1.5 to 2.6 N m) are the coupling's share falling as the front grips (the force halves, its sign kept); before, 3.4 to 8.1 N m, the force turned over.

### 53.5 The minimum force at 29 %

His recordings 23-14-36 and 23-16-07 have `~FFB Minimum Force` 0.29, the two before 0.01. Their headers' 25 calibration values (the acceleration 1,591.27 rad/s², the delay 26 ms, the filter 10.5 ms, the noise, the loop's stiffness 0.7 and the rest) are the same to the digit in the four: no calibration ran between 23:11 and 23:14 (a new one reads every value again); with the minimum force the card's "Wheel force" went from 70 to 100 % (a player's setting, which the calibration never writes). The `wheelcal` event's `dead=0.29` is the minimum force (`ffb.c`, `wheel_cal`: `c->dead = g_min_force`), not a measure. So the 29 % came from the card's slider (0 to 30 %); he set it back to 1 % by hand for the next four.

What the rule made of it: within half the slider's share the fill is the drive's dead zone (unchanged); past it (10 % and 29 %) held at half the slider's force and filled at once: a step of ±0.05 at each crossing of the centre, the wheel near its ceiling a third of the time. Now the fill grows with the force it fills (manual, 5.): 23-16-07's 12 inversions and 13 jumps → 0 and 0. At 75 % (23-14-36's first 0.2 s) 29 % is within the share and stays the drive's: a direct drive has no dead zone to absorb it, and it chatters (13 inversions, the level ±0.3): the minimum force on a direct drive belongs at 0.

Can the calibration read 29 %? On the desk, yes: his desk wheel with a dry friction of a fifth of its force (`W_STICK 2.5`, `W_COUL 2.0`: a strong friction of its software, or a rim that sticks and slips) reads a dead zone of 0.302 and no friction (the friction taken for it: its coasts stop at once), and main writes a minimum force of 0.300 (its bound). Now a direct drive (the wheels pack's word: the VD6's `Drive=direct`; or the reading, as before) gets no minimum force (manual, 6.): 0.000 there; the gear and belt wheels unchanged; on the desk's PXN tester wheel 0.045 → 0 when the pack names it.

### 53.6 The desk's twelve wheels

The harness's closed loop (`ffbloop`, every desk wheel calibrated first with its scenarios, the 180SX, his controller file's keys on his wheel; the five scenarios corner, drift, park, kerb and held at rest; the game's force 2, 10, 50 and 100 %; the firmware's rule 0, the other two giving the same runs; 240 runs before, 240 after; `gainmx.py`, `mxsum.py` and the table in the captures):

- **the force against the slider**: the corner's force the same on every wheel to the third decimal (the direct drives 2, 10, 50, 100 %; the gear and belt wheels 0 to 1, 4 to 9, 47 to 49, 100 %), but the PXN tester's at 2 % (2 → 1 % of its 100 %: its dead zone read 0.045, past half the 2 % slider's force, is spread, 53.5); the loop's stiffness the scenarios choose the same on every wheel;
- **the mean force** the same within 0.003 N m but where the fill is spread (the PXN tester's at 2 %, 0.042 → 0.017 N m; the PXN kind gear wheel at 10 %, 0.020 → 0.004) and the belt wheel held at rest at 100 % (0.092 → 0.001 N m, its largest change within 10 ms 0.21 → 0.02: a pull the car does not give at rest, centred);
- **the peaks**: the largest change within 10 ms the same or lower (the gear and belt wheels at 50 and 100 % 0.09 to 0.21 → 0.02 to 0.05 N m: the stiffness in its band); the knocks the same but one run (the 25 N m drive behind its software's 6 ms filter, the drift at 100 %: 0.43 → 0.57 a second, its largest change 1.15 → 1.05 N m);
- **the stability**: the drift's swing the same within 0.1 degree, but the PXN tester's (50 %: 2.58 → 1.98 degrees; 100 %: 3.53 → 3.70, its fastest 178 → 238 degrees a second, the motor's 3 to 20 Hz 0.087 → 0.112 N m rms, its rebounds 0.71 → 1.00 a second: the stiffness's band, its lag on the loop of a 25 ms wheel; the band off, the same as before); no knock appears, no rebound but those.

### 53.7 Checks

- The recordings replayed (53.1 to 53.4): main's model at the recorded wheel gives the recordings' own figures; the eight before and after, open and closed; the episodes drawn (`plots/`, the car, main and this branch); `ffbrec.py summary` now says the loop's torque against the car's.
- The calibration: `ffbcal` on the desk's twelve wheels the same as before (no desk wheel is named a direct drive by the pack: their minimum force unchanged); the PXN tester's with `WDRIVE 4` (the pack's direct drive) 0.045 → 0, with a strong dry friction 0.300 → 0 (53.5). Its safety unchanged (no limit, step nor stop touched).
- The desk's twelve wheels (53.6).
- The simulation unchanged (`verify_branch.sh` on the branch's first commit): the harness 32/32 identical in float and on the PC, the walls −222.82 and −222.27; the smoke `f7f077e0a266` at 0 and 2 workers, as the reference; the rain smoke `701f7709247f` as main's `rfpc.exe`; `tools/simscan.py`: `phys_ai_ahead` reaches the same 50 functions as on main, no write; `check_build --zlib` 116 sources compiled, none failed; `doc_refs` 0 broken; `site_stats --write` then `--check`; `make_public_release` 0 blocking. Its cost: a clamp and a few products a tick, two second order filters a step (the frame's `prof ffb:` not measured again).
- The PC (with Rust) and the VPK built without a warning; `gen_ui_data --check` 0 to translate or to update (no new text); `Open-rFactor.exe --check-fit` 0 out of their box (145,770 texts on 3,510 screens, the 27 languages at 100 % and 150 %, a test settings file).

### 53.8 For the tester

The new port; in the card "Force feedback": "Minimum force" at 0 (a direct drive has no dead zone; a new calibration sets 0 by itself); the recorder on, as tonight; drifts with the 180SX at the force he likes (10 %, 50 %, 100 %), a mark at each knock; send the files with a word for each mark.

## 54. The network (multiplayer) (1 December 2026)

The multiplayer's step 2 (docs/MULTIPLAYER.md; the manual, "Multiplayer (step 2)") needs the machine's UDP sockets. They
are `plat.h`'s "the network" functions, implemented on the PC by `src/platform/plat_pc_net.c` (Winsock 2, `ws2_32`;
the cryptographic generator of the nonces and tokens: `BCryptGenRandom`, `bcrypt`). The Vita's versions answer "no
network" (`plat_net_available` 0) until step 6; its pages say "Multiplayer is not available in this port" as before.

- **Sockets**: datagrams never blocking (`FIONBIO`); `SIO_UDP_CONNRESET` off (a datagram refused by another machine
  would otherwise make the next read fail on Windows: one server socket serves every client); `SO_EXCLUSIVEADDRUSE`
  (two servers on one machine take successive ports); `SO_BROADCAST` only on the list's socket (the LAN search). At most
  16 handles, each an IPv4 socket and, with `~IPv6` (`PLAT_UDP_BOTH`, 1 December 2026), an IPv6 one at the same port
  (`IPV6_V6ONLY`: no IPv4-mapped peer; 0.0.0.0 with ::, a test's 127.0.0.1 with ::1); a datagram leaves by its
  destination's family, both are read in turn; nothing of Winsock leaves the file.
- **Ports**: a server opens `Port Start` (34397) for the session and `Query Port Start` (34297) for the list's queries
  (`Multiplayer.ini`, spec_multijoueur 1.1), both **UDP**; when a port is taken it tries the next nine. A client's socket
  takes any free port. To host for the Internet, the host's router forwards UDP 34397 (and 34297 for the list's queries
  by address) to the host's PC.
- **Windows' firewall**: a server binds every interface (0.0.0.0, ::): the first time, Windows Defender Firewall asks
  whether `rfpc.exe` may receive on the network (its box, answered by the player: "Private networks" for the LAN). A
  client's socket is also bound to every interface and may show the same box once. Since 1 December 2026 the launcher
  gives a copy's `rfpc.exe` an inbound rule of its own when it installs or updates the copy (`install.c`, "Windows'
  firewall"; the author's request: no window of Windows in the middle of a game): one confirmation of Windows (UAC) runs
  `Open-rFactor.exe --firewall-apply add <rfpc.exe> <name>` elevated, which runs Windows' own `netsh advfirewall
  firewall` (the rule of that name deleted, then added: `dir=in action=allow program=<rfpc.exe> enable=yes
  profile=any`); a rule of that name already there for that program (`netsh ... show rule`, not elevated) is left, so an
  update asks nothing again; uninstalling the copy removes the rule. Its name is the copy's entry in Windows' installed
  programs (`Open-rFactor-<id>`). Declined or failed, nothing changes (the box of Windows at the first game, as before);
  `install.log` says which. `--firewall add|remove <copy>` does it alone; `--firewall-dry-run` runs nothing and writes
  the commands (tests). **A test run** (`autotest.txt`) binds every socket to the loopback (127.0.0.1, ::1) only and
  searches the LAN on the loopback: nothing leaves the machine and no box is shown (main.c `net_loopback_only`).
- **Verified**: two `rfpc` on this PC through the loopback (the manual's section), the server's socket on 127.0.0.1:34397
  and its query port on 34297, the client on an ephemeral loopback port; no firewall box appeared. The PC built without a
  warning (zig cc 0.16), the VPK too (the Vita's functions are stubs).
- **The Internet list** (step 4, 1 December 2026; the manual's "The Internet list (step 4)"): the DHT's node shares the
  list's socket (a client) or the query socket (a server): no other port. Its two caches are files of `run/`
  (`dht_nodes.txt`, `servers_seen.txt`). At a first start (no node in `dht_nodes.txt`) the names of the BitTorrent
  programs' public bootstrap nodes are resolved by the system (`getaddrinfo`) on a thread of their own. The client's list
  socket, bound to every interface, may show Windows' firewall box once, as the server's.
- **The router** (`netgate.c`): the default gateway and this machine's address on it from the routing table
  (`plat_net_gateway`: `GetBestRoute` of `iphlpapi`, then a UDP socket "connected" to the gateway and its own address read
  back; nothing is sent); PCP and NAT-PMP on the gateway's UDP 5351, SSDP's M-SEARCH sent to the gateway's UDP 1900 (to its
  own address, never the LAN's multicast group), its description and SOAP over TCP (`plat_tcp_*`: Winsock's sockets,
  never blocking, four at most). A test run's router is `tools/natsim.py`'s on the loopback (`mpgateway=`); the real one
  is never asked in a test.
- **A NAT in a test** (`mpnat=127.0.0.1:P`, `tools/natsim.py`): `net.c` sends every datagram to the simulated NAT with its
  destination in a prefix (its family on a byte, its 4 or 16 bytes, its port), to the NAT's control port of that family
  (127.0.0.1:P or [::1]:P), and takes only what comes from it; the platform's sockets are unchanged.
- **A test run and the real router** (1 December 2026; the manual's "Multiplayer: the rest of steps 3 and 4"): a test
  host started without `mpgateway=` once asked this PC's own gateway; now a test run asks only a gateway on the loopback
  (`netgate_loopback_only`), drops in `net.c`'s single sender any datagram to an address outside 127.0.0.0/8, and
  resolves no name (`getaddrinfo` is not called). The program's end waits up to 1.5 s for UPnP's DeletePortMapping
  (`net_shutdown`).
- **IPv6** (1 December 2026, `~IPv6`; `docs/MULTIPLAYER.md`, "Step 4: IPv6"): the sockets above; `plat_net_resolve_family`
  (`getaddrinfo` in one family or either, IPv4 first); `plat_net_gateway6`: this machine's global IPv6 address (a UDP
  socket "connected" towards a public IPv6 address: nothing sent) and its adapter's default gateway (`GetAdaptersAddresses`
  with `GAA_FLAG_INCLUDE_GATEWAYS`; usually link-local, with its scope); the router's PCP over IPv6 leaves from that global
  address (a link-local source would be refused: RFC 6887's ADDRESS_MISMATCH). The DHT's IPv6 node runs only where the
  machine has a global IPv6 address. Without IPv6 in Windows (no `AF_INET6` socket) a handle is IPv4 alone.
## 55. The pad's steering by the force feedback (1 December 2026)

The user's request: "a plugin for the pads, switched on and off in the launcher, that would pass the force feedback into the pad: the steering would use the FFB forces, softer than an ON/OFF input, and you would feel the shocks and the counter-steer, like CarX", with Assetto Corsa's "joypad assist" (Custom Shaders Patch) as the feel to find. Not a DLL nor a plugin: the port's own code, common to the machines (`game/padsteer.c`); the rule, its sources, the reference compared and the bench's figures: manual, "The pad's steering by the force feedback". On the PC before it: the pad's stick is the steering command at once (§6.9, `spec_reglages` §5) and the motors play the game's rumble pad (§6.9.6; with the port's model, §45, the car's whole torque on the right motor).

### 55.1 Switching it on

- **The launcher**: Controls page, "Controllers": "Pad steering by force feedback" (`~Pad FFB Steering`, off by default), its sentence ending "Applies when the game's force feedback type is Game Pad"; "Pad stick force" (`~Pad Stick Force`, 50 to 200 %, 100 %: since the second version the push of the stick fully over, how quickly it turns in; the response around the centre stays the same), "Pad steering feedback" (`~Pad Steering Feedback`, 25 to 200 %, 100 %: the car's torque in the column) and, since the second version, "Pad grip limit" (`~Pad Grip Limit`, 0 to 100 %, 100 %: the stick turns the steering no further than the front tyres' grip; 0 % none, the first version's). In `rfpc.ini` (or a profile's `rfvita_options.ini`): `~Pad FFB Steering=1`, `~Pad Stick Force=1`, `~Pad Steering Feedback=1`, `~Pad Grip Limit=1`.
- **The game's setting it needs**: on the force feedback page, the type "Game Pad" (the controller file's `FFB Device Type` 3, the game's rumble pad). With "Wheel" (1), "Joystick" (2) or "Off" (0) nothing changes, even with the switch on: a wheel never gets the column. The steering must be one stick's axis: Steer Left and Steer Right on its two halves (the controls page's capture of the stick moved left, then right).
- The column's own damping is the controller file's `FFB steer damper coefficient` (the game's key of a force feedback wheel's column; 0.1 by default, 0.175 in the game's presets; 0 gives the reference's free column).
- The log: `padsteer: the pad's steering column on (~Pad FFB Steering 1, FFB Device Type 3, the steering one axis of a controller)`, and `off` with the reason when it leaves.

### 55.2 The pad's motors

With the column on, an XInput pad (§6.9) plays on its right motor (the steering's, Y) the car's torque's quick part (a front wheel's knock, a landing, the bumps, the front scrubbing past its grip: `padsteer_shock`, at the frame's peak, through the soft clip) instead of the whole torque, plus the game's rumble strip effect (kerbs; dirt and gravel on a rumble pad); on both motors the game's jolt (the collisions; the surfaces' change); on the left motor (X) the engine and the brakes, as the game. These two effects of the game, which the port's model leaves to the car's torque for a wheel, are made again for the pad (`ffb.c`, `g_pad`); nothing else changes in `ffb.c` for a wheel, and nothing in `plat_pc_xinput.c`. The levels are the game's (`FFB Effects Level`, `FFB Gain`, the steering force's `output max`); the platform sums each motor to 1 at most. The force feedback's own thread is not started for the pad's column: its steering level is sent once a frame, as the game sends its effects.

### 55.3 Test words

- `padsim=T:X[:THR[:BRK]],...` (`inputtest.c`): while driving, JOY1 is a pad given by the test (named "Xbox Controller (XInput)", its axes X Y Z RX RY S0 S1, its motors on X and Y), the platform's devices left aside: with `nopad` nothing real is read or moved and nothing is sent to a device (`ffb_test_mute`). Its left stick at X from T seconds of game time after the green, its triggers on Z as DirectInput combines them (the frozen profile `xfg`'s Accelerate Z−, Brake Z+) and on S1, S0. The simulated pad of §6.9.7 (`xpad`) is the platform's and `nopad` hides it: `padsim` is the one to use with `nopad`. The input thread of Fixed Rate Inputs samples the given pad at real instants, so two runs differ by their timing: `~Frame Inputs=1` for repeatable runs.
- `padlog` or `padlog=N`: the column's state every 30 (N) frames (`padsteer: t u rate car stiffness hands yaw cut use room limit R`: since the second version the command left to the front tyres' peak and what the grip limit took off the hands' move).
- `padline[=S[:T]]` (`inputtest.c`, the second version): the `padsim` pad driven round the lap from the green by a simulated driver: the steering it wants from the AI's dry line (pure pursuit of its point 0.7 s ahead, the wheels' angle over the lock the steering has), the stick that steering with the game's rule, or pushing the column towards it (3 of the stick per unit of the command missing, an integral of 2 a second; T 1: fully over whenever it misses more than 0.05); the triggers from the game's Brake Help speeds at the next waypoint times S (1), the brake and the throttle eased as the front, the rear tyres pass their peak; the gears by the revs (`inputtest_shift`, given to the race's input in `main.c`). A line each lap (`padline: lap N time ...`: the front tyres' largest slip over their peak and its mean, the largest distance off the line, the share of the lap with the stick fully over) and every half second. A test driver, not a fast one: it leaves the track in some laps above 75 % of the line's speeds.
- With `ffblog=<file>` (`UserData/Controller/<file>.ini`, `FFB Device Type` 3): the steering motor's level each frame, `ffbpad: t peak level`.

### 55.4 Checks

Branch `feat/pad-ffb-steering` on `main` a26e173 (the maintainers' verification script, then by hand). The harness 32/32 in float and on the PC, walls −222.82 and −222.27; the smoke with the choice at its default (off): 3,320 `sim` lines at 0 and 2 workers identical to the byte to `main`'s reference (`f7f077e0a266`), in the rain (`wsteps=0.88 wseed=7`) the same as `main`'s `rfpc.exe` (`701f7709247f`); the VPK and the PC built without a warning; `check_build --zlib` 117 common sources and the harness compiled; `doc_refs` 0 broken; `site_stats --write` then `--check` up to date; `make_public_release` 0 blocking; `gen_ui_data --check` 0 to translate or to update; `Open-rFactor.exe --settings <test file> --check-fit` 0 in each of the 27 languages at 100 % and 150 %; `simscan.py query phys_ai_ahead`: no write. The cost: the player's step 0.25 ms a frame with the column against 0.23 ms without (12,000 frames of one `padsim` script). The gate in the game (the switch on with a wheel's type: the same `sim` lines as off, to the byte), the column's bench and its comparison with the reference: manual, "The pad's steering by the force feedback (port choice)". Captures outside the repository: the bench's tables, the traces as SVG (the AE86's drift and corner, the rF3's release at 200 km/h, the steering motor).

The second version: branch `feat/pad-steering-v2` on `main` b7ebe66 (the maintainers' verification script, then by hand). The harness 32/32 in float and on the PC, walls −222.82 and −222.27 (the front tyres' slips are kept for the column only while it drives: the steps compute what they did); the smoke with the choice at its default (off): 3,320 `sim` lines at 0 and 2 workers identical to the byte to `main`'s reference (`f7f077e0a266`), in the rain the same as `main`'s `rfpc.exe` (`701f7709247f`); the gate in the game (the simulated driver `padline` on Brianza_JR): the switch off with "Game Pad", off with "Wheel" and on with "Wheel" the same 490 `sim` lines (`9fd3979fca34`), on with "Game Pad" the column's own (`c14dde0e5703`), the same at 0 and 2 workers; the VPK and the PC built without a warning; `check_build --zlib` 122 common sources compiled; `doc_refs` 0 broken; `site_stats --write` then `--check` up to date; `make_public_release` 0 blocking; `gen_ui_data --check` 0 to translate or to update; `--check-fit` 0 in the 27 languages at 100 % and 150 %; `simscan.py query phys_ai_ahead`: no write, no escape in `physics.c` (with `track.c`, its two counters as on `main`). The cost: the player's step 0.24 ms a frame with the column against 0.23 ms without. Captures outside the repository: the bench's tables (the straight line, the stick's offset, the corner with the stick fully over, the scenarios), the traces as SVG (the AE86 at 100 km/h with the stick fully over, the rF3 released at 200 km/h, the Ka's straight line at force 2), the gate and the laps.

### 55.5 The second version (1 December 2026)

The user's feel of the first version: hard to keep the car straight, less intuitive than the reference's script, and too much understeer; his settings: `~Pad Stick Force` 2, the steering on one axis of an XInput pad without a dead zone, `Speed Sensitive Steering` 0. Measured and corrected (manual, "The pad's steering by the force feedback (port choice)", its second version):

- **The straight line.** At force 2 the first version's column turned twice as far for the same small move of the stick (or its rest error): a simulated driver with a human's delay could not hold the lane at 150 to 200 km/h. The car's torque in the column was half the reference's (its level 1 at twice the car's grip-limit torque), and the column's inertia made a light single-seater weave after a correction. Now: the car's torque counts twice (the reference's scale), the column has no inertia (as the reference), and "Pad stick force" only changes the push of the stick fully over: the centre answers the same at 50 % or 200 %. The straight line is as calm as the reference's on the bench (the heading's error 0.6° against 0.9° before at 150 km/h; at force 2 0.7° where the first version left the lane).
- **The front's grip limit** ("Pad grip limit", on): the stick fully over turns the steering to the angle at which the front tyres give their most and stops there; the car turns instead of ploughing on (the front tyres at their peak instead of 1.3 to 5 times past it; the AE86 no longer spins at 100 km/h with the stick fully over). It follows the tyres' own peak, so the speed, the load, the rain and the car. A counter-steer is never held; at walking pace the full lock stays.
- **What one feels**: the steering steadier around the centre at speed, a smaller angle for a small stick (the car's pull is stronger: the stick covers the grip over more of its travel), a stick fully over that bites without washing out; the car may now rotate more on the throttle, since its front grips: release the stick (it counter-steers by itself) or lift.
- **The defaults**: `~Pad Stick Force` stays at 100 %. Its meaning changed: at 200 % only the turn in is quicker (90 % of the lock at rest in 0.20 s instead of 0.45 s) and the straight line stays calm; nothing pushes the front past its peak any more.

### 55.6 For the user

- The launcher: Controls, "Pad steering by force feedback" on; in the game, Options, Controls, the force feedback page: type "Game Pad", effects at "Full"; the steering on the left stick (left, then right).
- Drive a car you know (a stock car, the AE86 of AE86CLUB, a Shift Street car): the steering should feel soft at speed, come back by itself when the stick is let go, and counter-steer by itself in a slide with the stick released; the stick's first third covers the grip, the rest pushes into understeer.
- "Pad stick force" (the stick quicker and stronger) and "Pad steering feedback" (the car's pull) in the launcher; the controller file's `FFB steer damper coefficient` (0 a free column like the reference's, 0.175 the game's presets) changes how fast it comes back.
- What to tell: the feel at rest, in a corner, letting go, in a drift; the motors (bumps, kerbs, hits); whether it weaves after letting go at high speed in a light open-wheeler.
- Since the second version: try first "Pad stick force" at 100 %: the centre no longer depends on it, and the stick fully over now stops where the front tyres grip most; raise it (150, 200 %) if turning in feels slow, the straight line will not suffer. "Pad grip limit" at 100 % (0 % for the first version's steering, which turns on into understeer). Tell whether the straight line is easier to hold, whether the stick fully over still understeers, whether the car now rotates too readily on the throttle, and with which car.

### 55.7 The car's rotation and power steering in the column (1 December 2026)

The user (his pad, `FFB Device Type` 3, the column on at `~Pad Stick Force` 2 and `~Pad Steering Feedback` 2): "the
rotation and power steering files do not seem to be taken into account outside a wheel". The column was given the
rotation the car's wheel is drawn with (270°, `Steering Wheel Range`, for his Ferrari 360 Modena of 900°) and none of
the car's power steering (60 %, his launcher setting), which only a wheel's force feedback took. Now (manual, "The pad's
steering by the force feedback (port choice)", its third change; §47 6.):

- **The rotation**: the car's own (900° for the Ferrari 360), which the drawn wheel turns through. Nothing in the
  column depends on it (it works in shares of the lock): the bench at 270° and at 900° gives the same figures to the
  digit, and in the game the Ferrari 360 without its power steering file gives the same 820 `sim` lines on `main` (drawn
  at 270°) and on the branch (drawn at 900°) with the column on (`padline`, Brianza_JR).
- **The power steering**, by the wheel's rule (`steer_assist`: the share of the effort at the car's reference, halved at
  its speed, none with the engine stopped): the car's torque, stiffness and damping on the column are what the hands
  hold, T / F of the car's. The column's level 1 is what the hands hold at the car's grip limit, (1 − a) R: every car's
  grip limit is the level 1 of the column, the stick covering the grip over the same travel whatever the car's weight,
  and an assisted car's is the effort its driver holds there. So an assisted car keeps its grip limit, its parking
  effort and its hairpins as before, and gets the shape of its assistance: the centre unassisted (the valve closed),
  firmer against a limit the assistance lightened (1 / (1 − a): 2.5 times at 60 %). The pad's motors keep the car's
  torque as it is.
- **Measured** (`tools/simtest`, `padsteer`, the Ferrari 360 Modena of Shift Street with the user's 60 % at every speed;
  `main` against the branch; the AE86, no power steering, identical to the digit in every scenario). With the launcher's
  defaults (force 1, feedback 1):

| Scenario | `main` | branch |
|---|---|---|
| At rest, the stick fully over: 0.9 of the lock | 0.433 s | 0.433 s |
| Hairpin 15 / 30 km/h, the stick fully over: the wheels | 36.4° / 20.9° | 36.6° / 21.1° |
| 80 km/h, the stick fully over: the wheels, the front's slip | 11.5°, 1.18 of its peak | 11.5°, 1.18 |
| The stick at 0.3, 80 / 150 / 200 km/h: the wheels | 1.72° / 1.10° / 0.99° | 1.27° / 0.83° / 0.72° |
| Lateral acceleration then | 0.47 / 0.58 / 0.63 g | 0.35 / 0.45 / 0.50 g |
| Straight line, simulated driver (K 1), 100 / 150 / 200 km/h: heading rms | 0.66° / 0.60° / 0.61° | 0.54° / 0.46° / 0.40° |
| the same: offset from the lane rms | 0.43 / 0.65 / 0.87 m | 0.52 / 0.78 / 0.99 m |
| the same at K 2, 200 km/h | diverges (heading 8.7° rms) | 0.34°, 0.53 m |
| Released after a flick, 150 / 200 km/h: heading drift rms, the command settled | 1.46° / 1.18°, 1.35 / 1.75 s | 0.96° / 0.76°, 1.13 / 1.15 s |
| Drift (60 km/h, stick 0.5, released): the counter-steer, caught | 5.9° at 0.47 s, 0.50 s | 6.2° at 0.45 s, 0.50 s |
| Slalom 80 km/h, stick 0.5 at 0.5 Hz: the wheels, the yaw rate | ±3.79°, ±0.39 rad/s | ±3.49°, ±0.36 rad/s |

  With the user's force 2 and feedback 2: the stick at 0.3 gives 0.98° / 0.58° / 0.47° of the wheels at 80 / 150 / 200
  km/h against 1.50° / 0.89° / 0.75°; the straight line's heading 0.49° / 0.41° / 0.35° rms against 0.63° / 0.55° /
  0.48°, its offset 0.66 / 1.00 / 1.29 m against 0.55 / 0.80 / 1.02 m; at rest, in the hairpins, with the stick fully
  over and in the drift the same as `main` (within 0.1°).
- **What it changes, in words**: an assisted car is steadier around the centre on the pad: in a gentle corner at speed
  the same stick turns the wheels about a third less at the user's settings (a quarter less with the defaults), so it
  takes more stick; the stick fully over, the parking, the hairpins, the counter-steer are as before. The straight
  line's heading is steadier and a nervous thumb (the driver at K 2) no longer makes the Ferrari weave off at 200 km/h;
  a lazy thumb (the same gain) lets it drift a little more across the lane before correcting. The more assistance, the
  firmer the centre against the limit.
- **Not taken**: the wheel's levels over R (the wheel's force feedback without a known wheel torque: lighter everywhere
  but at the centre). On the pad the stick reached the assisted car's grip at a fraction of its travel: the stick at 0.3
  at 200 km/h 3.78° instead of 0.99° of the wheels, the front at 1.04 of its peak and a 7.7° slide, 7 crossings of the
  centre released (4 before); the straight line's heading 0.88° rms and 13 corrections at 200 km/h (0.61° and 5); the
  drift caught later (0.62 s, 0.50 s before). And the pad's steering motor given the column's scale: the understeer at
  the front's peak (80 km/h, the stick fully over) rumbled 2.5 times as much (0.10 of the motor against 0.04; 0.20
  against 0.05 at the user's settings): the motors stay as they were.
- **In the game** (Brianza_JR, `padline`, `~Frame Inputs` 1, `nopad`, copies of the frozen profile with "Game Pad" and
  with "Wheel"): the rF3 of OWChallenge06 (no power steering) the same `sim` lines on `main` and on the branch with
  the switch off and "Game Pad", off and on with "Wheel", on with "Game Pad"; the Ferrari 360 the same off with "Game
  Pad", off and on with "Wheel", its own on with "Game Pad" (the power steering), the same at 0 and 2 workers. The
  simulated driver of `padline` (made with the rF3) does not hold the Ferrari 360 on either build: at 60 and 70 % of
  the line's speeds with the defaults, 70 and 80 % at the user's settings, each leaves the road in the first laps (the
  same corner, waypoint 111, stops `main` at 60 % and the branch at 70 %; the branch did two laps at 60 % where `main`
  stopped): not a measure of the change. The cost: the player's physics 0.22 to 0.27 ms a frame on both builds (the
  `prof phys` lines of those runs), the power steering's boost (a few Newton steps a pass) lost in it.
- **For the user**: in the cockpit and in the replays the Ferrari 360's wheel now turns through its 900° (§47 6.; the
  pictures before and after are kept outside the repository). With the column, try the Ferrari 360 with its power
  steering at 60 % and at 0 % (the launcher's "Steering per car"): tell whether the centre at speed feels too firm or
  right, whether gentle corners need too much stick, and whether parking and hairpins feel the same.

## 56. Real Feel, the PC's force feedback (1 December 2026)

The user's request of 1 December 2026 (the PXN tester's "soft locking every transition causing it to clank" with the port's model, and his good feel of Real Feel in the real game): Real Feel recreated, and the PC's force feedback by default. The rule: manual, "Force feedback: Real Feel"; port choice `~Force Feedback Model` 2 (the PC's default), 1 the port's model, 0 the game's.

### 56.1 The launcher

Controls page, card "Force feedback": the row "Force feedback model" (Real Feel, Open-rFactor, The game's; in the 26 languages), its sentence saying where Real Feel's settings are: the player's own `RealFeelPlugin.ini` in the game's folder (the copy's, after the installation: copy the file there from the real game's folder), read by `rfpc`, never written. Most of the card's other rows (the calibration's, the minimum force, the damping) are the port's model's: Real Feel does not read them (manual, 4.), and the launcher greys them while Real Feel is chosen (§57). The log line `ffb: Real Feel:` says the file read, the car's section found (or the defaults) and every value.

### 56.2 The replays of the tester's four recordings

The PXN tester's recordings of 1 December 2026 (`rfpc` b7ebe66, his PXN VD6, 900°, the Shift Street mod's Nissan 180SX; the coordinator's files in the captures, `ffb/tester_2026-12-01`) replayed in the harness (`ffbrec.py replay`, `sim ffbreplay` with `RF 1`: Real Feel on the same steps, its telemetry every fourth step, its call at each recorded frame; the rack force from the steps' bars torque, −5.6415 N per N m over the wheel's ratio, the 180SX's steering arm fitted in the harness's `ffb` mode within 1.6 N rms). Real Feel with his file exactly: the 180SX has no section, so [General]'s defaults (4,500 N, the damper 6,450, no smoothing, no grip effect, Kf 4,000, Ks 7, A 1.5, Kr 3), with the sign the car needs: −4,500 (its rack force is the opposite of its bars' torque towards Steer Left, as his two other cars of that mod have −3,500 and −4,600; with +4,500 Real Feel pulls the wrong way and the player reverses it with right Ctrl and 8). Over the driving time, "the car" the simulation's own steering torque (the steps' bars, over 10 ms); his loop's settings differed between the sessions (the calibration's delay 31.5 ms and filter 16.5 ms for the first two, 9 and 7.1 then 7 and 3.7 ms for the last two: the coupling 30 to 35 N m a command, then 400 to 840):

| Recording (effects level, his friction, the game's force) | opposite the car by more than 20 N m, % of the time: the port's model → Real Feel | changes of more than 40 N m within 75 ms with the car steady: port → Real Feel | the force in held corners at the rim (N m): port, Real Feel | the desk's wheel: changes past 0.5 N m within 10 ms a second, port → Real Feel |
|---|---|---|---|---|
| 13-12-51 (Full, on, 50 %) | 4.88 → 0.10 | 1 → 0 | 2.16, 1.64 | 1.85 → 2.90 |
| 13-18-43 (Full, on, 100 %) | 2.36 → 0.19 | 1 → 0 | 1.98, 2.65 | 1.11 → 4.48 |
| 13-31-34 (Low, off, 50 %) | 6.85 → 0.33 | 3 → 0 | 2.16, 1.31 | 1.32 → 2.75 (the whole session) |
| 13-31-34 (71 %) | 2.52 → 0.34 | 0 → 0 | 3.20, 2.17 | |
| 13-31-34 (100 %) | 4.69 → 0.09 | 0 → 0 | 5.75, 3.54 | |
| 13-38-33 (Low, off, 71 %) | 2.37 → 0.10 | 0 → 0 | 1.86, 1.92 | 0.54 → 1.38 (the whole session) |
| 13-38-33 (31 %) | 7.63 → 0.11 | 1 → 0 | 1.34, 0.88 | |

The game's own force (`~Force Feedback Model` 0) gives this car nothing (its `SteeringFFBMult` 0). Against the car's low-passed torque (the port's model's own reference) the coordinator's count of sudden changes with the car steady goes from 1.1 to 37.5 a minute (the port's model) to 0 to 10.2 (Real Feel): Real Feel follows the rack force, which turns over 30 to 50 ms before that low-passed torque in a transition, without going past it. In the coordinator's example (13-38-33, 15.03 to 15.16 s) the port's loop went from +54 to −27 N m and back to 0 while the wheel was still turning towards the new side (the "soft lock"); Real Feel from +10 to −5 N m-equivalent and on to the new side.

Real Feel's force is a step a frame of the telemetry's rack force (90 times a second, no smoothing in his file): on the desk's model of his wheel (no software filter of its own, a hand on his path) its changes past 0.5 N m within 10 ms are more frequent than the port's model's; in the real game his wheel's own filter smooths them (his calibrations read 3.7 to 16.5 ms). `SmoothingLevel` 1 or 2 in his file does the same (his RX-7 and Supra have 2).

### 56.3 Why the port's model clanked in his transitions

His four sessions do not share the loop: the calibration's delay 31.5 ms and filter 16.5 ms in the first two (Full,
the wheel's friction on), 9 and 7.1 ms then 7 and 3.7 ms in the last two (Low, the friction off); the coupling's spring
(0.07 / (G τ²)) 28 to 35 N m a command, then 360 to 840. His controller file has no damper, no friction and no
vibration of the game: the effects level and the friction change nothing else. Replayed with the loops swapped, the
rest the same: 13-38-33 (Low) with the 31.5 ms loop, 24.2 → 4.5 sudden changes a minute at 31 % and 14.2 → 0 at 71 %;
13-12-51 (Full) with the 7 ms loop, 4.9 → 34.2. The clanks follow the coupling's stiffness. The term that turns over is
the lead (manual, "Force feedback: the car's torque behind the coupling, bounded"): the car's torque continued by its
tangent over the wheel's move since the step (about 45 ms: the steps' queue and their low-pass). In a quick transition
(2 commands a second) the front grips again (its stiffness from 0 to 1,200 N m a command within 0.1 s) and the lead
announces the reversal 50 to 60 ms before the car and past it (13-38-33, 15.07 to 15.16 s: the loop +54 → −27 → 0 N m
while the car went from +53 to −10 and the wheel still turned to the new side); behind a stiff coupling it is felt
whole: a wall against the wheel's move, then let go. The lead taken out (the car's side between nothing and the steps'
torque), the share of the time the loop opposes the car by more than 20 N m falls from 3.0-9.5 % to 0.5-2.5 % and the
sudden changes by 30 to 70 %, not to nothing: the rest is the stiff coupling's own dynamics. The port's model is set
aside (Real Feel is the default) and not corrected here (the user's order: Real Feel first).

### 56.4 The light wheel at 30 %

In his last session at 31 % (13-38-33 from 30.8 s), the force in the held corners is the game's slider's share: the port's model 1.34 N m at the rim against 1.86 at 71 % for the same car's torque (0.90 and 0.58 of it in the car's newton metres), Real Feel 0.88 N m. Nothing is taken off beyond the slider: no minimum force (0 on his direct drive), no dead zone, the device's gain at full and the slider in the levels, no clipping at those levels. Real Feel with his file is lighter still in the held corners (its 4,500 N for the level 1: 0.5 to 0.6 of the port's model's scale for this car): `MaxForceAtSteeringRack` lower (3,500, or right Ctrl and 9 / 7 in the car) for more force.

### 56.5 Checks

- The maintainers' verification script on the branch (`verify_branch.sh`, the first commit): the harness 32/32 identical in float and on the PC, the walls −222.82 and −222.27; the smoke `f7f077e0a266` at 0 and 2 workers, as the reference (3,320 `sim` lines; Real Feel playing on the test's virtual wheel, the steps' detail on as with the port's model); the rain smoke `701f7709247f` as `main`'s `rfpc.exe`; `check_build --zlib` 122 sources compiled, none failed; `doc_refs` 0 broken; `site_stats --write` then `--check`; `make_public_release` 0 blocking (a comment naming the research folder taken out after the first run). The game's model (`~Force Feedback Model` 0) and the Vita (its value 0) unchanged: nothing of Real Feel runs there.
- The PC with Rust and the VPK built without a warning; `gen_ui_data --check` 0 to translate or to update (the row's name, sentence, description and words in the 26 languages); `Open-rFactor.exe --check-fit` 0 out of their box (147,066 texts on 3,510 screens, the 27 languages at 100 % and 150 %, a test settings file).
- `rfpc` with Real Feel (`race drive log track=Brianza_JR walldrive ffblog=LogitechG27 nopad`, a test copy): `ffb: Real Feel: no RealFeelPlugin.ini in the game's folder: the plugin's own values; the car [rFactor Academy Racer]: no section`, the values sent once a frame, `prof ffb: … Real Feel playing (its own values)`. The file's reader (`sim rfini`) on the tester's file: [General]'s 4,500, 6,450, smoothing 0, `VehicleDelimiterSize` 64; `[Supra RZ (JZA80)]` found whatever its case (−4,600, smoothing 2); the 180SX's names absent: the defaults.
- The four replays above (the captures, `ffb/transitions2`: `win/`, `replays/`, `scripts/metrics2.py`, `scripts/run_closed2.sh`); with `SmoothingLevel` 2 the desk's changes past 0.5 N m within 10 ms 1.38 → 1.03 and 4.48 → 3.04 a second (13-38-33, 13-18-43).

### 56.6 A car without its section: the sign (port choice `~Real Feel Car Sign`, on)

Real Feel gives a car its file has no section of its `[General]` default, `DefaultMaxForceAtSteeringRack`, with the
same sign for every car; whether the wheel then pulls the way the steering does depends on the car's steering bars
(their rack force's sign, spec_multicorps 9.3), and the player reverses a car with right Ctrl + numeric 8. In the
plugin's own file of the user's archive 58 of the 186 cars carry a negative force, and the PXN tester's Nissan 180SX
(no section in his file) needs −4,500 where his default gives +4,500 (§56.2). The user's choice of 1 December 2026:
`~Real Feel Car Sign` on by default on the PC (1; the Vita 0, no force feedback): for a car without its section the
force takes the sign the car's rack force needs (`PhysFfbRef.rack_sign`, from the car's physics: the bars' torque
towards Steer Left), its size the file's default. A car with its section keeps exactly its file's value, sign
included, and the keys still reverse it. 0 gives Real Feel's own behaviour. The log's line `ffb: Real Feel:` names
the section used, or none.

### 56.7 For the tester

His own `RealFeelPlugin.ini` (copied from the real game's folder into the game's folder the port uses: the installer's copy); the launcher's "Force feedback model": Real Feel (the default); the game's force slider as in the real game; the recorder on, as before; for the 180SX a section of its own, `[Nissan 180SX (RPS13)]` (its VEH's `Team`, as the log's `ffb: Real Feel:` line names it) with `MaxForceAtSteeringRack=-4500`, or right Ctrl and numeric 8 in the car to reverse it; with `~Real Feel Car Sign`
on (the default since §56.6) the 180SX without a section already pulls the right way, at his default's 4,500 N.

## 57. The launcher: the settings Real Feel does not read, greyed (1 December 2026)

The user's request of 1 December 2026: when Real Feel is chosen in the launcher, grey every calibration setting that
this model does not use. Controls page, card "Force feedback": the row "Force feedback model" now comes first in the
card (it was last, after the calibration's rows); while it is Real Feel (`~Force Feedback Model` 2, the PC's default,
read as `rfpc` reads it: the value rounded) the rows `rfpc` does not read are greyed: shown with their value, their
control locked, no "Reset", and the line "Not used with Real Feel." under their sentence (the 26 languages). Nothing is
changed for them nor written: the save writes their `rfpc.ini` lines as they were, and a value set by hand or by the
calibration stays for the other models. Another model chosen, they are active again at once (the page is read again
after each change). `settings_pages.c`: `choice_greyed` (the list below), used by the rows and by `app_row_set` and "Reset"
(a greyed row's value cannot change); the window: `AppRow.why`, `rows.slint`. A slider that cannot be moved now looks
it, as the switches, lists and buttons already did (the steering per car's power steering sliders too, when it is off).

What Real Feel reads, from `game/ffb.c`: at `ffb_reset` Real Feel sets `g_rf` and leaves the port's model off
(`g_model` 0); `ffb_frame` plays the game's effects as the game makes them, effect 0's value replaced by Real Feel's.
The port's model's thread is never started (`out_start`, only with `g_model`), and only it reads these:

| Greyed with Real Feel | Read only for the port's model |
|---|---|
| Minimum force (`~FFB Minimum Force`) | `g_min_force`, into `out_settings` (the thread's player) and `wheel_cal` |
| Steering damping (`~FFB Damping`) | `out_settings`: `ffbp_damping` |
| Force at a standstill, Loop stiffness (`~FFB Standstill Force`, `~FFB Loop Stiffness`) | `out_settings`: `ffbp_loop` |
| Wheel acceleration, Loop delay (`~FFB Wheel Acceleration`, `~FFB Wheel Latency`) | `out_settings`: `ffbp_wheel` (and a line of the log) |
| Axis noise, Axis step, Wheel software filter, Wheel resonance, Resonance height, the five force curve points, Software spring cancelled, Software damping taken off | `wheel_cal`: the thread's target response |
| Update interval (`~FFB Wheel Update`) | `g_update_us`, the thread's sending (`out_tick`), and `wheel_cal` |
| Friction compensation, Friction by the wheel (`~FFB Friction Compensation`, `~FFB Device Friction`) | the steering column's friction of the port's model (`friction_level`, `g_fric_thread`); Real Feel plays the controller file's `FFB steer friction coefficient` as the game does |

With Real Feel, a pad whose steering the force feedback drives (`FFB Device Type` 3 and `~Pad FFB Steering` on:
`stepin_pad_gate`, which also wants the steering on one axis) keeps the port's model without its thread: it plays the
column's friction, so the last two stay active when the profile's `Controller.ini` says `FFB Device Type` 3 and the
page's "Pad steering by force feedback" is on.

Not greyed, since `rfpc` reads them with Real Feel: "Wheel rotation" (`~FFB Wheel Rotation`: the steering axis scaled
to the car's rotation, `steering.c`); "Show clipping"; "Wheel force", "Your software's power" and "Clipping margin":
with Real Feel `model_frame` still makes the port's model's level of each step (for the log and the recorder) and its
clip lights "FFB CLIP" (`g_clip_us`, through the scale of `ffbm_full_m`), besides Real Feel's own value past ±1 (the
manual's "Force feedback: Real Feel" names only the latter): these three change nothing else with Real Feel. The
calibration (it sets the rotation), "Before the calibration", the steering per car and the recorder (Real Feel's own
ticks) stay as they are. No row of the launcher serves Real Feel alone: its settings are the player's
`RealFeelPlugin.ini` (§56.1), and `~Real Feel Car Sign` is hidden. `rfpc` is unchanged.

Checks: the PC built without a warning (`rfpc.exe` and `Open-rFactor.exe`); `gen_ui_data --check` 0 to translate or
to update; `Open-rFactor.exe --check-fit` 0 texts out of their box (147,066 texts on 3,564 screens, the 27 languages at
100 % and 150 %, on a test copy whose model is Real Feel: the greyed rows and their line measured); the window itself
on a test copy (`--settings`, `--copy`, 1280 x 720): with Real Feel the rows greyed, their values set by hand (150 %,
5 %) and their defaults shown without "Reset"; "Open-rFactor" chosen in the list, the same rows active at once with the
same values and their "Reset"; the test copy's `rfpc.ini` unchanged (nothing saved). `rfpc` unchanged: no harness nor
smoke.

## 58. Tone mapping (port choice) (2 December 2026)

The user's request of 2 December 2026: Gran Turismo 7's tone mapper in the engine, the HDR kept inside (no HDR10 output,
nothing to switch on in Windows or on the screen), the PC only, a port choice with its line in the launcher, the game's
picture to the pixel when it is off, and the least cost (0.3 ms a frame at 2560 x 1440 at most). Port choice `~Tone
Mapping` (`game/port.h`; PC 1, Vita 0: the console never runs it), on the launcher's Graphics page (group "Picture",
the 26 languages). It is read when the renderer starts (`rfpc.ini`'s line, which the launcher writes, or the command
line: `--"~Tone Mapping" 0`); a profile's `rfvita_options.ini` read later does not change it.

### 58.1 The curve

`platforms/pc/src/vulkan/vk_tone.c` writes in GLSL Polyphony Digital's sample implementation of the talk "Driving Toward
Reality: Physically Based Tone Mapping and Perceptual Fidelity in Gran Turismo 7" (`gt7_tone_mapping.cpp` 1.0 of
2025-08-10, SIGGRAPH 2025's Physically Based Shading course; MIT, "Copyright (c) 2025 Polyphony Digital Inc.": its notice
in the file, in `THIRD_PARTY_NOTICES.md` and in `licenses/GT7-tone-mapping-LICENSE.txt` beside `rfpc.exe`; the same
code as the ReShade port github.com/aletschfirn/gt7tonemapper): the "GT tone mapping" curve with its convergent shoulder
(peak 2.5, alpha 0.25, mid point 0.538, linear section 0.444, toe 1.28), ST 2084's conversions, ICtCp and Jzazbz, and
`GT7ToneMapping` in its SDR mode: the curve applied to each channel, then a blend (0.6) with the same intensity whose
chroma is the input's (in ICtCp), faded to white from 0.98 to 1.16 of the peak's intensity, times 1 / 2.5. A value of
the picture is the game's display value (sRGB, 1 its white): decoded to Rec. 709 light, times the exposure, turned into
Rec. 2020 (the sample's input), mapped, turned back into Rec. 709 (held to 0..1) and encoded in sRGB again.

The exposure is 2.5: GT7's SDR paper white (250 cd/m2) over its frame buffer's 1 (100 cd/m2). With it the curve's linear
section (2.5 x the game's light from 0.215 to 0.444) gives back the game's value as it is: a mid grey (18 %) stays
17.9 %, a skin (sRGB 0.90 / 0.70 / 0.60) becomes 0.89 / 0.70 / 0.60.
Below it the toe darkens the darkest tones (sRGB 0.25 becomes 0.21), above it the shoulder rolls the highlights off
(the game's white, 1, shows 0.92; white is reached at 1.47 times the game's white in light).

The curve is computed once, on the GPU, into a table of 48 x 48 x 48 texels (16-bit floats, the 48 slices side by side
in one 2D image of 2,304 x 48 of the bindless table, 864 KiB), when the renderer starts and after a device made again:
its input is log2 of the picture's value (from 2^-10, a quarter of the screen's first step, to 2^2), its output log2 of
the screen's value, so that both parts of the curve the sample keeps straight in logarithms (its linear section, its
toe's power) come out of the interpolation exact. A pixel reads the table twice (bilinear) and mixes the two slices.
A triangular dither of one 8-bit step (two hashes of the pixel's place, the same every frame) is added at the output
against the bands of an 8-bit screen; a black pixel stays black. The sample's settings are hidden port choices:
`~Tone Mapping Exposure` (2.5), `~Tone Mapping UCS` (0 ICtCp, 1 Jzazbz), `~Tone Mapping Blend` (0.6), `~Tone Mapping
Fade Start` and `~Tone Mapping Fade End` (0.98, 1.16).

### 58.2 The world's picture

The screen keeps its RGBA8 picture (the interface's) and gets a second one, R11G11B10F (`B10G11R11_UFLOAT_PACK32`, 4
bytes a sample as the RGBA8 one; RGBA16F on a GPU that cannot draw it at the screen's samples), at the screen's size and
FSAA samples. `gfx_world` (`game/gfx.h`; nothing on the Vita and the null renderer) tells the renderer which draws on
the screen are the 3D world's: `race_draw.c` `race_draw_execute` from its views to the drops on the screen and the scene's
copies, then `race_virtual_mirrors`; `spin.c` the showroom. While the world draws, the screen's two pictures are
swapped (`vk_frame_targets.c` `pic_swap`): every draw, clear, copy and pipeline of "the screen" takes the HDR picture, cleared at
its first pass of the frame; a pipeline's key and a recorded piece carry the pass's colour format. When the world ends,
its rectangle is owed to the screen: before the next draw of the interface, the frame's end, a read-back or a copy of
the screen (`world_pass`), its samples are resolved in floating point (FSAA: the edges averaged as light, before the
curve) and `vk_tone_pass` brings them through the table into the RGBA8 picture over the rectangle; the menus, the themes
and the HUD are drawn over it as before. The pictures the player keeps are the ones he saw: the captures (`capture.txt`,
`window.txt`), the Screenshot command (`UserData/ScreenShots`), the test words' pictures.

- A view drawn over the page without filling it, the showroom whose scene has no sky (`gfx_world` 2): the page under
  its rectangle is copied first into the HDR picture (`vk_tone_import`), the view's edges and its glass blend with it
  as light, and the curve's pass keeps the page wherever the world left it as it was (within the HDR picture's rounding
  of the page's value): the page around the car is the game's, to the pixel. The themes' car alone over the page
  (`spin_car_view`) keeps the game's picture.
- The rear view (`GFX_TARGET_WORLD`, `cockpit.c`) is RGBA16F, its alpha kept as the game's map keeps it: the cockpit's
  mirrors and the virtual mirrors show it through the same curve as the main view.
- The screen's copy (the drops on the screen, the wet reflections' last picture) is the HDR picture's.
- A device lost: both pictures made again with the screen, the table baked again; a window resized: both made again at
  its size.
- Its programs: the HDR variants of the materials' and the skies' pixel programs (§58.3) are made with the program, only
  with the choice on (the SPIR-V cache keeps them), and used by the pipelines of a floating point pass.

R11G11B10F keeps 6 bits of mantissa in red and green and 5 in blue: near white, 2 to 4 steps of an 8-bit screen, which a
sky's gradient showed as tinted bands that the output's dither cannot hide. The HDR variants add, before the colour is
written, a uniform noise of one step of the format relative to the value (`rfv_hdr_dither`: 1/64 in red and green,
1/32 in blue; none with RGBA16F): the bands become a grain under the curve's dither.

### 58.3 The light past white

An RGBA8 target held every write to 1; in the floating point picture nothing does but the programs themselves. What the
port opens, and why (only real sources of light):

| Where | In the game's picture | With `~Tone Mapping` |
|---|---|---|
| The materials' programs (`vk_prog_glsl.c` `fragment_glsl`) | Direct3D's hold of the result to 0..1, then the fog | kept for the material's own colour (the maps lit by the scene's light, c x D x V, the light itself held by the game's `sat()`); what the specular term, DX7's vertex specular and the reflection (the cube map) add, and the light the wet look mirrors from the last picture (its sun, its lamps), pass white; the alpha stays 0..1 |
| The dynamic sky (`game/sky.c`, under `RFV_HDR`) | its own curve, Reinhard's x / (1 + x) of its exposed radiance, then its gamma | kept up to where GT7's linear section ends in the game's light (`RFV_HDR_KNEE`: 0.444 at the exposure 2.5); past it the radiance goes on at Reinhard's slope there and GT7's shoulder brings it to white: the sun's disc and the light about it pass white; the lightning bolt too |
| The light sky (`~Light Sky`) | its table's display value, the sun's and the moon's discs, held | the same, its radiance found again from its table (`sk_hdr_disp`) |
| The drops on the screen | the picture they bend, held | the HDR picture they bend, as it is |
| Blends that add light: glows, flares, sparks, the beams in the air, the headlights' projections, `~Beam Light`'s lamps on the surfaces | held at 1 by the target | accumulate past 1 (the format) |
| A mod's HLSL shader | held at 1 by the target | its result passes whole: the port does not split it into terms; its own `saturate()` holds what its author held |

Kept as the game: the emissive light (inside the game's `sat()` of the light, `D`), DX8's saturated steps inside the
forms, the shadows, the fog, the basic program and the 2D, the game's sky pictures (`~Dynamic Sky` 0 and `~Light Sky`
0).

### 58.4 Its cost

Measured on the test words `race drive log steps=1 nopad rfm=OWChallenge06.rfm wseed=1234 track=Brianza_JR`, the
cockpit on the grid, 1,280 x 720 pixels, FSAA 8 samples, `--ZoneEveryFrame 1`, an RTX 4090, the same camera and frames
in both runs: the "perf drive:" lines give "the tone curve" (`GFX_ZONE_TONE`: the resolve and the pass) 0.01 to
0.02 ms a frame with the choice, 0.00 without; the card's whole frame 0.51 to 0.59 ms with it, 0.55 to 0.76 without
(the runs' noise). The pass's work goes with the pixels (and the resolve with the samples): about 0.04 to 0.08 ms at
2,560 x 1,440. In the window without the focus, the card at its low clocks, the same pass measured 0.07 ms. Memory: the
HDR picture is the screen's size times its samples times 4 bytes (29.5 MB at 1,280 x 720 with 8 samples, 118 MB at
2,560 x 1,440), its one-sample picture and the page's copy a screen each, the table 864 KiB.

### 58.5 Its limits

- The curve's toe darkens the darkest tones: a night on the grid has a mean luminance of 14 where the game's has 19
  (the GT7 game adapts its exposure; the sample, and the port, do not). `~Tone Mapping Exposure` raises everything.
- The game's whites (a texture's 1) show 0.92: the shoulder keeps room for the light past white.
- The reflection mappers' cube maps, the cockpit's faces and the studio's clip pictures are render targets of the
  game's RGBA8: their light stays held at 1 (the mappers' cubes are copied from such targets). The themes' car over the
  page keeps the game's picture.
- The HDR picture has no alpha (R11G11B10F): a blend that reads the screen's alpha (`DST_ALPHA`) reads 1. None of the
  game's own draws on the screen does.
- A mod's shader is not split into terms (§58.3).

### 58.6 Checks

- The PC built without a warning, at each of the five commits; the GT7 programs compile with `glslangValidator`
  (Vulkan 1.3); the curve's constants checked line by line against the sample.
- `~Tone Mapping` 0 against main's `rfpc.exe` (09779c51), FSAA 8 samples, `wseed=1234`, `steps=1`: Brianza_JR's cockpit
  (three pictures), two pictures in the rain, Montreal_GP (a mod's track), the Panoz showroom: identical, pixel for pixel.
- With 1 (pictures outside the repository, before and after): facing the sun at 16:00 (the sun's disc 234 -> 255,
  pixels at 250 or more 720 -> 140,034); dusk at 18:00 (806 -> 78,734); the rain; the night with the headlights (a
  Panoz on the grid at 22:00); the cockpit; Montreal_GP; the showroom (only the car and its turntable change, the page
  is the game's to the pixel). The mid-tones as the game's.
- A device lost (`window.txt` `devicelost`), a window resized to 1,024 x 576, a capture and the Screenshot command: the
  world brought by the curve before and after, the table baked again.
- `gen_ui_data --check`: 0 to translate or to update.

## 59. Ambient occlusion (port choice) (3 December 2026)

The user's request of 2 December 2026, after the directional light: an ambient occlusion like NVIDIA's HBAO+, written
for the port in Vulkan from the public papers its documentation cites (HBAO, Bavoil and Sainz 2008; interleaved
rendering, Bavoil and Jansen 2013; Scalable Ambient Obscurance, McGuire, Mara and Luebke 2012; GTAO, Jimenez, Wu,
Pesce and Jarabo 2016, allowed), no line of HBAO+ copied and nothing downloaded; it darkens only the sky's light (the
ambient), never the sun, the headlights or what glows; full resolution, an edge-keeping blur, no halo, no flicker;
FSAA 8 samples, the cockpit and the mirrors as they are; under about 1 ms at 3,440 x 1,440 on an RTX 4090. Port choice
`~Ambient Occlusion` (`game/port.h`; PC 1, Vita 0: the console never runs it), on the launcher's Graphics page (group
"Picture", the 26 languages); hidden, `~Ambient Occlusion Radius` (1.5 m) and `~Ambient Occlusion Strength` (1). It is
read when the renderer makes its programs (`rfpc.ini`'s line, which the launcher writes, or the command line).

### 59.1 The method: GTAO's integral, interleaved

Of the four, GTAO's: what a surface's ambient must be multiplied by is the share of the sky's light it still receives,
the visible part of its hemisphere weighted by the cosine (the irradiance), and GTAO integrates exactly that, in closed
form along each slice once its two horizons are found. HBAO's integral (the sine of the horizon's elevation over the
tangent, attenuated) and SAO's obscurance (a sum of falloff terms) are estimates of the same thing that need more
directions and more samples to reach it; at the same reads GTAO's is smoother and nearer the truth on a wall's foot and
under a car. From Bavoil and Jansen the port takes the interleaving (the directions change over a 4 x 4 pattern of
pixels, the blur over the same 4 x 4 gathers them), done in one pass at full resolution rather than in sixteen
quarter-size layers: at 1 to 5 million pixels the full-size pass stays cheap and has no reconstruction's edge. From SAO,
the pixel's point and normal found from the depth alone.

### 59.2 The passes

- **The depth**: the main view's depth prepass (§36, `vk_frame_prepass.c` `vk_prepass`: the screen pass's plain opaque draws of the
  port's programs, their depth only, at one sample a pixel and the screen's size) is made when the choice is on, with
  FSAA too (before, only without FSAA, for the cascades' skips; those still need one sample). Alpha-tested draws (leaves,
  fences), a mod's own shader and what comes after a blended draw that writes the depth are not in it.
- **The occlusion** (`vk_prog.c` `k_ao_main`, `vk_frame_prepass.c` `ao_pass`, after the prepass, before the screen's pass): an
  R8 picture of the screen's size. A pixel's point in the eye's space comes from its depth through the view's frustum
  (`gfx_view_3d`), its normal from its neighbours' points (on each axis the side nearer in depth, so an edge's other side
  is left out). Through the eye's ray, 2 slices; in each, on both sides, 6 points of the depth up to the radius (1.5 m;
  its length on the screen at most an eighth of the view's height, nearer points denser: t squared), the highest
  horizon kept, each point's weight falling to 0 at the radius (an object farther away does not count: no dark halo
  around a car over a far wall), the horizons held to the surface's own half space. The cosine-weighted visible arc of
  each slice in closed form, weighted by the length of the normal's projection in the slice, divided by what the open
  surface sees: 1 where nothing hides the sky. The slices' angle and the points' offset follow a 4 x 4 Bayer pattern
  (16 rotations). The result to the power `~Ambient Occlusion Strength`.
- **The blur** (`k_ao_blur`): the mean over the 4 x 4 pixels of the pattern (all 16 rotations), each weighted by how
  near its point lies to the pixel's plane (0 at 2 % of the depth): the pattern is gone, a surface does not take the
  occlusion of the one behind its edge (no halo), and the same picture comes every frame for the same view (nothing
  random from frame to frame: no flicker).
- **Its use**: the screen pass's lit programs of the main view read the blurred picture at their pixel (`SunP` `ao`, the
  views' block copied with its word for that pass's draws only, `ao_block`; the block also gives the prepass's depth and
  the view's near and far planes). A fragment nearer than the prepass's depth there by more than 2 % (a leaf, a fence,
  what the prepass leaves out) takes 1: it does not take the occlusion of what lies behind it. The occlusion `ao` is a
  share of the sky's light in linear light; in the game's display values a factor `ao^(1/2.2)`:
  - with `~Directional Light`, the sky's light of the six directions times `ao` (`k_dl_funcs` `dl_sky`), the sun's
    term, the bounce's share of it and the glow as before;
  - without it, the ambient's scene part (`la`, `shaders.c` `shader_light_scene_part`: the ambient less the material's
    own glow) less `la (1 - ao^(1/2.2))`;
  - lit per vertex (DX7's programs), the colour less what the sky gave it, per pixel: the vertex gives the sky's part of
    its colour without the sun and with it (`oAoS`, `oAoL`), mixed by the sun's share.
  The rear view, the mirrors' and reflections' maps, the cascades and a mod's shader take none (their draws keep the
  views' block without the word); the TV cameras' view is the main view and has it; the cockpit is the main view's.

### 59.3 What changes

Captures (outside the repository, `after_light` and `after_ao`, the same test words:
`race drive log nopad steps=1 wseed=7 skytest=0.22,0.55 camseq=8:4,15:0`, 1,280 x 720, FSAA 8 samples): Brianza_JR at
08:00, 13:00 and 17:30, the TV camera and the cockpit, and Goiuriaoiz (a mod's track) at 13:00. The ground under and
around the cars, the wheels' insides, the cockpit's corners and its sides, the foot of the pit wall and the guard rails,
the stands' corners darker; open ground, the sky and the sunny side unchanged. On the pictures the mean pixel goes down
0.3 to 0.8 levels of 255; 1.2 to 4.6 % of the pixels by more than 4 levels, up to 56 levels under a car (its contact
shadow, which the game's projected shadow does not give); none brighter.

### 59.4 Its cost

The "perf drive:" lines (§43) give it as "its ambient occlusion" inside the main view (`GFX_ZONE_AO`): on an RTX 4090
at 1,280 x 720 with 8 samples, 0.09 to 0.10 ms a frame at Brianza_JR (0.04 at Goiuriaoiz, more sky), the prepass 0.01 to
0.02 more, the lit programs' read of the picture about 0.05. Its passes go with the pixels, not with the samples: about
0.5 ms at 3,440 x 1,440 (5.4 times the pixels), the prepass about 0.1. Memory: two R8 pictures of the screen (1.8 MB at
1,280 x 720, 9.9 MB at 3,440 x 1,440) and the prepass's depth (4 bytes a pixel) when FSAA had none.

### 59.5 Its limits

- It sees what the main view sees: an object out of the picture or hidden behind another does not hide the sky; at the
  picture's edges the horizons are cut short (less occlusion there). The depth has no thickness: a thin pole seen from
  the front hides the sky as a wall would, within the radius only.
- Within the radius only (1.5 m): a narrow street of stands or a tunnel's middle keeps the light the game gives it (the
  game's lightmaps and its own ambient there).
- What the prepass leaves out (leaves, fences, a mod's shader) neither hides the sky nor takes the occlusion.
- The mirrors and the reflections have none.

### 59.6 Checks

- The PC built without a warning; `--TestAllPrograms 1`: 246 programs written and compiled, 0 failed (the occlusion's
  two passes are made at the first frame of a race and logged when refused).
- `~Ambient Occlusion` 0 against the directional light's commit (51fe5ba2), Brianza_JR at 13:00, the TV camera and the
  cockpit: identical, pixel for pixel.
- With 1, a run with a debug output of the occlusion alone (not kept): the contact under the cars, the wheels, the
  cockpit and the stands' corners; open ground 1; no pattern of the 4 x 4 cells and no halo at the cars' outline.
- `gen_ui_data --check`: the choice's name, sentence and long description in the 26 languages.

## 60. The light, the sky and the clouds of 3 December: their cost (3 December 2026)

The user's request of 2 December 2026: the directional light (`docs/PORTING.md` "Directional light (port
choice)"), the ambient occlusion (§59), the clouds laid out by a weather map (`docs/PORTING.md` "The clouds' weather
map (port choice)") and the shadows of the clouds one sees (`docs/PORTING.md` "Cloud shadows that follow the clouds
(port choice)"), at a cost that keeps a scene over 144 frames a second at 3,440 x 1,440 with 8 samples on his RTX
4090. The Vita does not change: the four choices are 0 there.

### 60.1 The measure

The test words `race drive log nopad steps=1 track=Brianza_JR rfm=OWChallenge06.rfm starttime=780 wseed=7
skytest=0.6,0.45 camseq=8:4,15:0 perfspan=9,14,16,21 perfquit` (broken clouds at 13:00; Goiuriaoiz with
`track=Goiuriaoiz rfm=ANY_DEV_ONLY.rfm`), 1,280 x 720, FSAA 8 samples, `--ZoneEveryFrame 1`, an RTX 4090: the
"perf span" lines (§43) of the trackside camera (9 to 14 s, 300 frames) and of the cockpit on the grid (16 to 21 s,
299 frames), with the build before the day's work, the day's last, and the day's last with each choice at 0
(`opt=Directional_Light=0`, `opt=Ambient_Occlusion=0`, `opt=Sky_Cloud_Map=0`, `opt=True_Cloud_Shadows=0`,
`opt=Cloud_Shadows=0`). The run's own copy of the player file has `Inactive Sleep Time="-1"`: a test window without the
focus sleeps 25 ms a frame by the game's rule and the card falls to its low clocks (the same frames measured 8 to 10 ms
on the card instead of 0.7 to 1.2).

### 60.2 The card's time by part

Milliseconds a frame at 1,280 x 720, before the day's work / after it:

| Part (the zones of §43) | Brianza_JR, trackside | Brianza_JR, cockpit | Goiuriaoiz, trackside | Goiuriaoiz, cockpit |
|---|---|---|---|---|
| The whole frame | 0.49 / 0.71 | 0.81 / 1.18 | 0.83 / 1.12 | 0.79 / 1.17 |
| Sun shadows (the cascades: unchanged) | 0.16 / 0.16 | 0.14 / 0.14 | 0.08 / 0.08 | 0.08 / 0.08 |
| The main view, with its prepass and its occlusion | 0.18 / 0.33 | 0.21 / 0.38 | 0.36 / 0.50 | 0.22 / 0.37 |
| of which the depth prepass, the ambient occlusion | - / 0.02, 0.14 | - / 0.03, 0.09 | - / 0.02, 0.09 | - / 0.02, 0.10 |
| Sky and clouds (the dome, the clouds' shadow map) | 0.11 / 0.18 | 0.43 / 0.62 | 0.35 / 0.50 | 0.43 / 0.67 |

Each choice by difference (Brianza_JR, the day's last with the choice at 0; the runs' noise about 0.02 ms):
- `~Directional Light`: within the noise (the main view 0.35 and 0.36 at 0, 0.33 and 0.38 with it): a few products a
  pixel and a cube of six colours;
- `~Ambient Occlusion`: 0.09 to 0.14, its prepass 0.02 to 0.03 more (at 0 the main view 0.20 and 0.22, no prepass);
- `~Sky Cloud Map`: the cockpit's dome 0.32 at 0, 0.45 with it (+0.13; Goiuriaoiz's about +0.17); the trackside
  camera looks up over the stands, its clouds seen through a short path: its dome under 0.01 ms either way (with
  `~Cloud Shadows` 0 the zone reads 0.00);
- `~True Cloud Shadows`: the clouds' shadow map 0.11 at 0, 0.18 with it (40 samples instead of 24), whatever the
  screen (1,024 x 1,024 texels); the lit programs' four readings of it within the noise (the main view 0.34 and 0.37
  at 0); on the processor 0.041 ms a frame for the map and the area's two points, 0.038 at 0.

### 60.3 At 3,440 x 1,440

The passes that go with the pixels (the main view, its prepass, the occlusion, the dome, the tone curve, the rest)
times 5.4 (the pixels' ratio, 5.375), the cascades and the clouds' shadow map as they are (their maps' sizes): an
upper bound, a draw's vertices do not grow with the pixels. The card's frame:

| Scene | Before | After | Frames a second, the card alone, after |
|---|---|---|---|
| Brianza_JR, trackside | 1.4 ms | 2.3 ms | about 430 |
| Brianza_JR, cockpit | 3.3 ms | 4.9 ms | about 200 |
| Goiuriaoiz, trackside | 3.6 ms | 4.9 ms | about 205 |
| Goiuriaoiz, cockpit | 3.4 ms | 5.1 ms | about 195 |

By part at that size: the directional light 0.1 ms at most, the ambient occlusion with its prepass 0.6 to 0.9, the
weather map's clouds 0.7 to 0.9 in a view along the horizon (nothing in one looking up), the true cloud shadows 0.07
(the map) and 0.1 at most (the readings). The budget of 144 frames a second is 6.94 ms: these scenes leave 1.8 ms or
more of it on the card. The processor's frame is apart (2.2 to 2.8 ms here with 9 AI cars). The clouds' quality is
`~Sky Cloud Steps` (64 samples a pixel at most: fewer cost less); the clouds at a reduced resolution with reprojection
were not needed. Memory: the weather map 256 KiB (256 x 256, four bytes a texel); the shadow map as before.

### 60.4 The launcher

`~Directional Light` and `~Ambient Occlusion` are lines of the launcher (`platforms/pc/launcher/choices.txt`, the 26
languages), each a switch on the Graphics page, group "Picture". `~Sky Cloud Map` and `~True Cloud Shadows` were
switches of the Weather page, group "Sky and clouds", until 3 December 2026; the user then asked for the clouds' new
systems to stay as they are, with no switch: they are `section = hidden` (the PC's value, 1; a `~Name=0` line written
by hand in `rfpc.ini` still reads, for a comparison). They are read when the renderer and the sky make their programs:
a change takes effect at the next start.

## 61. The dedicated server (3 December 2026)

The game's `rFactor Dedicated.exe` is the PC's `dedicated.exe` (`docs/PORTING.md`, "Multiplayer: the dedicated server
and its votes"; `docs/MULTIPLAYER.md`, "Step 5: the dedicated server and its votes"): until 5 December 2026 `rfpc.exe`
started with the word `+dedicated`, since then a closed program of Open-rFactor's releases beside it, which takes the
same words (§61.5).

### 61.1 The command line

    dedicated.exe --Headless 1 --run dedicated +dedicated [+profile "DedicatedServer2"]

- `--Headless 1`: no game window, nothing drawn (the null renderer of `Headless`, §8; the settings, §6.1); the way it
  was tried (without it the program opens its game window, which only costs). The server's own window, as the game's
  dedicated program's, is apart (§61.4); `+nowindow` keeps it closed.
- `--run dedicated`: its own `RunDir` (beside `rfpc.exe`), so that its `log.txt` does not mix with a player's run on
  the same copy; the profiles stay the copy's (`UserData`; on the player's own installation, the run's
  `dedicated\UserData`, copied from the installation's at its first start).
- `+dedicated`: the server without a player, on **its own profile**, as the game's dedicated program's
  (`spec_multijoueur` §1.3, §7.2): `UserData\DedicatedServer\DedicatedServer.plr`, made at its first start when missing
  (`apps_profile_want`; the profile lists leave it out), never the player's; `+profile "<name>"`, the game's word
  (`spec_multijoueur` §7.3), another (`dedicated.c` `ded_profile_word`: a folder's name, never a path; the launcher's saved
  servers are `DedicatedServer2`, `DedicatedServer3`..., which the profile lists leave out too, `profile_is_server`,
  `orf_server_profile`). It takes that profile's series (`Game
  Description`), its circuit list `UserData/DedicatedServer/Dedicated<rFm>.ini` (written with every track of the series
  when it is missing: edit it to keep some; its `[SETTINGS]` `MaxClients=` is the room in place of `Max MP Players`, as
  the program's Players), its `Multiplayer.ini` (ports, passwords, `Dedicated Target Rate`, the votes' options, the
  sessions' lengths...), its `rfvita_options.ini` (the port's network choices for this server only), loads the first
  circuit of the list and opens the server; its log says each step (`dedicated: ...`, `net: dedicated: ...`). Its AI
  drive the cars of the classes it allows: the series' career's `MultiPlayerFilter`, else the profile's `MULTI Allowed
  Vehicles` (the program's "Available Opponents"; `apps_field.c` `pool_fill`). Every server's practice 1, qualifying and
  warm-up last `Multiplayer.ini`'s `Practice 1 Time`, `Qualifying Time` and `Warmup Time` minutes and qualifying's laps
  are `Qualifying Laps` (0: the GDB's; `spec_seances` §3.1, `race.c` `build_sessions`).
- **No single instance's lock** (3 December 2026): as `rFactor Dedicated.exe`, which takes none (`spec_multijoueur`
  §7.3), `+dedicated` does not take the game's `Global\rFactor_APP_MUTEX_` (`plat_pc.c` `single_instance`): the game
  starts beside it and joins it, and several servers run at once, each in its own run folder (§61.3).
- **Its channel with the launcher** (`dedicated.c` `ded_channel`, each second): its state in `dedicated.status` in its run
  folder (written beside, then renamed: `stage=`, `series=`, `event=`, `session=`, `clock=`, `uptime=`, a `driver=` line
  per car with its vehicle, AI or not and ping, `humans=`, `ai=`, `max=`, and the ports it holds, `port=` and `qport=`:
  `net_host_ports`), and the lines of `dedicated.cmd` there
  (renamed, read, removed; 200 bytes at most each) run as its administrator's own chat line: `/nextsession`,
  `/restartrace`, `/restartweekend`, `/addai`, `/boot <name>`, or a message to everyone. Files on this machine only:
  nothing is opened on the network for it.
- It ends with an administrator's `/shutdownserver`, or a file `dedicated.stop` in its run folder (the launcher's
  Stop writes it), or when no circuit can be loaded.

### 61.2 The launcher's page "Dedicated server"

The user's request of 3 December 2026: "a section of its own, just under Home; absolutely everything set: the
sessions, the mods used, the AI to add, everything a multiplayer server defines". The page (`platforms/pc/launcher/
dedicated.c`; `app.h` `PAGE_DEDICATED`, the window's `page-dedicated`; the home page's link "Dedicated server" leads
to it) sets everything the game's dedicated program sets in its four pages and in its files (`spec_multijoueur` §7.2),
with the game's values, bounds and defaults (`rFactor.exe`'s registration of `Multiplayer.ini`, `sub_447130`, and of
the player file), in the files that program and `dedicated.exe` read, so that the command line and the page start the
same server:

| Card | What | Where |
|---|---|---|
| Saved servers (§61.3) | **Create** a new server | `rfpc\DedicatedServers.ini` |
| A card for each saved server (§61.3) | its state (stopped, starting, open on an event with its session and clock; its drivers out of its room and its AI), its ports and the address the game of this PC joins it at, **Start** / **Stop**, its log, **Show** (its settings and its administration below) | its `dedicated.status`; `dedicated.exe --Headless --run <its run folder> +dedicated +profile "<its profile>"`; `dedicated.stop` |
| This server | the shown one's name, **Duplicate**, **Delete** | `rfpc\DedicatedServers.ini`; its profile and run folder |
| Administration · its name (the shown server, while it is open) | Next session, Restart the race, Restart the weekend, Add an AI driver, Kick (a driver of its list), a message to the drivers | `dedicated.cmd` (§61.1) |
| Server | name (26 characters), the passwords to join (15), of the administrators and of the super-administrator (26, hidden as typed), the message of the day (95), the room (2 to 104), the game's and the query's ports | `Multiplayer.ini`; the room also the list's `MaxClients=` |
| Connection | each driver's data (`Max Data Per Client`), the collisions' fade, Nagle, the loading's pause and priority, the drivers not limited (prefix, profile number); no connection type, upload or download since 4 December 2026 (the author's choice: the modern network measures each line, manual, "Multiplayer: the modern network"; the game's three keys are ignored) | `Multiplayer.ini` |
| Series and cars | the series (every rFm of the copy as `rfpc` sees it: its own and the archives of `Mods`, the mods installed loose left out and the Mods page's switches applied; `orf_modview.h`), the classes allowed (the series' vehicles' classes but `NO_AI`, `AI_ONLY` and the pace car's; none ticked: every car of the series), fixed setups (for the AI too), fixed upgrades, the forced driving view, each vehicle once, the files compared and what a driver whose files differ gets | `DedicatedServer.plr` (`Game Description`, `MULTI Allowed Vehicles`, `Fixed Setups`, `Fixed AI Setups`, `Fixed Upgrades`); `Multiplayer.ini`; the series' career file's `MultiPlayerFilter` when it has one |
| Circuits | the series' tracks (its `Track Filter`, as the catalogue lists them) chosen and ordered, one row each (Remove), "Add a circuit"; none: every circuit of the series | `Dedicated<rFm>.ini`, the program's form (`[SETTINGS]`, `[TRACKS]` with each line's `//callvote event` reminder) |
| Sessions | practice 1 to 4, qualifying, warm-up (on or off), the lengths ("The track's", 1 to 10, 15 to 90 by 5, 105 to 165 by 15 minutes) and qualifying's laps (the track's, 3 to 15, unlimited), each start time (random, random daytime, the track's, by half hours), private and closed qualifying, the race's length (a share of the track's race, laps, time, both), its time scale and weather | `DedicatedServer.plr` (`Run Practice1`... `MULTI ...`); `Multiplayer.ini` |
| Start and race control, Rules, Aids allowed | the type of start, reconnaissance laps, the walkthrough, the safety car, the flag rules and blue flags; damage, failures, fuel and tyre use, crash recovery, speed compensation, parc fermé and its free settings, stopping before leaving a car, the AI toggle; the highest level of each of the thirteen aids | `DedicatedServer.plr` (`MULTI ...`); `Multiplayer.ini` (`Must Be Stopped`, `Allow AI Toggle`, `Allowed ...`) |
| AI drivers, Drivers and spectators, Votes, Automatic advance | `Minimum AI`, `Maximum AI`, their strength; spectators, passengers, hot swaps, chats; the votes' percentages, voters, restarts, `Admin Functionality`, `Allow Any Event`; the delays, the laps finished after each session (`Allow Hotlap Completion`'s bits), the pause without players, the server's rate | `Multiplayer.ini`; the strength `MULTI AI Driver Strength` and the career's `MultiPlayerAIStrength` |
| Open-rFactor's network choices | `~Internet List`, `~Router Port`, `~IPv6`, `~Mod Downloads` (the game's own `Enable Autodownloads` beside it), `~Download Rate Limit`, `~MP Car Hold`, the start when every driver is ready and its countdown (`~MP Ready Start`, `~MP Ready Countdown`, 11 December 2026), the platforms accepted (`~Accept Platforms`' bits) | the profile's `rfvita_options.ini` (this server's only) |

- **The dedicated server's profile** is its own, as the game's: the copy's `UserData\DedicatedServer` (in the player's
  own installation, `<rfpc>\dedicated\UserData\DedicatedServer`, the dedicated run's; until that run has profiles the
  page reads the installation's own `UserData\DedicatedServer` and writes them into the run, the installation never
  written); each other saved server's, its own `DedicatedServer<N>` (§61.3). A file that is missing is written with the lines set only; a line is changed in place (its value) or added
  to its section, every other byte kept; nothing is written before **Save** (or Start, which saves first). Each row
  says its file and key.
- **Start** runs the command line of §61.1 in the copy (no window, `CREATE_NO_WINDOW`), after Save; the page then reads
  each server's `dedicated.status` four times a second while one runs (two seconds' rows kept, `app_page_waiting` 2):
  stopped, starting, or open; **Stop** writes `dedicated.stop`. A change while it runs is used at its next start
  (`Multiplayer.ini`'s at its next circuit).
- **Left out, and why**: `~Host Migration` (a dedicated server has no host to replace: it is the players' own servers'
  choice); RaceCast's and the matchmaker's settings (closed services); the running page's "Go To Next Race" and "Ban"
  (the port's administrator has no such command: the votes have them, the manual's "Multiplayer: the dedicated server
  and its votes"); `MULTI Opponents` (a server's AI are `Minimum AI` and the votes'). A client's own car is not
  checked against the classes allowed yet (the AI's are).

### 61.3 Several servers, and the game beside them

The user's request of 3 December 2026 (`docs/MULTIPLAYER.md`, "Step 5: several dedicated servers, and the game beside
them").

- **The game and its servers at once**: `+dedicated` takes no lock (§61.1, `spec_multijoueur` §7.3); the game keeps
  its one instance (§28). Each server has its own run folder, so its own `log.txt`, `player_key.txt` (its player key and
  identity in the list), `list_port.txt` and channel files; the game's are in its own run folder. A server takes
  `Port Start` and `Query Port Start` of its own `Multiplayer.ini`, or the first free one of the nine after each
  (`SO_EXCLUSIVEADDRUSE`), and writes the ports it holds in its status (`port=`, `qport=`). The game joins it as any
  client: by the LAN list (the query ports `Query Port Start` to + 9), `127.0.0.1` or the PC's address.
- **The launcher steps aside while the game runs** (since 4 December 2026, the author's choice): Play (and Car Tool's
  Open Car Tool) hides its window once `rfpc.exe` has started (`settings.c` `app_hide_for_game`: the one visible
  top-level window of the program, `ShowWindow` `SW_HIDE`), and `app_game_state`, which the window's timer reads each
  second, shows it again in front as soon as the copy's game no longer runs. The window is hidden, not closed: the
  program goes on (its dedicated servers, its updates) and nothing is started again; a game started otherwise (its
  shortcut, `rfpc.exe` itself) leaves the launcher as it is.
- **The launcher keeps running after Play** (`ui/src/lib.rs` `do_play`, `game_state`): what runs is read from the system
  every second, never remembered (`winsys.c` `ui_procs`: the processes whose program is the copy's `rfpc.exe`, its
  `cartool.exe` or, since 5 December 2026, its `dedicated.exe`, their command line read with `NtQueryInformationProcess`'
  `ProcessCommandLineInformation`; `+dedicated` and `--run` tell a server and its folder), so the launcher closed and opened again finds the game and its servers as they
  are. While the copy's game runs, **Play** is greyed on the home page and in the bar, and a line under it says "The game
  is running. Settings you change now are used at its next start." (`app_game_state` 1); Save says it again. While
  another rFactor game holds the game's single instance (`Global\rFactor_APP_MUTEX_`: another copy, the player's own
  rFactor), Play waits the same way, "one game at a time" (2): the game itself would refuse to start. A dedicated server
  never counts (§61.1). Closing the launcher stops neither the game nor a server.
- **A copy in use is not updated** (`install.c` `setup_copy_busy`): while a program of its `rfpc` folder runs (its
  `rfpc.exe`, `cartool.exe` or `dedicated.exe`: its game, Car Tool or one of its servers), "Repair or update" and "Uninstall" (Your copies), an installation over it and the command
  line's `--uninstall` are refused before anything is written: "The game or a dedicated server of this copy is running:
  its files are in use. Close the game and stop its servers, then try again." No copy is left half written.
- **Several saved servers** (`dedicated.c`, "Saved servers" and "This server" at the top of the page): each has a name
  and everything the page sets, in its own files. Where they are kept:

  | What | Where |
  |---|---|
  | the list (name, profile, run folder of each; the one shown) | `<copy>\rfpc\DedicatedServers.ini` (`Shown=`, a `[Server]` block each: `Name=`, `Profile=`, `Run=`), written at the first change of the list |
  | a server's profile (`<profile>.plr`, `Multiplayer.ini`, `Dedicated<rFm>.ini`, `rfvita_options.ini`) | `<copy>\UserData\DedicatedServer<N>` (in the player's own installation, `<rfpc>\dedicated<N>\UserData\DedicatedServer<N>`) |
  | its run folder (`log.txt`, `player_key.txt`, `list_port.txt`, `dedicated.status`, `dedicated.cmd`, `dedicated.stop`) | `<copy>\rfpc\dedicated<N>` |
  | a deleted server | `<copy>\rfpc\DedicatedServers.deleted\<run>-<date>-<time>\` (`server.ini`, `profile\`, `run\`) |

  **Migration**: without `DedicatedServers.ini` the list is the one server there was (`UserData\DedicatedServer`, run
  folder `dedicated`), named after its `Default Game Name` (else "Server 1"), its files untouched; the list is written
  only when it changes. **Create** makes `DedicatedServer<N>`/`dedicated<N>` (the first free N from 2) with the game's
  settings, its name in `Default Game Name`; **Duplicate** copies the shown server's profile (its player file renamed
  `<profile>.plr`, a new `Unique ID`); the name row renames it on the page (Save). **Delete** asks first, refuses the
  last server and a running one, and moves its profile and its run folder (never erases them) into
  `DedicatedServers.deleted`, where they can be taken back; a folder in use stops it before anything moved. Another
  server shown while the page has changes asks to save them first. Each starts as `dedicated.exe --Headless --run dedicated<N>
  +dedicated +profile "DedicatedServer<N>"`. The command line has the same (`--gui-ded-list`, `--gui-ded-server <n|name>`,
  `--gui-ded-new [name]`, `--gui-ded-dup [name]`, `--gui-ded-rename <name>`, `--gui-ded-delete`).
- **Several servers at once** (`dedicated.c` `rows_servers`, `srv_start_stop`): each saved server has its own card
  with its state read from its own `dedicated.status` (stopped, starting, open on its event with its session, clock and
  drivers), its ports, **Start** / **Stop**, its log and **Show** (its settings, and its administration while it is
  open, below). What runs is the system's (`ui_procs`, read at most five times a second for all of them), so servers
  started by the command line or before the launcher was opened are found as well. **Two servers never take the same
  port**: a new or duplicated server gets the first free pair from the game's own (`Port Start` 34397 + n, `Query Port
  Start` 34297 + n; n from 0 to 99, free when no other saved server is set to it or holds it and no program holds it,
  `ui_udp_owner`), so the first ten are within the query ports the game's LAN list asks (`Query Port Start` to + 9);
  and before a Start the page says a conflict instead of starting: "Port {0} is {1}'s, which runs: give {2} other ports
  on this page ({3} and {4} are free), or stop {1}.", the same for a port another program holds (its name), and a game
  port equal to the query port. Each card says the address the game of this PC joins its server at (`127.0.0.1:` its
  game port; it is in the game's LAN list as well, and at the PC's own address). The command line's `--gui-ded-list`
  says each server's state, its ports (held or set) and its session; `--gui-play` and `--gui-state` are the window's
  Play and the line under it (tests).

### 61.4 A program, not the game; Stop, Force stop, the copy's version, the server's window (4 December 2026)

The user's report of 4 December 2026 (`docs/MULTIPLAYER.md`, "Step 5: the dedicated program, its stop and its window";
`spec_multijoueur` §7.4, read in `rFactor Dedicated.exe`).

- **What `+dedicated` opens on the PC**: no sound device (SDL's audio not started, the mixer not made), no game
  controller (SDL's gamepad and joystick parts not started, DirectInput's enumeration skipped: `pc_joy_start`), so no
  force feedback; no video (`movie_none`: every Bink open returns none); the log says "rfpc: the dedicated program: no
  game controller read, no force feedback, no sound device" (until 5 December 2026 "rfpc: +dedicated: the dedicated
  program: ..."; `rfpc.exe` given `+dedicated` starts the same way, then only says where the server is: §61.5). The
  game started normally keeps its videos, sound and controllers (the smoke's hash unchanged).
- **Stop at any moment**: `dedicated.stop` is looked for from the program's start by a thread (`dedicated.c` `ded_watch`,
  every 250 ms); a server whose loop has not turned for a second (a circuit's load) is ended 2 s after the stop at
  most (`plat_exit_now`: the log flushed, the process ended with code 0). The launcher's Stop keeps the first
  `dedicated.stop` it wrote, so its age is the time since Stop.
- **Force stop** (`dedicated.c` `D_SRV_FORCE`, `settings.c` `app_dedicated_force`): when a server still runs 10 s after
  Stop (`app_dedicated_stop_age`), its card shows "Force stop" ("It still runs 10 s after Stop: this ends its program,
  this server's only."). It opens only the process found for that server's run folder (`ded_proc_of`: the copy's
  `rfpc.exe`, `+dedicated` and that `--run`), ends it, waits for it 5 s, then removes its `dedicated.stop`,
  `dedicated.cmd` and `dedicated.status`; "The dedicated server's program (process {0}) was ended." (or "could not be
  ended."). The command line: `--gui-ded-force` (the shown server's).
- **A copy not up to date** (`settings.c` `app_dedicated_outdated`): a marked copy (`OpenRFactor.install`) whose
  `Version=` is not the launcher's own (`orf_version()`, the one Your copies compares) starts no server; Start says,
  and the "Saved servers" card shows above its servers: "This copy is version {0}, the launcher {1}: its rfpc.exe cannot
  run this page's servers. Update this copy first (Your copies > Repair or update).". A version unknown (a build outside
  git) is not judged; the player's own installation has no mark; Stop and Force stop are never refused.
- **The server's window** (`platforms/pc/src/platform/plat_pc_server.c`, `game/dedicated_window.h` `PlatServerView` and
  `plat_server_window_*`, `plat.h`'s until 5 December 2026): a Win32 window of class `OpenRFactorDedicatedServer` made and run by its own thread (Tahoma 8,
  as the game's dialogs), titled "Open-rFactor Dedicated Server - <profile>". The program's side (`dedicated.c`) fills its view
  each second (`ded_window_view`: its data rate as measured, "N kbit/s up, N kbit/s down", the last statistics window's
  bytes with the downloads' flow, since the modern network has no declared connection to give a share of) and takes its
  commands each frame (`ded_window_commands`: `dedicated_server.c` `dedsrv_admin`, the
  same `apply_issue` as the votes, and `net_chat_send`); a 500 ms timer redraws it. Its close box or Exit asks the end,
  read by the loop (and by the watcher during a load); the Vita has none. `+nowindow` makes none ("dedicated:
  +nowindow: no window, as the dedicated program's").
- **The launcher's switch** (`dedicated.c` `D_SRV_WIN`): "Its window" on each server's card ("The server's own window:
  its state, its drivers and the AI, its buttons. Off: none (+nowindow), for a computer without a screen. Used at its
  next start."), on by default, kept as `Window=0` in its `[Server]` block of `DedicatedServers.ini` when off. Start
  passes `+nowindow` when it is off; the start's line says "with its window" or "without a window".

  | Trial (127.0.0.1, a test copy marked as installed) | Result |
  |---|---|
  | Start, Stop, 11 s, the page (with the `rfpc.exe` of b5552c55, playing its start videos) | "Force stop" on the card; `--gui-ded-force`: "The dedicated server's program (process 65976) was ended.", no `rfpc.exe` of the copy left |
  | Start on the copy marked `0.1 (4e03ed56)`, the launcher `0.1 (42b7ecda)` | refused (code 1) with the message; the card says it above its servers; no process started |
  | Start with "Its window" on (this branch's `rfpc.exe`) | the window there 1.5 s after Start, "Game Information:" filled; Stop: the program ended 1 s later |

### 61.5 A closed program, dedicated.exe (5 December 2026)

The author's rule of 5 December 2026, before the first publication: the engine's sources are given, what is around it
is given as a program. The dedicated server is `dedicated.exe`, a closed program of Open-rFactor's releases beside
`rfpc.exe` (`dist\rfpc`, a copy's `rfpc` folder), under the launcher's licence, as Car Tool is (§40.17); it takes the
words of §61.1 and does what §61.1 to §61.4 say. `rfpc.exe` is exactly what the public sources build: it links
`game/dedicated_public.c` (`cmake/sources.cmake` `RFV_SOURCES_DEDICATED_PUBLIC`, the interface `game/dedicated.h`),
where `+dedicated` writes "dedicated: +dedicated: the dedicated server is not this program: it is dedicated.exe, ..."
in the log, shows a box of the system (`plat_message_box`: "The dedicated server is the program dedicated.exe, beside
rfpc.exe in Open-rFactor's releases: the launcher's Dedicated server page starts it."), and ends. Before it, the
platform starts as for the dedicated program (`pc_dedicated`: no single instance's lock, no sound, no controller), so
that a launcher of before, which starts `rfpc +dedicated`, gets the message and never the game. What stays in the
engine and why: `docs/MULTIPLAYER.md`, "Step 5: the dedicated server, a closed program".


## 62. The middle and high layers and the track's painted clouds: their cost (3 December 2026)

The user's report of 3 December 2026: the old flat clouds still drawn with the new volumetric clouds (`docs/PORTING.md`
"The middle and high layers remade (port choice)" and "The track's painted clouds under the dynamic sky (port
choice)"). The Vita does not change: `~Sky Cloud Layers` is 0 there and `~Sky Track Clouds` 1, the game's.

### 62.1 The measure

The test words `race drive log nopad steps=1 wseed=3 skytest=0.45,0.55 camseq=8:4,15:0 look=8,0 shots=15.5
perfspan=9,14,16,21 perfquit` with `track=Brianza_JR starttime=780` (the session's cirrus; `skylayer=0.7,0.9,-1,-1`
an altocumulus field, `skylayer=0.85,0.1,-1,-1` a veil, `starttime=1125 skylayer=0.5,0.85,-1,-1` the dusk) and
`track=Montreal_GP rfm=F1_2000_RVR.rfm starttime=780`; MetropolitanExpress with `starttime=780
viewworld=-3168.7,30,376,-2168.7,206,376 shots=12 perfspan=9,13 perfquit`. 1,280 x 720, FSAA 0 (the exe's defaults:
the test folder's `Config.ini` sets nothing), `--ZoneEveryFrame 1`, an RTX 4090, the run's player file with `Inactive
Sleep Time="-1"` (§60.1). Before: `opt=Sky_Cloud_Layers=0 opt=Sky_Track_Clouds=1`, the previous program byte for
byte; after: the choices' values. Each run once.

### 62.2 The card's time

"Sky and clouds" (the dome and the clouds' shadow map, the zones of §43), milliseconds a frame, before / after; the
trackside camera from 9 to 14 s (300 frames), the cockpit on the grid from 16 to 21 s (299 frames):

| Scene | Trackside | Cockpit |
|---|---|---|
| Montreal_GP, the session's cirrus (13:00) | 0.49 / 0.49 | 0.74 / 0.75 |
| Brianza_JR, the session's cirrus (13:00) | 0.42 / 0.42 | 0.66 / 0.67 |
| Brianza_JR, altocumulus (13:00) | 0.43 / 0.45 | 0.67 / 0.71 |
| Brianza_JR, veil (13:00) | 0.43 / 0.45 | 0.67 / 0.71 |
| Brianza_JR, dusk (18:45) | 0.27 / 0.30 | 0.59 / 0.61 |
| MetropolitanExpress, 176 m over the track (9 to 13 s) | 0.74 / 0.75 | - |

The other zones within the runs' noise (about 0.02 ms, §60.2). The middle layer's three samples cost up to 0.04 ms
where it spreads across the sky (altocumulus, veil), the cirrus' one sample nothing measurable; leaving out
MetropolitanExpress' two painted batches nothing measurable either. The processor's frame stays within its noise (2.0
to 3.1 ms in these runs, either way): the coverage's thresholds are measured once a session on the new fields (2,304
points, 9 noise samples each instead of 4), and the camera's sun and the area's sun (`sun_visibility`, three calls a
frame) read the weather's map twice and 9 noise samples more.

### 62.3 At 3,440 x 1,440

The dome goes with the pixels: times 5.4 at most (§60.3), up to 0.2 ms more a frame where the middle layer is seen
across the sky, the cirrus nothing measurable. The scenes of §60.3 keep their 1.6 ms or more of the 6.94 ms of 144
frames a second.

### 62.4 The launcher

The two choices were switches of the launcher's Weather page, group "Sky and clouds" (`~Sky Cloud Layers`, on, and
`~Sky Track Clouds`, off on the PC), for a few hours: on 3 December 2026 the user asked for the clouds' new systems to
stay as they are, with no switch, and both are `section = hidden` in `platforms/pc/launcher/choices.txt` (the PC's
values; a line written by hand in `rfpc.ini` still reads, for a comparison). The first is read when the sky makes its
programs, the second at a track's load: a change takes effect at the next start.

## 63. Rain on the cars: passes, resources and cost (3 December 2026)

A function of the port, not of the game: `docs/PORTING.md`, "Rain on the cars (the port's own, after a clean-room
spec)" (Part 1, the bodywork). On the PC its two choices are on, `~Rain Car Wetness` 1 and `~Rain Car Drops` 1; the
Vita does not change (both 0 there: its renderer has no such program).

### 63.1 Rendering

- **The programs** (`vk_prog.c`): the port's lit programs of a car's parts that read the sun (`sun_reads`), not skinned
  (the drivers) and not a mod's HLSL, take the rain when `~Rain Car Wetness` is on (`rain_reads`, read once):
  `car_rain` is written before `sun_wet_in`, which calls it first for a car's part (`vRx.z`, 1 + the part's class) in
  place of the wet look's rule. The vertex program fetches the vertex's exposure and heat from the model's texture
  (`texelFetch` at the part's first vertex + `gl_VertexIndex`, 1,024 a row) and hands them on at location 13. The
  blocks are buffer references (`GL_EXT_buffer_reference_uvec2`): the part's (`RainD`, 32 bytes: the car's block, the
  texture, the first vertex, the class) in the push constants' `p2` (offset 112, `uvec2 rd`), the car's (`RainC`, game
  `GfxRainCar`, 1,152 bytes: the world into the car's frame, the map's box, the wetness's terms, the drops' strength
  and turns, the maps' words, the 32 x 32 map's bytes). With the choice at 0 the text is the one before, byte for byte
  (and the programs' cache, keyed by the text, the same).
- **The calls** (`game/gfx.h`): `gfx_rain_car` (the car's block into the frame's arena, once per car drawn),
  `gfx_rain_part` (the part's block before a part's draw; `spin_draw.c` `draw_part_tex`, and the blended parts sorted with
  the scene's), `gfx_rain_maps` (the maps, once a frame); no-ops in the null renderer and on the Vita, where
  `gfx_rain_able` answers 0 (Vulkan 1): no model's exposure is made there.
- **The maps' passes** (`vk_rain.c` `vk_rain_maps`, from `game/rainfx_maps.c` at the start of the shadow passes,
  `race_capture.c` `shadow_maps_exec`): on the frame's draw command buffer, outside any render pass of a view, in their own zone
  (`GFX_ZONE_RAIN`, "the rain's maps" in the perf line, §43). For each 60 Hz step of the frame (four at most): the
  drops' state moved on (a triangle over 1,024 x 1,024, two pictures taken in turn); then the streaks faded by the
  frame's steps (2,048 x 2,048), the frame's landings and runs drawn (instanced quads, nine copies each for the wrap,
  the larger value kept), the two pictures and their levels (halving blits). No pass on a frame without a step, none
  before the first rain, none 10 s after the last drop.
- **The device lost**: the maps and their pipelines are made again at the next frame with a step, cleared
  (`vk_rain_drop`): the drops start over.

### 63.2 Resources

| What | Size |
|---|---|
| The drops' state: two 1,024 x 1,024 RGBA16F | 16 MiB |
| The drops' picture: 1,024 x 1,024 RGBA8 with its levels | 5.3 MiB |
| The streaks' state: two 2,048 x 2,048 R8 | 8 MiB |
| The streaks' picture: 2,048 x 2,048 RGBA8 with its levels | 21.3 MiB |
| The fixed drops: 1,024 x 1,024 RGBA8 with its levels | 5.3 MiB |
| A model's exposure: 4 bytes a vertex (1,024 a row) | about 0.1 to 0.25 MiB a car model |
| A model's exposure in the cache (`rainexp/`) | 2 bytes a vertex, 35 to 65 KiB for the cars tried |
| Each frame, in the arena | 1,152 bytes a car drawn, 32 bytes a part drawn |

The maps are made at the first rain of a run and kept to its end (56 MiB in all).

### 63.3 The measure

The test words `race drive log track=Brianza_JR nopad steps=1 opponents=3 cmd=Toggle_AI_Control@4
camseq=6:3,22:0,30:4 shots=10,20,26,34 perfspan=11,19,22.5,25.5` with `rfm=Panoz.rfm weather=2 wcond=0.85` (rain) and
`rfm=OWChallenge06.rfm weather=3 wcond=1.0` (storm), `--ZoneEveryFrame 1`, an RTX 4090, 8 samples (FSAA 35), the
window 3,440 x 1,417 (the swapchain's size in the log), the run's own copy of the player file with `Inactive Sleep
Time="-1"` (§60.1): the "perf span" lines of the chase camera at speed in the pack (11 to 19 s), of the chase behind it
(19 to 22.5 s) and of the cockpit (22.5 to 25.5 s, its mirrors drawn). Before: the program of `main` before the work;
after: the work's, and the same with `opt=Rain_Car_Drops=0`. Each run once.

The card's frame and its main view (ms, the mean of the span's frames; "the rain's maps" its own zone):

| Span | Before (`main`) | After | After, `~Rain Car Drops` 0 |
|---|---|---|---|
| Rain, Panoz: the chase at speed (11 to 19 s) | 8.66 (main view 6.72) | 8.99 (7.01; maps 0.12) | 7.91 (6.24) |
| Rain, Panoz: the chase (19 to 22.5 s) | 6.11 (4.46) | 6.47 (4.80; maps 0.11) | 6.28 (4.65) |
| Rain, Panoz: the cockpit (22.5 to 25.5 s) | 5.39 (3.28) | 6.04 (4.06) | 5.87 (3.74) |
| Storm, OWChallenge06: the chase at speed | 7.71 (5.36) | 8.03 (5.75; maps 0.12) | 7.88 (5.55) |
| Storm, OWChallenge06: the chase | 5.93 (3.90) | 6.25 (4.32; maps 0.11) | 6.04 (4.04) |
| Storm, OWChallenge06: the cockpit | 5.45 (2.98) | 5.42 (3.20) | 5.62 (3.20) |

The cost: the maps 0.11 to 0.12 ms when they move on; the lit programs 0.2 to 0.8 ms more in the main view (the wetness
0.15 to 0.45, the drops 0 to 0.3, once 0.75); in all 0.3 to 0.65 ms on the card's frame (once nothing). The runs' own
scatter is as large: each session draws its own weather (its clouds, its light) and the AI's places differ, so a single
span can move by 0.3 ms either way (the drops' column is once under the "before" one). The exposure is made at a car
model's load on the processor's cores (1.1 to 1.6 s a model, the cars tried; once, then read from the cache in under 1
ms); nothing on the processor each frame but the cars' blocks (1,152 bytes a car drawn) and the drops' landings and runs
(at most 4,000).

For an RTX 4090 at 3,440 x 1,440 with 8 samples (the runs were at 3,440 x 1,417, 1.6 % fewer pixels): the same, about
0.3 to 0.7 ms, 4 to 10 % of a frame at 144 per second (6.94 ms). With the rain on the cars a rain race keeps 144 frames
a second in the cockpit (5.4 to 6.0 ms) and in the chase camera behind the pack (6.3 to 6.5 ms); the chase at speed in
the pack does not (8.0 to 9.0 ms), and did not before (7.7 to 8.7 ms): its main view and its ambient occlusion keep it
there, not this work.

### 63.4 Checks

The validation layer in a rain scene: the validation layer of `rfpc --Validation 1`, the storm with OWChallenge06 at Brianza_JR: no error of this work; the 11 errors it reports, all from a mod's HLSL programs made into SPIR-V at the menus' start (a constant block's members overlapping, an input location given twice), are `main`'s too, the same with the same words. The bench's 32 outputs, the walls, the smoke at 0 and 2
workers and the rain's smoke as before (the simulation untouched).

## 64. Rain on the cars: the glass, its passes and cost (3 December 2026)

A function of the port, not of the game: `docs/PORTING.md`, "Rain on the cars (the port's own, after a clean-room
spec)" (Part 2, the glass). On the PC its four choices are on, `~Rain Windscreen` 1, `~Rain Glass Refraction` 1, `~Rain
Breath Fog` 1 and `~Rain Wipers` 1; the Vita does not change (all 0 there).

### 64.1 Rendering

- **The glass's passes** (`vk_glass.c` `vkg_rain_glass`, from `game/rainfx_glass.c` `rainfx_glass_frame` once a frame
  before the views, on the frame's draw command buffer, in the zone of the rain's maps, `GFX_ZONE_RAIN`): for the glass
  of the car the camera follows, in its unwrap (the atlas): the spray's source (the glass seen from above, the parcels of
  `~Spray Drops` added), its projection into the atlas (the amount, the breath's fog, the impact's cosine and speed), the
  wipers' buffer (each texel's place in each wiper's frame, the sector its blade swept since the last frame: every
  texel of the glass tested against the wipers as the frame gives them, its angle counted from the blade's own line,
  `wipe_at`, §64.5), the drops
  (40,960 places in three pictures of 32-bit floats taken in turn, one fragment a place: the candidates landing, then
  every drop moved on), the water's state (faded, held under 1 - D, the wipers' cover taken off, the drops drawn in),
  the final map (the water's normal from its height, its height, the drops' alpha), the film and the fog, the wipers'
  traces. Nothing while the sky's clock stands; nothing 60 s after the glass dried.
- **The glass's program** (`vk_prog_glsl.c` `glass_fragment_glsl`): a part of that glass (`gfx_rain_glass_part`, its places
  in the atlas by the vertex's index) is drawn a second time over itself by the backend's own program, whatever its
  material's: the water's normal the glass's tilted by the final map's slope, the wet look's mirror and the sun's
  highlight on the drops, the fog, the film and the traces as a veil; from the cockpit, what lies behind the glass bent
  through the water (`~Rain Glass Refraction`: a copy of the picture drawn so far, `gfx_rain_glass_copy`, taken once
  before the first such part of the frame).
- **The wipers' mesh** (`spin.c`): the port's wiper (a blade and its arm, 96 vertices) drawn with the car's parts while
  it turns.
- **The device lost**: the pictures and their pipelines are made again at the next frame with a glass, cleared (the
  water starts over).

### 64.2 Resources

| What | Size |
|---|---|
| The spray's source: 256 x 256 RGBA16F | 0.5 MiB |
| Its projection: 512 x 512 RGBA8 | 1 MiB |
| The drops: two times three pictures of 256 x 160 RGBA32F | 3.75 MiB |
| The water's state: two pictures of side x side RGBA16F with their levels (side 2,048 for a glass's scale under 1) | 85.3 MiB |
| The final map: side x side RGBA8 with its levels | 21.3 MiB |
| The film and the fog: two 256 x 256 RGBA8 | 0.5 MiB |
| The wipers' buffer: 512 x 512 RGBA16F | 2 MiB |
| The traces: two 1,024 x 1,024 RGBA8 with their levels | 10.7 MiB |
| The glass's fixed maps: five 512 x 512 RGBA8 | 5 MiB |
| The glass's copy (`~Rain Glass Refraction`): the screen's size in the views' colour format, one sample | 19.5 MiB at 3,440 x 1,417 |
| A model's places in the atlas: 4 bytes a vertex of its glass (1,024 a row) | a few KiB a car model |
| A model's unwrap in the cache (`rainglass/`) | 5 bytes a vertex of its glass |

The pictures are made at the first glass in the rain of a run and let go when its glass dried 60 s (about 150 MiB in
all with the copy).

### 64.3 The measure

The words of §63.3 (`perfspan=11,19,22.5,25.5`, `--ZoneEveryFrame 1`, an RTX 4090, 8 samples), the Esperante coupe
(`rfm=Panoz.rfm veh=Esp_CoupeRed.veh`): the rain (`weather=2 wcond=0.85`), the drizzle (`wcond=.73`, a rain of 0.10),
the drying (`weather=9`); the open OWChallenge06 in the storm (`weather=3 wcond=1.0`). Before: the program of Part 1;
after: Part 2's (the drizzle with the windscreen's normal corrected; the drying and the storm before it, the same
program's cost). The card's frame and its main view (ms; the rain's maps its own zone, Part 1's 0.10 to 0.12 in it),
the window 3,440 x 1,417 (the desktop enlarges the 1,280 x 720 window of some runs: only runs of the same size are set
side by side):

| Span | Before | After |
|---|---|---|
| Drizzle, coupe: the chase at speed (11 to 19 s) | 5.82 (main view 4.08; maps 0.12) | 6.06 (4.08; maps 0.37) |
| Drizzle, coupe: the chase (19 to 22.5 s) | 5.86 (3.97; maps 0.10) | 6.14 (4.00; maps 0.38) |
| Drizzle, coupe: the cockpit (22.5 to 25.5 s) | 5.89 (3.61) | 6.52 (3.98; maps 0.38) |
| Drying, coupe: the chase at speed | 7.66 (6.04) | 7.88 (6.05; maps 0.22) |
| Drying, coupe: the chase | 7.15 (5.42) | 7.48 (5.46; maps 0.24) |
| Drying, coupe: the cockpit | 5.26 (3.22) | 5.72 (3.46; maps 0.22) |
| Storm, OWChallenge06: the chase at speed | 8.48 (6.16; maps 0.12) | 8.56 (6.15; maps 0.22) |
| Storm, OWChallenge06: the chase | 6.09 (4.03; maps 0.11) | 6.21 (4.01; maps 0.23) |
| Storm, OWChallenge06: the cockpit | 5.58 (3.18) | 5.89 (3.24; maps 0.22) |

The rain on the coupe was measured before at 3,440 x 1,417 (9.39, 7.19 and 5.73 ms; with `~Rain Windscreen` 0 after:
9.41, 7.28 and 6.19, the runs' scatter) and after at 1,280 x 720 only (2.87, 2.39 and 2.20 ms, the maps 0.37 to 0.39).

The cost: the glass's passes 0.25 to 0.28 ms in a closed car's rain (the maps' zone from 0.10 to 0.12 to 0.37 to 0.39),
0.10 to 0.12 for an open car's small screens and in the drying (0.22 to 0.24: the water on the glass dries with the
track); the glass's program 0.25 to 0.4 ms in the main view from the cockpit (the windscreen and the side windows, the
copy of the picture), nothing seen from outside; in all 0.25 to 0.3 ms on the card's frame from the chase camera and
0.45 to 0.65 ms from the cockpit. The drops' places, the pictures' sizes and the passes are fixed: the rain's strength
does not change the cost. On the processor: the frame's block and the spray's parcels about the glass (at most 4,096);
the unwrap at a car model's load (0.3 to 10 ms for the cars tried, then read from the cache).

For an RTX 4090 at 3,440 x 1,440 with 8 samples (1.6 % more pixels than the runs): the same, about 0.3 ms from the
chase cameras and 0.5 to 0.7 ms from the cockpit. A rain race keeps 144 frames a second in the cockpit (5.7 to 6.5 ms)
and behind the pack (6.1 to 7.5 ms); the chase camera at speed in the pack in heavy rain does not, and did not before
(9.4 ms: its main view and its ambient occlusion).

### 64.4 Checks

The validation layer of `rfpc --Validation 1` on the coupe in the rain: no error of this work; the 11 errors it reports
come from a mod's HLSL programs made into SPIR-V at the menus' start, `main`'s too. The bench's 32 outputs, the walls,
the smoke at 0 and 2 workers and the rain's smoke as before (the simulation untouched).

### 64.5 The wiped surface each frame (4 December 2026)

`docs/PORTING.md`, "The wiped surface follows the blades". The wipers' pass (W) and the drops' landing test each place
against the wipers of the frame (`k_head`'s `wipe_at` and `in_sweep`), each place's angle counted from the blade's own
line; the fixed maps' map 4 keeps its B at 0 (it held the sweep of the maps' making). The glass's block grows from 48
to 56 vec4 (`GlBlock`, the program's `GP`: `v[48 + k].x` wiper k's line off its centre), the car's `RainC` from 32 to
40 vec4 for its wipers (`wp[32 + k].x`): 128 bytes more a car drawn. No new pass, no new picture.

The measure: the words of §63.3 with `rfm=Shift_Street.rfm veh=360_Modena.veh weather=3 wcond=1.0 wseed=7` (the 360
Modena of Shift Street with the user's wiper file, in the storm), `--ZoneEveryFrame 1`, an RTX 4090, 8 samples; before
`main`'s program (593c3fab), after this work's; the rain's maps (ms, the zone's mean over the span):

| Span | Before | After |
|---|---|---|
| The chase at speed (11 to 19 s) | 0.71 | 0.37 |
| The chase (19 to 22.5 s) | 0.45 | 0.54 |
| The cockpit (22.5 to 25.5 s) | 0.39 | 0.39 |

The desktop enlarged the after run's window to 3,440 x 1,417 (the before run's stayed 1,280 x 720): its main view is
not compared; the maps' pictures do not depend on the window. The difference stays within the runs' scatter (§63.3).
On the processor: the blade's line at each change of a turned piece's wiper (0.28 ms a blade on the 360), nothing in
between.

### 64.6 The race's wipers at the load, the glass chosen, the blades from the cockpit (4 December 2026)

`docs/PORTING.md`, "The race wipes as the tool does, the glass chosen, the blades from the cockpit". Three changes of
the common code, none of the renderer:

- **The turned pieces' wipers measured at the load** (`spin_wipers.c` `rain_own_wipers`, before `spin_load.c` `upload_parts`): the race
  freed the pieces' vertices before the first rain frame measured them, so its glass was never wiped. The same work
  (0.28 ms a blade on the 360) moves from the first rain frame to the model's load.
- **The glass chosen** (a wiper file's `[Glass]`): it changes which parts go into the glass's unwrap at the load
  (`rain_glass_prepare`); the unwrap's cache key holds the parts, so a choice has its own entry in `rainglass/`. Nothing
  at run time but the parts drawn: on the 360 with its gauges' glass left dry, the windscreen's water drawn over 5 of
  the glass's draws a frame instead of 6 (`prof vk`).
- **A wiper file's blades from the cockpit** (`dv_compute`): from the 360's cockpit 4 draws and 6,188 triangles more a
  frame (`prof gpu`: 259 draws and 186,348 triangles before, 263 and 192,536 after; the storm at Brianza_JR); the
  outside views unchanged (300 draws, 290,667 triangles from the swingman with `main`'s program and with this work's).

## 65. Rain on the cars: the lens, the mirror and the drips (3 December 2026)

A function of the port, not of the game: `docs/PORTING.md`, "Rain on the cars (the port's own, after a clean-room
spec)" (Part 3). On the PC its three choices are on, `~Rain Lens Drops` 1, `~Rain Mirror Drops` 1 and `~Rain Car
Drips` 2000; the Vita does not change (all 0 there).

### 65.1 Rendering

- **The lens** (`game/rainfx_lens.c`, the sky's kind 9, in the zone of the rain's maps, `GFX_ZONE_RAIN`): over the main
  view just drawn, before the 2D, a quad a drop (512 at most) read from the scene's copy (`track_scene_copy_now`, the
  wet look's, else `gfx_screen_copy`), 16 samples a pixel; no depth test. It replaces the drops on the screen
  (`~Raindrops On Screen`) on the views it draws.
- **The mirror** (`rainfx_lens.c` `rainfx_mirror_draw`, the sky's kind 10, in the rear view's zone): after the rear
  view is drawn into its map, the map copied (`gfx.h` `gfx_target_copy`: the bound render target's pass closed, its
  picture copied into an image of its own at its size and colour, `vk_frame_copies.c` `vkg_target_copy`), then one quad over
  the map reading the copy, 32 samples a pixel where a drop lies; the map's next pass loads what it holds.
- **The drips** (`game/rainfx_drips.c`, the sky's kind 11): in the main view's last blended bucket, after the rain's
  streaks, the drops and the rings as quads in the world (the view's modelview, the frame's projection), the depth
  tested, not written, blended over; T0 the sky's noise atlas (its program reads none: the outline's noise is a hash);
  the light in the rows. The step and the sort on the processor, once a frame.
- **The open glass's drops** (`vk_glass.c`): the drops' pass (§64.1) adds a drop that reaches an open edge to a list
  (`atomicAdd` on a counter, 64 entries of two `vec4`) in a buffer of the host's memory (coherent, cached when offered)
  with a GPU address, one list a frame's slot (`VK_FRAMES`); a memory barrier makes the pass's stores visible to the
  host; the processor reads a slot's list when the slot comes round (its fence waited by `vk_frame_open`), then clears
  its counter (`vk_glass_escaped`, `gfx_rain_glass_escaped`). Only on a device with `fragmentStoresAndAtomics`.
- **The device lost**: the copies and the list's buffer are made again at their next use; the drops on the lens and
  the drips are the processor's and go on.

### 65.2 Resources

| What | Size |
|---|---|
| The lens's quads: 512 x 4 vertices of 36 bytes | 72 KiB a frame |
| The mirror's copy: the rear view's map at its size and colour (1,024 x 64 to 2,048 x 128; RGBA16F with `~Tone Mapping`) | 0.5 to 2 MiB |
| The drips' pool (2,000 drops of 76 bytes) and rings (512 of 28 bytes) | 0.16 MiB |
| Their quads: 2,512 x 4 vertices of 36 bytes, 6 indices each | 0.4 MiB a frame |
| A model's drips' sources: 768 points of 6 floats and its wheels | 18 KiB a car model |
| The open glass's lists: 2 x 2,304 bytes of the host's memory | 4.5 KiB |

### 65.3 The measure

The words of §63.3 (`perfspan=11,19,22.5,25.5`, `--ZoneEveryFrame 1`, an RTX 4090, 8 samples, the window 1,280 x 720),
the same program with the three choices at 0 (`opt=Rain_Lens_Drops=0 opt=Rain_Mirror_Drops=0 opt=Rain_Car_Drips=0`)
and on. The card's frame (ms), and in it the main view, the rain's maps' zone (the lens) and the rear view:

| Span | The three at 0 | On |
|---|---|---|
| Rain, coupe: the chase at speed (11 to 19 s) | 2.93 (main 1.85; maps 0.40) | 3.10 (1.97; 0.42) |
| Rain, coupe: the chase (19 to 22.5 s) | 2.43 (1.39; 0.41) | 2.57 (1.44; 0.46) |
| Rain, coupe: the cockpit (22.5 to 25.5 s) | 2.22 (0.98; rear 0.04) | 2.38 (1.04; rear 0.07) |
| Storm, OWChallenge06: the chase at speed | 2.70 (1.56; 0.22) | 2.74 (1.57; 0.23) |
| Storm, OWChallenge06: the chase | 2.03 (1.00; 0.22) | 2.10 (1.04; 0.24) |
| Storm, OWChallenge06: the cockpit | 1.96 (0.79; rear 0.05) | 1.98 (0.82; rear 0.07) |

Against Part 2's program (before), the same words: the drizzle 1.97, 2.06 and 2.36 ms before, 1.91, 1.99 and 2.41
after; the drying 2.57, 2.54 and 2.12 before, 2.40, 2.36 and 1.98 after (the runs' scatter: the drops are few there).

The cost: 0.02 to 0.17 ms on the card's frame at 1,280 x 720: the drips and their rings 0.02 to 0.12 ms in the main
view (100 to 270 quads a frame), the lens 0.01 to 0.05 ms in the rain's maps' zone, the mirror 0.02 to 0.03 ms in the
rear view's (its map's size, not the screen's). On the processor: the lens 0.02 to 0.04 ms a frame, the mirror 0.01 to
0.02, the drips 0.01 to 0.07 (their step, their sort, their quads); a model's sources once at its load (two passes
over its triangles, within the model's load).

For an RTX 4090 at 3,440 x 1,440 with 8 samples (5.4 times the pixels): the mirror the same, the lens's and the rings'
pixels 5.4 times, the drips' quads mostly a pixel or less; estimated 0.2 to 0.5 ms on the card's frame. With Part 2's
cockpit at 5.7 to 6.5 ms there (§64.3), a rain race stays at about 144 frames a second in the cockpit (6.2 to 7 ms);
the chase camera at speed in the pack in heavy rain did not before (9.4 ms) and does not.

### 65.4 Checks

The validation layer of `rfpc --Validation 1` on the open car in the storm (its glass's list read back, the drips, the
mirror, the lens): no error of this work; the same 11 errors from a mod's HLSL programs as `main`'s. No device lost in
the runs. The bench's 32 outputs, the walls, the smoke at 0 and 2 workers and the rain's smoke as before (the
simulation untouched).

## 66. Rain on the cars: every material, the wiped arc (3 December 2026)

A function of the port, not of the game: `docs/PORTING.md`, "Rain on the cars (the port's own, after a clean-room
spec)" ("Every material takes the rain, whatever program draws it"; the wipers' "wiped arc"). No new choice: under
`~Rain Car Wetness` and `~Rain Wipers` (PC 1, Vita 0).

### 66.1 Rendering

- **The rain drawn over a part** (`vk_frame_rain.c` `vk_rain_over`, `vk_prog_glsl.c` `rain_over_vertex_glsl`, a pipeline key's prog
  `VK_RAIN_OVER_PROG`): right after each draw of a car's part whose program does not read the rain (a mod's own HLSL
  shader, a program of the port's lit by no light; `vk_prog_reads_rain` 2), the same vertices and indices again: the
  position and the base map's uv pair from the program's layout, the part's model-view and the view's frame block (a
  mod's program receives both under the choice, `shaders.c` `rain_over_on`), the part's block (its exposure, first
  vertex, class, its cover: `gfx_rain_part_cover`); blended ONE, ONE_MINUS_SRC_ALPHA, the depth tested as the part's,
  not written, with a bias of two steps nearer (constant and slope). Not for a lamp's glow or a part blended by adding
  its light (`GFX_RAIN_LIGHT`), nor while the car holds no water and no rain falls on it (the car's block: its mean, I,
  its map's cells); a triangle none of whose vertices sees the sky is cut before the sun's share is read. The
  windscreen's water (GO) is drawn over a mod's glass the same way.
- **The wiped arc** (`vk_glass.c`): the traces' pass keeps, in its G, each texel's time since a blade last passed (a
  255th a step of the 40 Hz timer, 6.4 s at most); the drops' pass keeps a candidate landing in the wipers' sweep (each
  wiper's whole sweep as the frame gives it, `in_sweep`, §64.5) by sat(that time x 0.5 sat(5 I)); the film's pass
  takes the film and the fog where the blade passes (the wipers' buffer's cover). No new pass, no new picture.

### 66.2 Resources

None new: one more pipeline (per target format and sample count), the part's block of 48 bytes it already had (its
last three words now the cover's), the traces' picture's free channel.

### 66.3 The measure

The words of §63.3 (`perfspan=11,19,22.5,25.5`, `--ZoneEveryFrame 1`, an RTX 4090, 8 samples, the window 1,280 x
720) with the Golf of Shift Street (`rfm=Shift_Street.rfm veh=Golf92_01.veh`, three of the series' cars about it), the
rain (`weather=2 wcond=0.85`) and the storm (`weather=3 wcond=1.0`); before: `main`'s program; after: this work's. The
card's frame and its main view (ms; the rain's maps 0.36 to 0.41 in both):

| Span | Before | After |
|---|---|---|
| Rain, Golf: the chase at speed (11 to 19 s) | 2.77 (main view 1.76) | 2.82 (1.80) |
| Rain, Golf: the chase (19 to 22.5 s) | 2.57 (1.55) | 2.63 (1.60) |
| Rain, Golf: the cockpit (22.5 to 25.5 s) | 2.09 (0.99) | 2.34 (1.21) |
| Storm, Golf: the chase at speed | 3.09 (1.90) | 3.12 (1.94) |
| Storm, Golf: the chase | 2.68 (1.48) | 2.73 (1.54) |
| Storm, Golf: the cockpit | 2.30 (0.92) | 2.53 (1.19) |

The rain drawn over 27 to 46 draws a frame (the four cars' parts drawn by the mod's shaders, while they hold water), the
windscreen's water over 8 to 13 (the Golf's glass, its mod's shader). The cost: 0.03 to 0.05 ms on the card's frame from
the chase cameras, 0.23 to 0.25 ms from the cockpit, where the Golf's windscreen now holds its water (Part 2's own
cost on a car of the port's programs: §64.3); the wiped arc adds nothing (a channel of a picture already made, a test
in a pass already run). For an RTX 4090 at 3,440 x 1,440 with 8 samples (5.4 times the pixels): 0.1 to 0.3 ms from the
chase cameras, 0.6 to 1.3 ms from the cockpit at most.

### 66.4 Checks

The validation layer of `rfpc --Validation 1` on the Golf in the rain (the chase, then the cockpit): the same 11 errors
before and after, all from a mod's HLSL programs made into SPIR-V at the menus' start; none of this work. The bench's 32
outputs, the walls, the smoke at 0 and 2 workers and the rain's smoke as before (the simulation untouched).

## 67. The sky's effects: costs (4 December 2026)

The user's request of 4 December 2026: the grade, the lens's flare, the air's veil, the sun's shafts and the automatic
exposure of `docs/PORTING.md` "The sky's effects (port choices)", each at the lowest resolution that does not show, in
one combined pass at the screen's size, nothing done each frame on the processor that can be done once, a few tenths
of a millisecond per effect on a mid card and no loss of fluidity on his RTX 4090 at 3,440 x 1,440 with 8 samples.
The Vita does not change: the five choices are 0 there.

### 67.1 What runs, and where

- The processor, each frame: `sky_post.c` `sky_post_frame` (the main views' matrices, the air's, the sun's and the lens's
  values, the exposure's target, the grade's gains: a few hundred operations). Once: the sky's multiple scattering
  (a table of 32 heights x 32 sun angles for 4 hazes, made with the clouds' atlas, about 0.1 s), the lens's ghosts (10
  pairs of faces at three wavelengths, at the first frame with `~Lens Flare`).
- The card, in the frame's first world pass (`vk_frame_targets.c` `world_pass`): the depth's copy (one a frame, for the air,
  the measure and the grade), the air at half the screen's size (RGBA16F: 3 to 12 steps of 80 m a texel), the measure
  on 64 x 32 cells (16 readings each) and its histogram in two passes (64 x 32, then 64 x 1), the adaptation in one
  texel (with the share of the sun's disc seen: 32 readings over it, smoothed in time); then one pass at the screen's
  size in place of the plain tone curve's pass: the grade's matrix, the air brought up (4 texels weighed by depth), the
  lens's glare by the pixel's angle from the sun and its ghosts while the sun is seen, the exposure, the curve's table.
  The later passes of the frame (the mirrors) take the exposure and the grade only.
- Memory: the air 1.8 MiB at 1,280 x 720 (9.4 MiB at 3,440 x 1,440), the luminances 16 KiB, the histogram's rows 32
  KiB and their sum 1 KiB, the adaptation twice 16 bytes.

### 67.2 The measure

The test words `race drive nopad log track=Brianza_JR rfm=F1_2000_RVR.rfm veh=BAR_22.veh wseed=6 weather=0
starttime=1050 look=6,25 perfspan=15,25 perfquit` (17:30, a low sun, broken cumulus, the cockpit), 1,280 x 720, FSAA 8
samples, `--ZoneEveryFrame 1`, `--NoFocusPause 1`, an RTX 4090: the "perf span" line (§43) from 15 to 25 s (about
4,350 frames), with the build before the work (main `1ea31f36`), then this one with the five choices at 0 (the clouds
alone), at 1, and with `~Sun Shafts`, `~Lens Flare` or `~Auto Exposure` at 0; then the same words with `skytest=0,0`
(a clear sky: the sun seen whole, its ghosts drawn) with and without `~Lens Flare`. No other `rfpc` ran meanwhile.

### 67.3 The card's time by part

Milliseconds a frame at 1,280 x 720:

| Part (the zones of §43) | Before | Effects 0 | All 1 | `~Sun Shafts` 0 | `~Lens Flare` 0 | `~Auto Exposure` 0 |
|---|---|---|---|---|---|---|
| The card's frame | 1.089 | 1.126 | 1.214 | 1.190 | 1.208 | 1.213 |
| Sky and clouds | 0.64 | 0.67 | 0.68 | 0.68 | 0.68 | 0.68 |
| The air (with the depth's copy) | - | 0.00 | 0.07 | 0.05 | 0.07 | 0.07 |
| The exposure's measure | - | 0.00 | 0.02 | 0.02 | 0.02 | 0.02 |
| The tone curve (the effects' pass) | 0.04 | 0.05 | 0.03 | 0.03 | 0.02 | 0.03 |
| The processor's frame | 2.35 | 2.28 | 2.29 | 2.30 | 2.29 | 2.30 |

Each by difference (the runs' noise about 0.02 ms on a zone, 0.01 on the card's frame):
- the clouds without a repeated pattern: +0.03 in the sky's zone, +0.04 on the card's frame;
- `~Sky Haze`: the air's 0.05 with the depth's copy; the sky's multiple scattering within the sky zone's noise;
- `~Sun Shafts`: +0.02 (one comparison of a cascade and one reading of the clouds' map a step);
- `~Auto Exposure` and `~Lens Flare`: the measure 0.02, shared; the exposure in the pass within the noise (1.213 and
  1.214); the ghosts within the noise with the sun in the picture (the clear sky: 0.786 without them, 0.783 with);
- `~Sky Grading`: nothing a frame that shows (a matrix in the pass; the table baked again at most every 0.25 s);
- the effects' pass in place of the plain one: the tone curve's zone 0.02 to 0.03 against 0.04 to 0.05, the noise.

The five effects: 0.09 ms on the card (1.126 to 1.214); the processor's frame unchanged within its noise.

### 67.4 At 3,440 x 1,440, and on a mid card

At 3,440 x 1,440 (5.4 times the pixels) the air and the effects' pass go with the pixels (the air 0.07 to about 0.38
ms, its depth's copy in it), the measure does not (its 64 x 32 cells: 0.02): about 0.4 ms for the five. With §60.3's
cockpit at 4.9 ms, about 5.3 ms against the 6.94 ms of 144 frames a second. Estimated: the tests' windows stay at 1,280
x 720 or less.

No mid card was at hand. For one of about a quarter of the RTX 4090's rate at 1,920 x 1,080 (2.25 times the pixels):
the haze about 0.5 ms, the shafts 0.2, the measure 0.1, the rest under 0.05 (an estimate by those ratios, not a
measure). `~Sun Shafts` 0 takes off about a third of the air, `~Sky Haze` 0 all of it.

### 67.5 The launcher and the checks

Four of the five lines are `section = hidden` in the launcher (`platforms/pc/launcher/choices.txt`), `~Lens Flare` a
switch of the graphics page's Picture group since 5 December 2026 (67.6): the PC's value, 1; a `~Name=0` line written
by hand in `rfpc.ini` still reads, for a comparison. They are read at the first frame of a race.

The validation layer of `rfpc --Validation 1`, with its synchronisation checks, on the clear low sun (the five effects
drawn, the ghosts in the picture): 0 errors, 0 warnings. The bench's 32 outputs identical in float and in double, the
walls at -222.82 and -222.27, the smoke `f7f077e0a266` at 0 and 2 workers as the reference, the rain's smoke
`701f7709247f` as main's (drawing only: the simulation is not read or written); the VPK and the PC built without a
warning; `check_build` (158 sources, 0 failed), `doc_refs` 0, the site's figures, the public export (0 blocking), the
launcher's texts (`gen_ui_data --check`: 0 to translate or update; `--check-fit`: 0 texts out of their box).

### 67.6 The lens flare redone (5 December 2026)

`docs/PORTING.md` "The lens flare redone": the uniform veil gone, a glare about the sun by each pixel's angle, 13 ghosts
of a coated lens instead of 30, the share of the sun's disc read over 32 points (at least 2 pixels, the edge's pixel
past the picture's edge, the light's test for the sun behind a glass) and smoothed over 0.12 s. The measure: the user's
scene (Brianza_HistA, the Panoz GTP, 17:30, the swingman camera, the low sun ahead through the trees: test words `drive
nopad opponents=0 track=Brianza_HistA rfm=Panoz.rfm veh=GTP_11.veh wseed=0xF49BEBA9 starttime=1050 weather=0 camfix=3
camfixnow cmd=Toggle_AI_Control@4 steps=1 perfspan=37,47 perfquit`, `--ZoneEveryFrame 1`), 1,280 x 720, 600 frames
each, three runs of each build in turn (main `62a9600f` and this one), then each with `~Lens Flare` 0. No other `rfpc`
of these runs at the same time; an RTX 4090.

| The card's frame (ms) | Run 1 | Run 2 | Run 3 | `~Lens Flare` 0 |
|---|---|---|---|---|
| Before | 1.016 | 1.015 | 1.013 | 0.998 |
| After | 1.021 | 1.023 | 1.024 | 1.002 |

The lens costs 0.018 ms before and 0.021 ms after (+0.008 ms: the glare's angle on every pixel; fewer ghosts); the
zones at their 0.01 ms: the effects' pass 0.04 both, the measure (with the disc's 32 readings) 0.02 to 0.03 both. At
3,440 x 1,440 the pass goes with the pixels: about +0.04 ms (estimated). The processor: `sky_post_frame` a few dozen
operations more a frame (the sun's angle out of the field), the glare's constant once.

### 67.7 The colour grading, bloom and glare (5 December 2026)

`docs/PORTING.md` "The colour grading, bloom and glare (port choices)": six choices, PC 1, Vita 0, switches of the
launcher's Picture group like `~Lens Flare` (67.5). What runs, and where:
- The processor, each frame: `grade.c` `grade_inputs` (the scene's index and its seven weights: a few dozen operations)
  and `grade_frame`; `~Grade Curve`'s R and `~Grade Sun`'s terms are made again when their inputs move (three tables of
  the curve's 256 points and their inverses: 71 us measured), at most every 0.25 s, as the table that holds R is baked
  (5 us a frame on average with the inputs moving every frame at 60 a second).
- The card, in the frame's first world pass: the bloom's pyramid from half the screen's size (RGBA16F, 6 levels from 640
  x 360 at 1,280 x 720 down to 20 x 12: 13 readings a texel down, 9 up, 11 passes), the glare's streaks at a quarter of
  the screen's size (four RGBA16F images, 8 passes of 7 readings); in the effects' pass the bloom and the glare read
  once a pixel, the facing of the sun a few operations after the table (`vk_tone.c`); its Fs in the adaptation's second
  texel (`vk_post.c`'s measure). The curve's change and the colourfulness by tone are in the tone curve's table: nothing
  a pixel, the table baked again at most every 0.25 s. The zone `the bloom and glare` of the perf span line (§43).
- Memory at 1,280 x 720: the pyramid's levels and sums 4.7 MiB, the streaks 1.8 MiB (at 3,440 x 1,440 about 35 MiB).

The measure: the user's scene of 67.6 (Brianza_HistA, the Panoz GTP_11, 17:30, the swingman camera, the low sun ahead,
`perfspan=37,47 perfquit`, `--ZoneEveryFrame 1`), 1,280 x 720, 600 frames a run, an RTX 4090, no other `rfpc` of these
runs at the same time: main `e27be476` four times, this work three times, and with the choices at 0 one by one.

| The card's frame (ms) | Runs | Mean |
|---|---|---|
| Before (main) | 1.019, 1.022, 1.019, 1.015 | 1.019 |
| The six at 0 | 1.022, 1.017 | 1.020 |
| `~Bloom` and `~Glare` 0 (the grading's four on) | 1.027 | |
| `~Glare` 0 | 1.080 | |
| `~Grade Sun` 0 | 1.095 | |
| All on | 1.101, 1.100, 1.097 | 1.099 |

By difference: the bloom 0.05 ms (its zone 0.03, the rest in the effects' pass), the glare 0.02 (its zone 0.03 to 0.04),
`~Grade Sun`, `~Grade Curve`, `~Grade Saturation` and `~Grade Light Colour` within the runs' noise (0.005 each at most):
0.08 ms for the six. The processor's frame (the scene is bound by it: its wait for the card 0.01 ms): 1.160 to 1.172
before, 1.194 to 1.195 after (+0.03 ms: the bloom's and the glare's 19 passes recorded), 1.167 with the six at 0. At
3,440 x 1,440 (5.4 times the pixels) the pyramid and the streaks go with the pixels: about 0.4 ms (estimated); on a mid
card at 1,920 x 1,080 about 0.7 ms (by the ratios of 67.4: an estimate, not a measure).

## 68. The launcher's signed updates (4 December 2026)
The part of `Open-rFactor.exe`, the installer and launcher (a closed program): not in this repository.

## 69. The public release: the engine alone (4 December 2026)

The plan the author accepted on 1 December 2026, made ready on 4 December: the working repository (everything: the
engine, `Open-rFactor.exe`, the site, the tools) stays private; a public repository holds the engine alone, one commit a
version, with the programs attached to its Releases. The engine stays free and can be forked (GPL-3.0-or-later up to
0.8.0, MPL-2.0 from 0.8.1 on: `NOTICE`);
`Open-rFactor.exe`, the installer and launcher, and the site are closed (§69.3).

### 69.1 The engine alone

The public tree is the working repository at a revision, without what stays private and without the private parts of
the files that go. It builds alone, from a new folder, without the launcher, without Rust and without Slint:

- `platforms/pc/CMakeLists.txt` includes the launcher's `launcher.cmake` only when it is in the checkout, and makes the
  version itself (§69.2); the launcher's own licences (its fonts, its crates) are added by `launcher.cmake`;
- `build_pc.ps1` looks for cargo only where the launcher's sources are, and without them ends with `dist\rfpc` (no
  `dist\Open-rFactor.exe`, no warning);
- `tools/ci_pc.py` builds `rfpc.exe` alone there (`--rust-toolchain` only for the launcher), and `build-pc.yml` installs
  Rust only where the launcher's `Cargo.lock` is; on a private repository it runs by hand only, on a public one at each
  change of what the PC build reads;
- `build-check.yml` compiles every Python file of `tools/`, `cmake/` and `platforms/` that is there.

What the export gives: the same `rfpc.exe` as the working repository's at the same revision, for the simulation (the
smoke's `sim` lines, the bench, the walls); its log adds the version and the project's mention (§69.2).

### 69.2 The version and the project's mention

The version is the repository's `VERSION` (`MAJOR.MINOR.PATCH`): `platforms/pc/cmake/version.cmake` writes
`orf_version.h` at each build (`ORF_VERSION_NUMBER`, `ORF_VERSION_TAG` `v<VERSION>`, the tag of the public repository
that holds that version's sources, and `ORF_VERSION_TEXT`, the number with the revision in a git checkout:
`0.1.0 (1a2b3c4d)`, else the number alone). `rfpc` names it first in its log (`rfpc 0.1.0 (1a2b3c4d)`, `plat_pc.c`)
and in the window's metadata. Then every machine's log names the project's mention `NOTICE`'s rule on the name asks
for, just after `rfvita start` (`main.c`): `Open-rFactor, by retromodding90,
https://github.com/retromodding90/Open-rFactor (MPL-2.0, with the rule on the name of its NOTICE)`. Its words are
`game/project.h`'s. A modified version puts its own name in `PROJECT_MODIFIED` there and keeps the rest: its log then
starts the line with that name and "modified from" (`NOTICE`'s rule on the name). The smoke's hashes read only the
`sim` lines: these two lines change none.

### 69.3 What stays closed

`Open-rFactor.exe`, the installer and launcher, is a closed program: free to download and to use, its sources are not
published (its licence goes with it in the release, `licenses/Open-rFactor-launcher-LICENSE.txt`); the `rfpc.exe` it
carries is this repository's, MPL-2.0, and its page "About" names it, the link to its sources at the same tag,
the rule of `NOTICE` and the third parties' notices. The project's site is closed as well (all rights reserved), served
from the public repository's `gh-pages` branch. The PS Vita's version is in progress: its sources come later.




## 70. The drone camera (the port's own)

(4 December 2026.) The user's wish of the same day: a camera like a drone, for fine videos, a box of the launcher that
puts it in place of the spectator cameras on their key, flown with the keyboard's W A S D (Z Q S D) and the mouse, its
moves very smooth, its speed set with the mouse. It is not the game's: the port choice `~Drone Camera` (`game/port.h`),
0 on the PC and the Vita; at 0 nothing changes. Code: `game/drone.c` (the drone), `game/race_cameras.c` (`press_drone`,
`drone_camera_frame`, its branch of the main view), `game/controls.c` (`controls_mask_keys`, `controls_mask_joy`),
`game/main.c` (`drone_pad_frame`: where the pad is the drone's), `plat.h` (`plat_mouse_capture`, `PlatMouse.dx` / `dy`,
`plat_joy_xpad`). Since 5 December 2026 an XInput pad flies it too (70.6).

### 70.1 The choice and the launcher

The launcher's Display page, group Camera: the box "Drone camera", beside "Field of view below 34°", in its 27
languages. Five values beside it, hidden in the launcher (`choices.txt`) and read from a `~Name=value` line of
`rfpc.ini` (or the profile's `rfvita_options.ini`):

| Key | Default | What |
|---|---|---|
| `~Drone Speed` | 10 | the speed's step, 0 to 17: 0.25 m/s at 0, 1.41 times more at each step (8 m/s at 10, 90 m/s at 17); set by the wheel and kept in the profile's `rfvita_options.ini` when its note ends and when the drone is left |
| `~Drone Smoothing` | 1 | the time constants' factor, 0.05 to 10 (1: 0.35 s for the speed, 0.15 s for the view, 0.25 s for the lens, 1.4 s for the return behind the car); 2 twice as smooth and slow to answer |
| `~Drone Min Height` | 0.5 | the least height of the eye over the track's drawn ground, metres (0.1 at the least) |
| `~Drone Look Follows Speed` | 1 | the mouse's look follows the speed's step (the user's wish of the same day, after trying the drone: "the drone's speed must also act on the mouse's moves, for fine smooth pictures"): the turn per pixel times the square root of the speed over the default step's 8 m/s, 2 at most (0.18 at step 0, 0.5 at step 6, 1.41 at step 12, 2 from step 14), and the view's easing divided by the square root of that (0.36 s at step 0, 0.15 s at step 10, 0.11 s from step 14); Shift does not change it; 0: the same look at every speed |
| `~Drone Slow Ramp` | 5 | the seconds the drone takes at the speed's step 0 to reach 98 % of its speed, and to stop (the user's wish of 5 December 2026: "at its least speed, 5 seconds to reach its speed in a move, for a very smooth flight"), times `~Drone Smoothing`: the keys' velocity eased in and out by a ramp before the inertia, its time constant 1.17 s at step 0, shorter with the square root of the speed and 0 from step 10. At step 0: 50 % at 1.2 s, 90 % at 3.1 s, 98 % at 5.0 s, and a glide of 0.38 m once the keys are released; 98 % at 3.4 s at step 2, 2.4 s at step 4, 1.8 s at step 6, 1.37 s (the inertia alone, as before) from step 10; Shift does not change the ramp; 0: the inertia alone at every step |

### 70.2 Opening, the return, leaving

- **Opening.** The Spectator Cameras command (the key the player bound it to; End in the usual profiles) opens the
  drone in place of the track's spectator cameras, track cameras or not. It starts from the view shown at that moment:
  the eye, the point aimed at, the up and the lens of the last picture drawn (`prepare_view`), and the eye's move since
  the picture before (when under 120 m/s), eased out: no cut, no jolt. Its help shows for 6 s over the picture (two
  lines: the keys by the keyboard's own letters and the command's key; a third, the pad's, while an XInput pad is the
  drone's: 70.6).
- **The return.** The command pressed again brings it back behind the watched car, smoothly: 7 m behind, 2.2 m up,
  aiming 3 m ahead of the car at 0.6 m, with the swingman's lens; a critically damped spring of 1.4 s near the car,
  up to four times slower from far (from 50 m, 1 + log2(d / 50) / 2), so that it never overshoots. It then follows the
  car until a key or the mouse flies it again, from the speed it had. Another car watched, or the car jumping (more
  than 5 m plus 150 m/s over the frame: a reset, a replay's rewind), ends the return where it is.
- **Leaving.** Any other camera command (Driving, Onboard, Swingman, Tracking; in the car, at the monitor or in a
  replay) leaves the drone; the next opening starts again from the view shown.
- **Where.** In the car (the player or the AI driving), at the monitor (on its picture: the help and the notes are
  written over it, its wheel is the drone's while the pointer is over it), in the instant replay (the drone flying as
  it begins goes on, and comes back with the camera at its end) and in the studio of a replay (which reads no other
  camera command, but this one). In a multiplayer session it is this machine's camera only: nothing of it is sent,
  the server and the other players see nothing of it.

### 70.3 The controls

| Input | The drone |
|---|---|
| W, A, S, D by their place (Z, Q, S, D on a French keyboard) | forward, left, back, right, on the view's heading kept level (looking down does not dive) |
| E and Q by their place (E and A on a French keyboard) | up and down |
| Shift held (left or right) | three times faster |
| The right mouse button held over the picture | the pointer held and hidden, the mouse turns the view (0.0025 rad a pixel at 70 degrees and step 10, less with a narrower lens or a slower step: `~Drone Look Follows Speed`); released, the pointer comes back where it was |
| The wheel over the picture | the speed's step, up or down; a note shows the speed for 2 s |
| The wheel with the right button held | the lens, 0.87 times its field a notch (4 to 100 degrees); a note shows it |
| Spectator Cameras again | back behind the watched car |
| An XInput pad's left stick | forward, back and sideways, as W A S D; the speed follows the tilt (70.6) |
| Its right stick | turns the view, its rate following the tilt, as the mouse's look follows the lens and the speed's step |
| RT / LT | up / down, the speed following the press |
| RB / LB held | the lens narrows (zoom in) / widens, its field halved or doubled each second held, 4 to 100 degrees; a note shows it |
| The cross pad's up / down | the speed's step up / down at each press, repeated while held; a note shows it |

Why these. The look on the right button: the pointer stays free otherwise for the replay's bar, the monitor's buttons
and the menus, and a held pointer cannot leave the window. Up and down on E and Q: Space is a fixed key of the game
("Press SPACE To Skip Formation Lap") and Ctrl the time's keys' modifier (Ctrl+T, Ctrl+G). The keys are read by their
place (the DIK scancodes of `plat_keys`), the same keys on every layout; the help names them by the layout's own
letters (`plat_key_char`).

**The drone's keys are its own.** While it flies, its eight keys (W, A, S, D, Q, E, both Shifts) are taken from the
controller's commands (`controls_mask_keys`): a command bound to one of them (the car's, the game's) does nothing then;
a key held at the opening stays taken until it is released. Not while a text is typed (the chat): the keys go to it and
the drone does not move. The other keys and the wheel's buttons keep their commands. The pad's sticks, triggers, LB,
RB and the cross pad's up and down are taken the same way while the pad is the drone's (70.6).

### 70.4 Very smooth

Every move is integrated exactly over the frame's length, so that the path does not depend on the frame rate:
- **The inertia.** The keys give a target velocity; the velocity reaches it by 1 - exp(-dt / 0.35 s) and the place
  moves by the exact integral of that velocity over the frame (p += vT dt + (v - vT) tau (1 - exp(-dt / tau))).
  Below step 10 (`~Drone Slow Ramp`) the target velocity is itself first eased by a ramp of time constant tr (1.17 s
  at step 0), so that the velocity follows two lags in a row: from rest an S curve, with no jolt. The ramp, the
  velocity and the place are solved in closed form over the frame (two exponentials, or the double root when tr is
  0.35 s): a 6 s press at step 0 then 6 s of glide moves the drone 1.497519 m at 30, 60 and 144 frames a second.
- **The view.** A frame's mouse move is spread evenly over the frame and the view follows it with a lag of 0.15 s (at
  step 10: longer when slower, `~Drone Look Follows Speed`),
  solved exactly for that ramp: no step of the mouse shows, whatever its rate. No roll: the up is the world's (a bank
  of the view the drone starts from is eased out in 0.5 s); the pitch is held within 85 degrees up and down.
- **The lens** eases to its target in 0.25 s, in the logarithm of its field (a zoom as even going in as out).
- **The clock** is the frame's real time, not the session's: a paused, slowed, rewound or fast-forwarded replay is
  flown through at the drone's own pace.
- **The ground.** The eye never goes under `~Drone Min Height` over the track's drawn ground under it
  (`track_height_draw`, read from 1.5 m above it): coming down, it is bounded by an exponential toward that height
  (0.1 s), so that it lands softly; never under 0.1 m. No wall, tree or building stops it.
- **The picture**: the near and far planes and the detail of the watched car's swingman camera, the track's objects
  drawn as for its track cameras; the sound's listener at the drone, with its velocity.

### 70.5 The tests

The test words `dronefly` (one scripted flight from the drone's start, from rest, at the speed step 10 and never kept:
forward, a turn, a strafe and a climb, Shift, the view turned down and up, back and left, a descent onto the floor,
the wheel's speed up and down and its zoom in and out; its time cut at each change of the script, so that it is the
same flight at any frame rate; "dronefly: done" at its end, 16 s) and `dronelog` (the place, velocity, angles, lens,
the return's and the floor's states at each frame: "drone:" lines). The window's test commands (`window.txt`) have
`look DX DY`: a mouse move without the pointer moving.

In a marked test copy, Brianza_JR, 1,280 x 720, the sound at 2 %, `nopad`, the camera on the second AI's car
(`watchcar=2`):
- **The choice at 0**: the Spectator Cameras command gives the game's spectator camera (TRACKING013 there), as before.
- **The smoothness**: the same scripted flight at 60 frames a second (977 frames, 16.4 ms each) and without a limit
  (8,483 frames, 1.9 ms each), compared in the drone's start frame: 174 m flown, the two paths 0.7 mm apart at most
  off the floor, the angles 0.004 degrees, the lens 0.0004 degrees, the same end to the millimetre; the acceleration
  read from the places on a grid of 1/60 s: at most 149 and 137 m/s^2 (the inertia's answer to Shift), no spike in
  either run; the view's turn at most 0.600 rad/s, no spike; the lowest eye exactly 0.500 m over the ground.
- **The keys and the mouse, in a race behind an AI**: the keys moved, strafed and raised it; the look turned it 1.03
  rad for 480 pixels and up for a move up; the wheel took the speed from step 10 to 13 and then 5 (8.0, 22.6, then
  1.4 m/s), kept as `~Drone Speed="5"` in the profile; the right button with three notches took the lens from 60 to
  39.5 degrees, the speed unchanged; Shift held three times the speed; no command of the car fired from the drone's
  keys. The return from 500 m away crossed to the car in about 5.5 s (at most about 240 m/s, smoothly) and followed
  it; Driving Cameras left the drone (TV cockpit).
- **In the instant replay**: the drone flew through its play, rewind, fast forward, slow motion and pause (its frames
  at the real time throughout, the scripted flight complete); its notes stand above the replay's letterbox.
- `porttexts`: the drone's five texts fit in the seven languages.

### 70.6 The XInput pad

(5 December 2026.) The user's wish of the same day: the triggers to go up and down, the sticks to move, LB and RB for
the lens, the cross pad's up and down for the speed. An XInput pad (a slot that holds one, `plat_joy_xpad`: port choice
`~XInput Pads`; the Vita answers 0) flies the drone as the keyboard and the mouse do, all of them at once. Nothing else
of the pad is read; a wheel or another DirectInput controller is not read by the drone. Code: `game/drone.c`
(`read_pad`), `game/main.c` (`drone_pad_frame`), `game/controls.c` (`controls_mask_joy`).

- **The sticks.** A stick's tilt counts past a radial dead zone, XInput's own (7,849 of 32,767 for the left stick,
  8,689 for the right), then as the square of what is left of it, scaled to 0..1: a soft start for slow, precise shots
  (half a tilt gives 0.117 of the speed), the whole speed at full tilt. The left stick is W A S D's target velocity
  (the same inertia, slow ramp and speed's step: 70.4). The right stick turns the view at 1.5 rad/s at full tilt,
  times the lens over 70 degrees and `~Drone Look Follows Speed`'s factor, as the mouse's look, through the same
  smoothing; pushed up, the view looks up (no inversion).
- **The triggers.** RT up, LT down, past XInput's trigger dead zone (30 of 255), then the square: E and Q's climb, its
  speed following the press.
- **The lens.** RB held narrows it (zoom in), LB widens it: its field halved or doubled each second held, between 4
  and 100 degrees, eased as the wheel's (0.25 s), with the same note.
- **The speed.** The cross pad's up or down: one step a press, with the same note; held, repeated after 0.5 s every
  0.1 s, as a key repeats.
- **Spectator Cameras** keeps its binding, a key or an element of the pad: that element is never taken from the
  command, and it opens the drone and brings it back as before.

**Where the pad is the drone's** (`drone_pad_frame`, once a frame before the frame is drawn): where the drone's picture
is the whole screen and no menu is there to navigate: in the car (not under Escape's box), the monitor's full-screen
picture (the page whose one gizmo is the picture captioned "MAX") and the bare picture of a replay's studio. Not at the
monitor with its picture in a window, nor on the studio's page with its buttons: the pad navigates those menus as
before, and the drone flies there with the keyboard and the mouse. Not under a modal box, the download question, or
while a text is typed. The help's pad line shows only while the pad is the drone's.

**What it takes.** While the pad is the drone's, what the drone reads of it (both sticks, the triggers: Z, S0 and S1,
LB, RB, the cross pad's up and down) is taken from the commands (`controls_mask_joy`: a command bound to them reads
that element at its rest, in the frame's reading, the input thread's and the force feedback's) and from the menus' pad
(`drone_pad_frame`: those buttons and the sticks cleared; the car's free look read the sticks there until 6 December
2026, the Vita's alone since: 6.9.5.1). The other
buttons keep their commands. An element away from its rest when the drone stops stays at rest for the commands until
it is let go, as a key (70.3); an input held when the pad becomes the drone's (the drone's opening, a box closed) does
not fly it until it is let go.

**Several pads.** Every XInput pad flies it: their sticks and triggers summed, then bounded to one full tilt (two pads
never fly it faster than one), their buttons as one. A pad lost presses nothing.

**The test.** `window.txt`'s simulated pad (`xpad`), the machine's controllers hidden (`joysim.txt`: an empty list), in
an unmarked root of the stock game, Brianza_JR, 1,280 x 720, the sound at 2 %, `dronelog` (its "drone pad:" lines:
each frame's commands from the pads), the frozen profile (Steer Left and Right on JOY1's X, Brake and Accelerate on its
Z, Shift Up on its B): before the drone, the left stick steered the car (1.000) and RT gave the throttle (1.000); RT
held into the drone's opening read 0 for the car at once, and the drone waited for its release; half the left stick
flew it at 0.1173 of the speed, the whole tilt at 1; the right stick turned it 0.60 rad in 0.53 s and pitched it up;
RT and LT raised and lowered it 2.9 m and 1.6 m; RB held 0.8 s took the lens from 72.5 to 49.6 degrees, LB held back
to 72.7; the cross pad's up and down took the speed's step from 10 to 11 and back, held 1.1 s from 10 to 16; during
the flight Steer Left and Right, Accelerate and Brake read 0 with their elements held, while B still gave Shift Up
(1.000); the left stick held as Driving Cameras left the drone kept the steering at 0 until it was let go, then steered
the car again (1.000): 13 checks, none failed. The help's third line with the pad fits in the seven languages
(`porttexts`).

## 71. The crash report and the start's watch (8 December 2026)

(8 December 2026.) A tester's `log.txt` ended in the middle of the start, the window black: nothing said which step the
program was in, whether it was still working or waiting, or whether it had crashed. Two port tools answer that, not the
game's, PC only: the start's steps said in `log.txt`, with a watch that says again a step that lasts, and a report of a
crash written in `log.txt` before Windows ends the program. Code: `game/main.c` (`start_step`),
`platforms/pc/src/platform/plat_pc_crash.c`, `plat.h` (`plat_watch_step`; on the Vita it does nothing, the console's
log says each step already).

### 71.1 The start's steps

`start_step` writes a line as each step begins, with the program's clock and the time the step before took; the last
one when the main loop's second turn begins, a whole frame drawn:

    start: the game's folder and the mods' archives, at 0.11 s
    start: the window and the renderer, at 0.12 s (the game's folder and the mods' archives: 11.3 ms)
    start: the menus' file, its pictures and fonts, at 0.13 s (the window and the renderer: 2.4 ms)
    start: the catalogue: the series, the cars, the tracks, then the profile, at 0.14 s (...)
    start: the start's pictures, the port's choices and the cars' texture cache, at 0.18 s (...)
    start: the start's tests and the series' scan, at 0.29 s (...)
    start: the controls and the sound, at ...
    start: the menu theme, then the first frame, at ...
    start: the first frame drawn at ... (the menu theme, then the first frame: ... ms)

A `log.txt` that ends after one of these lines names the step where the start stopped.

### 71.2 The watch

At the first step a small thread (64 KiB of stack) starts and wakes each second. A step that lasts is said again at 10,
30 and 60 seconds, then each minute, with where the main thread is:

    start: <the step> still under way after 10 s; the main thread at: ntdll.dll+0x..., rfpc.exe+0x..., ...

The main thread is suspended for the instant of reading its registers and the top of its stack (16 KiB at most), then
resumed: its instruction, then the words of its stack that fall inside `rfpc.exe`'s image (return addresses, a few
of them stale), 24 at most, each as module+offset. Two such lines alike mean a wait (a driver's call, a lock); lines
that differ mean a program that works. The thread ends with the start: nothing runs after the first frame.

### 71.3 The crash report

`pc_crash_install` (at `plat_pc.c`'s start) gives the process its filter of the exceptions nothing handled. On the
first one (an access violation, a division by zero, a stack overflow, a failed check of the C library, a damaged
heap...), before Windows ends the program, `log.txt` receives:

- `crash: <its kind> (<its code>) at <module+offset>`, and for an access violation whether it read, wrote or ran, at
  which address;
- `crash: in the main thread (<its number>)` or `in another thread`, with the start's step when the start was under way,
  or `after the start`;
- `crash: calls, the newest first: ...`: the faulting thread's stack unwound by the system's tables of the functions
  (`RtlVirtualUnwind`), 32 calls at most, each as module+offset;
- `crash: minidump written: <run>/crash.dmp`: a minidump (the threads, their stacks, the modules: about 100 KB after
  an access violation, the whole stack after a stack overflow) beside `log.txt`, written by the system's `dbghelp.dll`
  when it is there;
- `crash: Open-rFactor ends here; please send log.txt (and crash.dmp when it is there) with what you did`.

Each line is one write appended to `log.txt` by `plat_pc_crash.c` itself, never through `main.c`'s writer (the crash
may have broken its state, and another thread must not use it), and echoed to the console and the debugger. A stack
overflow leaves no room on its own stack: its report is written by another thread (256 KiB of stack), the faulting
thread's number and stack bounds kept first, waited 30 seconds at most. The filter then lets Windows go on: its own
report and the exit code are as before. An offset of `rfpc.exe` is named by that build's `rfpc.pdb`, which the
maintainers keep for each release (the package leaves it out).

### 71.4 The test words and the checks

Two test words (`autotest.txt`) show them at work: `startwait=N`, a step of N seconds after the start's tests, and
`crashtest`, a write at address 0 at the same place (`crashtest=stack`: calls that never return, until the stack
overflows).

Checks (PC Release, 8 December 2026, `run_quiet.py` keeping Windows' error box away from the test process alone, the
smoke's words with `Headless 1`):

- `startwait=35`: the steps as in 71.1 up to `the test word startwait, at 0.29 s`, then `still under way after 10 s`
  and `after 30 s`, the main thread in `ntdll.dll`'s wait under the same `rfpc.exe` calls both times; `the controls
  and the sound, at 35.29 s (the test word startwait: 35001.0 ms)`; the first frame drawn at 35.75 s.
- `crashtest`: `crash: an access violation (0xc0000005) at rfpc.exe+0x419390, writing address 0x0`, `in the main
  thread (...), during the start's step: the start's tests and the series' scan`, 5 calls (three of `rfpc.exe`, then
  `KERNEL32.DLL` and `ntdll.dll`'s thread start), `crash.dmp` of 101,522 bytes, the last line; the exit code 0xc0000005,
  as without the report.
- `crashtest=stack`: `crash: a stack overflow (0xc00000fd) at rfpc.exe+0x...`, `in the main thread (...), during the
  start's step: the start's tests and the series' scan`, 32 calls (the stack's probe, then the test's own calls), a
  `crash.dmp` of 16.8 MB (the main thread's stack, full), the last line; the exit code 0xc00000fd. The first run showed,
  after the probe, two words it had pushed taken for calls: after a function without a table the unwinder now skips the
  words that fall in no module.

## 72. The Mods folder repaired at the start (8 December 2026)
The part of `Open-rFactor.exe`, the installer and launcher (a closed program): not in this repository.

## 73. The graphics presets (8 December 2026)
The part of `Open-rFactor.exe`, the installer and launcher (a closed program): not in this repository.

## 74. The categories of the Mods folder (10 December 2026)

(10 December 2026; the author's wish of the same day: the tracks installed loose zipped into the copy's `Mods`, each
one's loose files deleted right after its zip is checked, rFactor's own tracks never zipped; the mods sorted into
category folders.) For players: [MODS.md](MODS.md), "The categories of the Mods folder"; the port's rule:
`docs/PORTING.md`, "Mod archives (port choice)".

### 74.1 What the port reads

`Mods\Series` and `Mods\Locations` (`game/modplace.h`: `MOD_SERIES`, `MOD_LOCATIONS`, `mod_place`, `mod_is_category`,
`mod_category`) are read as the top of `Mods`, on the PC and the Vita (`game/modfs.c` `place_found`, for the top, then
`Series`, then `Locations`): their zips and mods' folders are mods, nothing deeper is. The names of `Mods` are one
namespace: the order and the conflicts go by the name alone, a name in two places is read in the first of them and the
others are not mounted (the log names each), so that a mod moved between the places reads the same: its order, its
conflicts, `DisabledMods`, its cache (keyed by its name). The categories are made, empty, in a marked copy by `rfpc`
(`main.c` `mods_folder_make`), the launcher (`app.c` `showrooms_make`, at each start) and the installer (`install.c`
`mods_and_rain_step`).

Everything that reads `Mods` follows:

- the launcher's view of a copy (`platforms/pc/shared/orf_modview.c` `view_open`, `view_list_place`: the same order and
  the same rule of the first place; `mv_place_dir`, `mv_find`, `mv_folder_has`, `mv_arc_shown`) and so the cars' and
  the rain tyres' lists, Car Tool's zips of wipers (`orf_wiperarc.c`: a name free in every place) and the tyres
  manager's texts (`tyres_manager.c`: an archive named with its place);
- the Mods page (`mods.c` `scan_place`, `scan_dup`, `mods_name_taken`): each place listed, a name another place has
  not read and said ("Not read: Mods\{0} has the same name and is read..."), the switches by name; Convert, Unpack,
  Repack and the RAR's conversion write in the archive's own place (`mods_convert.c` `conv_one`, `mods_folders.c`
  `op_dir`, `mods_rar.c`), a new name free in every place (`mods_pack.c` `zip_name`);
- the dedicated server's page (`dedicated.c` `series_folder`: a series in a folder of any place);
- the multiplayer, its protocol unchanged (a server sends names, never paths): the player's own archive of a server's
  name is found in any place (`game/modfs_folders.c` `modfs_find_archive`; `netdl_client.c` `client_want`, its path
  under `Mods` kept in `CArc.own`; `netdl_archives.c`; `srvcopy.c`), the server's index lists the zips of every place,
  a download's copy is `Mods/<name>` only when no place has the name, and a server's copy is known by its folder
  (`modfs_session_copy`: `Servers/`);
- the PS Vita page (`vita.c`): it does not copy `Mods`; the console reads the categories as the PC.

The launcher's side, the start's sorting of `Mods` and the tracks installed loose zipped: in `Open-rFactor.exe`, the
installer and launcher (a closed program), not in this repository.

### 74.3 Checks

(10 December 2026; each run once.) The port's side, on a marked test copy whose rFactor folders are those of an rFactor
1.255 installation, read only:

- *The catalogue* (`catalog`, the null renderer), before and after the launcher's start: the same 311 vehicles, the
  same series and the same cars, the 8 lines of the archives' conflicts the same; 38 tracks became 42, the four layouts
  of the two tracks zipped from `GameData\Locations` (a track installed loose is not read: only rFactor's own content
  besides `Mods`). The four mods the start had moved put back at the top by hand: the catalogue the same again, but for
  the line that counts the categories' mounts.
- *The multiplayer* on the loopback, two `rfpc` without a window: a server on the copy, its track a zip of
  `Mods\Locations`; a client of another installation, unmarked, the same zip in its own `Mods\Locations`, the
  downloads refused (`mpdl=refuse`): the client joins ("the server's archive `<name>.zip` is here the same (its size,
  its directory's SHA-256) as Mods/Locations/`<name>.zip`: read first for the session", "nothing to download") and both
  machines read the track from that zip.
- *The branch's checks* (the PC built with the fuel trolley, as the releases): the harness 32 of 32 identical in float
  and in double, the walls -222.82 and -222.27; the VPK and the PC built without a warning; the smoke's `sim` lines
  f7f077e0a266 (3,320 lines) at 0 and 2 workers, those of the reference; the rain's smoke 701f7709247f, `main`'s;
  `check_build.py` 364 compiled and 0 failed (one run of the branch's script said 1 failed without its name; two runs
  again, 0); `doc_refs.py` 0 broken; `code_quality.py --check` no figure above `main`'s (the long lines 10,787, `main`
  10,788).

## 75. The start's safety: Vulkan's layers, the exclusive full screen and the safe start (10 December 2026)

(10 December 2026; the repository's issue 6 and the author's wish of the same day: the exclusive full screen and the
overlays made compatible first, then a safe start as a net.) In issue 6 (0.8.0, Windows 10, an NVIDIA Quadro P1000,
the exclusive full screen at 1,920 x 1,080 and 100 Hz, no mod) `log.txt` ends right after `rfpc: full screen,
exclusive (option ExclusiveFullscreen): display mode 1920x1080 at 100.00 Hz ...`, before any `vulkan:` line. Every
refusal on that path writes a line at once: the program crashed between the display mode's change and the device, in
the Vulkan loader, the driver or an implicit layer (an overlay's: Steam, Discord, OBS, RivaTuner, ReShade,
Overwolf...), and 0.8.0 had no crash report (§71) to say which. Code: `platforms/pc/src/platform/plat_pc_vklayers.c`
(the loader and its layers), `plat_pc_crash.c` (`pc_watch_substep`, the layer named), `plat_pc_input.c`
(`exclusive_choose`, `pc_window_exclusive_apply`), `platforms/pc/src/vulkan/vk_core.c`, `vk_core_start.c` (the card's
line, the exclusive full screen's last steps), `vk_frame.c` (`vkg_init`).

### 75.1 What log.txt says now

- Before the instance (`pc_vk_layers_start`): the loader the program uses (`vulkan-1.dll`, its path, its file's
  version), then each implicit layer, found where the loader looks: `HKEY_LOCAL_MACHINE` and
  `HKEY_CURRENT_USER\SOFTWARE\Khronos\Vulkan\ImplicitLayers` (read only), the display adapters' own
  `VulkanImplicitLayers` (the driver's layers: NVIDIA's `VK_LAYER_NV_optimus` and `VK_LAYER_NV_present`),
  `VK_ADD_IMPLICIT_LAYER_PATH`, or `VK_IMPLICIT_LAYER_PATH` alone when it is set. For each, from its manifest: its
  name, description, version, `api_version`, library, the variable of its `disable_environment`, and whether the loader
  loads it (registry value 0, its `enable_environment`, `VK_LOADER_LAYERS_ENABLE` and `VK_LOADER_LAYERS_DISABLE` with
  `~all~`, `~implicit~` and their `*` patterns, applied in the loader's order). A program run as an administrator reads
  neither the environment's paths nor `HKEY_CURRENT_USER`, as the loader does not:

      vulkan: the loader C:\WINDOWS\SYSTEM32\vulkan-1.dll, version 1.4.363.1; 8 implicit layers found, 5 loaded
      vulkan: implicit layer VK_LAYER_OBS_HOOK ("Open Broadcaster Software hook"), version 1, Vulkan 1.3.216, its
        library C:\ProgramData\obs-studio-hook\graphics-hook64.dll, from HKLM
        C:\ProgramData\obs-studio-hook\obs-vulkan64.json: loaded (DISABLE_VULKAN_OBS_CAPTURE=1 turns it off)
      vulkan: the card chosen: NVIDIA GeForce RTX 4090 (discrete, PCI 10de:2684), Vulkan 1.4.341; its driver: NVIDIA
        610.88 ("NVIDIA", "610.88"; driverVersion 0x98960000)

  (each a single line in `log.txt`).

- The extensions asked of the instance and of the device, each written before it is made.
- After the card's choice (`vk_core_card_log`): its name, type, PCI identifiers and Vulkan version, its driver's name
  and information (`VkPhysicalDeviceDriverProperties`) and its version decoded as its maker writes it (NVIDIA: 10 and 8
  bits, 610.88; Intel on Windows: 18 and 14 bits; the others: Vulkan's major.minor.patch).
- Each part of the window and the renderer's step is a sub-step of the start (`pc_watch_substep`): the Vulkan layers,
  the window, the Vulkan instance, the window's Vulkan surface, the graphics card's choice, the Vulkan device, the
  swapchain, with the exclusive full screen the first picture, its display mode and its swapchain, then the renderer's
  own objects. Each is written as it begins (`start: the window and the renderer: the Vulkan instance, at 0.65 s (the
  window: 255.5 ms)`), the watch (§71.2) says it again when it lasts, and a crash names it.
- The crash report (§71.3) names the layer when the faulting module is a layer's library (`crash: in the Vulkan layer
  VK_LAYER_... ("its description"), its library <path>`), the loader when it is `vulkan-1.dll`, and a layer whose
  library is among the calls when the fault is elsewhere (`crash: the calls pass through the Vulkan layer ...`).

### 75.2 The exclusive full screen's order

Before, `pc_window_open` set the display mode (SDL) before anything of Vulkan existed, then made the instance (with
`VK_KHR_get_surface_capabilities2`) and the device (with `VK_EXT_full_screen_exclusive`). A change of the display mode
before the loader, the driver and the layers have even started is not what programs do: the Vulkan programs that work
everywhere make their renderer whole in a window first, and DXVK (2.5.2) and libplacebo stopped asking for the
exclusive full screen on Windows because drivers and overlays misbehave around it. The order now, the same result for
the player (the mode closest to `Width` x `Height` at `Refresh` Hz, Alt-Tab, the exclusive mode taken again after its
loss: §28):

1. the window opens full screen, borderless at the desktop's mode, and the mode is chosen (`exclusive_choose`; the log
   says `set once Vulkan has shown its first picture`);
2. Vulkan is made whole: the instance, the surface, the card, the device, the swapchain at the desktop's size;
3. the first picture: one black picture cleared and presented (`first_picture`);
4. the display mode is set (`pc_window_exclusive_apply`: `SDL_SetWindowFullscreenMode`, the window synchronised, the
   surface's size read again); a mode the system refuses leaves the borderless full screen, said in the log;
5. the swapchain is made again, controlled by the program, and the exclusive mode taken with the focus, as before.

A window (`Fullscreen=0` with the option) takes the mode when it goes full screen, as before. The test setting
`TestWindowed=1` (with `autotest.txt` only) draws a full screen asked in a window of 1,280 x 720 at most and runs these
steps without setting the mode: its log shows the order without touching the screen.

### 75.3 What Vulkan is asked, and why

The overlays' known troubles with a Vulkan 1.3 program, from their public notes: a layer written for Vulkan 1.2 that
crashes a 1.3 program (Overwolf's, whose users are told to set `DISABLE_VULKAN_OW_OVERLAY_LAYER`), layers that make
`vkCreateDevice` fail (OBS's, Overwolf's and Twitch's in Dolphin's reports), RivaTuner's layer named in device losses
(`DISABLE_RTSS_LAYER`), OBS's `graphics-hook64.dll` as the faulting module of crashes at the start, and overlays that
draw their own picture into the swapchain's images at each present. What `make_instance` and `make_device` ask was read
again with that in mind:

- the instance: Vulkan 1.3, `VK_KHR_surface`, `VK_KHR_win32_surface`, `VK_KHR_get_surface_capabilities2` with the
  exclusive full screen only, `VK_EXT_debug_utils` and `VK_EXT_validation_features` with `Validation` only;
- the device: `VK_KHR_swapchain`, and each other extension only when the card announces it (`VK_EXT_memory_budget`,
  `VK_EXT_full_screen_exclusive` with the exclusive full screen, `VK_EXT_device_fault`, `VK_EXT_external_memory_host`,
  the diagnostics' own with their options); in the features' chain, Vulkan 1.2's and 1.3's structures and an
  extension's only when that extension is enabled: nothing to change;
- changed, the swapchain: its pictures may also be drawn into (`COLOR_ATTACHMENT` beside `TRANSFER_DST`), which every
  game's swapchain allows and which an overlay that draws into them expects; its format and colour space taken as a
  pair the surface gives (B8G8R8A8 or R8G8B8A8 UNORM in sRGB's non-linear space, else the surface's first pair), where
  the colour space was taken for granted; its composite alpha opaque when the surface allows it, else the first it
  allows, where opaque was taken for granted.

### 75.4 Start without overlays

`NoOverlays=1` (`rfpc.ini` or `--NoOverlays 1`; the launcher's Graphics page, first in the Advanced card, "Start without
overlays"): before the loader is loaded, the program sets in its own environment `VK_LOADER_LAYERS_DISABLE=~implicit~`
(the loaders since 1.3.234 read it; a value already there is kept, `~implicit~` added) and each implicit layer's own
`disable_environment` variable, for the older loaders: every implicit layer is left out of this process alone, the
registry and the other programs untouched, the overlays not shown in the game. The log says it (`vulkan: NoOverlays 1
(the launcher's "Start without overlays"): the implicit layers turned off for this program alone: ...`) and marks each
layer `off (NoOverlays)`. Car Tool (`cartool.exe`) reads the same `rfpc.ini`: it follows the box.

### 75.5 The safe start
The part of `Open-rFactor.exe`, the installer and launcher (a closed program): not in this repository.

### 75.6 Checks

(10 December 2026; each run once, on the author's machine: Windows 11, an RTX 4090 with NVIDIA's driver 610.88, the
loader 1.4.363.1, eight implicit layers found, among them OBS's, ReShade's, NVIDIA's two; no full screen at all: the
full screens asked drawn in a window of 1,280 x 720 by `TestWindowed`.)

- *The order of the exclusive full screen* (`Fullscreen=1`, `ExclusiveFullscreen=1`, 1,280 x 720 at 60 Hz,
  `TestWindowed=1`, `Validation=1`): the log gives the sub-steps in the order of 75.2, the first picture `VK_SUCCESS`,
  the display mode `not set (TestWindowed...)`, then the swapchain made again; the validation layers say nothing at the
  instance, the device and the swapchain (their only messages, 11, come later from `vkCreateShaderModule`, the SPIR-V
  of the menus' programs: outside this change).
- *A layer that crashes*: a test layer, `VK_LAYER_SST_crash_test` (a library and its manifest in the test's folder,
  given to the test's own processes alone by `VK_ADD_IMPLICIT_LAYER_PATH`), writing at address 0 on demand in
  `vkCreateInstance` or in `vkCreateDevice`. `log.txt`: `crash: in the Vulkan layer VK_LAYER_SST_crash_test (...), its
  library ...\sst_layer.dll`, `during the start's step: the window and the renderer: the Vulkan instance` (or `the
  Vulkan device`, the card's line before it), and `crash.dmp`.
- *The renderer that crashes*: the test word `crashtest=render` (`autotest.txt`) writes at address 0 when the device
  is made: the step named the same, no layer named.
- *The branch's checks* (the PC built with the fuel trolley, as the releases): the harness 32 of 32 identical in float
  and in double, the walls -222.82 and -222.27; the VPK and the PC built without a warning; the smoke's `sim` lines
  f7f077e0a266 (3,320 lines) at 0 and 2 workers, those of the reference; the rain's smoke 701f7709247f, `main`'s;
  `check_build.py` 364 compiled and 0 failed; `doc_refs.py` 0 broken; `code_quality.py --check` no figure above
  `main`'s (the long lines 10,765, `main` 10,772).
The launcher's checks: in `Open-rFactor.exe`, the installer and launcher (a closed program), not in this repository.

<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="https://retromodding90.github.io/Open-rFactor/media/logo-light.png">
    <img src="https://retromodding90.github.io/Open-rFactor/media/logo.png" alt="Open-rFactor, open source rFactor platform" width="560">
  </picture>
</p>

<p align="center"><b>A complete recreation of the rFactor&nbsp;1 engine, made in x64 with Vulkan.<br>
It's built to drive exactly like the original game, plus a few things we always wished it had.</b></p>

<p align="center">
  <a href="https://github.com/retromodding90/Open-rFactor/releases/latest">Download</a> &middot;
  <a href="#build-rfpc-from-source">Build from source</a> &middot;
  <a href="#documentation">Documentation</a> &middot;
  <a href="https://retromodding90.github.io/Open-rFactor/">Website</a> &middot;
  <a href="#a-problem-open-an-issue">A problem? Open an issue</a>
</p>

> **You need your own copy of rFactor 1.** Open-rFactor plays the game you already have. Nothing from the game comes
> with it: no track, no car, no file of any kind. It only reads your installation and never changes it.
> **A fresh, vanilla rFactor 1 is strongly recommended**: the game with its 1.255 update and no mod added to it
> ([below](#download-and-play)).

rFactor 1 came out in 2005 and many of us never really stopped playing it. Open-rFactor brings it to today's PCs with a
brand new engine, written from scratch in C. It reads the game you own (its tracks, cars, mods, menus and profiles) and
plays it the way the original does: the same handling, the same AI, the same race weekends. The PS Vita and Android
versions are in progress and coming soon.

Then it adds the things we always wanted in the game: rain that rolls in during a session, a sky that follows the clock
from dawn to night, sun shadows across the whole circuit, headlights that really light the road, and a pit crew that
jumps on your car when you come in. Each of those has a name and can be switched off, so the original is never far
away.


<table>
  <tr>
    <td width="50%"><img src="https://retromodding90.github.io/Open-rFactor/media/shots/03-start.jpg" alt="The field gets away from the grid"><br><sub>Lights out, and the whole field gets away.</sub></td>
    <td width="50%"><img src="https://retromodding90.github.io/Open-rFactor/media/shots/06-rain.jpg" alt="Heavy rain on the back straight"><br><sub>Heavy rain on the back straight. The track turns into a mirror.</sub></td>
  </tr>
  <tr>
    <td width="50%"><img src="https://retromodding90.github.io/Open-rFactor/media/shots/09-pit-crew.jpg" alt="The pit crew at work in the rain"><br><sub>A wet pit stop. The crew doesn't mind.</sub></td>
    <td width="50%"><img src="https://retromodding90.github.io/Open-rFactor/media/shots/10-vita.jpg" alt="In the cockpit on the PS Vita"><br><sub>The same race, on a PS Vita (in progress).</sub></td>
  </tr>
</table>

## What you can do today

On a Windows PC, you can already play from the main menu to the end of a championship:

- the game's own menus, your profiles, career mode, championships, the garage and your setups;
- practice, qualifying and races against the game's AI, with formation laps, standing and rolling starts, the safety
  car, flags, penalties, pit stops and strategy;
- your car driving on the game's own physics, with tyre wear, damage and parts coming off, every value read from the
  car's files;
- all your tracks, cars and mods as installed, with their materials and shaders (mods with their own shaders too),
  headlights, cockpits, gauges and HUD;
- engine, tyre and impact sounds, the spotter and the commentary, the intro videos, replays and the Replay Studio;
- your wheel, pedals and force feedback, set up the way the game sets them up;
- races with your friends over the Internet or a local network: servers found without any setting, the mods a server
  uses downloaded from it, a dedicated server (`dedicated.exe`, beside the game in the releases)
  ([docs/MULTIPLAYER.md](docs/MULTIPLAYER.md)).

The manuals explain the state of each part of the game ([docs/PORTING.md](docs/PORTING.md),
[docs/PORTING_PC.md](docs/PORTING_PC.md)).

### How it's made

Nothing is guessed. Every behaviour comes from the real game: its files, its telemetry, its screen, and its program
studied from a legally owned copy. What the game does is first written down in plain words
([docs/specs/](docs/specs/)), then programmed from that description. Not one line of the original code is copied.

When something feels different from the original, it gets fixed toward the original, never tuned by feel. A test bench
of 32 reference runs (`tools/simtest/`) keeps the physics honest, and the same inputs always give the same race, down
to the last byte, however many threads share the work.

## What's new compared to the original

Everything the port adds has a name, a line of [`game/port.h`](game/port.h). The launcher's settings show, in plain
words, those that do not change the race, and your profile's `rfvita_options.ini` can change any of them. Outside these, the PC version plays the game
exactly as it is. The main ones, all on by default on PC:

| What you'll notice | Where to switch it |
|---|---|
| A sky that follows the game's clock: the sun, the moon, the stars and many kinds of clouds, lighting the whole scene | `~Dynamic Sky`, `~Sky Cloud Volume`, `~Sky Variety`, `~Sky Scene Light` |
| Shadows from the sun over the whole circuit, cars and crew included, and cloud shadows drifting across the track | `~Dynamic Shadows`, `~Cloud Shadows`, `~Mod Shader Shadows` |
| Weather that changes during a session, storms with lightning and thunder, rain on every track | `~Variable Weather`, `~Weather Sounds`, `~Rain On Every Track` |
| Rain you can see: streaks in the air, a dark and glossy track that mirrors the scene, splashes, the spray the wheels throw along each car's path, drops on your visor or windscreen, headlights glowing in the rain | `~Rain Streaks`, `~Wet Track Look`, `~Wet Reflections`, `~Rain Splashes`, `~Spray Drops`, `~Raindrops On Screen`, `~Rain Visibility`, `~Headlights In Rain` |
| Water that gathers in the dips, puddles, dry ground under roofs, aquaplaning, slicks that struggle in the wet, AI cars that pit for rain tyres | `~Standing Water`, `~Puddles`, `~Rain Shelter`, `~Aquaplaning`, `~Slicks In The Wet`, `~AI Weather Tyre Stops` |
| Wings and panels that bend, hang and tear off in the wind, hubs knocked out of line, dents on the AI cars too | `~Soft Pieces`, `~Part Half Torn Off`, `~Part Torn Off By The Air`, `~Hub Damage`, `~Deform AI Cars` |
| Night races where your headlights really light the road and the dials glow in the cockpit | `~Beam Light`, `~Beam In Air`, `~Lit Instruments` |
| A pit crew that jacks the car up, changes the wheels and refuels it, for you and for every AI car | `~Animated Pit Crew`, `~AI Pit Crews` |
| Xbox-style pads and every controller you plug in, and the simulation shared across your CPU's cores | `~XInput Pads`, `~All Game Controllers`, `~Simulation Workers` |

How each one works, and how it was checked, is in the manuals. Modders who want their cars to get proper rain tyres
will find what they need in [docs/MODDING_RAIN_TYRES.md](docs/MODDING_RAIN_TYRES.md).

## What you need

- **The game**: your own rFactor 1 (made and tested with the 1.255 update); **a fresh, vanilla installation is strongly
  recommended** (below); mods are welcome afterwards, as archives in the copy's `Mods` folder.
- **The system**: Windows 10 or 11, 64-bit.
- **The graphics**: a graphics card with Vulkan 1.3 drivers.

## Download and play

1. **Download** `Open-rFactor-<version>-windows-x64.zip` from the
   [latest release](https://github.com/retromodding90/Open-rFactor/releases/latest), extract it and run
   `Open-rFactor.exe`. At its first start it installs Open-rFactor, in your language (27 of them).
2. **Find your rFactor 1 folder** (it guesses it), then **choose where Open-rFactor goes**: a new folder outside it,
   with room for a copy of your game (it shows the size). It copies the game there, adds the port and,
   if you wish, rain tyres for the stock cars. **Your installation is only read: nothing in it changes.** Folders at its
   top that are not part of rFactor 1 are listed unticked: tick those you want copied too.

   > **A fresh, vanilla rFactor 1 is strongly recommended for the installation**: the game as installed with its 1.255
   > update, with no mod added to it. Open-rFactor's copy starts from your installation as it is, so a file of the game
   > that a mod has already replaced or changed (a car, a track, a physics, sound or shader file) would be copied
   > changed and read as rFactor's own. Install your mods afterwards, as archives in the copy's `Mods` folder
   > ([docs/MODS.md](docs/MODS.md)).

3. **Race**: the next starts open straight on **Play** (the program you downloaded, its shortcut, or
   `rfpc\Open-rFactor.exe` in the new folder). It sets the screen, resolution, anti-aliasing and VSync as `rF Config`
   did, the game's frame rate cap (its `Max Framerate`, which no menu of the game shows), and the port's own options
   (shadows, sky, rain, lamps, controllers, sounds...), each said in a sentence; what would change the race (the
   physics, the AI, the stops, the damage) keeps the port's defaults, so that every player races the same game.

The copy belongs to Open-rFactor: the port may change it (its rain tyres, its `Config.ini`). The page **Your copies**
repairs or updates it (a newer `Open-rFactor.exe` puts its files there, your settings kept), finds a copy that moved,
makes another one, and uninstalls one: that folder is deleted, and nothing else. The page **About** names the version
and the licences.

The zip also holds `licenses\` (the licences of everything the program carries) and the source code of the game engine
at that version (`Open-rFactor-<version>-source.zip`).

### PS Vita and Android

In progress, coming soon: the same game code, on the PS Vita and PS TV and on Android phones and tablets, playing your
own rFactor 1 files.

## Build rfpc from source

This repository holds the game engine, `rfpc.exe`, with its source code. `Open-rFactor.exe`, the installer and
launcher, and the programs it installs beside the engine, Car Tool (`cartool.exe`) and the dedicated server
(`dedicated.exe`), are separate, closed programs: they come ready to run in the releases.

Requirements (Windows):

- Python 3 with `pip install ziglang==0.16.0` (zig cc is the compiler: the common code is GNU C) and `pip install ninja`;
- CMake 3.25 or later;
- the [Vulkan SDK](https://vulkan.lunarg.com/) (its headers and `glslang.dll`; set `VULKAN_SDK`, default
  `C:\VulkanSDK\1.4.363.1`);
- Git for Windows (its `sh` runs FFmpeg's configure on the first build).

```
git clone https://github.com/retromodding90/Open-rFactor.git
cd Open-rFactor
powershell -File platforms\pc\build_pc.ps1                (Release: dist\rfpc\rfpc.exe)
powershell -File platforms\pc\build_pc.ps1 -Config Debug  (dist\rfpc-debug\rfpc.exe, Vulkan validation layer on)
```

CMake fetches SDL3, zlib, FFmpeg and Lua at fixed versions, each checked by its SHA-256; nothing is installed on the
machine. The result, `dist\rfpc`, holds the program and its libraries, the four packs and `licenses\`.

To play with the program you built:

1. Put the `rfpc` folder into your rFactor 1 folder (best a fresh, vanilla one, as above), next to `rFactor.exe`. It
   finds the game on its own: it looks for the first folder above it that holds `UIData\UI.OSC`. Keeping it somewhere
   else? Tell it where the game is with `GameRoot=` in `rfpc.ini` (next to the program) or `--root <folder>`.
2. Run `rfpc.exe`. Your installation is only read: the PC version keeps its own copy of your profiles, its log and its
   caches in `run\` next to the program. Any key of `rfpc.ini` can also be given on the command line (`--Key value`).

Next to the program you'll also find its four packs: the pit crew (`pitcrew\`, under its own licences:
`pitcrew\LICENSE.md`, CC0 1.0 and CC-BY, with a credit to keep), the rain and thunder sounds (`weather\`), the steering
of rFactor's own cars (`steeringpack\`) and the wheel bases' figures from their makers (`wheels\`), plus the licences of
everything the program carries (`licenses\`). `PitCrewDir=` and `WeatherDir=` in `rfpc.ini` point to other folders; an
empty `PitCrewDir=` brings back the game's still crew.

### Checks

- `python -I tools/check_all.py`: every check below in one command, each one skipped with its reason where this machine
  cannot run it ([docs/ARCHITECTURE.md](docs/ARCHITECTURE.md), "The checks in one command").
- `tools/simtest/`: the physics test bench, run on PC against your installation (`RFACTOR_ROOT`); see its README.
- `python -I tools/check_build.py --zlib <zlib source>`: compiles the common code and the test bench with zig cc,
  without any file of the game.
- `python -I tools/ci_pc.py`: the CI's PC build, on Windows: `rfpc.exe` built without any warning
  (docs/CONTRIBUTING.md, "The checks GitHub runs").
- `tools/smoke.py` and `tools/simlog_diff.py`: the PC smoke run and the comparison of its simulation lines.

## Documentation

| Document | What's in it |
|---|---|
| [docs/PORTING.md](docs/PORTING.md) | the manual: every part of the game, what the original does, how the port was checked |
| [docs/PORTING_PC.md](docs/PORTING_PC.md) | the PC manual: Windows, the Vulkan renderer, wheels and pads |
| [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) | the code's map: the folders, how the parts talk, where to change what |
| [docs/specs/](docs/specs/) | plain-language descriptions of how the game behaves |
| [docs/MULTIPLAYER.md](docs/MULTIPLAYER.md) | the multiplayer, step by step, its security model and its protocol |
| [docs/MODS.md](docs/MODS.md) | for players: mods as archives in the game's `Mods` folder |
| [docs/MODDING_RAIN_TYRES.md](docs/MODDING_RAIN_TYRES.md) | for modders: rain tyres the port recognises |
| [docs/MODDING_STEERING.md](docs/MODDING_STEERING.md) | for modders: a car's steering wheel rotation and power steering |
| [docs/AI_PLUGIN.md](docs/AI_PLUGIN.md) | for developers: the AI's plugin point, where a program outside the engine receives the AI cars' state |
| [docs/CONTRIBUTING.md](docs/CONTRIBUTING.md) | how to help, and the rules the code follows |
| [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md) | the libraries we use, and their licences |

### Repository layout

| Path | What |
|---|---|
| `game/` | the game code, shared by every machine |
| `cmake/` | the build pieces every platform reads: the source lists (`sources.cmake`), FFmpeg (`ffmpeg.cmake`), the caches' identities (`build_id.cmake`), the licences shipped with the program (`notices.cmake`) |
| `platforms/pc/` | the PC's platform layer, its Vulkan renderer and its build |
| `packs/pitcrew/` | the pit crew's sets, under their own licences (`packs/pitcrew/LICENSE.md`) |
| `packs/weather/` | the rain and thunder sounds, recorded by the project's author (`packs/weather/LICENSE.md`) |
| `packs/steering/` | each of rFactor's own cars' steering wheel rotation and power steering, from the real cars they stand for (`packs/steering/README.md`) |
| `packs/wheels/` | the steering wheel bases the port recognises and what their makers publish: torque, rotation, drive (`packs/wheels/README.md`) |
| `docs/` | the manuals and the specifications |
| `tools/` | the physics test bench, the build check, the smoke run, analysis scripts, the telemetry plugin for the real game, the example of the AI's plugin point |

The code's own map, family by family: [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md).

## A problem? Open an issue

Open an [issue](https://github.com/retromodding90/Open-rFactor/issues/new/choose) and give:

- **the version**: the launcher's page **About** names it, and so does the first line of `log.txt` (`rfpc 0.8.0 ...`);
- **the log**: attach `log.txt`; the launcher's page **Advanced > Debug**, "Logs", opens its folder (built from source:
  `run\log.txt` next to `rfpc.exe`);
- **your machine**: Windows' version, the processor, the graphics card and its driver's version, your wheel or pad;
- what you did, what you expected, what happened instead, and the mods in use.

A behaviour that differs from the real rFactor 1 has its own form: give the evidence from the real game (a video,
telemetry, a screenshot). Never attach a file of the game, nor anything taken from one.

A **security flaw** never goes in an issue: report it privately, as [SECURITY.md](SECURITY.md) says.

## Contributing

For now the project takes no pull requests: the issues are the way to help (bugs, differences with the real game,
translations). Forks are free under the licence below. [docs/CONTRIBUTING.md](docs/CONTRIBUTING.md) says more.

## Support

Open-rFactor is free and non-commercial: nothing is sold, and supporting it unlocks nothing in the game or in the
launcher; the only thing it brings is your name among our thanks, on the launcher's home page and on the site. If you
enjoy it and want to be part of it, you can say thank you on [Patreon](https://www.patreon.com/cw/RetroModding): a gift is a thank-you, not a
payment, and it gives the project more time.

## Licence

The game engine, `rfpc.exe` and everything in this repository unless a file says otherwise, is free software under
the Mozilla Public License 2.0 (MPL-2.0, [LICENSE](LICENSE)) from version 0.8.1 on; the versions up to 0.8.0 stay
under the GPL-3.0-or-later they were published with. Every file of the engine, changed or not, stays under the MPL-2.0
with its source. The licence gives no right to the project's name ([NOTICE](NOTICE)): a copy keeps the mention
"Open-rFactor, by retromodding90" and the address of this repository in its notices, and a modified version says that
it is modified and by whom, and is not presented as Open-rFactor. Third-party components and their licences:
[THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md); the builds carry them in `licenses/`. The packs keep their own
licences: [packs/pitcrew/LICENSE.md](packs/pitcrew/LICENSE.md) (CC0 1.0 and CC-BY),
[packs/weather/LICENSE.md](packs/weather/LICENSE.md) (MPL-2.0),
[packs/steering/LICENSE.md](packs/steering/LICENSE.md) (MPL-2.0) and
[packs/wheels/LICENSE.md](packs/wheels/LICENSE.md) (MPL-2.0).

The launcher, `Open-rFactor.exe`, Car Tool, `cartool.exe`, and the dedicated server, `dedicated.exe`, are closed
software, free to use and to share unchanged (their licence is in the release's
`licenses\Open-rFactor-launcher-LICENSE.txt`). The website, its logo and its screenshots are not under the
MPL: their author keeps every right to them (each picture is named in
[media/LICENSE.md](https://retromodding90.github.io/Open-rFactor/media/LICENSE.md)).

## Credits

- **Pit crew** (`packs/pitcrew/`): a mechanic made of MakeHuman assets (MakeHuman Team, Joel Palmius, culturalibre
  after kveidem), CC0 1.0; coveralls "Elvs Male Coveralls 1" by Elvaerwyn (MakeHuman community), CC-BY; the wheel gun,
  "[Impact Wrench](https://sketchfab.com/3d-models/impact-wrench-6693cde3a0fc424dbacedf85e474eab3)" by Wilbruh,
  [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/) (converted, scaled and fitted to the hand, in the car's
  colours). The crew sets, their fitting and animation: the Open-rFactor contributors. Some of the `gt` crew's
  movements are retargeted from motion capture (the capture data is not in the sources): "The 100STYLE Dataset" by
  Ian Mason, Sebastian Starke and Taku Komura ([zenodo.org/records/8127870](https://zenodo.org/records/8127870),
  [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/); Neutral_FW, Neutral_FR, Neutral_ID; retargeted to the
  mechanic, feet planted, retimed, cut and blended) and the CMU Graphics Lab Motion Capture Database (the data used in
  this project was obtained from mocap.cs.cmu.edu; the database was created with funding from NSF EIA-0196217).
- **Rain and thunder** (`packs/weather/`): recorded by retromodding90, MPL-2.0.
- **The cars' steering** (`packs/steering/`): figures of the real cars, cited from the pages its README lists.
- **The wheel bases** (`packs/wheels/`): their makers' figures and USB identities, cited from the pages its README lists.
- **Logo and screenshots**: retromodding90 (the screenshots come from the trailer of the port, and from a PS Vita).
- **Libraries**: FFmpeg, SDL3, zlib, Lua, glslang, cgltf, dr_mp3, stb_truetype, Monocypher, the LZMA SDK, musl's
  mathematics and DirectXTex's block compression, each under its licence
  ([THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md)).

## Disclaimer

This project is not affiliated with, endorsed by or connected to Image Space Incorporated, Studio 397 or Motorsport
Games. rFactor and all related names, logos and trademarks are the property of their respective owners. PlayStation and
PS Vita are trademarks of Sony Interactive Entertainment. Android is a trademark of Google LLC. Its code contains none
of the original game's, and it ships none of the game's files: the screenshots and pictures here were made with the
port running its author's own copy. You must own a legal copy of rFactor 1 to use it.

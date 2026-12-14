# The AI's plugin point

The AI's plugin point hands what the AI cars are doing to a program outside the engine: a library of the machine (a DLL
on the PC) that the player names in his profile. It is for an external driver, a recorder, a tool that studies the
field. The plugin **receives**: each session's AI cars, and what each of them is **after each step of its physics**
(1/360 s of physics time on the player's full model), each snapshot numbered by the car's steps and stamped with its
physics time and rate and with the session's clock. It may also be **given** the track and each car's merged data
(`AI_PLUGIN_CAP_DATA`, below "The read export"), and **give back** a car's controls before each step
(`AI_PLUGIN_CAP_CONTROL`, below "The controls"): the fields it sets are taken, the rest held, and each snapshot says
what the step consumed (the applied echo, below). A plugin that gives nothing leaves the AI the port's own; without a
plugin named in the profile, or when one cannot be loaded or fails, the game runs exactly as without the plugin point.

**The steps need AI Player Physics.** The steps a plugin receives are those of the AI cars on the player's full model,
which the port choice `~AI Player Physics` puts them on ([AI_PLAYER_PHYSICS.md](AI_PLAYER_PHYSICS.md)). With the choice
off (the default), and in a network session, where it is always off, the AI cars run on the AI's own model, whose
passes are not handed: a plugin is then told the sessions and their cars only, and the log says so once a session
(below). The plugin is loaded all the same: it is not refused.

The code is `game/ai_plugin.c`; the interface a plugin is written against is `game/ai_plugin_abi.h`, one header that
includes only `stdint.h` and needs nothing else of the engine. An example is in `tools/aiplugin/` (below). The PC version
loads a plugin; a machine that loads no library (the Vita) runs without.

## Naming a plugin

Two lines in the player file of the profile (`run\UserData\<player>\<player>.PLR` on the PC, a copy the port makes of
the installation's `UserData`; in a copy made by the launcher, `<copy>\UserData\...`), in any section:

```
External AI Plugin="C:\path\to\the\plugin.dll"
External AI Plugin Log="C:\path\to\a\folder"
```

- **External AI Plugin**: the library. Give its **full path**: what it needs is then taken from its own folder and from
  the system's folders, never from the current folder nor from the `PATH`. It is a 64-bit library: the port is 64-bit.
  Empty (or the line absent): no plugin.
- **External AI Plugin Log**: a folder the player gives the plugin for its own files. The engine makes nothing of it: it
  hands the text to the plugin (`AiPluginHost.log_dir`), and what is written there is the plugin's doing. Empty: none.

Each value is kept as a text of the player file, 127 characters at most. The lines are read at each session's start, so
one can be changed between two sessions.

## What the engine does

At the beginning of a session (`ai_start`: practice, qualifying, the race, each of them), the engine loads the library
if it is not the one already loaded, and checks it:

1. **Its six exports** are all there (`ai_plugin_abi_version`, `ai_plugin_struct_size`,
   `ai_plugin_session_begin`, `ai_plugin_car_add`, `ai_plugin_car_remove`, `ai_plugin_session_end`).
2. **Its interface's number** is the engine's own: 2.
3. **Its structures** are the size of the engine's: the plugin tells the size its compiler makes of each of the ten, and
   one that differs (a library built for another machine, or with another packing) is refused.

Then the session begins for the plugin (`ai_plugin_session_begin`), which answers with its instance and what it will
use (**the capabilities**): a plugin asks only for what the engine does, and it exports the call that goes with what it
asks for. The AI cars of the field are told to it (`ai_plugin_car_add`), then each one added with **Add AI**; one
booted is told gone (`ai_plugin_car_remove`). While an AI car runs on **the player's full model**, its state is handed
to the plugin after each step of its physics (`ai_plugin_car_step`: below, "The steps"); a plugin that asks for the
controls is asked for them before each step (`ai_plugin_car_control`: below, "The controls"). At the session's end
(`ai_plugin_session_end`, where the game leaves the session) the plugin's instance is let go; the library stays loaded
for the next one, and a plugin may keep from session to session what it learnt.

**A failure leaves the game as it was.** A library that cannot be opened or is refused, a plugin that does not take a
session: one line in `log.txt`, and the session runs with the port's AI. A plugin that fails during a session (it does
not take a car, a snapshot or a control): one line, and nothing more is asked of it in that session; the step hook is
cleared and every car's latch let go, so the stock controller's own commands and the automatic aids apply from the
car's next step on — within the call the failure fell in, not at the next one (the gearbox's aids are each step's:
[AI_PLAYER_PHYSICS.md](AI_PLAYER_PHYSICS.md), "The step hook") — and `ai_plugin_session_end` still comes at the end,
that it closes what it opened. The engine itself never fails from a plugin's answer: every answer is a number, and the
game goes on.

A program that ends in a session (a crash, a test's end) gives no end to its plugin: one writes what it must keep as
it goes.

The lines of the plugin point in `log.txt` all begin with `ai plugin: `:

| Line | When |
|---|---|
| `ai plugin: <path>: session <n> begun: the plugin receives, the AI stays the port's own` | the plugin took the session |
| `ai plugin: <path>: not a library this machine can open; the AI stays the port's own` | no file there, or not a library of this machine |
| `ai plugin: <path>: not an AI plugin: one of its exports is missing` | check 1 |
| `ai plugin: <path>: written for the AI plugin interface <n>, this engine's is 2` | check 2 |
| `ai plugin: <path>: its structure <n> is <n> bytes, this engine's <n>` | check 3 |
| `ai plugin: <path>: session <n> not begun: the plugin did not take it` | `ai_plugin_session_begin` answered otherwise than 0 |
| `ai plugin: <path>: session <n> not begun: its answer is not a whole AiPluginInstance` | it answered 0 without writing the instance |
| `ai plugin: <path>: session <n> not begun: the plugin asks for what this engine does not do; the AI stays the port's own` | a capability the engine has not |
| `ai plugin: <path>: session <n> not begun: the plugin asks for the steps and has not the call that takes them` | `AI_PLUGIN_CAP_STEP` without `ai_plugin_car_step` |
| `ai plugin: <path>: session <n> not begun: the plugin asks for the controls and has not the call that gives them` | `AI_PLUGIN_CAP_CONTROL` without `ai_plugin_car_control` |
| `ai plugin: <path>: session <n>: no steps: the AI cars are not on the player's physics (~AI Player Physics off); the plugin is told the session and its cars only` | the plugin asks for the steps or the controls and the session runs without `~AI Player Physics` |
| `ai plugin: <name>: car <slot>: the driver takes the gears: the automatic box, Auto Lift and Auto Blip step aside; the auto clutch stays` | a car's control answer first sets GEAR (or holds it), the latch changing |
| `ai plugin: <name>: car <slot>: the driver takes the gears and the clutch: the automatic box, Auto Lift, Auto Blip and the auto clutch step aside` | a car's control answer sets CLUTCH too |
| `ai plugin: <name>: car <slot>: the driver gives the controls back: the automatic aids return` | a car's control answer sets no shift field again |
| `ai plugin: <name>: car <slot>: <what> (<n>): nothing more is asked of the plugin in this session; the AI stays the port's own` | a failure during the session |

A plugin's own lines, written with `AiPluginHost.log_line`, come under the same `ai plugin: ` and say their author
(`ai plugin: ai plugin example: session 3 begun: ...`). Each line of the log is a write of `log.txt` at once: a plugin
keeps what it has at every step in a file of its folder, and leaves to the log the rare line.

## What a plugin receives

All of it is in `game/ai_plugin_abi.h`, said field by field. In short:

| Call | Receives |
|---|---|
| `ai_plugin_session_begin` | what the engine is (`AiPluginHost`: its capabilities, the most cars a session holds, the log folder, the log function) and the session (`AiPluginSession`: its number, 1 for the first of the run, and with `AI_PLUGIN_CAP_DATA` the track, `AiPluginTrack`: below, "The read export"); answers its instance and the capabilities it will use |
| `ai_plugin_car_add` | the car (`AiPluginCar`): its **slot**, its id for the whole session (1 + the order the AI cars were added; the player's car is 0); the engine's number of its physics definition, the same for two cars of one vehicle with the same upgrades; its `.VEH`; its upgrade code; and with `AI_PLUGIN_CAP_DATA` its merged data (`AiPluginVehicle`: below, "The read export") |
| `ai_plugin_car_remove` | the slot of the car that left |
| `ai_plugin_car_control` | with `AI_PLUGIN_CAP_CONTROL`, before one step: the car's controls (`AiPluginControl`), filled with the stock controller's commands of the step; the plugin sets the fields it gives and answers 0 (below, "The controls") |
| `ai_plugin_car_step` | the car's state after one step of its physics (`AiPluginSnapshot`): its slot; the physics' steps a second; the car's step, numbered from 1 in the session; its physics time at the end of the step, the session's clock then and the step's length; its position, its three axes in the world, its velocity in the world; its velocity and its angular velocity in its own axes; the body's acceleration as the physics keeps it; the engine's rpm and the gear; per wheel (`AiPluginWheel`, left front, right front, left rear, right rear) the spin, the load, the rolling radius, the road wheel's angle, the tread's temperature, the slip angle's sine, the side force, the suspension's compression and the ground under the tyre; and the controls the step consumed (the `applied_*` fields: below, "The applied echo") |
| `ai_plugin_session_end` | nothing: the plugin's instance lets go |

The numbers are the engine's own, in SI units: metres, seconds, radians, newtons, degrees Celsius. The world is the
track's, **y up**; the car's axes are **x left, y up, z rear**. Every text and every code handed is the engine's, for
the call only: a plugin copies what it keeps. A snapshot is a copy: nothing in it is the engine's memory. The calls
never overlap.

## The steps

An AI car on the player's full model (`~AI Player Physics`, [AI_PLAYER_PHYSICS.md](AI_PLAYER_PHYSICS.md)) is stepped
1/360 s of physics time at a time, and the physics calls a hook at each of those steps (`phys_set_step_hook`,
`physics.h`: AI_PLAYER_PHYSICS.md, "The step hook"). The plugin point sets that hook for a session when the plugin
asks for the steps and the session runs with the choice on, and clears it at the session's end and when the plugin
fails; otherwise the hook stays 0 and the physics calls nothing. The physics stays generic: what a plugin receives is
made in `ai_plugin.c`, from what the hook gives, a model's id and the car's physics clock.

- **The car.** The hook names the car by its model's id (`phys_full_id`). As each car is told to the plugin, its id is
  put in a small table of the plugin point (more than twice the field's size, the id's low bits its place), taken out
  when the car leaves: a step finds its car there without a search. A car that is not in it, the player's car under
  the AI or a car still being planted, is not told. A car's record holds its clock origin, its call's and its step's
  bookkeeping and the latch of what its driver takes over; when a car leaves, the table is made again and every other
  car's record goes back whole: **Boot of one car does not touch the others** (a car driven keeps its gears and its
  step numbers).
- **The step's number, from the clock.** Before the car's first step since it was told, the plugin point notes the
  car's physics clock: its zero for the session. After each step, h is the clock's advance over the step,
  `physics_hz` the whole number nearest 1 / h (360), and `step` the car's steps since its zero, (clock - zero) / h to
  the nearest whole. Nothing is counted: the number is the physics clock's own. `physics_time` is `step` /
  `physics_hz`, in double, and `dt` is 1 / `physics_hz` as a float; `step` x `dt` gives `physics_time` to the float's
  rounding of `dt` (2^-24 of it), so a plugin that wants the time exact divides by `physics_hz`. The model's own clock
  keeps to the same steps within a part in 10^7.
- **The session's clock, for all the cars.** `session_time` is the session's clock at the end of the step, the one
  time base the cars share. The engine runs a car's steps in the stock AI's pass, once per tick of 1/40 s, 9 to a
  call (AI_PLAYER_PHYSICS.md, "How a car is stepped"); before the car's first step in a pass the plugin point notes
  its physics clock as the call's start, and after each step `session_time` is the session's clock at the pass's tick
  (`ai_tick`) plus the call's steps so far, (clock - the call's start) / h to the nearest whole, over `physics_hz`.
  Nothing is counted here either. Two cars at the same step of the same pass have the same `session_time`. While a
  car runs, `session_time` - `physics_time` stays the same, the session's time at the car's zero, to within the
  session clock's own rounding (17 µs over a race of 331 s in the smoke run). It grows by the time the car spends
  parked, when `physics_time` stops and the session goes on.
- **One snapshot a step, in order.** A car that is stepped has one snapshot per step: `step` 1 at the end of its first
  step since it was told, then one more each time, never skipped nor repeated. A car that is not stepped has none and
  its count waits: a car parked in its garage or on its grid slot, engine off and at rest, takes no step
  (AI_PLAYER_PHYSICS.md, "How a car is stepped"), and its `physics_time` stands still with it. It is the car's
  physics time, not the session's clock. A car whose PM the player's model cannot run stays on the AI's model and has
  none. A step of no length (a call of 0 s) moves nothing and gives no snapshot.
- **After the step, read only.** The snapshot is taken after the step, the car being the loaded one as the step left
  it, by the functions of the physics that write nothing: never by `phys_wheels`, which on the player's full model
  takes the model into the car (`phys_steer_angles` gives the road wheels' angles instead). A plugin that receives only
  (no `AI_PLUGIN_CAP_CONTROL`) changes nothing: the hook before the step hands the controls back as they are, and the
  race is the same with or without it, byte for byte. A plugin that asks for the controls may change them before the
  step (below, "The controls"); one that asks and sets nothing still changes nothing. The calls come on the thread that
  runs the simulation's steps, one car at a time, in the game's order of the cars: the same calls whatever the number
  of workers.
- **The acceleration** of a snapshot is the one the physics keeps for the car: the body's at the end of the last call
  that ran its steps. The engine runs a car's steps where it ran its AI object, 9 to a call inside the stock AI's pass
  of 1/40 s (AI_PLAYER_PHYSICS.md, "How a car is stepped"), so this one changes every 9th step. A plugin that wants it
  at each step takes the change of `velocity` between two snapshots.

**The rates.** A snapshot is stamped with the physics' own: `step`, `physics_time`, `dt` and `physics_hz` (360 on the
player's full model), and with `session_time`. An external driver works in those steps and that time. It plans and
drives at whole dividers of the physics' rate (180, 45 and 15 a second are every 2nd, 8th and 24th step), and picks its
steps by `step` itself, not by a count of its own; it places the other cars in time (traffic, gaps) by `session_time`,
the clock they all share. The stock AI's tick of 1/40 s is the stock controller's rate of decision and where the
engine runs the steps; it is no unit of the snapshots.

## The controls

A plugin that asks for `AI_PLUGIN_CAP_CONTROL` gives a car's controls back **before each step of its physics**
(`ai_plugin_car_control`, the same steps as `ai_plugin_car_step`: the cars on the player's full model, 1/360 s of
physics time at a time). The engine fills the `AiPluginControl` with the stock controller's commands of the step, so
the plugin sees what it overrides; the plugin sets `set` to the `AI_PLUGIN_CTRL_*` fields it gives, writes them, and
answers 0. The fields in `set` are taken into the copy the step consumes; the rest are held (the stock controller's
commands run). The channels are steer (-1 left .. 1 right of the AI's lock, the step clamps it), throttle, brake,
handbrake (0..1), clutch (0..1, the Clutch In pedal, 1 pressed) and gear (-1 reverse, 0 neutral, 1 the first; beyond
the car's last forward gear, neutral). A plugin that asks for the controls and sets nothing changes nothing: the race
is byte-identical to the same session without it.

**The gear channel, per step.** As filled, `gear` is the stock controller's request for the step: a gear at the first
step of a call that carries one, `AI_PLUGIN_GEAR_NONE` at every other step of that call (the stock controller decides
at its tick of 1/40 s; the physics takes its request at the call's first step only, and the control says so). A plugin
that sets `AI_PLUGIN_CTRL_GEAR` gives the step its direct gear: **`AI_PLUGIN_GEAR_NONE` left there with GEAR set asks
no gear of the step** (the gear is held, the box staying stepped aside): the keep is never taken for a gear to engage.
**While a plugin holds GEAR, the gears are its alone**: the stock controller's own request is not applied, whatever it
asks (first from neutral, neutral, reverse), and a direct gear the plugin asks again is simply still its request — it
is never left for the stock's. A direct gear that differs from the last one asked is a request; one asked again is not
a new one.

**The gears and the clutch, per car.** Which aids step aside is chosen by the fields the plugin sets, per car:

- **The plugin sets GEAR only.** The automatic box (Shift Mode), Auto Lift and Auto Blip step aside for that car: the
  driver asks the gears and does its own rev-match through the throttle. **The auto clutch stays on** (the game's own
  valid combination, a manual box with the auto clutch). The vehicle's own gearbox (its HDV's `SemiAutomatic`, shift
  times, lift and blip) still gates the physical shift, so the driver's shift timing rides the car's own gearbox feel.
- **The plugin sets CLUTCH too.** The auto clutch steps aside as well: the driver works the clutch pedal itself (the
  full external ownership of the box). Launch and stall become the driver's job.

The engine latches what a car's last answer took (`PHYS_TAKE_*` in `physics.h`): the aid levels read it at the call's
start, the command path at each step — the gearbox's aids too, so a latch that changes or is let go within a call is
that step's at once. The latch is cleared when the car leaves, at the session's end and at any failure, so the stock
controller's own commands and the automatic aids apply from the car's next step on, in the same call. The plugin point
says the change in the log once (the lines above): which aids a car keeps is read from the run. A parked car takes no
step and so no control call; its last controls are never applied. Booting another car leaves a driven car's latch as
it is.

**A quiet plugin is not timed out.** The engine learns only from a non-zero answer: a plugin that answers 0 forever
keeps driving, and one that hangs blocks the steps' thread (the simulation waits on it, as it waits on the physics).
The call is made on the steps' thread, one car at a time, in the game's order: the same calls whatever the number of
workers. A plugin that gives a car's controls makes the simulation depend on its own latency; it keeps to the physics'
budget (some 17 µs a car a step of 1/360 s, [AI_PLAYER_PHYSICS.md](AI_PLAYER_PHYSICS.md), "Cost").

## The read export

A plugin that asks for `AI_PLUGIN_CAP_DATA` is given the engine's own data, for the call only (it copies what it
keeps):

- **The track**, once at the session's beginning (`AiPluginSession.track`, an `AiPluginTrack`): the AIW as the
  engine's parsed waypoints (`AiPluginTrackPoint`), the merged truth the game's AI drives on — the dry line, the
  inside and outside lines locked or rebuilt from the road edges and `LaneSpacing`, the distance into the lap
  recomputed, the normals and the groove filled — not the file's text. With it the header's adjustments
  (`WorstAdjust` / `MidAdjust` / `BestAdjust`, `AIRange`, `LaneSpacing`, `AIBrakingStiffness`, `FuelUse`), the lap
  length and the pit lanes. A session with no track or no AIW (a network session) is given none (the pointer is 0).
- **Each car's merged data**, at its adding (`AiPluginCar.vehicle_data`, an `AiPluginVehicle`): every value the
  engine applies to that car, its upgrades merged into its definition and its setup's settings applied over it —
  never the base car's numbers. The mass as the engine holds it (the HDV's `Mass` plus the fuel in its tank), the
  forward gears' ratios and the final drive (the settings' picks from the merged lists), **the steering lock the
  engine applies** (the AI's, `SteerLockRange`'s top, by which the plugin's steer channel is normalized), the
  geometry (`LeftWheelBase`, the wheel tracks, `CGHeight`, `BodyCenter`), the applied rev limit, the mounted rolling
  radii, the built torque curve (rpm and N m, full and closed throttle; the engine's general multipliers are applied
  at its evaluation, not baked into the points), the box's kind (`SemiAutomatic`), whether the clutch keys were
  found, the shift delays, the body's base drag and direction vectors, the tyre's grip by load (`LoadSens`; and as the
  player's tyre applies it, `load_sens_lat` and `load_sens_long`: the load cubics of the two axes, `LoadSensLat` else
  `LoadSens` and `LoadSensLong` else `LoadSens`), its grip by slip (the slip curves' peaks), `DryLatLong`, the rolling
  resistance, and each corner's full-pedal brake torque at the optimum with the applied brake pressure. The groups are
  under a `valid` mask (`AI_PLUGIN_VEH_*`). The reader is `phys_veh_data` (`physics.h`), over the car's saved state and
  its definition; it writes nothing.

## The applied echo

Each snapshot says what the step consumed, the `applied_*` fields: `applied_set` (the `AI_PLUGIN_CTRL_*` bits the
plugin set on this step, 0 when it set none or asks for no control), the merged steer, throttle, brake, clutch and
handbrake the step was given, and `applied_gear_request` (the gear asked of the step: the plugin's direct gear where it
gave one on this step; else the stock controller's request, which the physics takes at the **first step of a call
only** — a call's other steps say `AI_PLUGIN_GEAR_NONE`, whatever the call's request — and never while the plugin
holds GEAR; `AI_PLUGIN_GEAR_NONE` when none was asked). With nothing written the fields mirror the stock
controller's own commands; with a field written they carry the plugin's. This is what the physics was **given** for
the step, the command before its consumers: the post-step effects are the snapshot's existing fields (`gear`, `rpm`,
the wheels). An external driver acknowledges application against this echo, not merely receipt: the controls written
in a step's `ai_plugin_car_control` appear in that same step's snapshot.

## Versions, sizes and capabilities

Every structure begins with `struct_size` and `abi_version`. **A later version adds what it needs at the end of a
structure, never between two fields, and no field is moved nor changes its meaning**: so a reader takes a structure up
to the size it knows, and `struct_size` says how far it was written. Today there is one version the engine serves:
version 2, whose structures are the size of its own, and no other (a version 1 plugin is refused by the number; the
interface gained the read export, the controls and the applied echo at version 2).

The **capabilities** say what a plugin point does: the engine which it has (`AiPluginHost.capabilities`), a plugin
which it will use (`AiPluginInstance.capabilities`), which must be a part of the engine's. There are three bits:
`AI_PLUGIN_CAP_STEP`, the snapshots after each step; `AI_PLUGIN_CAP_CONTROL`, the controls before each step; and
`AI_PLUGIN_CAP_DATA`, the track and each car's merged data. A plugin that asks for none of the steps or the controls
is told the sessions and their cars only (and the data, if it asks for it). The ten structures are `AiPluginHost`,
`AiPluginSession`, `AiPluginInstance`, `AiPluginCar`, `AiPluginSnapshot`, `AiPluginWheel`, `AiPluginControl`,
`AiPluginTrack`, `AiPluginTrackPoint` and `AiPluginVehicle` (`enum AiPluginStruct`); a plugin's `ai_plugin_struct_size`
answers the size of each.

## The example plugin

`tools/aiplugin/example.c` is the smallest plugin there is, and a check of the plugin point. By default it asks for
the snapshots and gives nothing back: it **writes every snapshot** it receives in a CSV file of the folder the player
gave (the `applied_*` columns included), and at the end of each session **a line per car in `log.txt`**: how many
snapshots came for it, from which of its steps to which, at what physics times, and its breaks, the snapshots whose
`step` is not the last one's plus one (none: the plugin point's promise).

```
python -I tools/aiplugin/build.py
```

builds `build/aiplugin/ai_plugin_example.dll` with zig cc (`pip install ziglang==0.16.0`; on another system,
`--target x86_64-windows-gnu`). The library is the example's own code and the C library's: nothing of the engine.

To see it at work:

1. Copy `ai_plugin_example.dll` where you keep your plugins, and make a folder for its file.
2. In the player file: `External AI Plugin="<the full path of the DLL>"` and `External AI Plugin Log="<the folder>"`.
3. Run sessions with AI cars, with `~AI Player Physics` at 1 for the snapshots. In `log.txt`, the choice off:

```
ai plugin: ai plugin example: session 1 begun: every snapshot goes to ai_plugin_example.csv of the log folder
ai plugin: C:\...\ai_plugin_example.dll: session 1 begun: the plugin receives, the AI stays the port's own
ai plugin: C:\...\ai_plugin_example.dll: session 1: no steps: the AI cars are not on the player's physics (~AI Player Physics off); the plugin is told the session and its cars only
ai plugin: ai plugin example: session 1, car 1 (r_Trainer10.veh): 0 snapshots
ai plugin: ai plugin example: session 1 ended: 0 snapshots of the cars told, 0 written to the CSV
```

With the choice on there is no `no steps` line, and the counts are the proof of the point: a car has one snapshot for
each of its steps, numbered from 1 to its last without a break, 360 for each second of physics it ran, and the CSV has
as many lines. At a session's end:

```
ai plugin: ai plugin example: session <n>, car <slot> (<vehicle>.veh): <n> snapshots, its steps 1 to <n> (0.0028 s to <t> s of its physics), 0 breaks
```

In the race of a smoke run (`tools/smoke.py`'s words, 20,000 frames), each of the three cars has 119,142 snapshots in
the CSV, its steps 1 to 119,142 and its physics time 1/360 s to 330.95 s and its `session_time` 1.5778 s to 332.5250 s, the same values for the three cars
at each pass, the same file at 0, 2 and 8 workers.

**The race is the same**: the plugin receives and gives nothing, so with or without it the "sim" lines of two runs
(`tools/smoke.py`) are identical byte for byte (`tools/simlog_diff.py`), as they are with no plugin named, against a
build without the plugin point, the choice on as off.
`docs/CONTRIBUTING.md`, "Building and checking", says how the two runs are made.

### The example's test modes

The environment variable `AI_PLUGIN_EXAMPLE_MODE`, read at the session's beginning, exercises the rest of the
interface (without it the plugin receives only, as above):

| Mode | Asks | Does |
|---|---|---|
| `receive` (default) | `STEP` | the snapshots only, no control |
| `control0` | `STEP`, `CONTROL` | sets nothing: the race must stay byte-identical to the same session without it (the zero-write proof) |
| `gear` | `STEP`, `CONTROL` | writes the stock gear back each step as it came, a keep (`AI_PLUGIN_GEAR_NONE`) left one: the automatic box, Auto Lift and Auto Blip step aside, the auto clutch stays |
| `gearclutch` | `STEP`, `CONTROL` | writes the stock gear and the clutch released: the auto clutch steps aside too |
| `gearhold` | `STEP`, `CONTROL` | asks neutral at its first call, then holds it (GEAR set, `AI_PLUGIN_GEAR_NONE`) whatever the stock controller asks (it asks first from neutral at every call): the car must stay in neutral, the gears the driver's alone |
| `data` | `STEP`, `DATA` | dumps the track to `ai_plugin_track.csv` and the first car's merged data to `ai_plugin_vehicle.txt` of the log folder |

In the control modes the plugin checks each snapshot's applied echo against the control call of the same step (the
fields it wrote and the stock ones it held, which pass through unchanged and so compare exactly; the gear is the one it
gave, else the stock controller's request as the call handed it for that step), counts the mismatches, and counts the
stock controller's gear requests handed again within a call's steps (they come at a call's first step only: a request
at two steps nearer than the call's 9 is the engine repeating one on steps that consume none). In the gear modes it
counts the stock's requests against the driver's gear, and the snapshots in a gear that is not the driver's (neither
the one it gives at the step nor the last it asked, a change going in while it holds; neutral excepted, every change
passing through it): both 0 when the gears are the driver's alone, and the keep never taken for a gear (the reverse
least of all). It logs the counts now and then as the snapshots come (a session cut short by the
smoke run's `QuitAfter` still leaves them), and at its end:

```
ai plugin: ai plugin example: session <n>: <n> control calls, <n> echo mismatches, <n> stock gear requests within a call's steps[, <n> stock gear requests against the driver's, <n> snapshots in another gear than the driver's]
```

The `gear` and `gearclutch` modes write the stock controller's gear back: the stock controller on the player's model
leaves the forward shifting to the automatic box (it asks only first from neutral, neutral and reverse), so with the
box stepped aside a car whose gear is merely echoed keeps mostly to first — these modes prove the aid lift, the gear
and clutch path and the echo, not a driving line; an external driver plans its own gears (the auto clutch stays on in
`gear`, so launch is the engine's; in `gearclutch` launch and stall are the driver's).

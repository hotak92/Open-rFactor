# AI cars on the player's physics (the port choice `~AI Player Physics`)

rFactor 1 moves its AI cars with a model of their own: one body on four wheels, the AI tyre, 2 or 3 passes of 1/80 s
in each tick of 1/40 s (the AI object, `physics_ai.c`). The human player's car runs on the full model: the multibody
car of its PM file, the player's tyre, steps of 1/360 s (`physics_multibody.c`). This page is about a choice of the
port, not of the game: with `~AI Player Physics` at 1 every AI car of the field runs on the human's model, each with a
model of its own, at the human's 360 Hz. It is off by default on both machines, and with it off nothing changes: the
simulation is the game's to the byte (section "Off: the game's, to the byte").

## What it does

| | The AI object (the game's, the default) | `~AI Player Physics` at 1 |
|---|---|---|
| model | one body, the AI suspension and tyre | the multibody model of the car's own PM, built from its own vehicle and setup (`mb_setup`) |
| step | 1/80 s (`AIMinPassesPerTick`), on the steps' workers | 1/360 s, the human's: 360 steps a second of physics time, on the steps' thread, in the game's order (section "How a car is stepped") |
| tyre and grip | the AI tyre, the track's `AIDryGrip` / `AIWetGrip`, the driver's skill | the player's tyre (`tyre_eval`), the human's grip: no AI grip key acts on its body |
| gearbox | the object's own box, the controller's gear requests | the player's automatic box with the auto clutch, Auto Lift and Auto Blip shifts the forward gears (the controller still asks first from neutral, neutral and reverse); the vehicle's own HDV (`SemiAutomatic`, shift times, lift and blip) does the rest. A car an external plugin shifts has these step aside for it ([AI_PLUGIN.md](AI_PLUGIN.md), "The controls") |
| controller | the stock AI | the stock AI, planning on the player's tyre: its tables, its speed profile, its ground and its compounds' grips from the player's tyre (section "The controller plans on the player's tyre") |
| damage | the AI's | the player's mechanical model (wheels off, bends, wings, parts), spared as an AI car's (`g_ai_spared`); no dents drawn, nothing in the human's Incident stream |
| wetness | the path's (`w_on`) | the path's, as the AI's (not the human's lateral table) |

The safety car stays on the AI object (it is set up mid-race and parked most of the time). A car whose PM the model
cannot run stays on the AI object too; the journal says which (below).

The car is, to the physics, a car of the human's kind that is not the human's: `Car.ai_body` 0, `Car.mb` 1, and two
new fields, `mb_id` (its model: 1 the human's, 2 and above one of the AI cars') and `ai_full` (1). Everything that is
the human's alone (force feedback, the pad, the Starter key and its message, the pit limiter's button, Launch Control,
ArcadeSupport's hold, the driving aids, the Incident stream) keeps to the human's car.

## The choice

`~AI Player Physics` (port.h; `rfvita_options.ini` / the PC's options): 0 the game's (the default on the PC), 1 on.

- Read at each session's start (`race.c` `start_field`), written into each car as it is planted (`ai_field.c`
  `plant`); nothing is read per tick.
- **Local sessions only**: in a network session it is off whatever its value (the choice is not agreed between
  machines, and a race on it is another race).
- **Not on the Vita**: off whatever its value (cost, below).
- The test word `aiphysics=1` in `autotest.txt` sets it for a run, as `workers=N` sets the workers.

The journal says it, every 30 lines of the test log and at the program's end, only when the choice made a model:
`ai physics: N cars on the player's model; models made M, freed F` (and the first PM refused, if any). The models of a
session are freed at its end, whichever way it ends, so a run that leaves its last session through the menus ends with
M = F. A run cut short by `QuitAfter` (the PC's frame limit) leaves through `plat_exit` inside its session, as the game
leaves every other allocation, and the last session's models are not freed: its last line shows them (for example
`models made 15, freed 12` with three cars).

## How a car is stepped

Each car on the player's model has its own `MbCar` (`physics_ai_full.c` makes it at the planting, frees it where the
bot's state goes: `ai_reset`, a car planted again, the safety car's bot). The human's model `g_mb` stays where it is
and as it is; every function of the model takes the model of the car it is given (`mb_of`).

The engine steps the car where it stepped its AI object: in the stock AI's pass, which runs once per tick of 1/40 s,
the stock controller's own rate of decision. Each call of that pass covers the tick's 1/40 s, and it is split as an AI
body's, so the game's general pass is unchanged (`ai_tick.c` needs no change):

1. `phys_step_ai_move`: the car's steps of 1/360 s over the call's length, 9 of them (`integrate`, its third mode); its
   collision pass waits.
2. `phys_ai_pass`: at its turn in the game's order, its collision pass and the end of its call.

The call is only where the engine runs the steps. The car's physics is one step of 1/360 s after the other, its clock
1/360 s further at each and running on from one call to the next (only its collision pass waits for the call's end, as
the human's comes after every 9th of his steps); what reads it step by step (the step hook, below) sees 360 steps a
second of physics time.

A car parked (engine stopped, brake at 1, nothing since its last call, at rest) takes no step, as the AI object
sleeps, and its clock stands still: a field in its garages costs nothing.

These calls run inside the human's call (the general pass, every 9th step of the human's car). What the human's call
keeps in the physics' globals and a nested call would rewrite (the aid levels, the gearbox's profile of the call, the
human's Repeat Shifts, Hold Clutch On Start, Pitcrew Push and Auto Reverse, the brake wear's factor, the instant of
the human's collision pass, the player's tyre lanes) is kept when the AI's pass begins and put back when it ends
(`full_keep`, `full_restore`). With the choice off the pass touches none of it and the same values go back.

## The step hook (for an external driver)

`phys_set_step_hook` (physics.h) sets one hook, called at each step of 1/360 s of every car on the player's model, on
the steps' thread, the car loaded:

```c
typedef struct PhysStepHook {
    void (*before)(void *ctx, int id, PhysInput *in, double t); /* the controls of this step */
    void (*after)(void *ctx, int id, double t);                 /* the step done: read only */
    void *ctx;
    int (*aids)(void *ctx, int id); /* what the driver takes over for a car: PHYS_TAKE_CMD/GEAR/CLUTCH, 0 none */
} PhysStepHook;
void phys_set_step_hook(const PhysStepHook *hook); /* 0 clears it */
int phys_full_id(const void *car);                 /* the id of a car's saved state */
```

- `before` gets a copy of the call's commands to change: `steer` (-1 to 1 of the AI's lock), `throttle`, `brake`
  (0 to 1), `handbrake`, `clutch` (the Clutch In pedal) and the direct gear (`direct_on`, `direct`). A hook that
  changes nothing changes nothing. The copy's `select_gear` is the stock controller's gear request as this step takes
  it: the call's request at the call's first step, `PHYS_NO_GEAR` at the others (they consume none).
- `after` is a read-only moment: the `phys_*` readers of the loaded car read the car at the step's end.
- `aids` says what the driver takes over for a car (`PHYS_TAKE_*`, physics.h), asked at its call's start (the aid
  levels, `aids_read`) and at each step (the command path): `CMD` the car's commands are the driver's (the step reads
  its copy as the player's commands), `GEAR` it asks the gears (the automatic box, Auto Lift and Auto Blip step aside,
  the auto clutch stays), `CLUTCH` it works the clutch too (the auto clutch steps aside). 0: the car keeps the aids of
  an AI car on the player's model; NULL: no driver takes any. The latch is the driver's to keep (the plugin point holds
  it per car, its last control answer's); the physics only reads it.
- **The gears are the driver's alone while it holds `GEAR`.** The call's request (the port's test words', the stock
  controller's `select_gear`) goes with the call's first step, and is then left out: the stock controller's gear never
  overrides the driver's direct gear, a gear of the driver's that it asks again included (a repeated direct gear is no
  new request, and needs no stock one beside it).
- **The latch is each step's.** The gearbox's aids of a step (`aids_pass`: the shift mode, the auto clutch, Auto Lift
  and Auto Blip) are the automatic ones of an AI car on the player's model less the latch of that step, read after the
  hook's `before`: a driver that takes the gears or gives them back within a call, or fails in it, has the box step
  aside or return at that step, the call's own steps still to run included. The aid levels of the call (`g_aid`: the
  weight the aids put in the tank) stay those of its start.
- `id` is the car's model id (above 1, never 0 for such a car; `phys_full_id` gives it from a bot's saved state); `t`
  the car's physics clock in seconds, at the step's start before and at its end after. It goes 1/360 s further at each
  step and stands still while the car takes none, and its zero is the car's own, not the session's: a driver counts
  the car's steps and its physics time from the first step it sees, and does what it does more slowly at whole
  dividers of those 360 steps a second. The 9 steps of one call are no unit of the hook: it is called once a step.
- The hook allocates nothing, draws nothing and touches only the car it is given: the simulation stays the same byte
  for byte whatever the thread count. Without a hook (the default) nothing is called.
- **Its user: the AI's plugin point** ([AI_PLUGIN.md](AI_PLUGIN.md), "The steps"). A plugin the player names in his
  profile and that asks for the steps or the controls has the hook set for a session run with this choice on: it
  receives each car's state after each of its steps, numbered by the car's steps from its first of the session and
  stamped with its physics time (360 a second), and a plugin that asks for the controls gives them before each step
  ([AI_PLUGIN.md](AI_PLUGIN.md), "The controls"), the `aids` latch stepping the automatic aids aside for a car it
  shifts. Without this choice a plugin receives no steps and gives no controls (it is told the sessions and their cars
  only).

## The controller plans on the player's tyre

The car runs the player's tyre, so its controller plans with it, as the stock AI plans with the tyre its object runs:
every grip the controller plans with is taken from the player's tyre of the car, in the AI tables' own shapes and
units. Nothing is measured or fitted: each quantity is the player's tyre's own formula (`tyre_eval`), read from the
same TBC keys.

| What the controller plans with | The AI tyre's (the game's) | On the player's model |
|---|---|---|
| the tables' force of a wheel at load F (`ai_phi`, `physics_ai_caps.c`): braking (A), lateral (B, C) and drive (D) by load | F x the AI load cubic on the mean of `LoadSensLat` and `LoadSensLong` x `AIGripMult` x the mean of `DryLatLong` x the once-a-second factor x the strength | F x the wheel's own load cubic of the axis (`tyre_consts`: `LoadSensLat` for B and C, `LoadSensLong` for A and D) x (`DryLatLong` - w (`DryLatLong` - `WetLatLong`)) of the axis x the wheel's grip Phi (temperature, pressure and wear, `tyre_after`) x the strength (`pl_phi`) |
| the load transfers' estimate in the same tables | one sum for the pitch and the roll | the longitudinal sum for the pitch, the lateral one to start the roll |
| the wetness w the grips are planned at | the path's, or `~Dry Line`'s line wetness, once a second (`phys_ai_second`) | the same rule, the same instant (kept in `Wheel.ai_wet`) |
| the ground under each waypoint (`geo_grip`, `ai_perf.c`) | 0.65 x the material's `Dry` + 0.35 | the material's `Dry` - w (`Dry` - `Wet`), the player's `ground_grip` |
| `~Slicks In The Wet`'s factor of the tables (`phys_ai_slick_tables`) | `AIGripMult` x the grips | the grips, without `AIGripMult` |
| the compounds' grips of `~AI Weather Tyre Stops` (`phys_compound_ai_grip`, `phys_compound_slick_grip`) | `AIGripMult` x the means of `DryLatLong` and `WetLatLong` | the means, without `AIGripMult` |
| the brake's ceiling (`phys_ai_brake_max`) | the AI tyre's force ceiling of the last pass | the player's tyre's force ceiling of the last step (`Wheel.fmax`) |

- **The vehicle's tables and speed profile** (built once a session from the vehicle's template, before any car of it is
  planted) are on the player's tyre too: the AI builds them with `phys_ai_plan_player` on, the tyre new and at its
  optimum (Phi 1) and dry, as the AI tyre's start from a factor of 1. Each car then builds its own every 5.5 + 2r s, as
  the game's, from its own tyre's state. Brake Help's profile (the human's aid) and the safety car's vehicle stay the
  AI tyre's.
- **What stays the stock design's**: the strength S (the track's `WorstAdjust` / `MidAdjust` / `BestAdjust` by the AI
  Driver Strength) multiplies the planned grip as it multiplies the AI tables; the vehicle's usage fractions
  (`AIPerfUsage`: Brake_Power 0.98 on the decelerations, Brake_Grip 0.9725 on A, Corner_Grip 0.97 on B and C, by
  default) and the game's 0.97 on D are applied on top, unchanged. The body is at the player's grip whatever the strength: below 1 the
  controller plans under what its car can do.
- **Not the AI's keys**: `AIGripMult` and the track's `AIDryGrip` / `AIWetGrip` act on nothing of such a car, body or
  plan.
- **The speed factor** `SpeedEffects[0]` (S0 / (S0 + V)) and the decelerations of the brakes and the engine
  (`phys_ai_brake_power`, no tyre) were already the same keys for both and are unchanged.

## What is not in it

- **The controller's other reads** answer as for a full-model car: wear and the player's slow quantities are the
  player's; what the controller reads of an object's last pass is given from the full model: the brake's ceiling
  (`phys_ai_brake_max`) from the player tyre's force ceiling, the engine's torque parts (`phys_ai_hold`) from the
  object's table at the engine's speed. The AI's own warm-up (`ai_theta`, which `~AI Weather Tyre Stops` weighs a
  compound's grip with), the brake glow (`phys_ai_discs`) and the mechanical damage level the controller reads to pit
  (`phys_ai_mech`) are not mapped from the full model yet.
- **New tyres between two builds**: the player's Phi is not reset at a tyre change (it follows from the next step), so
  the tables a stop builds at once carry the old tyres' Phi until the next build (5.5 + 2r s).
- **The replays and the re-simulation**: the model is not in the replay (as for the human's car); the re-simulation's
  copy (`physrp_names.h`) has the new names.
- **Per class**: all the AI cars or none, in this version.

## Cost

One car on the player's model costs about what the human's car costs. Measured (rfpc.exe under Wine on one PC,
headless, unthrottled, Brianza_JR, OWChallenge06, 3 AI cars, 2 workers, 60,000 frames, the journal's `perf drive:`
lines while the field raced): the AI's share of the steps 0.44 to 0.45 ms a frame of 1/60 s on, 0.13 to 0.15 ms off,
so about 0.10 ms per car per frame: 6 ms per car per second of race, some 17 µs per car per step of 1/360 s.
`prof phys:` counts 24 steps a frame (the human's 6 and 6 for each car: 360 Hz). Parked after the flag, the cars
cost nothing more than the AI object's (0.04 ms a frame, on and off). A field of a dozen cars fits a PC's frame; a full
field does not, and the Vita cannot carry one such car per step budget (the human's physics alone is 1.5 ms per step
on its Cortex-A9).

Memory: one `MbCar` per car, about 282 KB on the PC (185 KB in the Vita's float).

## Off: the game's, to the byte

With the choice at 0 (the default) no AI car is ever flagged, no model is made, and every new branch is false; the
human's model is the same object at the same address and every operation on it is the same. The port's choices line of
the journal gains `AI Player Physics=0`; nothing else of the log changes. The proof is the project's own: the physics
bench's 32 outputs identical in both precisions, and the smoke's `sim` lines identical with 0, 2 and 8 workers and in
the rain, against `main`.

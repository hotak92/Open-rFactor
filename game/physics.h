/* SPDX-License-Identifier: MPL-2.0 */
/* Copyright (c) 2026 retromodding90 and the Open-rFactor contributors */
/* The player's car's physics (physics*.c): the vehicle's files loaded, its upgrades, the track it drives on, the
   commands of a step and the state the rest of the game reads. */
#pragma once

#include <stddef.h>

#include "common.h"

typedef struct PhysInput {
    float steer;    /* -1 left .. 1 right */
    float throttle; /* 0..1 */
    float brake;    /* 0..1 */
    float handbrake; /* 0..1 */
    int shift;      /* +1 up, -1 down: a request of the port's test words, on the call's first step */
    int select_gear; /* 0 neutral, -1 reverse, PHYS_NO_GEAR to keep: likewise */
    /* The rest of the player's commands of a step as the game's input layer gives its step (spec_commandes 4.1); 0 for
       none (the AI cars and the harness clear the whole structure): clutch: the Clutch In pedal 0..1; shift_up,
       shift_down, neutral: Shift Up, Shift Down and Neutral held (the step makes its own requests from them,
       spec_commandes 4.2, 4.4); tc_override, launch: TC Override and Launch Control held; direct_on and direct: a
       direct gear asked for (-1 reverse, 0 neutral, 1..7; spec_commandes 4.3); neutral_bound: a control is assigned to
       Neutral; alt_neutral: Alternate Neutral Activation. */
    float clutch;
    unsigned char shift_up, shift_down, neutral, tc_override, launch;
    unsigned char direct_on, neutral_bound, alt_neutral;
    signed char direct;
    /* The steering comes from the pad's column (port choice ~Pad FFB Steering, padsteer.h): steer is the column's
       position, which the car's own torque already holds back at speed, so Speed Sensitive Steering does not scale it
       (and Opposite Lock, which only lets a counter-steer through that scale, has nothing left to do). 0: the game's. */
    unsigned char pad_column;
    /* The player's commands at each step of 1/360 s (stepin.c): when set, every step of the call asks pass() for its
       own (it fills the fields above from a copy of this structure), as the game's step asks its input layer. */
    void (*pass)(void *ctx, float h, struct PhysInput *out);
    void *pass_ctx;
    /* An AI car's engine cut before the call (a retiring car at its 5 s checks in a race): its engine speed goes to 0,
       where the AI engine stays (spec_ai_physics 12). */
    unsigned char ai_engine_cut;
    /* An AI car's first gear from neutral asked in a race in the second after the green: the change's timer 0.22 + 0.03
       nu instead of the upshift time, nu drawn by the controller on the steps' thread at the request, as the game draws
       it (ai.c; the passes draw nothing). 0: none. */
    float ai_first_timer;
} PhysInput;

#define PHYS_NO_GEAR (-99)

/* The forward gears a car can have (its HDV's ForwardGears). The game's tables stop at the seventh gear and an HDV that
   asks for more breaks its eighth (spec_transmission_joueur 2.5); the engine's tables hold this many, a permanent
   extension of the engine wanted by the maintainer (manual, "More than seven forward gears (an extension of the
   engine)"). The bound is the replay's: a car's state message carries 8 + its gear in its subtype, inside the game's
   range of the car states, 7 to 48 (spec_replay 3.4). */
#define PHYS_GEARS_MAX 40

/* One garage adjustment: value = base + step * setting, setting in [0, count). dbase and dstep are the same range as
   the file writes it, in double: the garage's texts are printed from them (spec_garage_moniteur 2.2). */
typedef struct PhysSetting {
    char key[40];
    float base, step;
    int count;
    int setting;
    double dbase, dstep;
} PhysSetting;

/* Reads the vehicle's HDV, engine, gear and tyre files; wheel geometry comes from the loaded car model. The HDV is
   merged with the HDV= lines of its upgrade levels (spec_physique_inventaire 3.3): the player's installed levels
   (phys_set_upgrades), then the track's TrackConfig*.ini entry (phys_set_track). */
int phys_load(const char *veh_path);
/* The GDB of the track being loaded, before phys_load and the AI vehicles: TrackName picks the upgrade levels of the
   vehicle folder's TrackConfig*.ini, RestrictorPlate (true, yes or 1) the HDV's RestrictorPlate= engine. "" or 0:
   no track. */
void phys_set_track(const char *gdb_path);
/* The player's installed level of each upgrade type, by type name, for the next phys_load (a type not given is
   level 0). AI cars take their VEH's AIUpgradeClass. */
void phys_set_upgrades(const char *const *types, const int *levels, int n);
/* A replayed vehicle's upgrade code (8 bytes, its replay's entry; spec_physique_inventaire 3.5): the vehicle of that VEH
   and driver (ai: an AI's, else the player's) takes the levels it gives instead of the installed ones or its
   AIUpgradeClass, then the track's configuration, in every reading (HDV, cockpit info, sounds, the race model's GEN).
   The first code of a VEH and driver is kept; veh_path 0 forgets them all. */
void phys_set_upgrade_code(const char *veh_path, int ai, const unsigned char *code);
/* The readings of one AI car (its physics, its body, its cockpit info, its sounds) between these two calls take code
   (its replay entry's 8 bytes) as its levels' base list, or its AIUpgradeClass when code is 0, whatever the codes given
   by VEH (phys_set_upgrade_code): two AI cars of one VEH each with its own. Main thread (or the thread waiting on it). */
void phys_ai_code_begin(const unsigned char *code);
void phys_ai_code_end(void);
/* The level of each upgrade type of a vehicle as a session's load takes them (the list its HDV is merged with): the
   types' names (valid until the next call) and levels; returns their count. Main thread. */
int phys_veh_levels(const char *veh_path, int ai, const char **types, int *levels, int cap);
/* A vehicle definition's levels as the upgrade code (8 bytes; def 0 the player's, else phys_state_def's): what a
   replay's entry records. 0 (and a code of zeros) for no definition. */
int phys_def_upgrade_code(int def, unsigned char *code);
/* The car's inner state a driver swap hands over (spec_multijoueur 6.2: the game's 120 bytes, packed on the driver's
   machine, put back on the co-driver's): each wheel's detached and burst flags, its bends' sum in the game's unit (rad
   x 18 / pi; -1 none on the way in), its tread zones and carcass (K), its tread left, its disc's temperature (K),
   thickness and breaking thickness (m); the fuel (l), the aero damage's additions (the front wing's lift and drag, the
   body's, the diffuser's, the rear wing's lift and drag) and the engine's life (s). The player's car (its full
   model). */
typedef struct PhysInner {
    int off[4], flat[4];
    float bend[4];
    float tread[4][3], carcass[4], wear[4], brake_temp[4], disc[4], disc_fail[4];
    float fuel;
    float aero[7];
    double life;
} PhysInner;
int phys_inner_get(PhysInner *out);
/* The same of the loaded AI body (step 5: the server's field cars for its backup); 0 not an AI body. */
int phys_ai_inner_get(PhysInner *out);
/* The co-driver takes the car in motion (spec_multijoueur 6.2): the full model posed where his machine shows the car
   (the remote car's origin, axes and velocity), every body given that velocity and no spin, each wheel at its rolling
   speed, the gear by the game's rule (pose_moving); then the inner state put back (in may be 0). 1 done. */
int phys_take_moving(const float pos[3], const float rot[9], const float vel[3], const PhysInner *in);
/* A car shown from another machine and driven here from now (step 5, the port's: the server's migration, a departed
   driver's car the AI holds): the loaded AI body keeps the pose and velocities its states gave it, its wheels roll at its
   forward speed, the gear given is engaged (-1..its gears) and its engine turns at that gear's speed, its idle at least;
   then the inner state put back (in may be 0). 1 done, 0 not an AI body. */
int phys_ai_resume_moving(int gear, const PhysInner *in);
/* The multiplayer's penalty mass (/setmass, spec_multijoueur 4.3), kg 0..255, on the car in use (the player's, player
   1, or the AI state phys_state_use gave): the player's in its tank with the aids' weight penalties, an AI object's in
   its mass; its contacts' mass with it. 0 off line. Main thread, between the frames' steps. */
void phys_set_ballast(float kg, int player);
float phys_ballast(void);
const char *phys_status(void);
/* What the last reading of the player's vehicle could not take from its files, or took from a fallback of the port
   ("; " between notes, empty when none): the harness inventory and the log. */
const char *phys_load_notes(void);
/* The player's vehicle as its last load merged its HDV with its upgrade levels, for the log: each type with its level,
   the HDV= lines added, the upgrade code, the engine's largest power and torque, the mass. */
const char *phys_upgrade_note(void);
/* A line for the log on the collision feelers of a vehicle definition (0 the player's, else phys_state_def's): how many
   of the game's 13 its HDV gave and how many were generated from its race model (spec_contact 3.1); a car left with
   none says so. Refreshed at each load and setup change. */
const char *phys_def_feelers_note(int def);
/* The same in numbers: the feelers set (13 when the HDV or the model gives them all), those read from the HDV, those
   generated, the top rear ones on the rear wing, and whether a race model was there to generate from. */
int phys_def_feelers(int def, int *read, int *generated, int *on_wing, int *model);
void phys_place(const float pos[3], float yaw);
/* AIW poses (garage, grid, pit): the point on the position is the body's front (front_z, from the model)
   on the CG axis, as in rFactor; the origin goes behind it and the car sits on the ground under its wheels. */
void phys_place_aiw(const float pos[3], float yaw, float front_z);
/* That point in the model frame: q[0] = x, q[1] = z. */
void phys_aiw_q(float front_z, float q[2]);
/* The player's car over dt in steps of 1/360 s, each one integration by the game's midpoint method
   (spec_integrateur): the commands of the call read at every step, two evaluations of the efforts, a trial done again
   shorter once when its efforts moved too much; the slow quantities (fuel, temperatures, wear, brakes) after each
   step. */
void phys_step(const PhysInput *in, float dt);
/* One AI tick (dt = 1/40 s) in passes passes: AIMinPassesPerTick, one more while the car is rotating past
   AIRotationThreshold (at most 10). A car marked by phys_ai_launch runs rFactor's own AI physics, read from
   the same HDV, TBC and setup: wheel angle = steer x the top of SteerLockRange at once, one contact point
   under each hub (AI spring in series with the tyre, AI damper and bars), the AI tyre, engine locked to the
   driven wheels in gear, all forces at the contacts, AITorqueStab, AIDownforceZArm/Bias. Walls, other cars,
   damage, fuel and the engine state are the player's routines. Any other car gets the player's solver
   with the steer fraction taken as a fraction of the lock. */
void phys_step_ai(const PhysInput *in, float dt, int passes);
/* Stage E, the AI cars' passes on several threads (port; PORTING "Simulation spread over several threads"). An AI call
   is its passes, then its collision pass (which meets the other cars) and its end. phys_ai_ahead runs the passes of
   phys_step_ai(in, dt, passes) on a car's saved state buf (phys_state_save), which it changes: only buf and out are
   written, nothing of the module (the ground through the queries given, which must give track_surface's and
   track_ground's answers and write nothing: track_surface_mt, track_ground_mt), so several cars may run at once on
   several threads. Returns 0 when this car's
   call cannot be split (not an AI body, nothing loaded): nothing is changed and the steps' thread runs phys_step_ai. phys_step_ai_after(buf, in, dt, out), on the steps' thread, makes
   that car the loaded one and finishes the call (collision pass, end, the wake, rivals and waypoint used up): the
   loaded car and the module are then exactly as after phys_step_ai(in, dt, passes) on the car before its passes, with
   the same wake, rivals and waypoint given. */
typedef struct PhysAiAhead {
    int ok;
    int backfire;   /* the call's backfire event, raised by its gear request */
    float v0[3];    /* the body's velocity before the passes */
} PhysAiAhead;
struct TrackTerrain;
typedef int (*PhysGround)(float x, float z, float y_hint, float *y, float normal[3], const struct TrackTerrain **terrain);
/* The wheels' ground probe (track_ground's question and answer: track_ground_mt on a worker). */
typedef int (*PhysWheelGround)(float x, float y, float z, float up, int *tri, float *y_out, float normal[3],
                               const struct TrackTerrain **terrain);
int phys_ai_ahead(void *buf, const PhysInput *in, float dt, int passes, const float wake[3], PhysGround ground,
                  PhysWheelGround wheel_ground, PhysAiAhead *out);
void phys_step_ai_after(const void *buf, const PhysInput *in, float dt, const PhysAiAhead *ahead);

/* ---------- AI cars on the player's model (docs/AI_PLAYER_PHYSICS.md, port choice ~AI Player Physics) ----------
   With the choice on, an AI car is a car of the player's kind that is not the human's (Car.ai_full): the player's step
   of 1/360 s on a model of its own (physics_multibody.c mb_of). The engine runs a car's steps where it ran its AI
   object, in the stock AI's pass of 1/40 s (9 steps a call), the call split as an AI body's for the game's general
   pass (phys_step_ai_move, then phys_ai_pass: both take it). Off (the default), no car is ever made one and nothing
   below runs. phys_full_wanted: the choice (0 on the Vita whatever its value). */
int phys_full_wanted(void);
/* The loaded car, a vehicle's template just loaded (not an AI body), becomes one on the player's model: its model is
   made and built from its definition and setup (mb_setup), and the AI's constants its controller reads are set with
   its launch draws (u, nu: as phys_ai_launch). 0 when the PM gives no car the model can run: nothing is kept, and the
   caller makes the car an AI copy as before (phys_ai_launch). Between steps only (the build's scratch is not
   reentrant). */
int phys_full_make(float u, float nu);
/* The model of a car's saved state (phys_state_save's buffer) is given back: the state goes away (ai_reset, a car
   planted again). A state without one, or 0: nothing. */
void phys_full_free(void *car);
/* The model's id of a car's saved state: above 1 for a car on the player's model (unique among the live ones; a
   model's slot takes another id at each of its next 2047 uses), else 0. The id the step hook below is given. */
int phys_full_id(const void *car);
/* One line for the journal: the cars made, the models made and freed since the start, and the first PM refused; 0
   (nothing written) while no model was ever made, the choice off. */
int phys_full_note(char *out, size_t cap);
/* The hook of an external driver at each step of 1/360 s of every car on the player's model, on the steps' thread, the
   car loaded (the phys_* readers of the loaded car read it). before: the controls of this step, given a copy of the
   call's commands to change (steer -1..1 of the AI's lock, throttle and brake 0..1, handbrake; the rest as the call's);
   after: the step done, a read-only moment (nothing of the car may be written). id: the car's model id
   (phys_full_id); t: the car's physics clock in seconds (before: at the step's start; after: at its end), 1/360 s
   further at each step and still while the car takes none, its zero the car's own: the hook is called once a step,
   whatever the call the step falls in. The car is mid-call at both: its CG is its body's. The hook allocates nothing,
   draws nothing and keeps to the car it is given: the simulation stays the same byte for byte whatever the thread
   count. 0 clears it; without a hook (the default) nothing is called and nothing changes. */
/* What the external driver takes over for a car (PhysStepHook.aids): the aids of an AI car on the player's model step
   aside for it. CMD: the car's commands are the driver's (the step reads its copy as the player's commands, the clutch
   pedal and the direct gear among them). GEAR: it asks the gears (the automatic box, Auto Lift and Auto Blip step
   aside; the auto clutch stays, the driver doing its own rev-match through the throttle), and they are its alone: the
   stock controller's gear request of the call is not given while it holds them, a gear of its own that it asks again
   included. CLUTCH: it works the clutch too (the auto clutch steps aside as well). 0: the car keeps the aids of an AI
   car on the player's model. */
#define PHYS_TAKE_CMD 1
#define PHYS_TAKE_GEAR 2
#define PHYS_TAKE_CLUTCH 4
typedef struct PhysStepHook {
    void (*before)(void *ctx, int id, PhysInput *in, double t);
    void (*after)(void *ctx, int id, double t);
    void *ctx;
    /* What the driver takes over for a car (PHYS_TAKE_*), asked at its call's start (the aid levels) and at each step
       (the command path: the commands, and the gearbox's aids, so that a latch that changes or goes within a call is
       the step's at once): the latch of its last answer. 0 when the car is not the driver's. NULL: no driver takes any
       (the default hook, the steps received only). */
    int (*aids)(void *ctx, int id);
} PhysStepHook;
void phys_set_step_hook(const PhysStepHook *hook);
/* The player's tyres on two threads (port; PORTING "Cost of the simulation"): at each evaluation of the player's
   multibody car the rear tyres (wheels 2 and 3, contact and forces) go to a steps' worker while the steps' thread does
   the front ones. Each wheel writes only its own state and its wheel body; the counters and the rims' spark requests of
   each thread are summed after the four; the worker's ground probes write nothing (ground, ground_any: track_ground_mt
   and track_ground_any_mt, the same answers). The same result to the bit as one thread. The lanes: the steps' workers
   (simthread.h: open a cycle, give a piece, wait for it with the cycle open, close; spin: no nap meanwhile); 0 or no
   worker: one thread. mode (~Player Tyre Threads): 0 one thread, 1 two, -1 the faster as measured (A/B of the first
   evaluations of each car loaded, written in "prof phys:"). Not set (the harness): one thread. */
typedef struct PhysTyreLanes {
    int (*workers)(void);
    void (*open)(void);
    void (*push)(int seq, void (*fn)(void *arg, int item, int lane), void *arg, int item);
    void (*wait)(void);
    void (*close)(void);
    void (*spin)(int on);
    PhysWheelGround ground;
    int (*ground_any)(float x, float y, float z, float up, int *tri, float *y_out, const struct TrackTerrain **terrain);
} PhysTyreLanes;
void phys_set_tyre_lanes(const PhysTyreLanes *lanes, int mode);
/* The fuel (litres) and the body's spin in its own axes (phys_probe's local_rot) of a saved state. */
float phys_state_fuel(const void *buf);
/* The live C_L' of an AI car's saved state (phys_ai_lift_now of that car). */
float phys_state_lift(const void *buf);
/* The AI tyres' demand u of the last pass (phys_wheel_use) of a saved state, or of the loaded car with buf 0. */
void phys_state_tyre_use(const void *buf, float out[4]);
void phys_state_local_spin(const void *buf, float out[3]);
/* Bytes of one car. phys_state_save / phys_state_load swap that car with the live one. */
int phys_state_bytes(void);
void phys_state_save(void *buf);
void phys_state_load(const void *buf);
/* The loaded car without a copy (port; PORTING "Cost of the simulation"): buf itself becomes the live car, so that a
   phys_state_save(buf) after it has nothing to copy. The same result as phys_state_load(buf) as long as the caller
   saves buf again after its last change of the live car and reads buf itself only through the live car meanwhile: the
   AI's tick. phys_state_release puts the live car back in the module's own place (its content kept: one copy, only if a
   buffer is still in use). phys_state_check(1) checks each use (a test word): a buffer changed after its last save is
   counted and named in the "prof ai:" line (it would have been dropped by phys_state_load). */
void phys_state_use(void *buf);
void phys_state_release(void);
void phys_state_check(int on);
int phys_state_check_line(char *out, int cap);
/* Vehicle definition of a saved state (0 the player's). A session holds at most PHYS_DEF_MAX of them: the player's and
   one for every other car of the game's slots (spec_nombre_adversaires 1). */
#define PHYS_DEF_MAX (GAME_SLOTS + 1)
int phys_state_def(const void *buf);
/* Another vehicle for an AI car: its own files and the wheels of its model (spin body), default setup. Writes the
   settled car to car_out (phys_state_bytes); the current car stays. 0 when the vehicle cannot be read. */
int phys_def_load(const char *veh_path, int body, void *car_out);
/* The same with an AI car's setup file, read over the HDV's setup; 0 or "" keeps the HDV's. One definition per HDV,
   upgrade levels and setup file. */
int phys_def_load_setup(const char *veh_path, const char *setup, int body, void *car_out);
/* 1 when the .veh uses the same HDV as the player's car, with the same upgrade levels for an AI car of it. */
int phys_same_vehicle(const char *veh_path);
/* Drop the AI vehicle definitions (a new field). */
void phys_defs_clear(void);
/* Feeler box and CG of the current car, car space. 0 without feelers. */
int phys_box(float lo[3], float hi[3], float cg[3]);
/* Zero linear and angular velocity. Used to hold a car that must not cross a closed pit exit. */
void phys_halt(void);
/* rot is column-major: car axes (+x left, +y up, +z rear) in world space. */
void phys_pose(float pos[3], float rot[9]);
/* The player's car under the AI: its model drawn that far (car space) behind the frame of phys_pose (the full model's
   whole-car CG less the AI object's CG); 0 for any other car. */
void phys_player_shift(float d[3]);
/* The trigger instances (track.h TRIGGER_* bits) the loaded car's last collision pass cut with its segments, S to each
   feeler's end (spec_collisions_joueur 26); *met: those of them the pass before did not cut (the line met). And the
   lines met by its passes since the last call of phys_trigger_take (then cleared), with, for each line's first meeting
   (by TRIGGER_* bit k, arrays of TRIGGER_N), the time into its call of that pass (tin[k]) and the part of the pass's
   tick before the line (part[k]: the scoring's crossing is the step instant less it). phys_trigger_part: that part for
   a line of the last pass's *met. phys_set_pass_front: the body's front (the model's front_z) of the car whose passes
   follow, its point R in that part. */
int phys_trigger_bits(int *met);
int phys_trigger_take(double *tin, double *part);
double phys_trigger_part(int bit);
void phys_set_pass_front(float front_z);
/* Live car: origin, axes and world velocity. The player's velocity is its 40 Hz state's (spec_collisions_joueur 9): the
   body's plus what the collision impulses given to it still owe over the steps to come. */
void phys_body(float pos[3], float rot[9], float vel[3]);
/* Other cars the next collision pass meets (spec_contact 16). A rival is struck through its collision hull (the CollTarget
   triangles of its race model's root, spin_body_hull): phys_state_rival fills what the pass needs from the car's saved
   state (full set). A rival without it (full 0) or whose vehicle has no hull cannot be struck, as in the game. Empty
   disables it. The wall test does not call this, so a run with no rivals is the wall run. */
typedef struct PhysRival {
    float pos[3];
    float rot[9];
    float vel[3];
    int id; /* the caller's id, given back in phys_take_reactions and to the contact hook */
    /* The car's own feeler box and CG in its frame (phys_box), when box is set: the objects' and the port's tools. */
    float lo[3], hi[3], cg[3];
    int box;
    int fixed; /* the safety car: it takes nothing (spec_contact 16.7, 16.8); its mass still shares the depth */
    /* A multiplayer remote car (spec_contact 6.2): the normal impulse with it cut by this share, min(1, |t_A - t_B| /
       Collision Fade Thresh) of its state's age (0: the whole impulse, every car off line). */
    float fade_cut;
    float mass; /* kg, the 40 Hz state's (Mass + 0.5 + penalties + fuel, spec_contact 16.6) */
    /* Set by phys_state_rival: */
    int full;
    float avel[3];         /* world */
    float inertia[3];      /* the HDV's principal moments, car axes */
    int def;               /* its vehicle definition: the hull */
    float hull_o[3];       /* the hull's (the model's) origin from pos, car axes */
    float rmax;            /* its farthest feeler from the CG: its radius in the game's grid is rmax + 0.1 m */
    float wc[4][3], wr[4]; /* wheel centres from pos (car axes) and radii */
    float wspin[4];        /* wheel spins, rad/s, > 0 rolls forward */
    unsigned won;          /* wheels present, bit i */
    /* Set by the caller: */
    int grid;    /* its key in the search grid (objects.c objects_car_enter: 0 the player's car, 1 the safety car, 2 + i
                    the AI car i); -1 none (the harness: the pass meets the rivals in their order) */
    int field;   /* in the field's list (wheel against wheel, spec_contact 16.4); 0 for the safety car */
    void *state; /* its saved state (phys_state_save's buffer, the loaded car's never): the pass gives it its share at
                    once (impulse, damage, last impact, depth); 0 leaves the impulse owed (phys_take_reactions) */
} PhysRival;
void phys_set_rivals(const PhysRival *r, int n);
/* The rival part of a saved state (0: the loaded car): pose, the 40 Hz state's velocities and mass, HDV inertia,
   vehicle, hull origin, wheels; full = 1. id, fixed, field and state are left to the caller. */
void phys_state_rival(const void *buf, PhysRival *r);
/* The car about to run its collision pass: its caller id (given to the contact hook) and whether it is the safety car
   (fixed: it takes nothing from a car record, its records push the other car with its K alone, spec_contact 16.7).
   Used up by the next pass. */
void phys_set_pass_self(int id, int fixed);
/* Called for each AI car (id: phys_set_pass_self's for the car of the pass, PhysRival.id for the other) that takes an
   impulse from a car record (spec_contact 16.9), before that record's damage: the contact point's z in its axes (> 0
   behind) and its mechanical state (0 sound, 1 must pit, 2 out): the caller's reaction. */
void phys_set_contact_hook(void (*hook)(int id, float z_local, int mech));
/* The game's general collision pass at the player's 9th step (spec_contact 16.1): when set, the player's step calls it
   (with the time into the call, s) instead of running its own pass; it returns 0 to let the step run its own pass.
   Inside, phys_player_pass runs the player's pass on the loaded car. */
void phys_set_general_pass(int (*hook)(float t_into_call));
void phys_player_pass(void);
/* Player steps run since the last call (the general pass's clock). */
int phys_take_player_steps(void);
/* The loaded car's last impact (spec_contact 16.7, the game's telemetry): its age (s, -1 none), size (N s, negative when
   the car was the one struck) and point (car axes from the CG). */
void phys_last_impact(float *age, float *j, float pt[3]);
/* The loaded car's strongest record of its collision passes since the last call (its hit sound, spec_contact 16.10):
   its size (N s), what it hit (TERRAIN_SOUND_*) and its point (car space). 0 and nothing when there was none. */
int phys_take_hit(float *j, int *surface, float pt[3]);
/* The AI cars' collision pass (spec_annexes_physique 9): at the end of each phys_step_ai of an AI car, against the
   rivals given (the caller gives the other AI cars only on the ticks of AI to AI Collision Rate, the player at every
   tick) and the track when the car's filter allows it: moved 3 cm since its last test, and 3 wheels on a surface under
   0.985 grip, or a feeler within 10 cm of a collision width of the AIW (wp_dwidth), or past the nearest waypoint's
   neighbour. phys_set_ai_track gives the nearest waypoint of the car about to step: wp_pos, the unit perpendicular
   (towards the right), the smallest left and right collision widths of it and its two neighbours, their positions
   (on = 0: no waypoint, the track is tested); spared: the AI cars take no damage (recon and formation laps). The rivals
   and the waypoint are used up by the next phys_step_ai. */
typedef struct PhysAiTrack {
    int on;
    float wp[3], perp[3];
    float coll_l, coll_r;
    float prev[3], next[3];
    int has_prev, has_next;
} PhysAiTrack;
void phys_set_ai_track(const PhysAiTrack *t, int spared);
/* phys_step_ai in two parts, for the game's general pass (spec_contact 16.1): phys_step_ai_move integrates the loaded
   AI car without its collision pass (what its call leaves for the pass in out); phys_ai_pass then runs that pass and
   the end of the call on the loaded car (its state as phys_step_ai_move or phys_ai_ahead left it). phys_step_ai_move
   returns 0 for a car not on the AI's model (phys_step_ai then). */
int phys_step_ai_move(const PhysInput *in, float dt, int passes, PhysAiAhead *out);
void phys_ai_pass(const PhysInput *in, float dt, const PhysAiAhead *ahead);
/* Effects only (spec_effets_restants 1.2): the sides of the bottom's sparks the car's passes asked for, drawn from the
   game's generator on the steps' thread right after those passes, where the game draws them (its passes): the loaded car
   (buf 0) or a saved state (the passes run ahead, phys_ai_ahead). In the general pass, at each car's turn of the loop of
   the passes; phys_ai_pass draws any left. */
void phys_ai_bottom_sides(void *buf);
/* The loaded AI copy would take a first gear now as a change from neutral (box free, no change running, neutral
   engaged, first not already asked): the case where the game may draw the green's timer (PhysInput.ai_first_timer). */
int phys_ai_first_gear_ready(void);
/* The AI cars' passes since the last call: passes, those that tested the track, contact records, time (us; 0 in the
   harness). */
void phys_ai_coll_stats(int *passes, int *tests, int *records, unsigned *us);
/* The loaded AI car's own counts since it was built: its passes that tested the track, its contact records. */
void phys_ai_coll_count(int *tests, int *records);
/* Impulses a car contact gave the other cars during the last steps, summed per rival id (world N s at a
   world point), and the translation of their share of the depth (world m: a remote car of the multiplayer, whose
   state is not here, spec_contact 9). The list is cleared by the call. */
typedef struct PhysReaction {
    int id;
    float impulse[3];
    float point[3];
    float move[3];
} PhysReaction;
int phys_take_reactions(PhysReaction *out, int cap);
/* Drafting (spec_annexes_physique 4, spec_aero_joueur 10). phys_set_drafting: the series' Drafting{} (rFm) before the
   vehicles are loaded (bit k of mask: v[k] given; the HDV's [BODYAERO] keys win over it). phys_wake: eight times a
   second (every 45 steps of 1/360 s), every car on the track: its CG, z axis (rearwards), velocity and acceleration
   (world), its vehicle (phys_state_def, -1 leaves no wake); fills each car's samples of the others' wakes 1 m ahead (A)
   and 1 m behind (B) of its CG, the air speed (world, m/s) they give. phys_set_wake gives them to the loaded car (the
   player's aero turns them into car axes at each evaluation); phys_set_ai_wake gives an AI car their mean, which its
   aero takes off its speed (drag and downforce) in the next phys_step_ai. phys_accel: the loaded car's acceleration
   (world) at its last evaluation (the player's multibody body: its efforts with the links' reactions over its mass; an
   AI car: its last pass), as the game keeps it for the wakes. phys_draft_point: the loaded car's point for the wakes
   (world): the player's multibody car at its whole CG aimed at by the placement (body CG + R o), another car at its CG.
   It is also the car's place, the 40 Hz object's position (+0x2898) that every reader of a vehicle's place takes (the
   AI's pack, the lap distances, the flags, the steward; spec_controle_ia 10.1). phys_place_offset: that point in the
   loaded car's axes from its origin (pos + R l). */
void phys_draft_point(float x[3]);
void phys_place_offset(float l[3]);
/* One car of phys_wake (every car of the session that leaves or meets a wake: the player's, the safety car, the field). */
typedef struct PhysWakeCar {
    float cg[3], z[3], vel[3], acc[3];
    int def;
    float wake[2][3];
} PhysWakeCar;
void phys_set_drafting(const float v[7], unsigned mask);
void phys_wake(PhysWakeCar *cars, int n);
void phys_set_wake(const float a[3], const float b[3]);
void phys_set_ai_wake(const float w[3]);
void phys_accel(float a[3]);
/* The game's two shared draw tables (u, nu) and their byte counter (the effects', particles_shared_tables): the physics
   draws there as the game does (damage, parts thrown, failures, starter delay, misfires). Without them (the harness)
   it makes its own the same way. */
void phys_set_shared_tables(const float *u, const float *nu, unsigned char *count);
/* Give the loaded car an impulse at a world point. An AI car takes it in its velocity and spin, and the damage of that
   impulse. The player's car (spec_contact 8.4, spec_collisions_joueur 9) takes it as a force 40 J at the point
   for the next 9 steps of 1/360 s, and the damage of that one impulse at once. */
void phys_apply_impulse(const float impulse[3], const float point[3]);

/* The track's side of the player's collision pass (spec_collisions_joueur 3, 5), implemented in track.c: the n segments
   from s to ends[k] against every triangle of the scene's CollTarget meshes, road and kerbs as well as walls, whatever
   their slope. One-sided: a segment cuts a face when s is in front of it and the end behind it; the normal is the
   face's own, never turned. One cut per segment, the nearest to s. Fills hits[k] of each segment cut (t along
   s -> ends[k], the face's unit normal, its material) and returns the mask of the segments cut (bit k). */
struct TrackTerrain;
typedef struct PhysFeelerHit {
    float t;
    float n[3];
    const struct TrackTerrain *terrain;
} PhysFeelerHit;
int track_feelers(const float s[3], const float (*ends)[3], int n, PhysFeelerHit *hits);
/* The same query in the game's order (spec_collisions_joueur 25; track_ground.c track_feelers_game): the cut kept for a
   segment is the last one the game meets (its search grid's cells, the scene's instances, their meshes and triangles),
   with the query's centre p (the CG) and radius rq (max(|S - p|, R_max)). Set by the session; the harness keeps
   track_feelers. */
typedef int (*PhysTrackQuery)(const float p[3], float rq, const float s[3], const float (*ends)[3], int n, PhysFeelerHit *hits);
void phys_set_track_query(PhysTrackQuery q);
int track_feelers_game(const float p[3], float rq, const float s[3], const float (*ends)[3], int n, PhysFeelerHit *hits);
/* Free objects (cones, posts, signs, the cars' parts: spec_circuits 4; spec_collisions_joueur 12, 25), met by every car's
   collision pass (the player's, the AI's, the safety car's) through these calls, set by the session (objects.c), 0 for
   none (the harness). The pass meets the cars and the objects in the order of the game's search grid (candidates: the
   entries of the query's square, objects as their id, cars as -2 - their grid key), then the track:
   - a car: its hull (spec_contact 16.2), the feeler kept as the last cut;
   - a sign: the feelers' segments against its triangles (cut: from s + 0.025 s of the sign's speed), the feeler kept as
     the last cut; its record is built with the others, from the sign's body (body: its pose, speeds, mass, inertia);
   - a cone, post, wheel, wing or part: its vertices in the car's box (vertex), a record at once, before the feelers'.
   n is the normal the car is pushed along, j and e the impulse the car takes, share the part of the depth the car is
   moved. react gives each object its side once the sharing is done (j and delta shared). advance and pass: the
   objects' own 40 Hz pass around the player's collision pass when the game's general pass does not run it (no field),
   at t_into_call into the call. */
#define PHYS_OBJ_RECS 16
#define PHYS_OBJ_SIGN 2 /* objects.h OBJ_SIGN */
typedef struct PhysObjCar {
    float cg[3], rot[9];   /* CG in the world, car axes (column-major) */
    float vel[3], avel[3]; /* world */
    float mass;
    float inertia[3];      /* principal, car axes; 0 leaves out the rotational term */
    float lo[3], hi[3];    /* feeler box from the CG, car axes */
    float rmax;            /* farthest feeler from the CG */
    /* The feelers' segments: from s to ends[k] (feeler number feeler[k]). n = 0: none. */
    const float *s;
    const float (*ends)[3];
    const int *feeler;
    int n;
} PhysObjCar;
typedef struct PhysObjContact {
    int obj, feeler;       /* the object (objects.c), the feeler (-1 for a cone, a post...) */
    int kind;              /* its type (objects.h OBJ_*) */
    float c[3], n[3];      /* contact point and normal, world */
    float delta, j, e[3];  /* depth, impulse size and direction */
    float fric, slide, share, meff, vn;
} PhysObjContact;
typedef struct PhysObjBody {
    float pos[3], rot[9], vel[3], avel[3];
    float mass, inertia[3];
} PhysObjBody;
typedef struct PhysObjects {
    int (*candidates)(int self, const float p[3], float rq, int *out, int cap);
    int (*kind)(int obj);
    int (*body)(int obj, PhysObjBody *b);
    unsigned (*cut)(const PhysObjCar *car, int obj, float (*hp)[3], float (*hn)[3]);
    int (*vertex)(const PhysObjCar *car, int obj, PhysObjContact *out);
    void (*react)(const PhysObjContact *c, float j, float delta);
    /* A piece knocked off a car by the damage of a record: the car's grid key, the piece (objects.h OBJ_WHEEL with the
       wheel, OBJ_WING 0 front 1 rear, OBJ_PART n), its damage file values (mass, inertia, spring, damper, friction) and
       its launch (origin, axes column-major, velocity, spin; world). The object joins the awake list at once: the
       passes still to come meet it. */
    void (*launch)(int car, int type, int index, const float coll[7], const float pos[3], const float rot[9], const float vel[3],
                   const float spin[3]);
} PhysObjects;
void phys_set_objects(const PhysObjects *objects);
/* The grid key of the car about to run its pass (PhysRival.grid's): it does not meet itself. Used up by the pass. */
void phys_set_pass_grid(int key);
/* The objects' own pass around the player's collision pass when no general pass runs (no field): before it, after it,
   with the time into the call (s). Set by the session. */
void phys_set_objects_tick(void (*advance)(float t_into_call), void (*pass)(float t_into_call));

/* CrashRecovery of the loaded car, player or AI (spec_replacements 2; spec_collisions_joueur 14.1, spec_tick 4.8).
   phys_wheel_surface: wheels on the car and how many of them have no ground triangle under them (not: off the ground);
   an AI wheel's is the triangle of its last ground probe (spec_ia_pneus 3.8).
   phys_pose_angles: the game's angles of the pose (pitch, yaw, roll, rad). phys_recover: the car stopped, neutral asked
   for, moved rigidly to the origin pos with those angles, not set on the ground; engine, tyres, brakes, fuel, damage
   kept. phys_recover_upright: heading kept, pitch and roll 0, turned about the placement point R (front_z: the model's
   front, spin_front_z). phys_vehicle_removed: Vehicle Removal's mark (mechanical state 2, engine smoke out). */
void phys_wheel_surface(int *attached, int *none);
void phys_pose_angles(float ang[3]);
void phys_recover(const float pos[3], const float ang[3]);
/* The loaded car moving at v (m/s) along its nose, no spin, its wheels rolling (the rolling start's skip). */
void phys_set_forward_speed(float v);
void phys_recover_upright(float front_z);
void phys_vehicle_removed(void);
/* The point the game places a car by (R, spec_placement 3.3) in the world, front_z the model's front; and the origin that
   puts R on p with the game's angles ang (no setting on the ground). */
void phys_ref_point(float front_z, float out[3]);
void phys_origin_for(float front_z, const float p[3], const float ang[3], float origin[3]);
/* The loaded car's CG in the world (the player's: its body's). */
void phys_cg_world(float out[3]);
/* What the drawing carries the loaded car's pose by between its states: the velocity of its origin (the player's: its
   body's, as the game takes it) and its spin, world. Reads only. */
void phys_shown_motion(float v[3], float w[3]);
/* A remote car's shown motion set on the loaded car (multiplayer; nothing stepped): origin, axes, CG velocity, world
   angular velocity. */
void phys_set_motion(const float pos[3], const float rot[9], const float vel[3], const float avel[3]);
/* The player's collision passes since the last call: passes, contact records, the strongest impulse (N s) and the
   time spent in them (microseconds; 0 in the harness). */
void phys_coll_stats(int *passes, int *records, float *j_max, unsigned *us);
/* Port tool: the "prof phys:" line, the player's physics per frame since the last call (means over frames), part by
   part; the totals are reset. */
void phys_prof_line(char *out, size_t cap, int frames);
/* Port tool: phys_state_load / save calls, the AI cars' collision passes and their time (us) since the last call. */
void phys_prof_copies(unsigned *copies, unsigned *aic_passes, unsigned *aic_us);
/* Per wheel (LF, RF, LR, RR): steer angle, roll angle and hub offset from the modelled position, in car space. */
void phys_wheels(float steer[4], float roll[4], float offset[4][3]);
/* The loaded car's road wheels' steer angles, per wheel as phys_wheels gives them, read only: nothing is taken into
   the car, so that a reader between two steps of the player's full model (the AI's plugin point, ai_plugin.c) changes
   nothing. */
void phys_steer_angles(float steer[4]);
/* On the full physics (the multibody): each wheel's axle (its body's x axis) and its carrier's up axis (spindle, or the
   axle), car space, as the game draws the wheels and pulls the suspensions; 0 otherwise. */
int phys_wheel_axes(float axle[4][3], float up[4][3]);
float phys_speed(void);
float phys_rpm(void);
float phys_rev_limit(void);
float phys_rev_logic(void); /* RevLimitLogic, rpm */
/* The session's weather (spec_annexes_physique 6.9), given before each phys_step (race.c, from weather.c): air and
   track (deg C: engines, brakes, the player's tyres, the AI's engines), the rain h (0..1: the tyres' heat exchanges),
   the wetnesses on and off the path (0..1) and the lateral table (wetness at 0, 0.25 .. 3.75 m from the dry line, for
   the player's wheels; all w_on when w_on = w_off); w_on is also the AI's wet grip. The start values of a placement
   take the air given last. Before any call: air 20, track 21.5, dry. */
#define PHYS_WET_LAT 16
typedef struct PhysWeather {
    float air, track;
    float rain;
    float wet_on, wet_off;
    float lat[PHYS_WET_LAT];
} PhysWeather;
void phys_set_weather(const PhysWeather *weather);
int phys_gear(void);
/* The gear the rest of the game reads (HUD, cockpit display, reverse lights, the replay's car): the engaged one,
   neutral through a change's delay (the game publishes the engaged gear +0x2B98; the gear asked for never leaves the
   physics). */
int phys_gear_shown(void);
int phys_gear_count(void);
/* Next gear for an AI car, or PHYS_NO_GEAR. The shift and the clutch ease have to finish first.
   An upshift also needs both axles above 0.8 grip, which is the PC check. */
int phys_ai_gear(void);
/* Course type for the AI's downshift points (DownshiftAlgorithm's third value on ovals). */
void phys_ai_oval(int oval);
/* AI capacities (rFactor's performance tables): at total vertical load L, braking, lateral and drive
   forces in N, before the AIPerfUsage fractions. Load transfers use the tables' CG height (the preparation's,
   +0x3CC0), the roll split of the AI springs and bars, k_aero from the AI centre of downforce. */
void phys_ai_caps(float load, float *brake_f, float *lat_f, float *drive_f);
/* The same with both lateral tables: B (the left wheels unloaded, read for a demand below 0) and C (phys_ai_caps'). */
void phys_ai_caps_bc(float load, float *brake_f, float *lat_b, float *lat_c, float *drive_f);
/* ~AI Player Physics: the tables above, the slick tables and the compounds' grips taken from the player's tyre
   (docs/AI_PLAYER_PHYSICS.md, "The controller plans on the player's tyre"). phys_ai_plan_player: on while the AI loads
   a vehicle of such a session (its template is no car on the player's model); phys_ai_plans_player: that, or the
   loaded car is on the player's model. Off (never set, no such car), the AI tyre's as before. */
void phys_ai_plan_player(int on);
int phys_ai_plans_player(void);
/* The harness' reading (sim.c): wheels on the car, and those touching nothing (no surface, or 0.25 m clear of it). Not
   CrashRecovery's count (phys_wheel_surface). */
void phys_wheel_contact(int *attached, int *loose);
int phys_ai_drive(void);          /* 0 rear, 1 all, 2 front wheel drive */
float phys_ai_mass(void);
/* The loaded car's maximum power over its mass (W/kg), the vehicle's value +14332: the championship's minimum of laps
   and the career's strengths compare it between cars. */
float phys_power_weight(void);
/* The vehicle sheet's figures, read from the VEH's files with the upgrade levels given (types[i] at levels[i]; none:
   every type at its level 0): the largest full-throttle power (W) and its engine speed, the largest torque (Nm) and its
   speed (rad/s, steps of 100 rpm under the last RPMTorque point), the HDV's Mass (kg). 0 when the HDV cannot be read.
   Main thread only. */
#define PHYS_SHEET_POINTS 64
typedef struct PhysSheet {
    int ok;
    double power, power_at, torque, torque_at;
    float mass;
    /* From the same reading, for the menu themes (car.sheet): the fuel tank (FuelRange's last step, litres), the forward
       gears ([DRIVELINE] ForwardGears), the rev limit (RevLimitRange at its setting, rpm, 0 without), the engine's
       RPMTorque points at full throttle (rpm, N m; without boost or ram). */
    float fuel_max, rev_limit;
    int gears, curve_n;
    float curve_rpm[PHYS_SHEET_POINTS], curve_torque[PHYS_SHEET_POINTS];
} PhysSheet;
int phys_sheet(const char *veh_path, const char *const *types, const int *levels, int n, PhysSheet *out);
/* Port tool "upsurvey": a vehicle's HDV merged as a session's load merges it (the player's levels, none outside a career,
   or ai: its AIUpgradeClass; no track), its upgrade types with their levels, the HDV= lines added, the sheet's figures,
   the last TireBrand and [ENGINE] Normal=, a hash of its non-empty lines. 0 when the HDV cannot be read. Main thread. */
typedef struct PhysUpSurvey {
    int types, lines;
    char levels[1600];
    double power, power_at, torque, torque_at;
    float mass;
    char tyres[64], engine[96];
    unsigned hash;
} PhysUpSurvey;
int phys_up_survey(const char *veh_path, int ai, PhysUpSurvey *out);
/* A vehicle's cockpit info as the game reads it: the file cockpit ("" or 0: the VEH's own text), then the CPIT= lines
   of the vehicle's upgrade levels (the HDV's; ai: an AI car's), each type's after an empty line. malloc'd; 0 when
   nothing can be read; *merged (when given) the count of CPIT= lines added. Main thread. */
char *phys_cockpit_text(const char *veh_path, int ai, const char *cockpit, int *merged);
/* A vehicle's sounds as the game reads them: the file sfx (the car's .sfx; "" or 0 none), then the SFX= lines of the
   vehicle's upgrade levels (the HDV's; ai: an AI car's), each type's after an empty line. malloc'd; 0 when there is
   neither a file nor a line; *sfx_len the file's part, *lines the SFX= lines added, note the types whose level added
   some. Main thread. */
char *phys_sfx_text(const char *veh_path, int ai, const char *sfx, size_t *sfx_len, int *lines, char *note, size_t ncap);
float phys_ai_lift(void);         /* downforce per (m/s)^2 */
/* C_L' of the loaded car's last AI pass: its downforce per (m/s)^2 less what a wake took (the live corner speed's). */
float phys_ai_lift_now(void);
float phys_ai_drag(void);         /* drag per (m/s)^2 */
/* The AI tables' drag per (m/s)^2: the drag plus the tyres' rolling at 64 m/s, kept on the car. */
float phys_ai_table_drag(void);
/* The rolling of the AI's acceleration estimate: the tyres' RollingResistance over their vertical rates (summed, m),
   the four wheels' drag torques (N m) and the mean effective radius of the driven wheels (m). */
void phys_ai_roll_parts(float *rc, float *fr, float *rbar);
float phys_ai_se(void);           /* mean SpeedEffects[0], 1e9 when a tyre has none */
/* AI brakes + closed throttle at v, m/s^2, no tyre limit: in the gear the AI box holds while braking, over
   the mass plus the engine and wheels that gear ties to the road. */
float phys_ai_brake_power(float v);
float phys_ai_engine_accel(float v);  /* full throttle in the AI's gear at v, m/s^2, no tyre limit */
float phys_ai_rolling(void);      /* rolling resistance and brake drag, N */
float phys_ai_brake_max(void);    /* brake pedal where the tyres saturate, 0..1 */
float phys_ai_hold(float v);      /* throttle that holds v in the current gear */

/* Garage setup, keyed "SECTION.KeyRange" as in the HDV. */
int phys_setting_count(void);
PhysSetting *phys_setting(int index);
PhysSetting *phys_setting_find(const char *key);
float phys_setting_value(const PhysSetting *s);
/* The setting as the vehicle's files give it (after the garage rules at the end of the reading), or 0. */
const PhysSetting *phys_setting_factory(const char *key);
/* Upgrade level of each type merged into the player's HDV, "l0,l1,..." in the upgrade file's order (spec 3.3). */
const char *phys_setting_levels(void);
/* The GDB last given to phys_set_track, "" for none. */
const char *phys_track_gdb(void);
/* Recomputes the car from the current settings (call after changing any). */
void phys_apply_settings(void);
void phys_factory_defaults(void);
int phys_compound_count(void);
const char *phys_compound_name(int index);
/* The compound's WetWeather=1 (a rain tyre): the pit menu hides it in practice and qualifying until the track has been
   wet in the session (spec_meteo 7.1). */
int phys_compound_wet(int index);
/* The TBC's Radius of compound index's wheel block (0 FL, 1 FR, 2 RL, 3 RR), as read; 0 without that compound. */
float phys_compound_radius(int index, int wheel);
/* An AI car at its session's preparation (spec_meteo 6.1, spec_stands 3.3): the category wanted is rain (Wet Compound)
   at w_on 0.25 or more, else dry (Dry); the last compound of the TBC with that name, else compound 0, on both axles,
   four new tyres. Returns the compound. Nothing else of the game's AI looks at the weather for its tyres (the port's
   choice ~AI Weather Tyre Stops does, ai_pits.c weather_tyres). */
int phys_ai_session_tyres(float wet_on);
/* The compound the session's preparation would take at that wetness (phys_ai_session_tyres' choice, nothing mounted). */
int phys_ai_compound_for(float wet_on);
/* A rain compound by the game's names (spec_stands 3.3: Intermediate Compound 5, Wet Compound 6, Monsoon Compound 7). */
int phys_compound_rain(int index);
/* The AI grip of a compound (spec_ia_pneus 3.4): the four wheels' mean of AIGripMult x the mean of DryLatLong (dry) and
   of WetLatLong (wet), its D and H, and of its cold grip at the fitting (cold, spec_ia_pneus 3.3: 1 - 0.5 [GripTempPress[0]
   (Topt - Tstart) / (Topt + 273.16)]^2); 0 without that compound. */
void phys_compound_ai_grip(int index, float *dry, float *wet, float *cold);
/* ~Slicks In The Wet: compound index's wheels' AIGripMult times DryLatLong and WetLatLong (g[i] = lat, long, wet lat, wet
   long) and whether each is a slick (s[i]), for phys_slick_table_ratio; 0 when the choice is off or none is a slick. */
int phys_compound_slick_grip(int index, float g[4][4], int s[4]);
/* An AI car's compound changed (the port's ~AI Weather Tyre Stops, at its stall): both axles take it; the tyres are
   mounted by the service (phys_new_tyres). */
void phys_ai_fit_compound(int index);
/* Test word "raintyre" (port tool, never in play; before the cars load): every TBC without the game's Wet Compound gets
   one made from its compound 0 by the ratios of the one installed rain tyre (RallyWorld's SafetyCar_FiaGT.tbc). */
void phys_test_rain_tyre(int on);
/* Ratios of the gear file's [GEAR_RATIOS] and [FINAL_DRIVE] lists, which the gear settings index. */
float phys_gear_list(int index);
float phys_final_list(int index);
/* Driving and driven teeth of those lists, in the same order as the ratios. */
void phys_gear_teeth(int index, int *driving, int *driven);
void phys_final_teeth(int index, int *driving, int *driven);
void phys_bevel_teeth(int *driving, int *driven);
float phys_hdv(const char *section, const char *key, int index, float fallback);
/* A number from the engine ini. Missing key returns fallback. */
float phys_engine(const char *key, int index, float fallback);
/* The merged vehicle of a car's saved state (phys_state_save's buffer), for the AI's plugin point
   (docs/AI_PLUGIN.md): every value the engine applies to that car, read from the state and its definition without
   loading it (the definition's upgrades merged, the setup's settings applied over it). The steering lock is the AI's
   (SteerLockRange's top, ai_consts), by which the plugin's steer is normalized; the ratios and final drive the
   settings' picks; the rev limit the setting's; the torque curve the built car's points (rpm, N m, full and closed
   throttle, the general multipliers applied at the evaluation, not here); the tyre numbers the left front's mounted
   compound; the brake torque each corner's full-pedal value at the optimum. Reads only, writes nothing. 1 when the
   state is a car and its definition is held; 0 otherwise (out then zeroed). Main thread, between the steps. */
#define PHYS_VEH_GEARS 9
#define PHYS_VEH_CURVE 64
typedef struct PhysVehData {
    float mass_kg;              /* the car's mass as the engine holds it (HDV Mass + its fuel) */
    int gear_count;
    float gear_ratio[PHYS_VEH_GEARS]; /* gears 1..min(gear_count, 9) */
    float final_drive;
    float steer_lock_rad;       /* the lock the engine applies (the AI's) */
    float wheelbase_m, track_front_m, track_rear_m, cog_height_m, body_center[3];
    float rev_limit_rpm;
    float radius[4];            /* the mounted rolling radii, LF RF LR RR */
    int curve_n;
    float curve_rpm[PHYS_VEH_CURVE], curve_torque[PHYS_VEH_CURVE], curve_back[PHYS_VEH_CURVE];
    int semi_automatic;
    unsigned clutch_present;
    float upshift_delay_s, downshift_delay_s;
    float aero_drag_base, aero_vec[18]; /* the body's six direction vectors, Left Right Up Down Aft Fore */
    float load_sens[3], dry_lat_long[2]; /* the TBC's LoadSens; the player's load cubics of each axis (LoadSensLat,
                                            else LoadSens; LoadSensLong, else LoadSens) in load_sens_lat and _long */
    float load_sens_lat[3], load_sens_long[3];
    float slip_peak_lat, slip_peak_long, slip_at_peak;
    float rolling_resistance;
    float brake_torque[4];      /* full pedal at the optimum, LF RF LR RR */
    unsigned brake_torque_ai_present;
    float brake_press_max;
} PhysVehData;
int phys_veh_data(const void *car, PhysVehData *out);
/* Bumps each time a vehicle's physics files are loaded. */
int phys_generation(void);
/* The HDV of the player's car (the path the physics read it from, under VehiclesDir), "" before one. */
const char *phys_hdv_path(void);
/* Garage estimates: top speed (m/s), steady cornering (g), 0-100 mph time (s). */
void phys_estimate(float *top_speed, float *cornering, float *accel);
/* Accelerations (m/s^2) at this speed: centripetal, drive, brake. Peak tyre force uses the
   driving step's load, camber and slip curve, sampled at the peak. AIGripMult scales these only. */
/* Lateral, drive and brake accel the AI can plan on. ay_demand shifts load from the
   inside wheels to the outside by mass * ay * CG height / track, split by the axle
   roll stiffness, so a corner is not planned on the static loads. */
void phys_pace(float speed, float ay_demand, float *lat, float *drive, float *brake);
/* Throttle that holds this speed: drag and rolling over the best gear's drive force. */
float phys_hold_throttle(float speed);
/* Grip left on each tyre. Player's car: the game's g (spec_pneu_joueur 3.9), K F^ s_p / |s| held to 1: about 1 while
   the tyre grips, falling with the slip (K at the peak), 0 in the air. AI car: 1 at or below the peak slip, lower once
   sliding. */
void phys_wheel_grip(float out[4]);
/* The tyre outputs of the last step per wheel (LF RF LR RR), what the game's aids read (ABS, traction control, the
   automatic box): g (as phys_wheel_grip), the peak force Fmax (N) and the demand u behind the tyre's heat and wear
   (the AI tyre's combined slip over its peak for an AI car). Any pointer may be 0. */
void phys_tyre_out(float g[4], float fmax[4], float u[4]);
/* Combined slip over peak slip per wheel (the share of the tyre in use) and vertical load, N. */
void phys_wheel_use(float out[4]);
/* The damage radius the loaded car's damage file gives a body deformation of this depth (m): a replay's deformation. */
float phys_deform_radius(float depth);
void phys_wheel_load(float out[4]);
/* Collision box of the HDV feelers, car space. Length is Z, width is X. 0 when the car has none. */
void phys_body_span(float *length, float *width);
/* The farthest feeler from the car's origin (the game's +0x3420, spec_phares 4 point 4), 0 without feelers. */
float phys_feeler_reach(void);
/* Multiplies the AI tyre grip inside phys_pace. 1 leaves the compound unchanged. */
void phys_pace_skill(float skill);
/* Forward gear ratios, from the original values: each ratio is divided by skill^0.27.
   skill 1 restores the file. The player copy is left on skill 1. */
void phys_gear_skill(float skill);
/* Full-throttle torque times skill^0.45 for an AI copy (1 restores it). */
void phys_power_skill(float skill);
/* AI launch from neutral: u (0..1) picks the launch rpm in LaunchRPMLogic, nu (-1..1) the clutch rate ClutchEngageRate
   x ClutchTorque / peak torque x (1 + nu / 3); the game's are the shared table's next u, then its next nu. Also marks
   the loaded car as an AI copy: phys_step_ai then runs the AI physics on it. */
void phys_ai_launch(float u, float nu);
/* The player's vehicle's preparation for a session: its 40 Hz object's launch draws (u, nu as phys_ai_launch), which the
   object takes when it is made (phys_player_to_ai). */
void phys_player_launch(float u, float nu);
/* Throttle with no drive and no engine braking at the current rpm. */
float phys_neutral_throttle(void);
/* Ratio of one gear in the car currently loaded. 0 when the gear does not exist. */
float phys_gear_ratio(int gear);
/* AI suspension for the AI physics (phys_step_ai on an AI copy) and the capacity tables, set on the loaded car
   (each car keeps its vehicle's). The player step is unchanged. even blends each spring toward the average, and
   each anti-roll bar toward the other (AIEvenSuspension, 0..1). spring multiplies the spring in series with the
   tyre (AISpringRate), and the bars with a further 0.5; with spring not 1 the wheels take 1 - spring of the body
   loads directly (spec_ia_pneus 3.5). damper multiplies every damper channel (AIDamperSlow + AIDamperFast). */
void phys_ai_rates(float even, float spring, float damper);

/* A body collision, summed over its contact, with the vehicle damage file's effects already applied. */
typedef struct PhysImpact {
    float point[3];  /* car space */
    float dir[3];    /* car space, unit, the way the body was pushed */
    float impulse;   /* N s, before the damage multiplier */
    float deform;    /* m of body deformation ([PHYSICAL] AeroDiv * VertMult) */
    float radius;    /* m, RadiusAdd + RadiusMult * impulse, up to RadiusMax */
    int surface;     /* TERRAIN_SOUND_* of what was hit */
    /* A record of the player's own collision pass (the results' Incident stream): what it met (PHYS_REC_*, NONE for any
       other damage, the other car's side of a contact included) and the other car's rival id (PhysRival.id, -2 the
       safety car) or the object's id (objects.c). */
    int rec_kind, rec_id;
} PhysImpact;
enum { PHYS_REC_NONE, PHYS_REC_CAR, PHYS_REC_OBJECT, PHYS_REC_TRACK, PHYS_REC_IMMOVABLE };
int phys_take_impact(PhysImpact *out);

/* The deformation of the bodies (spec_deformation; deform.h). The game dents every car's body at each damage past
   AeroMin, the player's and the AI's, and its collision hull is a mesh of that body: the other cars' feelers meet it
   dented. The physics keeps each car's hull (by its grid key: 0 the player's car, 1 the safety car, 2 + i the AI car
   i), with the game's list of operations, and hands every operation to the caller in the order of the steps
   (phys_take_dent): a dent (the point and the vector, car space as the model is drawn), the trim of a pit stop's
   repair, the full repair of a car reset in its garage. A car without a grid key (the harness) is not dented. */
typedef struct PhysDent {
    int grid;   /* whose body: its key in the search grid */
    int type;   /* DEFORM_DENT, DEFORM_TRIM, DEFORM_REPAIR (deform.h) */
    float time; /* the clock phys_dent_clock gave its step: the operations' order */
    float p[3]; /* the dent's point and vector, car space */
    float v[3];
} PhysDent;
/* The clock of the steps that come (race.c: the session's), the time of their operations. */
void phys_dent_clock(float t);
/* The next operation of the steps since the last call, 0 when none. */
int phys_take_dent(PhysDent *out);
/* Every car's hull back at rest, its list emptied (the restart of a session). */
void phys_dent_clear(void);
/* The hulls brought to the time t (a replay's time set; going back before an operation done, a hull is made again from
   its rest with the operations it kept up to t). */
void phys_dent_time(float t);
/* Port tool (log): the cars whose hull is dented, their operations and the memory of their copies. */
void phys_dent_stats(int *cars, int *ops, unsigned *bytes);
/* The loaded car reset with the first argument 0 (the return to the monitor, the getting in): its message class 1,
   sub-type 8, which the frame's pass over the messages handles at once, puts the full repair (type 2: every vertex at
   its rest place) in its body's list, at the clock phys_dent_clock gave; the operation goes to the caller's queue as
   any other (phys_take_dent). A list without an operation takes none. */
void phys_body_reset(void);
/* Port tool (log): the vertices of the loaded car's hull away from their rest places (0 at rest). */
int phys_dent_off(void);
/* ~Hub Damage (port.h, the port's: PORTING "The deformation's suspension and hub (port choice)"): each change of a car's
   hubs, a big hit's or a repair's, in the order of the steps: the car (its grid key), the clock of its step
   (phys_dent_clock) and its four hubs as they are now, in the car's axes: the shift on the carrier (m), the turn (rad:
   toe about y, + the wheel's front to the right; camber about z, + its top to the right) and the set (the sum of the hits'
   x past ~Hub Damage From; past ~Hub Drag From the wheel rubs, past ~Hub Lock From it is locked). */
typedef struct PhysHub {
    int grid;
    float time;
    float shift[4][3];
    float turn[4][2];
    float set[4];
    /* ~Part Half Torn Off (port.h, the port's): the pieces half torn off, 2 bits each in the order of the wings and the
       DEBRIS (bits 2 p): 0 on, 1 hanging from its high half (its low half's mounts gone), 2 hanging from its low half. */
    unsigned semi;
    /* ~Part Torn Off By The Air (port.h, the port's): the half of each piece the air tore off, 2 bits each in the same
       order: 0 none, 1 its low half, 2 its high half (it is its own object: objects.h, index + PHYS_CHUNK x the half). */
    unsigned cut;
} PhysHub;
/* ~Part Torn Off By The Air: a piece's half the air tore off is an object of its piece's type (wing or DEBRIS) whose index
   is the piece's plus PHYS_CHUNK times the half (1 low, 2 high). */
#define PHYS_CHUNK 16
int phys_take_hub(PhysHub *out);
void phys_hub_clear(void);
/* Test words and harness only: the loaded car's hubs, and each wheel's rub against its spin (N m; 1e6 locked). */
void phys_test_hubs(PhysHub *out, float drag[4]);
/* Test words only (piecelog): the loaded car's piece i (0 front wing, 1 rear wing, 2 + n DEBRISn): the shares of
   ~Part Hinge Strength the hits took from its low half's mounts, its high half's and its crease, whether it hangs (1, 2),
   which half the air tore off (1, 2), whether it is off; 0 when the car has no such piece. */
int phys_test_piece(int i, float hurt[3], int *semi, int *cut, int *off, float air[4]);
/* Parts knocked off since the last call: PHYS_PART_* bits, wheel i is PHYS_PART_WHEEL << i. */
enum { PHYS_PART_FWING = 1, PHYS_PART_RWING = 2, PHYS_PART_WHEEL = 4, PHYS_PART_DEBRIS = 64 };
int phys_take_detached(void);
/* Detachable parts: 0 front wing, 1 rear wing, 2 + n the GEN instance DEBRISn. */
#define PHYS_PARTS 14
/* Damage-file positions of (0,0,0) mean "from the graphics": the model's instance centre, car space. */
void phys_set_part_pos(int part, const float pos[3]);
/* The pieces of a car that can come off, as the replay's present-parts word numbers them: bits 0..3 the tyres LFTIRE,
   RFTIRE, LRTIRE, RRTIRE (with their spindles), 4 FWING, 5 RWING, 6 + n DEBRISn. */
#define PHYS_GONE_N 18
/* The loaded car's race model: the pieces whose instance it has (only those can come off), each one's pivot in car
   space (a wing's or DEBRIS's damage position when the file gives (0, 0, 0)), and for each wheel the DEBRIS (bit n)
   whose instance its SuspIns names (they come off with it). */
typedef struct PhysPartModel {
    unsigned present;
    float pivot[PHYS_GONE_N][3];
    unsigned wheel_debris[4];
    /* Each piece's meshes' box, car space (the port's half torn off pieces, ~Part Half Torn Off): lo, hi; lo > hi none. */
    float box[PHYS_GONE_N][2][3];
    /* ~Part Needs A Support (port.h): what each half of each wing and DEBRIS (i 0..13 as PHYS_PARTS, half 0 its low,
       1 its high) rests on: PHYS_SUP_BIT of the pieces' halves it touches (directly, or through an instance that never
       comes off and is not the body's), PHYS_SUP_BODY when it touches the body. 0 for both halves: none known (the
       piece holds on its own, as the game's). */
    unsigned support[PHYS_PARTS][2];
} PhysPartModel;
#define PHYS_SUP_BIT(i, half) (1u << (2 * (i) + (half)))
#define PHYS_SUP_BODY (1u << 28)
void phys_set_part_model(const PhysPartModel *m);
/* Port tool ("parttest"): what the damage of a car (a saved car, buf; 0 the loaded one) holds for one of its pieces
   (PHYS_GONE_* bit): the point it is measured from (car space; a wheel's hub at rest), whether the damage file gives it,
   its threshold and its draw, the file's RadiusAdd, RadiusMult, RadiusMax. 0 when the car's model has no such piece. */
typedef struct PhysPartDamage {
    float pos[3];
    int from_file;
    float detach, random, radius_add, radius_mult, radius_max;
    int with_wheel; /* a DEBRIS a wheel's SuspIns names: that wheel + 1 (it goes with it), else 0 */
} PhysPartDamage;
int phys_state_part_damage(const void *buf, int bit, PhysPartDamage *out);
/* The pieces knocked off the loaded car, or a saved car (buf), and not put back: PHYS_GONE_N bits. */
unsigned phys_parts_gone(void);
unsigned phys_state_parts_gone(const void *buf);
/* The player takes no damage in the pit lane. */
void phys_set_pit_lane(int in_pit_lane);
/* Body sliding along a wall or the ground: friction force (N) and sliding speed (m/s) this frame. */
void phys_scrape(float *force, float *speed);
/* The body scraping of the car's last collision pass (sound 39, spec_son 13): volume (0 none), pitch and the point in
   car space. */
int phys_scrape_sound(float *vol, float *pitch, float pt[3]);
void phys_repair(void);
/* The engine broke cleanly (its life ran out after any partial failure, spec_annexes_physique 2.5): it only brakes now,
   and the port retires the car. A partial failure keeps it running, misfiring. */
int phys_engine_dead(void);
/* The failures' time scale s of the session (spec_annexes_physique 2.3), before its cars are placed: in a race, the mean
   of (RaceLaps 120 / RaceTime + 1) / (laps + 1) and 7350 / (60 minutes + 150) over the limits it has; 1 elsewhere.
   With Failure Rate 2 or 3 the engine life is divided by it and the brakes wear s times faster. */
void phys_set_failure_scale(float s);
/* The first retirement reason the loaded car met: 1 engine (its life ran out), 2 gearbox, 4 suspension, 5 brakes,
   6 accident (an AI car's wheel), 0 none. */
int phys_dnf_reason(void);
/* Pit stops. */
float phys_fuel(void);
/* Engine start (spec_freins_moteur 2.6). The car is loaded with its engine stopped and the driver getting in starts
   it after StarterTiming (phys_place). phys_starter is the Starter key: the starter with its delay, if the engine is
   alive, has fuel and ignition, and the car has an OnboardStarter or stands in the pit lane. phys_engine_start
   launches the starter as the game does when it places the car: immediate (grid replacement in the formation and
   race phases) puts the engine at the bottom of IdleRPMLogic at once. The starter turns the engine only in neutral
   or with the clutch out. A stalled engine restarts by itself unless a key is bound to Starter
   (phys_set_starter_bound). */
void phys_starter(void);
void phys_engine_start(int immediate);
/* The starter of the loaded AI car armed (the getting in of a car the AI drives), its timer run down by its passes
   while its engine is stopped and it stands. */
void phys_ai_starter_arm(void);
/* The loaded AI car's engine started at once (the race's placings of the formation and the lights): an engine under its
   idle is at its idle. */
void phys_ai_engine_now(void);
/* The loaded AI car in neutral at once: no change running, no launch, the clutch fraction 1. */
void phys_ai_neutral(void);
/* The loaded AI car's launch speed, stored rev limit and engine speed (the object's +0x3174, +0x317C, +0x3178), rad/s. */
void phys_ai_rev_speeds(float *launch, float *limit, float *engine);
void phys_set_starter_bound(int bound);
/* The player's ignition switch (spec_lcd_tableau 3.1): what powers the cockpit's displays; the Ignition command turns
   it over. */
int phys_ignition(void);
void phys_ignition_toggle(void);
/* The pit jacks under the player's car (spec_annexes_physique 7.1, spec_stands 8.8): the lift (m) of body points 0-3
   above the ground under each; all 0 lets it down. phys_set_jacks: one lift for the left points, one for the right. */
void phys_set_jacks4(const float lift[4]);
void phys_set_jacks(float left, float right);
/* The pit crew's work on the player's car (spec_stands 8.10): a setting's option set on the car itself (the garage's
   setup unchanged) until phys_pit_clear; the option the car runs with; the car recomputed with them (its fuel kept); a
   compound mounted on one wheel (phys_pit_apply, then phys_new_tyres, mount it); the compound a wheel runs on; a tyre
   the crew sees as damaged (wear grip under 0.05, or the wheel gone). */
void phys_pit_value(const PhysSetting *s, int option);
int phys_pit_option(const PhysSetting *s);
void phys_pit_apply(void);
void phys_pit_tyre(int wheel, int compound);
void phys_pit_clear(void);
int phys_wheel_compound(int wheel);
int phys_tyre_damaged(int wheel);
/* The Launch Control command held (spec_annexes_physique 3.2), for the next steps: on a car with LaunchEfficiency, held
   in neutral under 2 m/s it arms the launch control (brake held, revs kept in LaunchRPMLogic), let go it launches (the
   clutch passing LaunchEfficiency x the driven tyres' grip), until the throttle pedal falls under 0.8. No key is bound
   to it on the Vita. */
void phys_launch_control(int held);
/* The onboard adjustments of the player's car (spec_commandes 6.1, 6.2). allowed: the session lets the setting change
   (its parc ferme mask, garage.h). phys_brake_bias: dir -1 forward, +1 rearward, 0 back to the garage's step; 0 when
   the car cannot (OnboardBrakeBias 0, fewer than two steps), else the rear share now in *rear. phys_boost_step: dir +1
   / -1 the step chosen; 0 when it cannot, else the step (1..n) and n. phys_boost_temporary: Temporary Boost held. */
int phys_brake_bias(int dir, int allowed, float *rear);
int phys_boost_step(int dir, int allowed, int *k, int *n);
void phys_boost_temporary(int held, int allowed);
/* The launch control's sounds (VS_LAUNCH_CONTROL_TOGGLE, at the arming and at the launch) since the last call. */
int phys_take_launch_sounds(void);
/* The traction control's cut at the player's last step: the throttle it took off (0 without it, or under TC Override;
   the sound 58, spec_son 4). */
float phys_tc_cut(void);
/* Pit speed limiter (spec_freins_moteur 4.5): the driver's switch and the lane's limit (m/s), for every step until
   changed. On a car with SpeedLimiter it caps the throttle on the speed the engine gives in the gear engaged
   (0.5 m/s wide); a car without one ignores it (phys_has_speed_limiter). */
void phys_speed_limiter(int on, float limit_mps);
int phys_has_speed_limiter(void);
/* A message of the player's car to show once ("Select neutral or disengage clutch to start engine"), or 0. */
const char *phys_take_message(void);

/* Driving aids of the player's car (spec_aides, spec_freins_moteur 4), in the order of the car's aid bytes. */
enum {
    PHYS_AID_TC,          /* Throttle Control 0..3 */
    PHYS_AID_ABS,         /* Antilock Brakes 0..2 */
    PHYS_AID_STABILITY,   /* Stability Control 0..2 */
    PHYS_AID_SHIFT,       /* Shift Mode 0..3: 1 upshifts, 2 downshifts, 3 both */
    PHYS_AID_CLUTCH,      /* Auto Clutch */
    PHYS_AID_INVULNERABLE,
    PHYS_AID_OPPOSITE,    /* Opposite Lock */
    PHYS_AID_STEERING,    /* Steering Help 0..3 */
    PHYS_AID_BRAKING,     /* Brake Help 0..2 */
    PHYS_AID_SPIN,        /* Spin Recovery */
    PHYS_AID_AUTOPIT,
    PHYS_AID_LIFT,        /* Auto Lift */
    PHYS_AID_BLIP,        /* Auto Blip */
    PHYS_AIDS
};
/* Effective level of an aid on the player's car (spec_aides 1.2), as the HUD's aid page shows it: the PLR's level held
   to the key's range (the session's cap in single player), ABS forced to 2 by Stability Control or Brake Help, the auto
   clutch by the automatic box, Auto Lift / Auto Blip by its upshifts / downshifts with the auto clutch (both 0
   without it). Read from the player file at each phys_step; the levels Autopit forces in the pit lane are not shown. */
int phys_aid_level(int aid);

/* The AIW line, for the aids that follow it (spec_aides 0): Steering Help, Brake Help, Spin Recovery, Autopit. One
   waypoint: the line point E, wp_pos, the unit perpendicular (towards positive latitudes, the right), the road's widths
   left and right of wp_pos, the line's braking speed (m/s: waypoint +0xD0, the backward pass of the speed profile,
   which the game last builds for the player's vehicle when the player drives, ai_brake_help_speed; < 0 unknown: Brake
   Help then only guards the road's edge at level 2), the previous and next waypoints (-1 none). nearest gives the
   waypoint nearest to a world point (hint: the last answer, -1 none), -1 when there is none; the aids ask it for the
   car's CG. Without a line (0, or a NULL callback) those aids do nothing. wet: the wet line's latitude from wp_pos
   (AIW wp_path[1], waypoint + 0x3C), the reference of the wheels' wetness (spec_annexes_physique 6.5 corrected by
   spec_meteo 13); a getter that leaves it gets 0. */
typedef struct PhysWaypoint {
    float e[3], wp[3], perp[3];
    float wet;
    float width_l, width_r;
    float v_brake;
    int prev, next;
} PhysWaypoint;
typedef struct PhysLine {
    int (*get)(int index, PhysWaypoint *out);
    int (*nearest)(const float pos[3], int hint);
} PhysLine;
void phys_set_line(const PhysLine *line);

/* What the player's aids need from the session, set before each phys_step (the pit lane flag itself is
   phys_set_pit_lane). pit_state: the team's state of the player's stop, 0 none, 2 driving to the stall, 3 at the stall
   (serviced), 4 service done. The stall (PitPos) with its heading (unit, horizontal), measured from the car's AIW point
   (ref_q: x and z in the car's frame, phys_aiw_q); the garage spot (GarPos) and GDB GarageDepth; finished: the car has
   taken the flag or retired. start_hold: Hold Clutch On Start applies now (a race's start lights, and the 0.33 s after a
   standing start's green, spec_aides 9.4). */
typedef struct PhysAidCtx {
    int pit_state;
    int stall_ok;
    float stall[3], stall_dir[3];
    float ref_q[2];
    int garage_ok;
    float garage[3];
    float garage_depth;
    int finished;
    int start_hold;
    /* ArcadeSupport (PLR, the aids' mode 3, spec_petits_systemes 1): brake and clutch held fully now (a race with a
       standing start, before the formation, at the lights and the 0.33 s after the green); it takes the place of the
       pedal held at load. */
    int arcade_hold;
    /* Autopit's two holds (spec_stands 8.5, 8.6): the lane worker has not waved (or waved less than 0.1 s ago), and the
       pit exit's light at red with its objects (XPITOUT, the light) and the line's direction at the car's waypoint. */
    int crew_hold;
    int exit_red, exit_n;
    float exit_obj[2][3], line_dir[3];
} PhysAidCtx;
void phys_set_aid_ctx(const PhysAidCtx *ctx);
/* Autopit's stall test (spec_aides 7.3): 1 once the player's car, Autopit driving it to the stall, has passed it by more
   than 5 m, or passed it more than 1.5 m to the side; the caller then cancels the stop (state 4). Cleared by the call. */
int phys_take_stall_missed(void);
float phys_fuel_capacity(void);
/* Litres per second at this throttle and rpm: FuelConsumption times revolutions per second. */
float phys_fuel_burn(float throttle, float rpm);
float phys_idle_rpm(void);
/* Speed in top gear at the rev limiter, from the loaded ratios and the driven tyre radius. */
float phys_top_speed(void);
/* DryLatLong times the compound's AIGripMult, averaged front and rear. */
void phys_ai_grip(float *lat, float *lon);
/* ~Slicks In The Wet (port.h; PORTING "Slicks in the wet (port choice)"). phys_slick_share: the share of its dry grip a
   slick keeps on wet asphalt at v m/s (a pure function: the walks' threads call it too). phys_ai_slick_tables: for the
   AI's tables of the loaded AI car (ai_perf.c perf_build), the wetness its grip factor holds (*w) and, per wheel, its
   AIGripMult times DryLatLong and WetLatLong (g[i] = lat, long, wet lat, wet long) and whether it is a slick (s[i]); 0
   when the choice is off, the car is not an AI body, its track is dry or none of its tyres is a slick. Then
   phys_slick_table_ratio gives the factor of the tables' capacities at v: the four wheels' AI blends with the slicks'
   wet grip at v over the same with their WetLatLong (pure). */
float phys_slick_share(float v);
int phys_ai_slick_tables(float *w, float g[4][4], int s[4]);
float phys_slick_table_ratio(float w, const float g[4][4], const int s[4], float v);
void phys_set_fuel(float litres);
void phys_new_tyres(int mask); /* bit i = wheel i (LF RF LR RR) */
/* GDB PlayerTireWear and PlayerFuelMult of the track, set before phys_load (1 when the track has none). */
void phys_set_track_mults(float player_tire_wear, float player_fuel_mult);
/* Tyre wear (spec_reglages D): wear = tread left, 1 new .. 0 worn (a worn tyre bursts); grip = the compound's wear
   curve at that tread (WearGrip1 / WearGrip2), which multiplies the tyre's grip. Mounting tyres (load, compound
   change, phys_new_tyres) sets wear 1 with the Tire Wear Multiplier read then. The player's solver wears its tyres
   at each step; for the AI's own model (next step) the same state and curve are there: phys_tyre_ai_wear is the
   TBC AIWear of a wheel, phys_tyre_wear_grip the curve, phys_set_tyre_wear writes the tread back. */
void phys_tyre_wear(float wear[4], float grip[4]);
float phys_tyre_ai_wear(int wheel);
float phys_tyre_wear_grip(int wheel, float wear);
void phys_set_tyre_wear(int wheel, float wear);
/* The AI tyre over a session (spec_ia_pneus), for a car marked by phys_ai_launch. GDB AITireWear, AIDryGrip and
   AIWetGrip of the track (1 when absent), set before the cars are built. phys_ai_second(dt) is the game's
   once-a-second update of the loaded AI car (dt = 1 s): wear dt f Fz AIWear AITireWear M_t Wear (never bursting),
   warm-up toward 1 by 6.6e-6 Fz u dt, then the grip factor warm-up x wear curve x AIDryGrip that the AI tyre and the
   performance tables (phys_ai_caps) multiply. Mounting tyres (phys_new_tyres) sets them new and cold.
   phys_ai_tyres: tread, wear grip, warm-up and AIPitThreshold (TBC, 0.85) of each wheel. */
void phys_set_ai_track_mults(float ai_tire_wear, float ai_dry_grip, float ai_wet_grip);
void phys_ai_second(float dt);
/* ~Aquaplaning (the port's; PORTING "Standing water, puddles and aquaplaning (port choices)"). phys_water_wheels: the
   loaded car's wheels on the ground, for the water they throw out (water.h water_eject_add): each one's place (x, z), its
   speed over the ground (m/s) and its tyre's width (m); the bits of the wheels on the ground. phys_water_state: what the
   water did to each wheel at the last evaluation (the player's) or pass (an AI car's): the water's depth (mm), the share
   of the load left on the ground, the critical speed (m/s, 0 without water over the texture) and the drag (N). */
int phys_water_wheels(float x[4], float z[4], float speed[4], float width[4]);
/* ~Dry Line (PORTING "A dry line drawn by the cars, and the sun drying the track (port choices)"): the loaded car's wheels
   on the ground for the tyres' drying of the step dt (water.h WaterDryWheel), their bits; phys_ai_line_wet: the wetness
   the next phys_ai_second of the loaded AI car reads in place of w_on (its line's, ai.c), -1 the game's w_on. */
struct WaterDryWheel;
int phys_dry_wheels(float dt, struct WaterDryWheel *out);
void phys_ai_line_wet(float w);
void phys_water_state(float y[4], float share[4], float vp[4], float drag[4]);
/* An AI car's failures at its once-a-second update (spec_annexes_physique 2.12), after phys_ai_second. run: the
   session's green phase and the car not in a caution queue (scoring status 10), the game's two conditions. Its four
   timers (engine, brakes, gearbox, suspension) drawn at its placement from the engine's LifetimeAvg / LifetimeVar with
   Failure Rate 1 or 2 run down; a failure waits while the car's state puts it off (engine and gearbox under half the
   rev limit, brakes off the pedal of its last call or under 10 m/s, suspension under 10 m/s); one that takes sets the
   car's mechanical state (phys_ai_mech) and its retirement reason (phys_dnf_reason); a broken engine is
   phys_engine_dead. */
void phys_ai_failures(float dt, int run);
void phys_ai_tyres(float wear[4], float grip[4], float warm[4], float pit[4]);
/* AI damage state of the loaded car (spec_degats_ia): 0 sound, 1 has to pit (drag excess from hits over 0.15, or a
   lost wing), 2 out (a wheel off); the drag excess over the prepared drag (0 .. 0.45). phys_ai_repair at its stall: state 1 back to 0, the
   excess halved, the bodywork mended (level 1) and the suspension and wheels too (level 2). */
int phys_ai_mech(float *drag_excess);
/* What last changed the loaded AI car's mechanical state (the port's journal, test word mechlog): the rule
   (PHYS_MECH_*), the state it set, and for an impact the record's impulse j (N s), its surface (the sound's terrain of
   the record, TERRAIN_SOUND_CAR for another car; -1 without an impact) and its point in the car's axes. */
enum {
    PHYS_MECH_NONE, PHYS_MECH_DRAG, PHYS_MECH_FRONT_WING, PHYS_MECH_REAR_WING, PHYS_MECH_WHEEL, PHYS_MECH_ENGINE,
    PHYS_MECH_BRAKES, PHYS_MECH_GEARBOX, PHYS_MECH_SUSPENSION, PHYS_MECH_REMOVED, PHYS_MECH_REPAIR,
    PHYS_MECH_HUB /* ~Hub Damage (the port's): a big hit moved a hub */
};
typedef struct {
    int why, state, surf;
    float j, at[3];
} PhysMechWhy;
void phys_ai_mech_why(PhysMechWhy *out);
void phys_ai_repair(int level);
/* The loaded car's tables are to be built again (an aero hit, a lost wing or a repair changed its drag or its
   downforce: the game builds them at once), taken once. */
int phys_ai_take_redo(void);
/* The pit jacks under an AI car's wheels (spec_ia_pneus 3.8): each wheel's lift, m, raises the ground its suspension
   reads; 0 lowers it. On the loaded car. */
void phys_ai_jacks(const float lift[4]);
/* An AI car's gearbox failed, stuck in its gear (spec_annexes_physique 2.12): its race ends at its next pit stop. On
   the loaded car. */
int phys_ai_box_stuck(void);
/* The engine's failure effects (smoke) put out, as the game does for an AI car that finished and has stood still 15 s.
   On the loaded car. */
void phys_ai_effects_off(void);
void phys_test_ai_hit(float a); /* emulator test only: an aerodynamic hit of size a (0..1) on an AI car */
void phys_test_damage(float j, const float local[3], const float dir[3]); /* test only: a record's damage, no push */
void phys_test_bends(float toe[4], float camber[4]); /* test only: the loaded car's bent wheels (rad) */
/* Driver's head (spec_reglages C.3): the VEH's HeadPhysics file read from the vehicle's folder up the tree, the head
   resting at eye (car frame), settled under 1 g; it then moves with the player's car, step by step. The offset is
   its displacement (car frame, m) and rotation vector (pitch x, yaw y, roll z, rad) x Head Physics (rotation also x
   Head Rotation), held to MinPos/MaxPos and MinOri/MaxOri. 0 without a head file. */
void phys_head_setup(const char *veh_path, const float eye[3]);
int phys_head_offset(float dpos[3], float drot[3]);
void phys_repair_body(int suspension);
int phys_damage_state(int *wing_missing, float *suspension); /* returns wheels off */
int phys_wheel_off(int wheel); /* 1 when that wheel (LF RF LR RR) is torn off */
void phys_test_body_damage(float drag); /* emulator test only: body drag as from a damage */
int phys_body_damaged(void);
/* Driver's brake pedal, 0..1, as last applied (brake lights). */
float phys_brake_input(void);
float phys_throttle_input(void);
#ifdef PHYS_HARNESS
/* Time the parts of the player's step for phys_prof_line (off by default in the harness). */
void phys_harness_pp(int on);
/* Print every record of the player's collision passes (feeler, closing speed, effective mass, J before and after the
   sharing, depth, direction in car axes). */
void phys_harness_coll_print(int on);
void phys_harness_velocity(float x, float y, float z);
void phys_force_gear(int gear);
/* The aids' working values of the last pass: the ABS factor of each wheel (1 without ABS), the traction control's
   factor on the throttle, Stability Control's k and its throttle floor, Steering Help's h and u1, Brake Help's
   reference speed and brake / throttle, Spin Recovery's torque, the Pitcrew Push force, the Auto Reverse integral. */
typedef struct PhysAidProbe {
    float abs_f[4], tc_f, sc_k, sc_floor, sh_h, sh_u1, bh_vref, bh_b, bh_t, sr_tau, push, rev_t, guard_vr, guard_t;
    int autopit;
} PhysAidProbe;
void phys_harness_aids(PhysAidProbe *out);
#endif

/* Internal state in the telemetry's terms, for comparing against recordings of the PC game (test word "telem", PORTING
   "The port's telemetry"). What the game's TelemInfoV2 holds for a car on the AI's physics (type 1), read on the loaded
   car after its call: the object's point, its CG (world), its velocity and its last pass's acceleration (forces / mass,
   gravity included), its spin, all in the car's axes; the orientation matrix by rows; engine speed (rpm), gear, fuel
   (L); per wheel its spin (rad/s, negative rolling forward), the probe's compression (radius - distance to the ground,
   below 0 in the air), the load (N, after the bars, bump stops and the AISpringRate compensation), the tyre's force
   along the car's x (N, the coupling included), the grip fraction g and the tread left. 0 when the loaded car is not an
   AI body. */
typedef struct PhysTelem {
    float pos[3], lvel[3], lacc[3], lrot[3], ori[9];
    float rpm, fuel;
    float pedal; /* the AI object's throttle pedal of its last pass (+0x2934): the call's, held by the limiter's band,
                    the gear change's regulator while one runs, 0 with an empty tank */
    int gear;
    float w_rot[4], w_defl[4], w_load[4], w_lat[4], w_grip[4], w_wear[4];
} PhysTelem;
int phys_telem(PhysTelem *out);
/* ---- Effects (spec_effets 3, 7, 9, 10): what the effects read of the loaded car; nothing here changes the simulation.
   phys_fx: the car as its last step left it (the effects' pass runs after the car's 40 Hz collision pass): per wheel
   the game's g, the peak force Fmax (the wheel touches when > 0), the contact's sliding speed |v_c| (m/s; the tyre
   sounds read g, Fmax and it, spec_son 3.1), the wetness W (player: under the wheel; AI: the caller's), the wheel's centre and velocity (world) and the TDF block under it; the engine's P1..P3 (white smoke, black
   smoke, flames), its load lambda = clamp(gamma w_e / w_lim), the oil temperature and the warning threshold H0 + 3 H1
   (deg C; the player's only), the engine's emission point (EngineEmission from the rear axle's reference, world), the
   body's velocity. For an AI car the
   throttle and w / w_max (its sentinel intensity, spec_effets 3.2).
   phys_take_fx: what the last phys_step / phys_step_ai call raised: its 40 Hz pass ran (pass), a backfire (spec_effets
   7.1: a downshift under braking with fuel above half the limiter, once in 2.5 s at most per car), the spark requests
   of its pass and the wall skids (spec 9: a corner feeler 0..3 past WallSkidThresh on a WallSkids block). Emptied at
   each call.
   Sparks (spec_effets_restants 1): 29 places, 0..12 the feelers (contacts), 13..24 the bottom's points, 25..28 the
   wheels (rims); a request carries its count, spread, velocity and the point where it was raised (world); the drawing
   puts a place's sparks at its point fixed in the car (phys_fx_places, PhysFx pos and rot; the wheels' at the hubs). An AI
   car's bottom (spec 1.2) asks for its front or rear pair, the side drawn in its pass (aib_n requests since the last
   pass, the last one's velocity and side: rand() % 2 drawn in the AI's physics pass, as the game draws it). */
struct TrackTerrain;
#define PHYS_FX_SPARKS 29
#define PHYS_FX_FEELERS 13
#define PHYS_FX_BOTTOM 13
#define PHYS_FX_RIM 25
typedef struct PhysFxSpark {
    float pos[3], vel[3];
    unsigned char count, spread;
} PhysFxSpark;
typedef struct PhysFxWall {
    float pos[3], n[3];
    float amount;
    const struct TrackTerrain *ter;
} PhysFxWall;
typedef struct PhysFxEvents {
    int pass, backfire;
    unsigned spark_mask;
    PhysFxSpark spark[PHYS_FX_SPARKS];
    unsigned char aib_n[2], aib_side[2]; /* aib_side: the last request's side, drawn in the pass (rand() % 2) */
    float aib_v[2][3];
    int wall_n;
    PhysFxWall wall[4];
} PhysFxEvents;
typedef struct PhysFx {
    float g[4], fmax[4], wet[4];
    float vc[4];
    float hub[4][3], hub_vel[4][3];
    const struct TrackTerrain *ter[4];
    float p[3];
    float lambda;
    float oil, oil_warn;
    float engine[3], vel[3];
    int ai;
    float ai_throttle, ai_w_frac;
    float pos[3], rot[9]; /* the car's origin and rotation: rot[0..2], [3..5], [6..8] its x, y, z axes in the world */
    float places[25][3], rim_r[4]; /* phys_fx_places of the car */
} PhysFx;
void phys_fx(PhysFx *out);
void phys_take_fx(PhysFxEvents *out);
/* The fixed points of a car's spark places 0..24 (car space from its origin: the 13 feelers' ends, the 12 bottom points),
   the rims' radii (Rim[0], else Radius / 2) and the engine's emission point (car space): of the loaded car (buf 0) or of
   a saved state. 0 without a car. */
int phys_fx_places(const void *buf, float places[25][3], float rim_r[4], float engine_at[3]);

/* What the sounds read of the loaded car besides (spec_son 4, 5), as its last step left it; nothing of the car changes.
   shaft_rpm: the gearbox's output, |mean spin of the driven wheels x final drive|; torque: the player's car, Nm at
   that shaft (negative on overrun); an AI car, its engine's torque through the gear (0 in neutral); speed_frac: the
   driven wheels' mean spin over the spin at the rev limit in the top gear, 0..1; the wheels' spins (rad/s); cranking:
   the starter's timer is above StarterTiming[2] (the starter turns the engine, spec_freins_moteur 2.6). */
typedef struct PhysSound {
    float shaft_rpm, torque, speed_frac;
    float wheel_spin[4];
    int cranking;
} PhysSound;
void phys_sound(PhysSound *out);
/* The loaded car's gearbox as its sounds read it when its machine is another one (a remote car, the game's control
   type 2, which shares the replay's rule: spec_son 3.5, 4.4): its output shaft from the driven wheels' spins its machine
   sent (spin, rad/s), the torque its throttle bounded to [0; 1], the share of its top speed from the same spins. Reads
   the car's driveline (driven wheels, final drive, top gear, limiter) only; writes nothing. */
void phys_sound_remote(const float spin[4], float throttle, PhysSound *out);

typedef struct PhysProbe {
    float local_vel[3];  /* car axes: +x left, +y up, +z rear */
    float local_rot[3];
    float rpm;
    int gear;
    float fuel;
    float wheel_rot[4];  /* rad/s */
    float wheel_load[4]; /* N */
    float wheel_defl[4]; /* m, suspension compression from static */
    float brake_temp[4];
    float tread_temp[4];
    float tread_zone[4][3]; /* the player's three tread zones (deg C), in the game's order (the HUD's strips, the garage's
                               recorded temperatures: spec_hud 7.4, spec_garage_moniteur 5.8) */
    float wheel_lat[4];   /* side force, N, positive towards the car's left */
    float wheel_slip[4];  /* sine of the slip angle */
    float pressure[4];
    float roll_radius[4];
    int surface[4];      /* TERRAIN_SOUND_* under the tyre, -1 in the air */
    float idle_rpm;
    float shaft_rpm;     /* gearbox output: |mean driven wheel spin x final drive| */
    float shaft_torque;  /* Nm at the gearbox output, negative on overrun, 0 in neutral */
    float oil_temp, water_temp; /* deg C */
    float oil_kpa, fuel_kpa;
} PhysProbe;
void phys_probe(PhysProbe *out);
/* The loaded car's upshift point (rpm, UpshiftAlgorithm: the HUD's gear turns red above it) and its launch control's
   state (0 off, 1 armed, 2 launching: the cockpit's RPM LEDs chase while it is not 0). */
float phys_upshift_rpm(void);
int phys_launch_state(void);
/* The same for the player's full model: the live car, or the model frozen while the AI drives (Toggle AI Control). */
void phys_probe_full(PhysProbe *out);

/* Toggle AI Control (spec_controle_ia): the player's car driven by the AI. phys_player_to_ai makes the live car (the
   player's full model) the car's 40 Hz object, integrated by the AI physics (phys_step_ai): the full model is kept
   aside, frozen; the object (prepared from the player's car at the first switch of the session, then kept: even,
   spring, damper are its vehicle's AI suspension) takes what the full model's step gives it (pose, speeds, wheels, gear,
   rpm, fuel), its pose moved back by back seconds (the AI's last 40 Hz pass) and the tyres' tread. 0 when it cannot.
   phys_player_from_ai gives the full model back, posed in motion at the object's pose moved on by fwd seconds, with its
   fuel and tread (spec 3.2, 10.3). phys_player_ai is 1 while the AI drives; phys_player_ai_session forgets the object
   (a new session) and, if needed, gives the full model back without a transfer. */
int phys_player_to_ai(float back, float even, float spring, float damper);
int phys_player_from_ai(float fwd);
int phys_player_ai(void);
void phys_player_ai_session(void);

/* Force feedback (spec_pc_entrees 5.4, 5.5; ffb.c), once a frame after its steps: the player's car as the steps left it.
   lat_mean is the game's F: the mean over the last 4 steps of 1/360 s of the front tyres' lateral forces (along their
   T axis, the axle's, + to the car's left; before the static anchor) summed; the front tyres' g, contact, Fmax, hub
   velocity on T and L (L rearwards) and MinSpeed; each wheel's spin (rad/s) and TERRAIN_SOUND_* under it (-1 in the
   air); the engine (rad/s), the brake command, the speed, SteerLockSetting and the top of SteerLockRange (rad), the
   steering command u, rpm and its limit; jolt: the forces 40 J e of the collision passes since the last call (the
   car's axes), emptied by the call. Nothing else of the car changes. */
typedef struct PhysFfb {
    float lat_mean;
    float g[2], fmax[2], hub_t[2], hub_l[2], min_speed[2];
    int contact[2];
    float omega[4];
    int surface[4];
    float engine, brake, speed, lock_set, lock_max, steer, rpm, rpm_max;
    double jolt[3];
} PhysFfb;
void phys_ffb(PhysFfb *out);

/* The port's force feedback (ffbmodel.h, port choice ~Force Feedback Model; PORTING "Force feedback: the port's
   model"): what each step of the player's multibody car gives the steering, read after the frame's steps. Only while
   phys_ffb_detail(1) asked for it (ffb.c, when a steering effect exists or a test word logs it): nothing is kept
   otherwise (the Vita, the game's model). Each field is computed from the step's own state and written only here; the
   simulation never reads any of it.
   Per front wheel, at the step's last evaluation (the midpoint of its last trial, the poses its solve used): the
   moments about the wheel's steering axis (the line through the ball joints of its carrier's fore_upper and
   fore_lower bars, pointing up; N m, the right-hand rule) of the tyre's slip force's lateral part from the pneumatic
   trail (P + L t less P), of that lateral part at the contact P (the caster's mechanical trail and the kingpin's offset),
   of the slip force's longitudinal part at P (the scrub radius: braking, traction, a locked wheel), of the normal force
   at P (the kingpin's inclination and the caster lifting the car as the wheel turns: where the road pushes) and at the
   wheel's centre (where the game applies it), of the leg's force on the carrier (PushrodSpindle), of every effort
   applied to the wheel and its carrier before the links' reactions (those, their weights, the drive's and the brake's
   torques), of the steering bar's own force (its multiplier: what the bar holds, the steered bodies' inertia and the
   solver's correction of the links included); the wheel's angle about that axis per unit of the rack's travel f
   (spec_multicorps 9.1: d delta / d f from the bar's two ends); the contact patch: load, Fmax, the lens's depth,
   radius, tread width, the hub's plane speed, the wheel's spin, its carrier's rotation rate about the ground's normal and
   the body's (the car's yaw there), the normal along the axis, g, the ground's class (TERRAIN_SOUND_*, -1 none); and
   the tyre's steering stiffness: d M / d delta of the four tyre moments at the contact (N m per radian of the wheel's
   angle), from the same evaluation with the wheel turned by +-0.01 rad about its axis (its slip axes, its contact and
   its trail's arm turned with it, the static anchor where it held at that evaluation with the wheel's centre turned
   away from it, the car's motion kept): what the moments do at once when the wheel turns, before the car answers; and
   d M / d (d delta / dt), N m per rad/s, the same with the carrier turning +-0.1 rad/s faster about the axis (the slip
   point and the hub moving across the ground, the anchor's damping): the tyres' own damping of the steering. */
typedef struct PhysFfbWheel {
    float m_trail, m_caster, m_scrub, m_load, m_load_centre, m_leg, m_applied, m_bar;
    float ratio;
    float fz, fmax, depth, radius, width, speed, spin, twist_rate, body_rate, n_axis, g, stiffness, rate_stiffness;
    int contact, surface;
} PhysFfbWheel;
/* One step: the car's clock at its end, the rack's travel per unit of the steering command (df/du = phi L(v) / L_max,
   spec_multicorps 9.2), the speed, the steering command u, the game's rack force (spec 9.3) and the front wheels. */
typedef struct PhysFfbStep {
    double t;
    float rack_per_u, speed, steer_u, rack_force;
    /* The share of a power steering's assist the engine does not drive (0 all of it, 1 none): a hydraulic pump turns
       with the engine and is sized to give its whole assist from the idle up (its flow control valve bounds it above),
       so the assist follows the engine's speed below the bottom of its idle and stops with the engine (stalled, switched
       off, not started yet): 1 - min(1, engine speed / idle0). 0 in a record made without an engine. */
    float assist_lost;
    PhysFfbWheel w[2];
} PhysFfbStep;
/* The car's reference, from its static pose (spec_multicorps 7, 9.1): per front wheel the static load W, its peak
   lateral grip Fmax(W) on a dry road with new tyres (spec_pneu_joueur 3.8), the pneumatic trail at the peak
   (PneumaticTrail W, g = 1), the moment of that force about the steering axis at P + L t, the axis's caster and
   inclination (rad), its mechanical trail and scrub radius on the ground (m), the ratio d delta / d f; SteerLockSetting
   and the top of SteerLockRange (rad); the rack force's sign. ok 0: not the multibody car, or a front carrier without its bars. */
typedef struct PhysFfbRef {
    int ok;
    float load[2], fmax[2], trail[2], moment[2], caster[2], inclination[2], mech_trail[2], scrub[2], ratio[2];
    float lock_set, lock_max;
    float rack_sign; /* the game's rack force (spec_multicorps 9.3) has the sign of the bars' torque towards Steer Left
                        times this */
    float hop[2];    /* each front wheel's vertical mode (Hz): its tyre's rate and its leg's (k c^2) on its wheel and
                        carrier bodies' masses */
} PhysFfbRef;
void phys_ffb_detail(int on);
/* The steps since the last call, oldest first, at most cap (the oldest dropped past PHYS_FFB_RING). */
#define PHYS_FFB_RING 512
int phys_ffb_steps(PhysFfbStep *out, int cap);
void phys_ffb_reference(PhysFfbRef *out);

/* The pad's steering column (port choice ~Pad FFB Steering, padsteer.h; PORTING "The pad's steering by the force
   feedback"): the same front wheels' detail as phys_ffb_steps, kept for the player's last step only, with what the
   column reads besides. phys_pad_detail(1) while the column drives the steering (stepin.c), 0 otherwise: the detail is
   computed while either this or phys_ffb_detail asks for it, and the simulation reads none of it but through the
   command the column gives the next step. yaw: the body's rotation rate about its own up axis (rad/s), + turning right
   (the steering command's sign); use: the front tyres' combined slip over their peak slip (1 at the peak); lock: the
   step's lock L(v) (rad); n: the steps since phys_pad_detail(1), 0 none yet. For the front's grip limit (~Pad Grip
   Limit): room, the steering command each front tyre has left along its pull before its whole slip reaches its peak
   slip (its TBC's, at its load and speed, as the tyre's step reads it), negative past it, 2 off the ground; pull, its
   force across it with the steering command's sign (N, + to the right: the side its slip is on), 0 off the ground. */
typedef struct PhysPadStep {
    PhysFfbStep st;
    float yaw, use[2], lock;
    float room[2], pull[2];
    unsigned n;
} PhysPadStep;
void phys_pad_detail(int on);
/* The player's last step (0 before any since phys_pad_detail(1)). */
int phys_pad_step(PhysPadStep *out);

/* The same wheels of the car being stepped (an AI car at its tick: ai.c keeps them for the car watched): rotation
   (rad/s), the front wheels' contact, the ground class under each (TERRAIN_SOUND_*, -1 none; kept off the ground). */
void phys_ffb_wheels(float omega[4], int contact[2], int surface[4]);
/* The drawing's reading of the car being stepped (spec_objets_etat 2, 3): each wheel's spin (rad/s, the value the game
   draws with), and the image of its TREAD materials from the compound last mounted (Intermediate Compound 1, Wet
   Compound 2, Monsoon Compound 3, any other 0). */
void phys_wheel_spin(float omega[4]);
/* The AI's discs (spec_objets_etat 7): advanced by dt (the game: 0.125 s, 8 times a second, for a car of the AI's
   physics), and their temperatures for each wheel (its axle's, deg C), for their glow. */
void phys_ai_discs(float dt);
void phys_ai_disc_temps(float out[4]);
int phys_tread_image(void);
/* Each wheel's own: the image of the compound mounted on it (~Tread Per Wheel, port.h; a drawing's reading only). */
void phys_tread_wheels(int out[4]);

float phys_steer_fraction(void);

/* ---------- the re-simulation (netreplay.c; docs/MULTIPLAYER.md, "Cheating: the re-simulation") ----------
   The player's car between two calls of phys_step as another machine needs it to run the same calls again: what the
   steps change, field by field (never what its files and its setup make: the machine that runs it loads the same
   vehicle and setup). phys_rp_bytes: its size here (0 when the loaded car is not the player's full model), phys_rp_sig: a
   signature of its fields' kinds and sizes (two machines of different precisions differ). phys_rp_take writes it (its
   bytes; -1 when a ground's material is not the scene's, 0 no room). phys_rp_give puts it in the loaded car after its
   load and setup: 1 done, 0 refused (a field not finite or past its bounds, an index past its table, the tyres or the
   penalty mass not the loaded car's), -1 its brakes' command or its boost not what the onboard commands give. Taking it
   writes nothing; giving it writes only the fields walked. */
int phys_rp_bytes(void);
unsigned long long phys_rp_sig(void);
int phys_rp_take(void *out, int cap);
int phys_rp_give(const void *in, int bytes);
/* The physics_resim.c line of the walk's field at byte offset (a divergence named in a test word's log), 0 none. */
int phys_rp_field_line(int offset);
/* The source line of the field the last phys_rp_give refused (its bounds), 0 none. */
int phys_rp_give_line(void);
/* What the session sets around the car before a call (race_update): the weather, the aids' context, the pit limiter, the
   pit lane, the wake, the pass's grid key and front, the dents' clock, the failures' scale, the Starter's binding. */
typedef struct PhysRpEnv {
    PhysWeather wx;
    PhysAidCtx ctx;
    float pit_speed;
    float wake[2][3];
    float fail_scale, dent_clock, pass_fz;
    int limiter_on, pit_lane, wake_on, pass_grid, grid_key, starter_bound;
    /* ~Dry Line's surface present (water.h): its cells, when every one is dry, give the wheels 0 in place of the weather's
       lateral table (the copy answers so; a wet one is not judged) */
    int water_surface;
} PhysRpEnv;
void phys_rp_env_take(PhysRpEnv *e);
void phys_rp_env_give(const PhysRpEnv *e);
/* The shared tables' draws taken since the start (a window that drew is not judged). */
unsigned phys_rp_draws(void);
/* 1 when the car lost a piece, a wheel, a tyre, its engine or a hub moved (the log says it of a judged window). */
int phys_rp_broken(void);
/* The car's pose and velocity (world) as phys_body gives them (the velocity the car's states carry). */
void phys_rp_pose(float pos[3], float rot[9], float vel[3]);
/* A hash of the whole car less the call's environment and what the game takes from it: equal before a call and after
   the call before it unless something else than the steps changed the car. */
unsigned long long phys_rp_car_hash(void);
/* phys_load with the race model of spin body body for the car's collision shape (0 the player's own). */
int phys_load_body(const char *veh_path, int body);
/* Test words (net.c "mpcheat="): the player's car made stronger than its files on this machine only. */
enum { PHYS_CHEAT_POWER = 1, PHYS_CHEAT_GRIP, PHYS_CHEAT_MASS };
int phys_test_cheat(int kind, float k);

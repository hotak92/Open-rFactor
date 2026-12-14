/* SPDX-License-Identifier: MPL-2.0 */
/* Copyright (c) 2026 retromodding90 and the Open-rFactor contributors */
#pragma once

/* The AI's plugin point, version 2: what a plugin is written against (docs/AI_PLUGIN.md). A plugin is a library of
   the machine (a DLL on the PC) that the player names in his profile, for an external driver or a tool. The engine
   (ai_plugin.c) loads it when a session begins, calls the functions a plugin exports (at the end of this file), and
   hands it what the AI cars are. This header is all a plugin needs: it includes nothing else, and it is the same for
   C and C++.

   What a plugin is given: each session's AI cars, and the state of a car **after each step of its physics** while
   it runs on the player's full model (steps of 1/360 s of physics time), each snapshot numbered by the car's steps and
   stamped with its physics time and the session's clock. With AI_PLUGIN_CAP_DATA it is also given the track as the
   engine's own parsed waypoints (AiPluginTrack, at the session's beginning) and each car's merged data as the engine
   applies it (AiPluginVehicle, at the car's adding). With AI_PLUGIN_CAP_CONTROL it may give a car's controls back
   **before each step** (AiPluginControl, ai_plugin_car_control): the fields it sets are taken, the rest are held. Each
   snapshot says what the step consumed (the applied_* fields): the plugin's own commands where it set them, the stock
   controller's where it did not.

   The calls never overlap: a session begins where it is loaded and ends where it is left; the cars are told, and their
   steps handed, from the thread that runs the simulation's steps.

   The rule of the sizes. Every structure begins with its size in bytes and the number of the interface it was written
   for (struct_size, abi_version). A later version adds what it needs at the end of a structure, never between two
   fields, and no field is moved nor changes its meaning: so a structure is read up to the size the reader knows, and
   struct_size says how far it was written. Today there is one version: the engine takes a plugin of its own number
   (ai_plugin_abi_version) whose structures are the size of its own (ai_plugin_struct_size: a plugin built otherwise is
   refused), and no other. A plugin of a later version is refused by an older engine; one of an earlier version can be
   served by a newer engine with the structures of its own version, written up to its size. The sizes are those of the
   machine's C compiler for these types alone (no packing).

   The numbers are the engine's own, in SI units: metres, seconds, radians, newtons, degrees Celsius. */

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define AI_PLUGIN_ABI_VERSION 2u
#define AI_PLUGIN_MAX_WHEELS 4u
#define AI_PLUGIN_MAX_GEARS 9u     /* the gear ratios AiPluginVehicle carries (its first nine forward gears) */
#define AI_PLUGIN_CURVE_POINTS 64u /* the engine's torque points a car's curve holds at most (PhysSheet's) */
#define AI_PLUGIN_GEAR_NONE (-99)  /* no gear asked (the engine's PHYS_NO_GEAR): in AiPluginControl.gear, the stock
                                      controller's "keep" for the step; in AiPluginSnapshot.applied_gear_request, no
                                      gear was asked of the step. Never a gear to engage: a plugin that sets
                                      AI_PLUGIN_CTRL_GEAR and leaves it asks none */

/* How a plugin declares each of its exports. */
#if defined(_WIN32)
#define AI_PLUGIN_EXPORT __declspec(dllexport)
#else
#define AI_PLUGIN_EXPORT __attribute__((visibility("default")))
#endif

/* What a plugin point does. The engine says what it does (AiPluginHost.capabilities) and a plugin what it will use
   (AiPluginInstance.capabilities), which must be a part of the engine's: a plugin that asks for one the engine does
   not do is refused. A plugin that asks for a capability exports the call that goes with it. A later one takes the
   next bit. */
enum AiPluginCap {
    AI_PLUGIN_CAP_STEP = 1u << 0,    /* ai_plugin_car_step: a car's state after each step of its physics. It comes for
                                        the cars on the player's full model, stepped 1/360 s at a time: none in a
                                        session without ~AI Player Physics (docs/AI_PLAYER_PHYSICS.md) */
    AI_PLUGIN_CAP_CONTROL = 1u << 1, /* ai_plugin_car_control: the controls before each step, for the cars on the
                                        player's full model (the same steps as CAP_STEP). The plugin sets the fields
                                        it gives; the engine takes them and holds the rest. A car the plugin shifts
                                        has the automatic aids step aside (docs/AI_PLUGIN.md, "The controls") */
    AI_PLUGIN_CAP_DATA = 1u << 2     /* the track at the session's beginning (AiPluginSession.track) and each car's
                                        merged data at its adding (AiPluginCar.vehicle_data): the engine's own parsed
                                        waypoints and the values it applies to the car, for the call only */
};

/* The engine's structures, for ai_plugin_struct_size. */
enum AiPluginStruct {
    AI_PLUGIN_STRUCT_HOST = 1,      /* AiPluginHost */
    AI_PLUGIN_STRUCT_SESSION = 2,   /* AiPluginSession */
    AI_PLUGIN_STRUCT_INSTANCE = 3,  /* AiPluginInstance */
    AI_PLUGIN_STRUCT_CAR = 4,       /* AiPluginCar */
    AI_PLUGIN_STRUCT_SNAPSHOT = 5,  /* AiPluginSnapshot */
    AI_PLUGIN_STRUCT_WHEEL = 6,     /* AiPluginWheel */
    AI_PLUGIN_STRUCT_CONTROL = 7,   /* AiPluginControl */
    AI_PLUGIN_STRUCT_TRACK = 8,     /* AiPluginTrack */
    AI_PLUGIN_STRUCT_TRACK_POINT = 9, /* AiPluginTrackPoint */
    AI_PLUGIN_STRUCT_VEHICLE = 10   /* AiPluginVehicle */
};

/* The answer of every call: 0 when the plugin took it. Anything else and the engine says the number in its log and
   does without the plugin from then on: the session goes on as if none were named (ai_plugin_session_end still
   comes at its end, so that the plugin closes what it opened). A plugin that refuses a host or a session says why
   with AiPluginHost.log_line before it answers. */
#define AI_PLUGIN_OK 0

/* What the engine is, given once to ai_plugin_session_begin: its text and its log function are valid for the whole
   session. */
typedef struct AiPluginHost {
    uint32_t struct_size;       /* sizeof(AiPluginHost) */
    uint32_t abi_version;       /* AI_PLUGIN_ABI_VERSION */
    uint32_t capabilities;      /* AiPluginCap: what this engine's plugin point does */
    uint32_t max_cars;          /* the most AI cars a session holds at once */
    /* "External AI Plugin Log" of the player file: the folder the player gives a plugin for its own files, "" when he
       gave none; as the player file has it. */
    const char *log_dir;
    /* One line (UTF-8, without its end of line) in the engine's log, log.txt. For the rare line (a session's beginning
       and end, a refusal, an error): each one is written to the file at once, so a plugin keeps what it has at every
       step in a file of log_dir. */
    void (*log_line)(const char *text);
} AiPluginHost;

/* The session that begins: each of a weekend's sessions, and a session loaded again. */
typedef struct AiPluginSession {
    uint32_t struct_size;       /* sizeof(AiPluginSession) */
    uint32_t abi_version;       /* AI_PLUGIN_ABI_VERSION */
    uint32_t id;                /* 1 for the first session of the program's run, then one more at each */
    uint32_t reserved;
    /* With AI_PLUGIN_CAP_DATA: the track as the engine's own parsed waypoints, for the call only (a plugin copies
       what it keeps). 0 when the session has no track or no AIW (a network session has neither). */
    const struct AiPluginTrack *track;
} AiPluginSession;

/* What a plugin answers ai_plugin_session_begin with, whole: its struct_size is sizeof(AiPluginInstance). */
typedef struct AiPluginInstance {
    uint32_t struct_size;       /* sizeof(AiPluginInstance) */
    uint32_t abi_version;       /* AI_PLUGIN_ABI_VERSION */
    uint32_t capabilities;      /* AiPluginCap: what the plugin will use in this session */
    uint32_t reserved;
    void *plugin;               /* the plugin's own instance, given back at each call that follows */
} AiPluginInstance;

/* An AI car of the field: told at the session's beginning, and when one is added (Add AI). The player's car and the
   safety car are not told. The text and the code are the engine's, for the call only: a plugin copies what it keeps. */
typedef struct AiPluginCar {
    uint32_t struct_size;       /* sizeof(AiPluginCar) */
    uint32_t abi_version;       /* AI_PLUGIN_ABI_VERSION */
    int32_t slot;               /* the car's slot as the game numbers them, and its id for the whole session: 1 + the
                                    order the AI cars were added (the player's car is 0) */
    int32_t vehicle;            /* the engine's number of the car's physics definition: the same for two cars of one
                                    vehicle with the same upgrades */
    const char *vehicle_file;   /* its .VEH: the path the engine's catalogue holds for the vehicle */
    const uint8_t *upgrade_code; /* the 8 bytes of its upgrades */
    uint32_t upgrade_code_size; /* 8, or 0 when the car has no upgrade code of its own (upgrade_code then 0) */
    uint32_t reserved;
    /* With AI_PLUGIN_CAP_DATA: the car's merged data as the engine applies it (its upgrades merged, its setup's
       settings applied), for the call only. 0 when the car's physics is not loaded. (Named vehicle_data: `vehicle`
       above is the definition's number.) */
    const struct AiPluginVehicle *vehicle_data;
} AiPluginCar;

/* One wheel of a snapshot, in the car's order: 0 left front, 1 right front, 2 left rear, 3 right rear. */
typedef struct AiPluginWheel {
    float spin;                 /* rad/s: the wheel's angular velocity */
    float load;                 /* N: the force on the tyre */
    float radius;               /* m: the tyre's rolling radius */
    float steer;                /* rad: the road wheel's angle about the car's up axis */
    float tread_temp;           /* deg C: the tread's temperature */
    float slip_sin;             /* the sine of the tyre's slip angle */
    float lateral_force;        /* N: the tyre's side force, positive towards the car's left */
    float deflection;           /* m: the suspension's compression from static, 0 in the air */
    /* The ground under the tyre: 0 dry, 1 wet, 2 grass, 3 dirt, 4 gravel, 5 rumble (the game's TDF Sound= names in
       their order, track.h TERRAIN_SOUND_), -1 in the air. */
    int32_t surface;
    int32_t reserved;
} AiPluginWheel;

/* An AI car's state after one step of its physics (ai_plugin_car_step): a copy, nothing in it is the engine's own
   memory. It comes for the cars on the player's full model, one per step of physics; a car on the AI's own model has
   none. Its time is the car's physics time, counted in its steps (docs/AI_PLUGIN.md, "The steps"). */
typedef struct AiPluginSnapshot {
    uint32_t struct_size;       /* sizeof(AiPluginSnapshot) */
    uint32_t abi_version;       /* AI_PLUGIN_ABI_VERSION */
    int32_t slot;               /* the car's slot (AiPluginCar.slot) */
    uint32_t physics_hz;        /* the car's physics' steps a second, a whole number: 360 on the player's full model */
    /* The car's steps in the session: 1 at the end of its first step, then one more at each, never skipped nor
       repeated. A car not stepped (parked) adds none: the count is its physics', not the session's clock. */
    uint64_t step;
    double physics_time;        /* s: the car's physics time at the end of the step, step / physics_hz */
    /* s: the session's clock at the end of the step, the one time base of every car: two cars' steps at the same place
       in the same pass have the same session_time. While the car runs it is physics_time plus a constant; it goes on
       while the car is parked, when physics_time stops (docs/AI_PLUGIN.md, "The steps"). */
    double session_time;
    float dt;                   /* s: the step's length, 1 / physics_hz (as a float) */
    float position[3];          /* m: the car's origin in the world (x, y up, z) */
    /* The car's axes in the world: row k (rotation[3 k], rotation[3 k + 1], rotation[3 k + 2]) is the car's axis k
       in the world's x, y, z; the car's axes are x left, y up, z rear. */
    float rotation[9];
    float velocity[3];          /* m/s, world */
    float local_velocity[3];    /* m/s, the car's axes */
    float local_angular_velocity[3]; /* rad/s, the car's axes */
    /* m/s^2, world: the body's acceleration as the physics keeps it (what the drafting reads): set at the end of each
       call that runs the car's steps, every 9th step, not at each step (docs/AI_PLUGIN.md, "The steps"). */
    float acceleration[3];
    float rpm;                  /* the engine's speed */
    int32_t gear;               /* the gear engaged: -1 reverse, 0 neutral, 1 the first */
    uint32_t wheel_count;       /* 4 */
    AiPluginWheel wheels[AI_PLUGIN_MAX_WHEELS];
    /* The controls the step consumed (the applied echo): what the physics was given for this step, the plugin's own
       commands where it set them and the stock controller's where it did not. The post-step effects are the fields
       above (gear, rpm, the wheels). applied_set is the AI_PLUGIN_CTRL_* bits the plugin set on this step: 0 when it
       set none (or asks for no control), the fields below then mirroring the stock controller's commands. */
    uint32_t applied_set;
    float applied_steer;        /* -1 left .. 1 right of the AI's lock, before the step's clamp */
    float applied_throttle;     /* 0..1 */
    float applied_brake;        /* 0..1 */
    float applied_clutch;       /* 0..1: the Clutch In pedal */
    float applied_handbrake;    /* 0..1 */
    /* The gear this step was asked to engage: the plugin's direct gear where it gave one this step; else the stock
       controller's request, which the physics takes at the first step of a call only (AI_PLUGIN_GEAR_NONE on a call's
       other steps) and never while the plugin holds the gears (AI_PLUGIN_CTRL_GEAR set, its latch kept: the stock's
       request is left out, a gear of the plugin's that it asks again included); AI_PLUGIN_GEAR_NONE when none was
       asked. The gear engaged at the step's end is gear above. */
    int32_t applied_gear_request;
} AiPluginSnapshot;

/* The fields of AiPluginControl a plugin gives: those in `set` are taken, the others are held (the physics keeps the
   value the plugin last gave). */
#define AI_PLUGIN_CTRL_STEER 1u << 0
#define AI_PLUGIN_CTRL_THROTTLE 1u << 1
#define AI_PLUGIN_CTRL_BRAKE 1u << 2
#define AI_PLUGIN_CTRL_CLUTCH 1u << 3
#define AI_PLUGIN_CTRL_GEAR 1u << 4
#define AI_PLUGIN_CTRL_HANDBRAKE 1u << 5

/* What a plugin gives for a car's controls before one of the steps of its physics (ai_plugin_car_control): the
   player's own commands, as his controller gives them. The engine fills it with the stock controller's commands of
   the step (so the plugin sees what it overrides); the plugin sets `set` to the fields it gives and writes them, and
   answers 0. The fields in `set` are taken, the rest are held (the stock controller's commands run). Setting GEAR
   takes the car's gears, and they are then the plugin's alone: the automatic box, Auto Lift and Auto Blip step aside
   for it, the auto clutch stays (the driver does its own rev-match through the throttle), and the stock controller's
   own gear request is not applied while the plugin holds the gears; setting CLUTCH too takes the clutch: the auto
   clutch steps aside as well (docs/AI_PLUGIN.md, "The controls"). The plugin writes it whole (struct_size is
   sizeof(AiPluginControl)). */
typedef struct AiPluginControl {
    uint32_t struct_size;       /* sizeof(AiPluginControl) */
    uint32_t abi_version;       /* AI_PLUGIN_ABI_VERSION */
    int32_t slot;               /* the car the controls are for */
    uint32_t set;               /* AI_PLUGIN_CTRL_*: the fields given */
    float steer;                /* -1 left .. 1 right of the AI's lock (the step clamps it) */
    float throttle;             /* 0..1 */
    float brake;                /* 0..1 */
    float clutch;               /* 0..1: the Clutch In pedal (1 pressed) */
    /* As filled: the stock controller's gear request for this step, a gear (-1 reverse, 0 neutral, 1 the first) at the
       first step of a call that carries one, AI_PLUGIN_GEAR_NONE at every other step. As given with AI_PLUGIN_CTRL_GEAR
       set: the plugin's direct gear, -1 reverse, 0 neutral, 1 the first, beyond the car's last forward gear neutral;
       AI_PLUGIN_GEAR_NONE asks no gear of the step (the gear is held, the automatic box staying stepped aside). */
    int32_t gear;
    uint32_t reserved;
    float handbrake;            /* 0..1 */
} AiPluginControl;

/* One AIW waypoint as the engine's own built record (track.h TrackPoint): the merged truth the game's AI drives on,
   not the file's text. x, y, z is the dry line (wp_pos + wp_perp x the dry latitude); every latitude counts from
   wp_pos. The inside and outside lines are the file's when wp_lockedLats locks them, else rebuilt from the road edges
   and LaneSpacing. along is the engine's recomputed distance into the lap. Engine-owned, for the call only. */
typedef struct AiPluginTrackPoint {
    uint32_t struct_size;       /* sizeof(AiPluginTrackPoint) */
    uint32_t abi_version;       /* AI_PLUGIN_ABI_VERSION */
    float x, y, z;              /* m, world (y up): the dry line */
    float along;                /* m into the lap (0 near the timing line, up to the lap's length) */
    int32_t next, prev;         /* the waypoint indices of WP_PTRS */
    int32_t link, pit_to, branch; /* link: WP_PTRS' third; pit_to: the branch's entry on a main point, else -1;
                                     branch 0 is the lap, any other a pit lane, a stall or a grid stub */
    float dry, wet;             /* the dry and wet latitudes from wp_pos */
    float in_lat, out_lat;      /* the inside and outside latitudes, locked or rebuilt */
    float width_l, width_r;     /* the road's left and right widths from wp_pos */
    float far_l, far_r;         /* the far left and right (0 when absent) */
    float cut_l, cut_r;         /* the cut-track limits (the road's width plus the cut margin) */
    float coll_l, coll_r;       /* the collision left and right from wp_pos (0 when absent) */
    float nx, ny, nz;           /* wp_normal, (0, 1, 0) when absent */
    float path0, groove_lat, galpha; /* the groove: wp_path[0], its latitude and its alpha there (0 without) */
    int32_t locked;             /* wp_lockedLats: bit 1 the inside, bit 2 the outside */
    int32_t wpse;               /* wp_wpse: 1 or 7 a pit-lane speed event, else 0 */
} AiPluginTrackPoint;

/* The track as the engine's parsed waypoints, handed once at the session's beginning (AiPluginSession.track). The
   points are engine-owned, for the call only: a plugin copies what it keeps. The header values are the AI database's
   (track.h TrackAi), the game's defaults where the AIW has none. */
typedef struct AiPluginTrack {
    uint32_t struct_size;       /* sizeof(AiPluginTrack) */
    uint32_t abi_version;       /* AI_PLUGIN_ABI_VERSION */
    int32_t point_count;        /* the waypoints (track_line_count) */
    int32_t pitlanes;           /* the AIW header's pitlanes (0 when absent) */
    float lap_length;           /* m: the track's length (the AIW's lap_length, else the dry line summed) */
    float worst, mid, best;     /* the AI strength adjustments (WorstAdjust / MidAdjust / BestAdjust) */
    float range, slow, lane;    /* AIRange, AISlow, LaneSpacing */
    float stiff[3];             /* AIBrakingStiffness, three components */
    float fuel_use;             /* FuelUse: the engine work of one lap (0 when the AIW has none) */
    int32_t lines, pit_path;    /* drivinglines; pitlanepaths' first value */
    const AiPluginTrackPoint *points; /* the waypoints, point_count of them (engine-owned, for the call only) */
} AiPluginTrack;

/* The groups of AiPluginVehicle a value is valid under (its `valid` mask). */
#define AI_PLUGIN_VEH_STATIC 1u << 0   /* the car's mass, gearing, geometry, rev limit, radii */
#define AI_PLUGIN_VEH_ENGINE 1u << 1   /* the torque curve (full and closed throttle) */
#define AI_PLUGIN_VEH_GEARBOX 1u << 2  /* the box's kind, clutch and shift feel */
#define AI_PLUGIN_VEH_AERO 1u << 3     /* the body's drag and direction vectors */
#define AI_PLUGIN_VEH_TYRE 1u << 4     /* the tyre's grip by load and slip, rolling resistance */
#define AI_PLUGIN_VEH_BRAKE 1u << 5    /* the brakes' torque and pressure */

/* A car's merged data as the engine applies it, handed at its adding (AiPluginCar.vehicle_data): every value the
   engine's exact current one, the car's upgrades merged into its definition and its setup's settings applied over it
   (never the base car's numbers). Engine-owned, for the call only: a plugin copies what it keeps. The steering lock is
   the one the engine applies to the car (the AI's, SteerLockRange's top), by which the plugin's steer channel is
   normalized; the gear ratios and final drive are the settings' picks from the merged lists; the rev limit the
   setting's. The torque curve is the built car's points (rpm, N m), full and closed throttle; the engine's general
   multipliers are applied at its evaluation, not baked into these points. */
typedef struct AiPluginVehicle {
    uint32_t struct_size;       /* sizeof(AiPluginVehicle) */
    uint32_t abi_version;       /* AI_PLUGIN_ABI_VERSION */
    int32_t slot;               /* the car it belongs to (AiPluginCar.slot) */
    uint32_t valid;             /* AI_PLUGIN_VEH_*: the groups whose values are valid */
    /* STATIC */
    float mass_kg;              /* kg: the car's mass as the engine holds it (its HDV's Mass + the fuel in its tank) */
    int32_t gear_count;         /* its forward gears */
    float gear_ratio[AI_PLUGIN_MAX_GEARS]; /* the applied ratios of gears 1..min(gear_count, 9) */
    float final_drive;          /* the applied final drive */
    float steer_lock_rad;       /* rad: the lock the engine applies (the AI's, by which steer is normalized) */
    float wheelbase_m;          /* m: LeftWheelBase */
    float track_front_m, track_rear_m; /* m: Front/RearWheelTrack */
    float cog_height_m;         /* m: CGHeight over the reference plane */
    float body_center[3];       /* m, car space: BodyCenter (the car's origin is the rear axle's centre) */
    float rev_limit_rpm;        /* rpm: the applied rev limit */
    float radius_fl, radius_fr, radius_rl, radius_rr; /* m: the mounted tyres' rolling radii */
    /* ENGINE */
    uint16_t curve_n;           /* the curve's points (<= AI_PLUGIN_CURVE_POINTS) */
    float curve_rpm[AI_PLUGIN_CURVE_POINTS];   /* rpm: the full-throttle curve's speeds */
    float curve_torque[AI_PLUGIN_CURVE_POINTS]; /* N m: its full-throttle torque */
    float curve_back[AI_PLUGIN_CURVE_POINTS];  /* N m: its closed-throttle torque (engine braking, <= 0) */
    /* GEARBOX */
    int32_t semi_automatic;     /* the HDV's SemiAutomatic (1 a shift-initiated semi-auto, 0 an H-pattern manual) */
    uint32_t clutch_present;    /* 1 when ClutchTorque and ClutchFriction were found */
    float upshift_delay_s, downshift_delay_s; /* s: the shift delays (the gearbox's feel) */
    /* AERO: the body's base drag (with the radiator's and brake ducts' settings) and its six direction vectors
       (Left, Right, Up, Down, Aft, Fore, each three components). The wings' own coefficients are not carried here. */
    float aero_drag_base;
    float aero_vec[18];
    /* TYRE: the left front tyre's merged numbers (the front compound's). */
    float load_sens[3];         /* the TBC's LoadSens: slope, final multiplier, final load (N); a wheel block's
                                   LoadSensLat or LoadSensLong replaces it for its axis (load_sens_lat, _long below) */
    float dry_lat_long[2];      /* DryLatLong: the lateral and longitudinal grip */
    float slip_peak_lat, slip_peak_long; /* the slip curves' peaks (normalized force) */
    float slip_at_peak;         /* rad: the slip at the lateral peak */
    float rolling_resistance;   /* RollingResistance: N m per metre of deflection */
    /* BRAKE: per corner LF RF LR RR, the full-pedal torque at the optimum (BrakeTorque x the pressure setting x the
       axle's share). */
    float brake_torque[4];      /* N m */
    uint32_t brake_torque_ai_present; /* 1 when a corner has BrakeTorqueAI (the AI path's override) */
    float brake_press_max;      /* the applied BrakePressure setting */
    /* TYRE, the load sensitivities the player's tyre applies (each wheel the cubic of its axis, the left front's here):
       LoadSensLat, else LoadSens; LoadSensLong, else LoadSens. load_sens above is the TBC's LoadSens itself. */
    float load_sens_lat[3];
    float load_sens_long[3];
} AiPluginVehicle;

/* The plugin's exports. Six are required: the engine refuses a library that lacks one of them. The two marked "with" a
   capability are required only of a plugin that asks for it. */

/* The number of the interface the plugin was written for: the engine's own (AI_PLUGIN_ABI_VERSION), or the plugin is
   refused. */
AI_PLUGIN_EXPORT uint32_t ai_plugin_abi_version(void);
/* The plugin's size in bytes of one of the engine's structures (enum AiPluginStruct), as its compiler makes it. */
AI_PLUGIN_EXPORT uint32_t ai_plugin_struct_size(uint32_t type);
/* A session begins: the plugin answers with its instance, whole, and what it will use. */
AI_PLUGIN_EXPORT int ai_plugin_session_begin(const AiPluginHost *host, const AiPluginSession *session,
                                             AiPluginInstance *instance);
/* The plugin is told each AI car of the field as the session begins, then each one added. */
AI_PLUGIN_EXPORT int ai_plugin_car_add(void *plugin, const AiPluginCar *car);
/* The car left the session (Boot): it is told no more. */
AI_PLUGIN_EXPORT int ai_plugin_car_remove(void *plugin, int32_t slot);
/* With AI_PLUGIN_CAP_STEP. The car's state after one step of its physics, in the game's order of the cars and of the
   steps: one call per car and per step, for the cars that are stepped (a car parked in its garage or at its stall is
   not: none comes for it then, and its count of steps waits). */
AI_PLUGIN_EXPORT int ai_plugin_car_step(void *plugin, const AiPluginSnapshot *snapshot);
/* With AI_PLUGIN_CAP_CONTROL. Before one step of the car's physics (the cars on the player's full model, the same
   steps as ai_plugin_car_step): the engine fills the control with the stock controller's commands of the step, the
   plugin sets the fields it gives (control->set) and writes them, and answers 0. A non-zero answer hands the car back
   to the stock controller and nothing more is asked of the plugin in the session. */
AI_PLUGIN_EXPORT int ai_plugin_car_control(void *plugin, int32_t slot, AiPluginControl *control);
/* The session ends (the next one begins with ai_plugin_session_begin again; the plugin keeps what it keeps). */
AI_PLUGIN_EXPORT int ai_plugin_session_end(void *plugin);

#ifdef __cplusplus
}
#endif

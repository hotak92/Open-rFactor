/* SPDX-License-Identifier: MPL-2.0 */
/* Copyright (c) 2026 retromodding90 and the Open-rFactor contributors */
#pragma once

/* The AI's plugin point, version 1: what a plugin is written against (docs/AI_PLUGIN.md). A plugin is a library of
   the machine (a DLL on the PC) that the player names in his profile, for an external driver or a tool. The engine
   (ai_plugin.c) loads it when a session begins, calls the functions a plugin exports (at the end of this file), and
   hands it what the AI cars are: it receives. This header is all a plugin needs: it includes nothing else, and it is
   the same for C and C++.

   What a plugin is given today: each session's AI cars, and the state of a car **after each step of its physics** while
   it runs on the player's full model (steps of 1/360 s of physics time), each snapshot numbered by the car's steps and
   stamped with its physics time and the session's clock. The controls of a car, which a plugin would give back before each step, are reserved
   (AiPluginControl): no engine offers them in this version, and nothing of what a plugin computes goes back to the
   game.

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

#define AI_PLUGIN_ABI_VERSION 1u
#define AI_PLUGIN_MAX_WHEELS 4u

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
    AI_PLUGIN_CAP_CONTROL = 1u << 1  /* ai_plugin_car_control: the controls before each step. Reserved: no engine
                                        offers it in this version */
};

/* The engine's structures, for ai_plugin_struct_size. */
enum AiPluginStruct {
    AI_PLUGIN_STRUCT_HOST = 1,      /* AiPluginHost */
    AI_PLUGIN_STRUCT_SESSION = 2,   /* AiPluginSession */
    AI_PLUGIN_STRUCT_INSTANCE = 3,  /* AiPluginInstance */
    AI_PLUGIN_STRUCT_CAR = 4,       /* AiPluginCar */
    AI_PLUGIN_STRUCT_SNAPSHOT = 5,  /* AiPluginSnapshot */
    AI_PLUGIN_STRUCT_WHEEL = 6,     /* AiPluginWheel */
    AI_PLUGIN_STRUCT_CONTROL = 7    /* AiPluginControl */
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
} AiPluginSnapshot;

/* The fields of AiPluginControl a plugin gives: those in `set` are taken, the others are held (the physics keeps the
   value the plugin last gave). */
#define AI_PLUGIN_CTRL_STEER 1u << 0
#define AI_PLUGIN_CTRL_THROTTLE 1u << 1
#define AI_PLUGIN_CTRL_BRAKE 1u << 2
#define AI_PLUGIN_CTRL_CLUTCH 1u << 3
#define AI_PLUGIN_CTRL_GEAR 1u << 4

/* What a plugin gives for a car's controls before one of the steps of its physics (ai_plugin_car_control): the
   player's own commands, as his controller gives them. **Reserved for a later version**: no engine offers
   AI_PLUGIN_CAP_CONTROL today, so ai_plugin_car_control is never called; the structure is here that enabling it be no
   change of the interface. The plugin writes it whole (struct_size is sizeof(AiPluginControl)). */
typedef struct AiPluginControl {
    uint32_t struct_size;       /* sizeof(AiPluginControl) */
    uint32_t abi_version;       /* AI_PLUGIN_ABI_VERSION */
    int32_t slot;               /* the car the controls are for */
    uint32_t set;               /* AI_PLUGIN_CTRL_*: the fields given */
    float steer;                /* -1 left .. 1 right */
    float throttle;             /* 0..1 */
    float brake;                /* 0..1 */
    float clutch;               /* 0..1: the Clutch In pedal */
    int32_t gear;               /* -1 reverse, 0 neutral, 1 the first */
    uint32_t reserved;
} AiPluginControl;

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
/* With AI_PLUGIN_CAP_CONTROL. Reserved: never called in this version. Before one step of the car's physics: the plugin
   writes the controls it gives, and answers 0. */
AI_PLUGIN_EXPORT int ai_plugin_car_control(void *plugin, int32_t slot, AiPluginControl *control);
/* The session ends (the next one begins with ai_plugin_session_begin again; the plugin keeps what it keeps). */
AI_PLUGIN_EXPORT int ai_plugin_session_end(void *plugin);

#ifdef __cplusplus
}
#endif

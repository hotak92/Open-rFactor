/* SPDX-License-Identifier: MPL-2.0 */
/* Copyright (c) 2026 retromodding90 and the Open-rFactor contributors */
/* The AI's plugin point (port tool, docs/AI_PLUGIN.md): a library the player names in his profile is begun at each
   session, told its AI cars, and receives what each of them is after each step of its physics while it runs on the
   player's full model (~AI Player Physics, docs/AI_PLAYER_PHYSICS.md: the physics' step hook, phys_set_step_hook, set
   here for the session). It may also be given the track and each car's merged data (AI_PLUGIN_CAP_DATA), and give a
   car's controls back before each step (AI_PLUGIN_CAP_CONTROL): the fields it sets are taken, the rest held, and a car
   it shifts has the automatic aids step aside. A plugin that gives nothing (or none named, or one that cannot be
   loaded, is refused or fails) leaves the game exactly as without the plugin point. The interface a plugin is written
   against is ai_plugin_abi.h. */
#include "ai.h"
#include "ai_plugin.h"
#include "ai_plugin_abi.h"

#include "apps.h"
#include "common.h"
#include "fsutil.h"
#include "gamerand.h"
#include "garage.h"
#include "loadbar.h"
#include "objects.h"
#include "particles.h"
#include "physics.h"
#include "plat.h"
#include "port.h"
#include "prof.h"
#include "results.h"
#include "rfm.h"
#include "scalar.h"
#include "settings.h"
#include "simthread.h"
#include "spin.h"
#include "track.h"
#include "vehrefs.h"
#include "vfx.h"
#include "water.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "simmath.h" /* last: the C library's transcendental functions are poisoned after it */

#include "simeval.h"
#include "simvec.h"

#include "ai_internal.h" /* last, as in every file of the AI: it needs the headers above */

/* The plugin's exports: the six every plugin has, and the two a plugin has with their capability. */
typedef struct AiPluginApi {
    uint32_t (*abi_version)(void);
    uint32_t (*struct_size)(uint32_t type);
    int (*session_begin)(const AiPluginHost *host, const AiPluginSession *session, AiPluginInstance *instance);
    int (*car_add)(void *plugin, const AiPluginCar *car);
    int (*car_remove)(void *plugin, int32_t slot);
    int (*session_end)(void *plugin);
    int (*car_step)(void *plugin, const AiPluginSnapshot *snapshot); /* with AI_PLUGIN_CAP_STEP */
    int (*car_control)(void *plugin, int32_t slot, AiPluginControl *control); /* with AI_PLUGIN_CAP_CONTROL */
} AiPluginApi;

static void (*g_log)(const char *line);
/* The library, kept from session to session once opened (a plugin keeps what it learnt; it is never closed by the
   game), and the path the profile names it by: "" when none is loaded. */
static void *g_lib;
static char g_lib_path[PATH_CAP];
static AiPluginApi g_api;
static void *g_plugin;        /* the plugin's instance, for one session */
static uint32_t g_caps;       /* what it uses in this session (AiPluginCap) */
static int g_failed;          /* it failed in this session: nothing more is asked of it */
static uint32_t g_session_id; /* the sessions begun, with a plugin or without */
static int g_hooked;          /* the physics' step hook is the plugin point's, for this session */
/* The AI's pass in course (ai_plugin_tick): its number since the start and the session's clock at its tick. */
static uint32_t g_ticks;
static double g_tick_clock;

/* The cars the steps are told for: each AI car of the field on the player's model, by its model's id (phys_full_id),
   put as the plugin is told the car and taken out when it leaves. A step finds its car without a search: an open table
   more than twice the field's size, the id's low bits its place. */
#define STEP_CARS 256 /* a power of two */
_Static_assert(STEP_CARS >= 2 * GAME_FIELD_MAX, "the table of the stepped cars stays at least half empty");
_Static_assert(AI_PLUGIN_MAX_GEARS == PHYS_VEH_GEARS, "the vehicle's gear ratios match the physics reader's");
_Static_assert(AI_PLUGIN_CURVE_POINTS == PHYS_VEH_CURVE, "the vehicle's curve points match the physics reader's");
typedef struct StepCar {
    int id;        /* the car's model's id; 0: a free place */
    int slot;      /* the car's slot (AiPluginCar.slot) */
    int started;   /* its first step since it was told is seen: t0 is set */
    double t0;     /* the car's physics clock at the start of that first step: its steps are counted from it */
    double t_step; /* the car's physics clock at the start of the step in course */
    uint32_t tick; /* the AI's pass of the car's call in course (g_ticks) */
    double t_call; /* the car's physics clock at the start of that call (its first step in the pass) */
    /* The controls of the step in course (the applied echo): what the plugin set (0 when it set none or asks for no
       control), the merged commands the step consumes, and the gear asked of it. Captured before the step, handed in
       its snapshot after. */
    uint32_t takes;       /* what the driver takes over for the car (PHYS_TAKE_*), its last answer's latch */
    uint32_t applied_set; /* the AI_PLUGIN_CTRL_* bits the plugin set on this step */
    float applied[5];     /* steer, throttle, brake, clutch, handbrake: the merged commands */
    int32_t applied_gear; /* the gear asked of the step (direct, else the call's request), PHYS_NO_GEAR none */
} StepCar;
static StepCar g_step_cars[STEP_CARS];

/* A line of the plugin point in the log. */
static void plugin_say(const char *fmt, ...) {
    char text[512], line[600];
    va_list ap;
    if (!g_log) return;
    va_start(ap, fmt);
    vsnprintf(text, sizeof(text), fmt, ap);
    va_end(ap);
    snprintf(line, sizeof(line), "ai plugin: %s", text);
    g_log(line);
}

/* AiPluginHost.log_line: the plugin's own lines, named as the plugin's in the log. */
static void plugin_log(const char *text) {
    char line[1024];
    snprintf(line, sizeof(line), "ai plugin: %s", text);
    if (g_log) g_log(line);
}

/* The library is forgotten: closed, and nothing of it is called again. */
static void library_forget(void) {
    if (g_lib) plat_lib_close(g_lib);
    g_lib = 0;
    g_lib_path[0] = 0;
    memset(&g_api, 0, sizeof(g_api));
}

/* The plugin's exports are taken, and the plugin is checked: its interface's number is this engine's, and its
   structures are the size of the engine's (ai_plugin_abi.h, the rule of the sizes). The two calls of the capabilities
   may be missing: a plugin that asks for one without it is refused at the session's beginning. 1 when the plugin can
   be begun; 0 and the reason in the log. */
static int library_check(const char *path) {
    static const struct { uint32_t type; uint32_t size; } sizes[] = {
        {AI_PLUGIN_STRUCT_HOST, (uint32_t)sizeof(AiPluginHost)},
        {AI_PLUGIN_STRUCT_SESSION, (uint32_t)sizeof(AiPluginSession)},
        {AI_PLUGIN_STRUCT_INSTANCE, (uint32_t)sizeof(AiPluginInstance)},
        {AI_PLUGIN_STRUCT_CAR, (uint32_t)sizeof(AiPluginCar)},
        {AI_PLUGIN_STRUCT_SNAPSHOT, (uint32_t)sizeof(AiPluginSnapshot)},
        {AI_PLUGIN_STRUCT_WHEEL, (uint32_t)sizeof(AiPluginWheel)},
        {AI_PLUGIN_STRUCT_CONTROL, (uint32_t)sizeof(AiPluginControl)},
        {AI_PLUGIN_STRUCT_TRACK, (uint32_t)sizeof(AiPluginTrack)},
        {AI_PLUGIN_STRUCT_TRACK_POINT, (uint32_t)sizeof(AiPluginTrackPoint)},
        {AI_PLUGIN_STRUCT_VEHICLE, (uint32_t)sizeof(AiPluginVehicle)}
    };
    size_t i;
    g_api.abi_version = (uint32_t (*)(void))plat_lib_symbol(g_lib, "ai_plugin_abi_version");
    g_api.struct_size = (uint32_t (*)(uint32_t))plat_lib_symbol(g_lib, "ai_plugin_struct_size");
    g_api.session_begin = (int (*)(const AiPluginHost *, const AiPluginSession *, AiPluginInstance *))
        plat_lib_symbol(g_lib, "ai_plugin_session_begin");
    g_api.car_add = (int (*)(void *, const AiPluginCar *))plat_lib_symbol(g_lib, "ai_plugin_car_add");
    g_api.car_remove = (int (*)(void *, int32_t))plat_lib_symbol(g_lib, "ai_plugin_car_remove");
    g_api.session_end = (int (*)(void *))plat_lib_symbol(g_lib, "ai_plugin_session_end");
    g_api.car_step = (int (*)(void *, const AiPluginSnapshot *))plat_lib_symbol(g_lib, "ai_plugin_car_step");
    g_api.car_control = (int (*)(void *, int32_t, AiPluginControl *))plat_lib_symbol(g_lib, "ai_plugin_car_control");
    if (!g_api.abi_version || !g_api.struct_size || !g_api.session_begin || !g_api.car_add || !g_api.car_remove ||
        !g_api.session_end) {
        plugin_say("%s: not an AI plugin: one of its exports is missing", path);
        return 0;
    }
    if (g_api.abi_version() != AI_PLUGIN_ABI_VERSION) {
        plugin_say("%s: written for the AI plugin interface %u, this engine's is %u", path, g_api.abi_version(),
                   AI_PLUGIN_ABI_VERSION);
        return 0;
    }
    for (i = 0; i < sizeof(sizes) / sizeof(sizes[0]); i++) {
        uint32_t got = g_api.struct_size(sizes[i].type);
        if (got != sizes[i].size) {
            plugin_say("%s: its structure %u is %u bytes, this engine's %u", path, sizes[i].type, got,
                       sizes[i].size);
            return 0;
        }
    }
    return 1;
}

/* The library of the profile: kept when it is the one already loaded, else the former is forgotten and this one is
   opened and checked. 1 when a plugin can be begun. */
static int library_load(const char *path) {
    if (g_lib && !strcmp(g_lib_path, path)) return 1;
    library_forget();
    if (!path[0]) return 0;
    g_lib = plat_lib_open(path);
    if (!g_lib) {
        plugin_say("%s: not a library this machine can open; the AI stays the port's own", path);
        return 0;
    }
    if (!library_check(path)) {
        library_forget();
        return 0;
    }
    snprintf(g_lib_path, sizeof(g_lib_path), "%s", path);
    return 1;
}

/* The stepped car of a model's id; 0 when the id is no car told to the plugin (the player's car under the AI, a car
   still being planted). */
static StepCar *step_car(int id) {
    unsigned i, at = (unsigned)id & (STEP_CARS - 1);
    for (i = 0; i < STEP_CARS; i++) {
        StepCar *e = &g_step_cars[(at + i) & (STEP_CARS - 1)];
        if (e->id == id) return e;
        if (!e->id) return 0;
    }
    return 0;
}

/* A stepped car put in the table, whole: at its place the record given, a new one (told: its id and its slot, the rest 0)
   or one kept, that a car told again starts again and no other loses what it holds. */
static void step_car_put(const StepCar *car) {
    unsigned i, at = (unsigned)car->id & (STEP_CARS - 1);
    for (i = 0; i < STEP_CARS; i++) {
        StepCar *e = &g_step_cars[(at + i) & (STEP_CARS - 1)];
        if (e->id && e->id != car->id) continue;
        *e = *car;
        return;
    }
}

/* A car that left (its slot): the table is made again without it, that no place of it is left in the way. Every other
   car's record goes back whole (a copy was taken first): its clock origin and its step's bookkeeping, and the latch of
   what its driver takes over, which the aid levels and the command path read: a Boot must not hand a driven car's
   gears and aids back to the automatic ones, nor number its steps again. */
static void step_car_drop(int slot) {
    static StepCar was[STEP_CARS];
    int i;
    memcpy(was, g_step_cars, sizeof(was));
    memset(g_step_cars, 0, sizeof(g_step_cars));
    for (i = 0; i < STEP_CARS; i++)
        if (was[i].id && was[i].slot != slot) step_car_put(&was[i]);
}

static void step_unhook(void) {
    if (g_hooked) phys_set_step_hook(0);
    g_hooked = 0;
    memset(g_step_cars, 0, sizeof(g_step_cars));
}

/* The plugin's session ends: its instance is let go, and it failed or not, it is asked nothing more. */
static void session_close(void) {
    int code;
    step_unhook();
    if (!g_plugin) return;
    code = g_api.session_end(g_plugin);
    g_plugin = 0;
    g_caps = 0;
    g_failed = 0;
    if (code) plugin_say("%s: the end of its session not taken (%d)", path_base(g_lib_path), code);
}

/* The plugin failed on a car: said once, and nothing more is asked of it in this session. */
static void failed(int slot, const char *what, int code) {
    g_failed = 1;
    step_unhook();
    plugin_say("%s: car %d: %s (%d): nothing more is asked of the plugin in this session; the AI stays the port's own",
               path_base(g_lib_path), slot, what, code);
}

/* The snapshot of the loaded car, as its step left it, in a copy: what the HUD and the AI read of a car (physics.h),
   by its readers that write nothing (never phys_wheels: on the player's full model it takes the model into the car).
   step: the car's steps so far, this one the last; hz: its physics' steps a second; session_s: the session's clock at
   the step's end. */
static void snapshot_of(AiPluginSnapshot *s, int slot, uint64_t step, uint32_t hz, double session_s) {
    PhysProbe probe;
    float steer[4];
    int k;
    memset(s, 0, sizeof(*s));
    s->struct_size = (uint32_t)sizeof(*s);
    s->abi_version = AI_PLUGIN_ABI_VERSION;
    s->slot = slot;
    s->physics_hz = hz;
    s->step = step;
    s->physics_time = (double)step / (double)hz;
    s->session_time = session_s;
    s->dt = (float)(1.0 / (double)hz);
    phys_pose(s->position, s->rotation);
    phys_body(0, 0, s->velocity);
    phys_accel(s->acceleration);
    phys_probe(&probe);
    for (k = 0; k < 3; k++) {
        s->local_velocity[k] = probe.local_vel[k];
        s->local_angular_velocity[k] = probe.local_rot[k];
    }
    s->rpm = probe.rpm;
    s->gear = probe.gear;
    s->wheel_count = AI_PLUGIN_MAX_WHEELS;
    phys_steer_angles(steer);
    for (k = 0; k < 4; k++) {
        AiPluginWheel *w = &s->wheels[k];
        w->spin = probe.wheel_rot[k];
        w->load = probe.wheel_load[k];
        w->radius = probe.roll_radius[k];
        w->steer = steer[k];
        w->tread_temp = probe.tread_temp[k];
        w->slip_sin = probe.wheel_slip[k];
        w->lateral_force = probe.wheel_lat[k];
        w->deflection = probe.wheel_defl[k];
        w->surface = probe.surface[k];
    }
}

/* The physics' step hook (physics.h PhysStepHook), at each step of 1/360 s of a car on the player's model, the car
   loaded. Before the step it gives the controls as they are (the controls are reserved: a hook that changes nothing
   changes nothing) and notes the car's physics clock: at the car's first step since it was told, the zero its steps
   are counted from; at its first step in the AI's pass, the start of its call. */
/* What the driver takes over for a car (PhysStepHook.aids): the latch of its last answer, read at the call's start
   (the aid levels) and at each step (the command path). 0 for a car not told to the plugin. */
static int step_aids(void *ctx, int id) {
    StepCar *e = step_car(id);
    (void)ctx;
    return e ? (int)e->takes : 0;
}

/* The aid lift said once when the latch changes (the run's evidence of which aids a car keeps): the automatic box,
   Auto Lift and Auto Blip step aside for a driver that asks the gears, the auto clutch too when it works the clutch. */
static void takes_say(const StepCar *e, uint32_t takes) {
    const char *what;
    if (takes == e->takes) return;
    if (!(takes & PHYS_TAKE_GEAR))
        what = takes & PHYS_TAKE_CMD ? "the driver gives the controls (the aids stay)" :
               "the driver gives the controls back: the automatic aids return";
    else if (takes & PHYS_TAKE_CLUTCH)
        what = "the driver takes the gears and the clutch: the automatic box, Auto Lift, Auto Blip and the auto clutch "
               "step aside";
    else
        what = "the driver takes the gears: the automatic box, Auto Lift and Auto Blip step aside; the auto clutch stays";
    plugin_say("%s: car %d: %s", path_base(g_lib_path), e->slot, what);
}

/* Before the step: the controls of it. With AI_PLUGIN_CAP_CONTROL the plugin is asked (the stock controller's commands
   given it, that it sees what it overrides); the fields it sets are taken into the copy the step consumes, the rest
   held, and the latch of what it takes over kept for the aid levels and the command path. A non-zero answer hands the
   car back (failed: the hook cleared, the stock controller's own commands apply untouched). The merged commands are
   captured for the snapshot's applied echo, whether or not the plugin wrote. The car's physics clock is noted too: at
   its first step since it was told the zero its steps are counted from, at its first step in the AI's pass the start
   of its call. */
static void step_before(void *ctx, int id, PhysInput *in, double t) {
    StepCar *e = step_car(id);
    (void)ctx;
    if (!e) return;
    if (!e->started) {
        e->started = 1;
        e->t0 = t;
    }
    if (e->tick != g_ticks) {
        e->tick = g_ticks;
        e->t_call = t;
    }
    e->t_step = t;
    e->applied_set = 0;
    if ((g_caps & AI_PLUGIN_CAP_CONTROL) && !g_failed) {
        AiPluginControl ctl;
        uint32_t takes;
        int code, gear;
        memset(&ctl, 0, sizeof(ctl));
        ctl.struct_size = (uint32_t)sizeof(ctl);
        ctl.abi_version = AI_PLUGIN_ABI_VERSION;
        ctl.slot = e->slot;
        ctl.steer = in->steer;
        ctl.throttle = in->throttle;
        ctl.brake = in->brake;
        ctl.clutch = in->clutch;
        ctl.handbrake = in->handbrake;
        ctl.gear = in->direct_on ? in->direct : in->select_gear;
        code = g_api.car_control(g_plugin, e->slot, &ctl);
        if (code) {
            failed(e->slot, "its controls before a step of its physics not taken", code);
            return;
        }
        takes = (ctl.set ? PHYS_TAKE_CMD : 0) |
                ((ctl.set & (AI_PLUGIN_CTRL_GEAR | AI_PLUGIN_CTRL_CLUTCH)) ? PHYS_TAKE_GEAR : 0) |
                ((ctl.set & AI_PLUGIN_CTRL_CLUTCH) ? PHYS_TAKE_CLUTCH : 0);
        takes_say(e, takes);
        e->takes = takes;
        e->applied_set = ctl.set;
        if (ctl.set & AI_PLUGIN_CTRL_STEER) in->steer = ctl.steer;
        if (ctl.set & AI_PLUGIN_CTRL_THROTTLE) in->throttle = ctl.throttle;
        if (ctl.set & AI_PLUGIN_CTRL_BRAKE) in->brake = ctl.brake;
        if (ctl.set & AI_PLUGIN_CTRL_CLUTCH) in->clutch = ctl.clutch;
        if (ctl.set & AI_PLUGIN_CTRL_HANDBRAKE) in->handbrake = ctl.handbrake;
        if ((ctl.set & AI_PLUGIN_CTRL_GEAR) && ctl.gear != AI_PLUGIN_GEAR_NONE) {
            /* The driver's gear of this step, a direct request. AI_PLUGIN_GEAR_NONE with GEAR set asks none: the gear is
               held, and the latch above keeps the automatic box and the stock controller's request off the car all the
               same (a "keep" is never taken for a gear, the reverse least of all). */
            gear = ctl.gear < -1 ? -1 : ctl.gear > PHYS_GEARS_MAX ? PHYS_GEARS_MAX : ctl.gear;
            in->direct_on = 1;
            in->direct = (signed char)gear;
        }
    }
    e->applied[0] = in->steer;
    e->applied[1] = in->throttle;
    e->applied[2] = in->brake;
    e->applied[3] = in->clutch;
    e->applied[4] = in->handbrake;
    /* The gear asked of the step: the plugin's direct gear; else the stock controller's request as the copy holds it,
       which the physics gives to the first step of a call only (it says NONE on the others) and to no step while the
       driver holds the gears (physics.c integrate leaves it out); else none. */
    e->applied_gear = in->direct_on ? in->direct : (e->takes & PHYS_TAKE_GEAR) ? AI_PLUGIN_GEAR_NONE : in->select_gear;
}

/* After the step: the snapshot, numbered from the car's physics clock alone, nothing counted. The step's length h is
   the clock's advance over it, and the physics' rate the whole number nearest 1 / h (360); the car's steps since its
   zero are (t - t0) / h to the nearest whole: the number is the clock's, not a count of the calls. The physics time
   handed is that number over the rate, and dt one step of that rate. The session's time is the pass's tick clock plus
   the steps of the car's call so far, (t - the call's start) / h to the nearest whole, over the rate: the same for two
   cars at the same step of a pass. A step of no length (a call of 0 s) moves the car's physics by nothing: no
   snapshot. */
static void step_after(void *ctx, int id, double t) {
    StepCar *e = step_car(id);
    AiPluginSnapshot s;
    double h, hz, n, k;
    int code;
    (void)ctx;
    if (!e || !e->started || g_failed) return;
    if (!(g_caps & AI_PLUGIN_CAP_STEP)) return; /* a driver that asks the controls only takes no snapshots */
    h = t - e->t_step;
    if (!(h > 0)) return;
    /* (each to the nearest whole: + 0.5, the positive number's whole part) */
    hz = 1.0 / h + 0.5;
    n = (t - e->t0) / h + 0.5;
    k = (t - e->t_call) / h + 0.5;
    if (!(hz >= 1 && hz < 1e6) || !(n >= 1 && n < 9.0e15) || !(k >= 1 && k < 1e6)) return;
    snapshot_of(&s, e->slot, (uint64_t)n, (uint32_t)hz,
                g_tick_clock + (double)(uint32_t)k / (double)(uint32_t)hz);
    /* The applied echo: the commands the step consumed (captured before it), the plugin's where it set them. */
    s.applied_set = e->applied_set;
    s.applied_steer = e->applied[0];
    s.applied_throttle = e->applied[1];
    s.applied_brake = e->applied[2];
    s.applied_clutch = e->applied[3];
    s.applied_handbrake = e->applied[4];
    s.applied_gear_request = e->applied_gear;
    code = g_api.car_step(g_plugin, &s);
    if (code) failed(e->slot, "its state after a step of its physics not taken", code);
}

void ai_plugin_set_log(void (*fn)(const char *line)) {
    g_log = fn;
}

/* The track as the engine's parsed waypoints (AiPluginTrack), filled at the session's beginning from the AIW the
   session loaded (track_line, track_ai): the merged truth the game's AI drives on, not the file's text. The points'
   buffer is kept from session to session, grown as a track needs; the plugin is given it for the call only. */
static AiPluginTrack g_track;
static AiPluginTrackPoint *g_track_pts;
static int g_track_cap;

static void track_take(void) {
    int n = track_line_count(), i;
    TrackAi ai;
    memset(&g_track, 0, sizeof(g_track));
    g_track.struct_size = (uint32_t)sizeof(g_track);
    g_track.abi_version = AI_PLUGIN_ABI_VERSION;
    if (n <= 0) return; /* no track or no AIW (a network session): the session is given none */
    if (n > g_track_cap) {
        AiPluginTrackPoint *grown = realloc(g_track_pts, (size_t)n * sizeof(*grown));
        if (!grown) return;
        g_track_pts = grown;
        g_track_cap = n;
    }
    for (i = 0; i < n; i++) {
        TrackPoint p;
        AiPluginTrackPoint *q = &g_track_pts[i];
        track_line(i, &p);
        q->struct_size = (uint32_t)sizeof(*q);
        q->abi_version = AI_PLUGIN_ABI_VERSION;
        q->x = p.x; q->y = p.y; q->z = p.z;
        q->along = p.along;
        q->next = p.next; q->prev = p.prev;
        q->link = p.link; q->pit_to = p.pit_to; q->branch = p.branch;
        q->dry = p.dry; q->wet = p.wet;
        q->in_lat = p.in_lat; q->out_lat = p.out_lat;
        q->width_l = p.width_l; q->width_r = p.width_r;
        q->far_l = p.far_l; q->far_r = p.far_r;
        q->cut_l = p.cut_l; q->cut_r = p.cut_r;
        q->coll_l = p.coll_l; q->coll_r = p.coll_r;
        q->nx = p.nx; q->ny = p.ny; q->nz = p.nz;
        q->path0 = p.path0; q->groove_lat = p.groove_lat; q->galpha = p.galpha;
        q->locked = p.locked; q->wpse = p.wpse;
    }
    track_ai(&ai);
    g_track.point_count = n;
    g_track.pitlanes = track_pitlanes();
    g_track.lap_length = track_lap_length();
    g_track.worst = ai.worst; g_track.mid = ai.mid; g_track.best = ai.best;
    g_track.range = ai.range; g_track.slow = ai.slow; g_track.lane = ai.lane;
    g_track.stiff[0] = ai.stiff[0]; g_track.stiff[1] = ai.stiff[1]; g_track.stiff[2] = ai.stiff[2];
    g_track.fuel_use = ai.fuel_use;
    g_track.lines = ai.lines; g_track.pit_path = ai.pit_path;
    g_track.points = g_track_pts;
}

/* The car's merged data (AiPluginVehicle) from the physics' reader of its saved state (phys_veh_data), for the call
   only. The groups are valid as the reader fills them; the engine's curve only when it has points. */
static void vehicle_of(AiPluginVehicle *v, const PhysVehData *d, int slot) {
    int i;
    memset(v, 0, sizeof(*v));
    v->struct_size = (uint32_t)sizeof(*v);
    v->abi_version = AI_PLUGIN_ABI_VERSION;
    v->slot = slot;
    v->valid = AI_PLUGIN_VEH_STATIC | AI_PLUGIN_VEH_GEARBOX | AI_PLUGIN_VEH_AERO | AI_PLUGIN_VEH_TYRE |
               AI_PLUGIN_VEH_BRAKE;
    if (d->curve_n > 0) v->valid |= AI_PLUGIN_VEH_ENGINE;
    v->mass_kg = d->mass_kg;
    v->gear_count = d->gear_count;
    for (i = 0; i < (int)AI_PLUGIN_MAX_GEARS; i++) v->gear_ratio[i] = d->gear_ratio[i];
    v->final_drive = d->final_drive;
    v->steer_lock_rad = d->steer_lock_rad;
    v->wheelbase_m = d->wheelbase_m;
    v->track_front_m = d->track_front_m;
    v->track_rear_m = d->track_rear_m;
    v->cog_height_m = d->cog_height_m;
    for (i = 0; i < 3; i++) v->body_center[i] = d->body_center[i];
    v->rev_limit_rpm = d->rev_limit_rpm;
    v->radius_fl = d->radius[0];
    v->radius_fr = d->radius[1];
    v->radius_rl = d->radius[2];
    v->radius_rr = d->radius[3];
    v->curve_n = (uint16_t)d->curve_n;
    for (i = 0; i < d->curve_n; i++) {
        v->curve_rpm[i] = d->curve_rpm[i];
        v->curve_torque[i] = d->curve_torque[i];
        v->curve_back[i] = d->curve_back[i];
    }
    v->semi_automatic = d->semi_automatic;
    v->clutch_present = d->clutch_present;
    v->upshift_delay_s = d->upshift_delay_s;
    v->downshift_delay_s = d->downshift_delay_s;
    v->aero_drag_base = d->aero_drag_base;
    for (i = 0; i < 18; i++) v->aero_vec[i] = d->aero_vec[i];
    for (i = 0; i < 3; i++) {
        v->load_sens[i] = d->load_sens[i];
        v->load_sens_lat[i] = d->load_sens_lat[i];
        v->load_sens_long[i] = d->load_sens_long[i];
    }
    v->dry_lat_long[0] = d->dry_lat_long[0];
    v->dry_lat_long[1] = d->dry_lat_long[1];
    v->slip_peak_lat = d->slip_peak_lat;
    v->slip_peak_long = d->slip_peak_long;
    v->slip_at_peak = d->slip_at_peak;
    v->rolling_resistance = d->rolling_resistance;
    for (i = 0; i < 4; i++) v->brake_torque[i] = d->brake_torque[i];
    v->brake_torque_ai_present = d->brake_torque_ai_present;
    v->brake_press_max = d->brake_press_max;
}

void ai_plugin_start(void) {
    const char *path = settings_string("External AI Plugin", "");
    AiPluginHost host;
    AiPluginSession session;
    AiPluginInstance instance;
    int d, code;
    session_close();
    if (!path[0] || !library_load(path)) return;
    memset(&host, 0, sizeof(host));
    host.struct_size = (uint32_t)sizeof(host);
    host.abi_version = AI_PLUGIN_ABI_VERSION;
    host.capabilities = AI_PLUGIN_CAP_STEP | AI_PLUGIN_CAP_CONTROL | AI_PLUGIN_CAP_DATA;
    host.max_cars = (uint32_t)g_cap;
    host.log_dir = settings_string("External AI Plugin Log", "");
    host.log_line = plugin_log;
    memset(&session, 0, sizeof(session));
    session.struct_size = (uint32_t)sizeof(session);
    session.abi_version = AI_PLUGIN_ABI_VERSION;
    session.id = ++g_session_id;
    track_take();
    session.track = g_track.point_count ? &g_track : 0;
    memset(&instance, 0, sizeof(instance));
    code = g_api.session_begin(&host, &session, &instance);
    if (code || instance.struct_size != sizeof(instance) || !instance.plugin) {
        plugin_say("%s: session %u not begun: %s", path, session.id,
                   code ? "the plugin did not take it" : "its answer is not a whole AiPluginInstance");
        return;
    }
    /* It began: refused all the same, its end is told, that it closes what it opened. */
    if (instance.capabilities & ~host.capabilities) {
        g_api.session_end(instance.plugin);
        plugin_say("%s: session %u not begun: the plugin asks for what this engine does not do; the AI stays the "
                   "port's own", path, session.id);
        return;
    }
    if ((instance.capabilities & AI_PLUGIN_CAP_STEP) && !g_api.car_step) {
        g_api.session_end(instance.plugin);
        plugin_say("%s: session %u not begun: the plugin asks for the steps and has not the call that takes them",
                   path, session.id);
        return;
    }
    if ((instance.capabilities & AI_PLUGIN_CAP_CONTROL) && !g_api.car_control) {
        g_api.session_end(instance.plugin);
        plugin_say("%s: session %u not begun: the plugin asks for the controls and has not the call that gives them",
                   path, session.id);
        return;
    }
    g_plugin = instance.plugin;
    g_caps = instance.capabilities;
    plugin_say("%s: session %u begun: the plugin receives, the AI stays the port's own", path, session.id);
    if (g_caps & (AI_PLUGIN_CAP_STEP | AI_PLUGIN_CAP_CONTROL)) {
        /* The steps are those of the cars on the player's model: with ~AI Player Physics off in this session (or in
           a network session, where it is off) there are none, and the plugin is told the session and its cars
           only. The hook is set for the steps (CAP_STEP) or the controls before them (CAP_CONTROL), or both. */
        if (g_ai_full) {
            static const PhysStepHook hook = {step_before, step_after, 0, step_aids};
            phys_set_step_hook(&hook);
            g_hooked = 1;
        } else {
            plugin_say("%s: session %u: no steps: the AI cars are not on the player's physics (~AI Player Physics "
                       "off); the plugin is told the session and its cars only", path, session.id);
        }
    }
    for (d = 0; d < g_count && !g_failed; d++)
        if (!g_bot[d].booted) ai_plugin_add(&g_bot[d]);
}

void ai_plugin_end(void) {
    session_close();
}

void ai_plugin_add(const Bot *b) {
    AiPluginCar car;
    AiPluginVehicle veh;
    PhysVehData vd;
    int code;
    if (!g_plugin || g_failed) return;
    memset(&car, 0, sizeof(car));
    car.struct_size = (uint32_t)sizeof(car);
    car.abi_version = AI_PLUGIN_ABI_VERSION;
    car.slot = b->slot;
    car.vehicle = b->veh;
    car.vehicle_file = b->veh_file;
    car.upgrade_code = b->up_has ? b->up_code : 0;
    car.upgrade_code_size = b->up_has ? (uint32_t)sizeof(b->up_code) : 0;
    /* The car's merged data, read from its saved state (the car is planted and captured before it is told): the
       engine's exact current values, its upgrades and setup applied. For the call only. */
    if ((g_caps & AI_PLUGIN_CAP_DATA) && b->car && phys_veh_data(b->car, &vd)) {
        vehicle_of(&veh, &vd, b->slot);
        car.vehicle_data = &veh;
    }
    code = g_api.car_add(g_plugin, &car);
    if (code) {
        failed(b->slot, "not taken as a car of the session", code);
        return;
    }
    /* A car on the AI's own model (its PM refused by the player's model, docs/AI_PLAYER_PHYSICS.md) has no id and no
       steps. */
    if (g_hooked && phys_full_id(b->car)) {
        StepCar car;
        memset(&car, 0, sizeof(car));
        car.id = phys_full_id(b->car);
        car.slot = b->slot;
        step_car_put(&car);
    }
}

void ai_plugin_boot(int slot) {
    int code;
    if (!g_plugin || g_failed) return;
    if (g_hooked) step_car_drop(slot);
    code = g_api.car_remove(g_plugin, slot);
    if (code) failed(slot, "its leaving not taken", code);
}

void ai_plugin_tick(double clock_s) {
    g_ticks++;
    g_tick_clock = clock_s;
}

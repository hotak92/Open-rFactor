/* SPDX-License-Identifier: MPL-2.0 */
/* Copyright (c) 2026 retromodding90 and the Open-rFactor contributors */
/* The AI's plugin point (port tool, docs/AI_PLUGIN.md): a library the player names in his profile is begun at each
   session, told its AI cars, and receives what each of them is after each step of its physics while its model is
   stepped in sub-steps (the physics' sub-step hook calls ai_plugin_substep). It gives nothing back: the AI is the
   port's own, and without a plugin named, or when one cannot be loaded, is refused or fails, the game runs exactly as
   without the plugin point. The interface a plugin is written against is ai_plugin_abi.h. */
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
    int (*car_substep)(void *plugin, const AiPluginSnapshot *snapshot); /* with AI_PLUGIN_CAP_SUBSTEP */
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
static double g_tick_clock;   /* the session's clock at the AI's tick in course (ai_plugin_tick) */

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
        {AI_PLUGIN_STRUCT_CONTROL, (uint32_t)sizeof(AiPluginControl)}
    };
    size_t i;
    g_api.abi_version = (uint32_t (*)(void))plat_lib_symbol(g_lib, "ai_plugin_abi_version");
    g_api.struct_size = (uint32_t (*)(uint32_t))plat_lib_symbol(g_lib, "ai_plugin_struct_size");
    g_api.session_begin = (int (*)(const AiPluginHost *, const AiPluginSession *, AiPluginInstance *))
        plat_lib_symbol(g_lib, "ai_plugin_session_begin");
    g_api.car_add = (int (*)(void *, const AiPluginCar *))plat_lib_symbol(g_lib, "ai_plugin_car_add");
    g_api.car_remove = (int (*)(void *, int32_t))plat_lib_symbol(g_lib, "ai_plugin_car_remove");
    g_api.session_end = (int (*)(void *))plat_lib_symbol(g_lib, "ai_plugin_session_end");
    g_api.car_substep = (int (*)(void *, const AiPluginSnapshot *))plat_lib_symbol(g_lib, "ai_plugin_car_substep");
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

/* The plugin's session ends: its instance is let go, and it failed or not, it is asked nothing more. */
static void session_close(void) {
    int code;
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
    plugin_say("%s: car %d: %s (%d): nothing more is asked of the plugin in this session; the AI stays the port's own",
               path_base(g_lib_path), slot, what, code);
}

/* The snapshot of the loaded car, as its step left it, in a copy: what the HUD and the AI read of a car (physics.h),
   by its readers that write nothing (never phys_wheels: on the player's full model it takes the model into the car). */
static void snapshot_of(AiPluginSnapshot *s, const Bot *b, float dt, double clock_s, int substep, int substeps) {
    PhysProbe probe;
    float steer[4];
    int k;
    memset(s, 0, sizeof(*s));
    s->struct_size = (uint32_t)sizeof(*s);
    s->abi_version = AI_PLUGIN_ABI_VERSION;
    s->slot = b->slot;
    s->clock = clock_s;
    s->dt = dt;
    s->physics_hz = 1.0f / dt;
    s->substep = (uint32_t)substep;
    s->substeps = (uint32_t)substeps;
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

void ai_plugin_set_log(void (*fn)(const char *line)) {
    g_log = fn;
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
    host.capabilities = AI_PLUGIN_CAP_SUBSTEP;
    host.max_cars = (uint32_t)g_cap;
    host.log_dir = settings_string("External AI Plugin Log", "");
    host.log_line = plugin_log;
    memset(&session, 0, sizeof(session));
    session.struct_size = (uint32_t)sizeof(session);
    session.abi_version = AI_PLUGIN_ABI_VERSION;
    session.id = ++g_session_id;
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
    if ((instance.capabilities & AI_PLUGIN_CAP_SUBSTEP) && !g_api.car_substep) {
        g_api.session_end(instance.plugin);
        plugin_say("%s: session %u not begun: the plugin asks for the sub-steps and has not the call that takes them",
                   path, session.id);
        return;
    }
    g_plugin = instance.plugin;
    g_caps = instance.capabilities;
    plugin_say("%s: session %u begun: the plugin receives, the AI stays the port's own", path, session.id);
    for (d = 0; d < g_count && !g_failed; d++)
        if (!g_bot[d].booted) ai_plugin_add(&g_bot[d]);
}

void ai_plugin_end(void) {
    session_close();
}

void ai_plugin_add(const Bot *b) {
    AiPluginCar car;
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
    code = g_api.car_add(g_plugin, &car);
    if (code) failed(b->slot, "not taken as a car of the session", code);
}

void ai_plugin_boot(int slot) {
    int code;
    if (!g_plugin || g_failed) return;
    code = g_api.car_remove(g_plugin, slot);
    if (code) failed(slot, "its leaving not taken", code);
}

void ai_plugin_tick(double clock_s) {
    g_tick_clock = clock_s;
}

void ai_plugin_substep(int car, int substep, int substeps, float dt) {
    AiPluginSnapshot s;
    int code;
    if (!g_plugin || g_failed || !(g_caps & AI_PLUGIN_CAP_SUBSTEP)) return;
    if (car < 0 || car >= g_count) return; /* the safety car's and the player's car's passes are not told */
    /* The session's clock at the end of the sub-step. */
    snapshot_of(&s, &g_bot[car], dt, g_tick_clock + (double)(substep + 1) * dt, substep, substeps);
    code = g_api.car_substep(g_plugin, &s);
    if (code) failed(g_bot[car].slot, "its state after a step of its physics not taken", code);
}

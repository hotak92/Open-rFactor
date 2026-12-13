/* SPDX-License-Identifier: MPL-2.0 */
/* Copyright (c) 2026 retromodding90 and the Open-rFactor contributors */
/* The example plugin of the AI's plugin point (docs/AI_PLUGIN.md): the smallest plugin there is, and a check of the
   plugin point. It writes every snapshot it receives in a CSV file of the folder the player gives it (External AI
   Plugin Log), and at the end of each session a line per car in the engine's log: how many snapshots came for it,
   between which of its steps and physics times, and how many times the step's number did not follow the last one's
   (never, the plugin point's promise). It computes nothing and gives nothing back: it asks for no control, and no
   engine offers one in this version of the interface.
   Built by build.py; it needs game/ai_plugin_abi.h and nothing of the engine. */

#include "ai_plugin_abi.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define EXAMPLE_NAME "ai plugin example"
/* The cars are kept by their slot: those of a slot this big or more are counted, not detailed. */
#define EXAMPLE_CARS 128
#define EXAMPLE_FILE_CAP 64

typedef struct ExampleCar {
    int32_t slot;            /* 0: no car of this slot was told */
    char vehicle_file[EXAMPLE_FILE_CAP];
    uint32_t snapshots;
    uint32_t breaks;         /* the snapshots whose step is not the last one's + 1 */
    uint64_t first, last;    /* the step of its first and of its last snapshot */
    double first_time, last_time; /* their physics times */
} ExampleCar;

typedef struct Example {
    void (*log_line)(const char *text); /* the engine's, kept from the session's beginning to its end */
    uint32_t session;
    uint32_t beyond;         /* the cars told, and the snapshots received, of a slot EXAMPLE_CARS or more */
    uint32_t written;        /* the lines of the CSV file */
    FILE *csv;
    ExampleCar cars[EXAMPLE_CARS];
} Example;

/* The car of a slot: 0 for a slot out of the table (it is counted in Example.beyond). */
static ExampleCar *car_by_slot(Example *e, int32_t slot) {
    return slot > 0 && slot < EXAMPLE_CARS ? &e->cars[slot] : 0;
}

/* The CSV file of the folder the player gave, appended to from session to session; 0 and a line in the log when it
   cannot be opened (the snapshots are then counted only). */
static int csv_open(Example *e, const char *dir) {
    char path[600], line[640];
    snprintf(path, sizeof(path), "%s/ai_plugin_example.csv", dir);
    e->csv = fopen(path, "a");
    if (!e->csv) {
        snprintf(line, sizeof(line), EXAMPLE_NAME ": %s cannot be written: the snapshots are counted only", path);
        e->log_line(line);
        return 0;
    }
    /* Windows opens an append stream at position 0 even when it has bytes: seek, or each session writes a header. */
    fseek(e->csv, 0, SEEK_END);
    if (ftell(e->csv) > 0) return 1;
    /* One line per snapshot: its stamps, then the whole of it. step is the car's step, time its physics time at the
       step's end, session the session's clock then, hz the physics' steps a second. The rotation's nine are the car's three axes in the world (ax, ay,
       az, then the next); gx, gy, gz is the acceleration. */
    fputs("session,slot,step,time,session_time,dt,hz,x,y,z,ax,ay,az,bx,by,bz,cx,cy,cz,vx,vy,vz,lvx,lvy,lvz,", e->csv);
    fputs("wx,wy,wz,gx,gy,gz,rpm,gear,", e->csv);
    fputs("w0_spin,w0_load,w0_radius,w0_steer,w0_tread,w0_slip,w0_lat,w0_defl,w0_surface,", e->csv);
    fputs("w1_spin,w1_load,w1_radius,w1_steer,w1_tread,w1_slip,w1_lat,w1_defl,w1_surface,", e->csv);
    fputs("w2_spin,w2_load,w2_radius,w2_steer,w2_tread,w2_slip,w2_lat,w2_defl,w2_surface,", e->csv);
    fputs("w3_spin,w3_load,w3_radius,w3_steer,w3_tread,w3_slip,w3_lat,w3_defl,w3_surface\n", e->csv);
    return 1;
}

/* One line per snapshot: the whole of it, each value with the digits that give it back as it is. */
static void csv_write(Example *e, const AiPluginSnapshot *s) {
    FILE *f = e->csv;
    int k;
    fprintf(f, "%u,%d,%llu,%.17g,%.17g,%.9g,%u", e->session, s->slot, (unsigned long long)s->step, s->physics_time,
            s->session_time, (double)s->dt, s->physics_hz);
    for (k = 0; k < 3; k++) fprintf(f, ",%.9g", (double)s->position[k]);
    for (k = 0; k < 9; k++) fprintf(f, ",%.9g", (double)s->rotation[k]);
    for (k = 0; k < 3; k++) fprintf(f, ",%.9g", (double)s->velocity[k]);
    for (k = 0; k < 3; k++) fprintf(f, ",%.9g", (double)s->local_velocity[k]);
    for (k = 0; k < 3; k++) fprintf(f, ",%.9g", (double)s->local_angular_velocity[k]);
    for (k = 0; k < 3; k++) fprintf(f, ",%.9g", (double)s->acceleration[k]);
    fprintf(f, ",%.9g,%d", (double)s->rpm, s->gear);
    for (k = 0; k < 4; k++) {
        const AiPluginWheel *w = &s->wheels[k];
        fprintf(f, ",%.9g,%.9g,%.9g,%.9g,%.9g,%.9g,%.9g,%.9g,%d", (double)w->spin, (double)w->load,
                (double)w->radius, (double)w->steer, (double)w->tread_temp, (double)w->slip_sin,
                (double)w->lateral_force, (double)w->deflection, w->surface);
    }
    fputc('\n', f);
    e->written++;
    /* A program that ends in a session (a crash, a test's end) gives no end to the plugin: what is written is not
       lost, at most the last few steps. */
    if (e->written % 2000 == 0) fflush(f);
}

AI_PLUGIN_EXPORT uint32_t ai_plugin_abi_version(void) {
    return AI_PLUGIN_ABI_VERSION;
}

AI_PLUGIN_EXPORT uint32_t ai_plugin_struct_size(uint32_t type) {
    switch (type) {
        case AI_PLUGIN_STRUCT_HOST: return (uint32_t)sizeof(AiPluginHost);
        case AI_PLUGIN_STRUCT_SESSION: return (uint32_t)sizeof(AiPluginSession);
        case AI_PLUGIN_STRUCT_INSTANCE: return (uint32_t)sizeof(AiPluginInstance);
        case AI_PLUGIN_STRUCT_CAR: return (uint32_t)sizeof(AiPluginCar);
        case AI_PLUGIN_STRUCT_SNAPSHOT: return (uint32_t)sizeof(AiPluginSnapshot);
        case AI_PLUGIN_STRUCT_WHEEL: return (uint32_t)sizeof(AiPluginWheel);
        case AI_PLUGIN_STRUCT_CONTROL: return (uint32_t)sizeof(AiPluginControl);
        default: return 0;
    }
}

AI_PLUGIN_EXPORT int ai_plugin_session_begin(const AiPluginHost *host, const AiPluginSession *session,
                                             AiPluginInstance *instance) {
    Example *e;
    char line[896];
    /* The rule of the sizes (ai_plugin_abi.h): a host or a session smaller than what I know is not taken, and its log
       function may not be there: nothing can be said. */
    if (host->struct_size < sizeof(AiPluginHost) || session->struct_size < sizeof(AiPluginSession)) return 1;
    if (!(host->capabilities & AI_PLUGIN_CAP_STEP)) {
        host->log_line(EXAMPLE_NAME ": this engine's plugin point does not hand the cars' steps: not taken");
        return 1;
    }
    e = calloc(1, sizeof(Example));
    if (!e) {
        host->log_line(EXAMPLE_NAME ": no memory for its session");
        return 1;
    }
    e->log_line = host->log_line;
    e->session = session->id;
    if (host->log_dir[0]) csv_open(e, host->log_dir); /* when it fails, its line is in the log */
    memset(instance, 0, sizeof(*instance));
    instance->struct_size = (uint32_t)sizeof(*instance);
    instance->abi_version = AI_PLUGIN_ABI_VERSION;
    instance->capabilities = AI_PLUGIN_CAP_STEP;
    instance->plugin = e;
    snprintf(line, sizeof(line), EXAMPLE_NAME ": session %u begun: %s", session->id,
             e->csv ? "every snapshot goes to ai_plugin_example.csv of the log folder" :
             "the snapshots are counted only");
    host->log_line(line);
    return AI_PLUGIN_OK;
}

AI_PLUGIN_EXPORT int ai_plugin_car_add(void *plugin, const AiPluginCar *car) {
    Example *e = plugin;
    ExampleCar *c = car->struct_size < sizeof(AiPluginCar) ? 0 : car_by_slot(e, car->slot);
    if (!c) {
        e->beyond++;
        return AI_PLUGIN_OK;
    }
    memset(c, 0, sizeof(*c));
    c->slot = car->slot;
    /* The text is the engine's, for the call only: what is kept is copied. The path is kept by its name. */
    if (car->vehicle_file) {
        const char *slash = strrchr(car->vehicle_file, '/');
        const char *back = strrchr(car->vehicle_file, '\\');
        const char *name = slash > back ? slash + 1 : back ? back + 1 : car->vehicle_file;
        snprintf(c->vehicle_file, sizeof(c->vehicle_file), "%s", name);
    }
    return AI_PLUGIN_OK;
}

AI_PLUGIN_EXPORT int ai_plugin_car_remove(void *plugin, int32_t slot) {
    /* The car is told no more; what came for it stays in the session's count. */
    (void)plugin;
    (void)slot;
    return AI_PLUGIN_OK;
}

AI_PLUGIN_EXPORT int ai_plugin_car_step(void *plugin, const AiPluginSnapshot *s) {
    Example *e = plugin;
    ExampleCar *c = s->struct_size < sizeof(AiPluginSnapshot) ? 0 : car_by_slot(e, s->slot);
    if (!c || !c->slot) {
        e->beyond++;
        return AI_PLUGIN_OK;
    }
    if (s->step != (c->snapshots ? c->last + 1 : 1)) c->breaks++;
    if (!c->snapshots) {
        c->first = s->step;
        c->first_time = s->physics_time;
    }
    c->last = s->step;
    c->last_time = s->physics_time;
    c->snapshots++;
    if (e->csv) csv_write(e, s);
    return AI_PLUGIN_OK;
}

AI_PLUGIN_EXPORT int ai_plugin_session_end(void *plugin) {
    Example *e = plugin;
    uint32_t total = 0;
    int slot;
    char line[320];
    for (slot = 1; slot < EXAMPLE_CARS; slot++) {
        const ExampleCar *c = &e->cars[slot];
        if (!c->slot) continue;
        total += c->snapshots;
        if (!c->snapshots)
            snprintf(line, sizeof(line), EXAMPLE_NAME ": session %u, car %d (%s): 0 snapshots", e->session, c->slot,
                     c->vehicle_file);
        else
            snprintf(line, sizeof(line),
                     EXAMPLE_NAME ": session %u, car %d (%s): %u snapshots, its steps %llu to %llu (%.4f s to %.4f s "
                     "of its physics), %u breaks", e->session, c->slot, c->vehicle_file, c->snapshots,
                     (unsigned long long)c->first, (unsigned long long)c->last, c->first_time, c->last_time,
                     c->breaks);
        e->log_line(line);
    }
    snprintf(line, sizeof(line),
             EXAMPLE_NAME ": session %u ended: %u snapshots of the cars told, %u written to the CSV%s%s",
             e->session, total, e->written, e->csv ? "" : " (none was open)",
             e->beyond ? "; and some of slots out of the example's table" : "");
    e->log_line(line);
    if (e->csv) fclose(e->csv);
    free(e);
    return AI_PLUGIN_OK;
}

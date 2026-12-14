/* SPDX-License-Identifier: MPL-2.0 */
/* Copyright (c) 2026 retromodding90 and the Open-rFactor contributors */
/* The example plugin of the AI's plugin point (docs/AI_PLUGIN.md): the smallest plugin there is, and a check of the
   plugin point. It writes every snapshot it receives in a CSV file of the folder the player gives it (External AI
   Plugin Log), and at the end of each session a line per car in the engine's log: how many snapshots came for it,
   between which of its steps and physics times, and how many times the step's number did not follow the last one's
   (never, the plugin point's promise).

   A test mode (the environment variable AI_PLUGIN_EXAMPLE_MODE, read at the session's beginning) exercises the rest of
   the interface; without it the plugin receives only, as before:
     receive    the snapshots only (AI_PLUGIN_CAP_STEP), no control asked;
     control0   the controls asked (AI_PLUGIN_CAP_CONTROL) but nothing set: the race must stay byte-identical;
     gear       the stock gear written back each step, a "keep" left one (the automatic box, Auto Lift and Auto Blip
                step aside);
     gearclutch the stock gear and the clutch released written back (the auto clutch steps aside too);
     gearhold   neutral asked once, then held (GEAR set, AI_PLUGIN_GEAR_NONE) whatever the stock controller asks (it
                asks first from neutral at every call): the car must stay in neutral, the gears the driver's alone;
     data       the track and the first car's merged data dumped to the log folder (AI_PLUGIN_CAP_DATA).
   In the control modes the plugin checks each snapshot's applied echo against the control call of the same step (the
   commands it wrote and the stock ones it held), counts the mismatches, and that the stock controller's gear request
   comes at a call's first step only; in the gear modes, that the stock's request never overrides the driver's gear.
   Built by build.py; it needs game/ai_plugin_abi.h and nothing of the engine. */

#include "ai_plugin_abi.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define EXAMPLE_NAME "ai plugin example"
/* The cars are kept by their slot: those of a slot this big or more are counted, not detailed. */
#define EXAMPLE_CARS 128
#define EXAMPLE_FILE_CAP 64

/* The test modes (AI_PLUGIN_EXAMPLE_MODE). */
#define MODE_RECEIVE 0
#define MODE_CONTROL0 1
#define MODE_GEAR 2
#define MODE_GEARCLUTCH 3
#define MODE_DATA 4
#define MODE_GEARHOLD 5
/* The steps of a call of a car (the stock AI's pass is 1/40 s, the steps 1/360 s): the stock controller asks a gear
   once a call, so its request never comes at two steps nearer than this. */
#define EXAMPLE_CALL_STEPS 9

typedef struct ExampleCar {
    int32_t slot;            /* 0: no car of this slot was told */
    char vehicle_file[EXAMPLE_FILE_CAP];
    uint32_t snapshots;
    uint32_t breaks;         /* the snapshots whose step is not the last one's + 1 */
    uint64_t first, last;    /* the step of its first and of its last snapshot */
    double first_time, last_time; /* their physics times */
    /* The last control call of this car (the echo check): the stock commands received, the fields written, the gear
       asked. have_ctl 0 until its first control call (a car that takes no step has none). ctl_gear_in: the stock
       controller's gear the call handed (a "keep" is AI_PLUGIN_GEAR_NONE). */
    int have_ctl;
    uint32_t ctl_set;
    float ctl_steer, ctl_throttle, ctl_brake, ctl_clutch, ctl_handbrake;
    int32_t ctl_gear;
    int32_t ctl_gear_in;
    int asked;                /* gearhold: the car's neutral was asked (then it is held) */
    int32_t target;           /* the last gear the plugin asked of the car (AI_PLUGIN_GEAR_NONE before one): it is the
                                 driver's gear while the plugin holds, the change's steps included */
    /* The stock controller's gear requests (its own rate is the call's): the step of the last one handed. */
    int req_seen;
    uint64_t req_step;
} ExampleCar;

typedef struct Example {
    void (*log_line)(const char *text); /* the engine's, kept from the session's beginning to its end */
    uint32_t session;
    int mode;
    char log_dir[600];       /* the folder the player gave (the engine's text, copied) */
    uint32_t beyond;         /* the cars told, and the snapshots received, of a slot EXAMPLE_CARS or more */
    uint32_t written;        /* the lines of the CSV file */
    uint32_t control_calls;  /* the control calls received (0 when no control asked) */
    uint32_t echo_bad;       /* the snapshots whose applied echo did not match the control call of the step */
    uint32_t req_again;      /* the stock controller's gear requests handed at two steps nearer than a call's */
    uint32_t stock_against; /* the control calls where the plugin gave a gear and the stock controller handed another */
    uint32_t gear_off;      /* the snapshots in a gear that is not the driver's: neither the one the plugin gives at
                            * the step nor the last it asked (a change goes in while the plugin holds), neutral excepted
                            * (every change passes through it) */
    int data_car_done;       /* the first car's merged data dumped */
    FILE *csv;
    ExampleCar cars[EXAMPLE_CARS];
} Example;

/* The counts of the control checks, for the log: the control calls, the echo mismatches, and the stock controller's
   gear requests handed again within a call (they come at a call's first step only); in the gear modes, the stock's
   requests against the driver's gear and the snapshots in another gear than the driver's. */
static void controls_said(const Example *e, char out[320]) {
    snprintf(out, 320, "%u control calls, %u echo mismatches, %u stock gear requests within a call's steps",
             e->control_calls, e->echo_bad, e->req_again);
    if (e->mode == MODE_GEAR || e->mode == MODE_GEARCLUTCH || e->mode == MODE_GEARHOLD)
        snprintf(out + strlen(out), 320 - strlen(out), ", %u stock gear requests against the driver's, %u snapshots in "
                 "another gear than the driver's", e->stock_against, e->gear_off);
}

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
       step's end, session the session's clock then, hz the physics' steps a second. The rotation's nine are the car's
       three axes in the world (ax, ay, az, then the next); gx, gy, gz is the acceleration. The applied_* columns are
       the controls the step consumed (the applied echo). */
    fputs("session,slot,step,time,session_time,dt,hz,x,y,z,ax,ay,az,bx,by,bz,cx,cy,cz,vx,vy,vz,lvx,lvy,lvz,", e->csv);
    fputs("wx,wy,wz,gx,gy,gz,rpm,gear,", e->csv);
    fputs("w0_spin,w0_load,w0_radius,w0_steer,w0_tread,w0_slip,w0_lat,w0_defl,w0_surface,", e->csv);
    fputs("w1_spin,w1_load,w1_radius,w1_steer,w1_tread,w1_slip,w1_lat,w1_defl,w1_surface,", e->csv);
    fputs("w2_spin,w2_load,w2_radius,w2_steer,w2_tread,w2_slip,w2_lat,w2_defl,w2_surface,", e->csv);
    fputs("w3_spin,w3_load,w3_radius,w3_steer,w3_tread,w3_slip,w3_lat,w3_defl,w3_surface,", e->csv);
    fputs("applied_set,applied_steer,applied_throttle,applied_brake,applied_clutch,applied_handbrake,", e->csv);
    fputs("applied_gear_request\n", e->csv);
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
    fprintf(f, ",%u,%.9g,%.9g,%.9g,%.9g,%.9g,%d", s->applied_set, (double)s->applied_steer,
            (double)s->applied_throttle, (double)s->applied_brake, (double)s->applied_clutch,
            (double)s->applied_handbrake, s->applied_gear_request);
    fputc('\n', f);
    e->written++;
    /* A program that ends in a session (a crash, a test's end) gives no end to its plugin: what is written is not
       lost, at most the last few steps. The counts go to the log now and then too, that a session cut short (the
       smoke run's QuitAfter leaves through the race) still leaves its control calls and echo mismatches. */
    if (e->written % 2000 == 0) fflush(f);
    if (e->written % 30000 == 0) {
        char line[400], note[320];
        controls_said(e, note);
        snprintf(line, sizeof(line), EXAMPLE_NAME ": session %u: %u snapshots so far, %s", e->session, e->written,
                 note);
        e->log_line(line);
    }
}

/* The track dumped to the log folder (the data mode): one line per waypoint, the engine's parsed points. */
static void track_dump(Example *e, const AiPluginTrack *t) {
    char path[600], line[640];
    FILE *f;
    int i;
    snprintf(path, sizeof(path), "%s/ai_plugin_track.csv", e->log_dir);
    f = fopen(path, "w");
    if (!f) {
        snprintf(line, sizeof(line), EXAMPLE_NAME ": %s cannot be written: the track is not dumped", path);
        e->log_line(line);
        return;
    }
    fputs("i,x,y,z,along,next,prev,link,pit_to,branch,dry,wet,in_lat,out_lat,width_l,width_r,far_l,far_r,", f);
    fputs("cut_l,cut_r,coll_l,coll_r,nx,ny,nz,path0,groove_lat,galpha,locked,wpse\n", f);
    for (i = 0; i < t->point_count; i++) {
        const AiPluginTrackPoint *p = &t->points[i];
        fprintf(f, "%d,%.9g,%.9g,%.9g,%.9g,%d,%d,%d,%d,%d", i, (double)p->x, (double)p->y, (double)p->z,
                (double)p->along, p->next, p->prev, p->link, p->pit_to, p->branch);
        fprintf(f, ",%.9g,%.9g,%.9g,%.9g,%.9g,%.9g,%.9g,%.9g", (double)p->dry, (double)p->wet, (double)p->in_lat,
                (double)p->out_lat, (double)p->width_l, (double)p->width_r, (double)p->far_l, (double)p->far_r);
        fprintf(f, ",%.9g,%.9g,%.9g,%.9g,%.9g,%.9g,%.9g,%.9g", (double)p->cut_l, (double)p->cut_r, (double)p->coll_l,
                (double)p->coll_r, (double)p->nx, (double)p->ny, (double)p->nz, (double)p->path0);
        fprintf(f, ",%.9g,%.9g,%d,%d\n", (double)p->groove_lat, (double)p->galpha, p->locked, p->wpse);
    }
    fclose(f);
    snprintf(line, sizeof(line), EXAMPLE_NAME ": session %u: track dumped, %d points, lap %.3f m, %d pitlanes",
             e->session, t->point_count, (double)t->lap_length, t->pitlanes);
    e->log_line(line);
}

/* The first car's merged data dumped to the log folder (the data mode): a line per field, the engine's applied
   values. */
static void vehicle_dump(Example *e, const AiPluginVehicle *v) {
    char path[600], line[640];
    FILE *f;
    int i;
    snprintf(path, sizeof(path), "%s/ai_plugin_vehicle.txt", e->log_dir);
    f = fopen(path, "w");
    if (!f) {
        snprintf(line, sizeof(line), EXAMPLE_NAME ": %s cannot be written: the car's data is not dumped", path);
        e->log_line(line);
        return;
    }
    fprintf(f, "slot %d valid 0x%x\n", v->slot, v->valid);
    fprintf(f, "mass_kg %.9g\ngear_count %d\nfinal_drive %.9g\nsteer_lock_rad %.9g\n", (double)v->mass_kg,
            v->gear_count, (double)v->final_drive, (double)v->steer_lock_rad);
    for (i = 0; i < v->gear_count && i < (int)AI_PLUGIN_MAX_GEARS; i++)
        fprintf(f, "gear_ratio[%d] %.9g\n", i + 1, (double)v->gear_ratio[i]);
    fprintf(f, "wheelbase_m %.9g\ntrack_front_m %.9g\ntrack_rear_m %.9g\ncog_height_m %.9g\n", (double)v->wheelbase_m,
            (double)v->track_front_m, (double)v->track_rear_m, (double)v->cog_height_m);
    fprintf(f, "body_center %.9g %.9g %.9g\nrev_limit_rpm %.9g\n", (double)v->body_center[0],
            (double)v->body_center[1], (double)v->body_center[2], (double)v->rev_limit_rpm);
    fprintf(f, "radius_fl %.9g\nradius_fr %.9g\nradius_rl %.9g\nradius_rr %.9g\n", (double)v->radius_fl,
            (double)v->radius_fr, (double)v->radius_rl, (double)v->radius_rr);
    fprintf(f, "curve_n %u\n", v->curve_n);
    for (i = 0; i < v->curve_n; i++)
        fprintf(f, "curve %d %.9g %.9g %.9g\n", i, (double)v->curve_rpm[i], (double)v->curve_torque[i],
                (double)v->curve_back[i]);
    fprintf(f, "semi_automatic %d\nclutch_present %u\nupshift_delay_s %.9g\ndownshift_delay_s %.9g\n",
            v->semi_automatic, v->clutch_present, (double)v->upshift_delay_s, (double)v->downshift_delay_s);
    fprintf(f, "aero_drag_base %.9g\n", (double)v->aero_drag_base);
    for (i = 0; i < 18; i++) fprintf(f, "aero_vec[%d] %.9g\n", i, (double)v->aero_vec[i]);
    fprintf(f, "load_sens %.9g %.9g %.9g\n", (double)v->load_sens[0], (double)v->load_sens[1], (double)v->load_sens[2]);
    fprintf(f, "load_sens_lat %.9g %.9g %.9g\nload_sens_long %.9g %.9g %.9g\n", (double)v->load_sens_lat[0],
            (double)v->load_sens_lat[1], (double)v->load_sens_lat[2], (double)v->load_sens_long[0],
            (double)v->load_sens_long[1], (double)v->load_sens_long[2]);
    fprintf(f, "dry_lat_long %.9g %.9g\n", (double)v->dry_lat_long[0], (double)v->dry_lat_long[1]);
    fprintf(f, "slip_peak_lat %.9g\nslip_peak_long %.9g\nslip_at_peak %.9g\nrolling_resistance %.9g\n",
            (double)v->slip_peak_lat, (double)v->slip_peak_long, (double)v->slip_at_peak,
            (double)v->rolling_resistance);
    for (i = 0; i < 4; i++) fprintf(f, "brake_torque[%d] %.9g\n", i, (double)v->brake_torque[i]);
    fprintf(f, "brake_torque_ai_present %u\nbrake_press_max %.9g\n", v->brake_torque_ai_present,
            (double)v->brake_press_max);
    fclose(f);
    snprintf(line, sizeof(line), EXAMPLE_NAME ": session %u: car %d data dumped (%d gears, %u curve points, lock "
             "%.4f rad, rev %.0f rpm)", e->session, v->slot, v->gear_count, v->curve_n, (double)v->steer_lock_rad,
             (double)v->rev_limit_rpm);
    e->log_line(line);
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
        case AI_PLUGIN_STRUCT_TRACK: return (uint32_t)sizeof(AiPluginTrack);
        case AI_PLUGIN_STRUCT_TRACK_POINT: return (uint32_t)sizeof(AiPluginTrackPoint);
        case AI_PLUGIN_STRUCT_VEHICLE: return (uint32_t)sizeof(AiPluginVehicle);
        default: return 0;
    }
}

AI_PLUGIN_EXPORT int ai_plugin_session_begin(const AiPluginHost *host, const AiPluginSession *session,
                                             AiPluginInstance *instance) {
    Example *e;
    const char *mode;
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
    snprintf(e->log_dir, sizeof(e->log_dir), "%s", host->log_dir);
    mode = getenv("AI_PLUGIN_EXAMPLE_MODE");
    if (mode && !strcmp(mode, "control0")) e->mode = MODE_CONTROL0;
    else if (mode && !strcmp(mode, "gear")) e->mode = MODE_GEAR;
    else if (mode && !strcmp(mode, "gearclutch")) e->mode = MODE_GEARCLUTCH;
    else if (mode && !strcmp(mode, "data")) e->mode = MODE_DATA;
    else if (mode && !strcmp(mode, "gearhold")) e->mode = MODE_GEARHOLD;
    if (e->log_dir[0]) csv_open(e, e->log_dir); /* when it fails, its line is in the log */
    if (e->mode == MODE_DATA && e->log_dir[0] && session->track) track_dump(e, session->track);
    memset(instance, 0, sizeof(*instance));
    instance->struct_size = (uint32_t)sizeof(*instance);
    instance->abi_version = AI_PLUGIN_ABI_VERSION;
    instance->capabilities = AI_PLUGIN_CAP_STEP;
    if (e->mode == MODE_CONTROL0 || e->mode == MODE_GEAR || e->mode == MODE_GEARCLUTCH || e->mode == MODE_GEARHOLD)
        instance->capabilities |= AI_PLUGIN_CAP_CONTROL;
    if (e->mode == MODE_DATA) instance->capabilities |= AI_PLUGIN_CAP_DATA;
    instance->plugin = e;
    snprintf(line, sizeof(line), EXAMPLE_NAME ": session %u begun (mode %d): %s", session->id, e->mode,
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
    c->target = AI_PLUGIN_GEAR_NONE;
    /* The text is the engine's, for the call only: what is kept is copied. The path is kept by its name. */
    if (car->vehicle_file) {
        const char *slash = strrchr(car->vehicle_file, '/');
        const char *back = strrchr(car->vehicle_file, '\\');
        const char *name = slash > back ? slash + 1 : back ? back + 1 : car->vehicle_file;
        snprintf(c->vehicle_file, sizeof(c->vehicle_file), "%s", name);
    }
    if (e->mode == MODE_DATA && !e->data_car_done && car->vehicle_data && e->log_dir[0]) {
        vehicle_dump(e, car->vehicle_data);
        e->data_car_done = 1;
    }
    return AI_PLUGIN_OK;
}

AI_PLUGIN_EXPORT int ai_plugin_car_remove(void *plugin, int32_t slot) {
    /* The car is told no more; what came for it stays in the session's count. */
    (void)plugin;
    (void)slot;
    return AI_PLUGIN_OK;
}

/* The controls before a step (the control modes): the stock commands are given; the plugin writes back what its mode
   says and holds the rest. control0 writes nothing (the race must stay the same); gear writes the stock gear as it
   came, a "keep" (AI_PLUGIN_GEAR_NONE) left one: the engine asks no gear of the step and keeps the box stepped aside;
   gearclutch adds the clutch released; gearhold asks neutral at its first call and holds it then, the stock's request
   seen and not followed. The values received and given are kept for the checks of the echo. */
AI_PLUGIN_EXPORT int ai_plugin_car_control(void *plugin, int32_t slot, AiPluginControl *control) {
    Example *e = plugin;
    ExampleCar *c = car_by_slot(e, slot);
    e->control_calls++;
    if (c) {
        c->have_ctl = 1;
        c->ctl_steer = control->steer;
        c->ctl_throttle = control->throttle;
        c->ctl_brake = control->brake;
        c->ctl_clutch = control->clutch;
        c->ctl_handbrake = control->handbrake;
        c->ctl_gear = control->gear;
        c->ctl_gear_in = control->gear;
        c->ctl_set = 0;
        if (e->mode == MODE_GEAR || e->mode == MODE_GEARCLUTCH || e->mode == MODE_GEARHOLD) {
            if (e->mode == MODE_GEARHOLD) {
                /* Neutral once, then held: the stock controller asks first from neutral at every call, and none of its
                   requests may go in. */
                control->gear = c->asked ? AI_PLUGIN_GEAR_NONE : 0;
                c->asked = 1;
                c->ctl_gear = control->gear;
            }
            control->set = AI_PLUGIN_CTRL_GEAR;
            if (e->mode == MODE_GEARCLUTCH) {
                control->set |= AI_PLUGIN_CTRL_CLUTCH;
                control->clutch = 0.0f; /* released: the driver owns the clutch */
                c->ctl_clutch = 0.0f;
            }
            c->ctl_set = control->set;
        }
    }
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
    /* The applied echo against the control call of this step: the fields written and the stock ones held. The values
       pass through unchanged, so they compare exactly; the gear is the one the plugin gave, else the stock controller's
       request as the call handed it for this step (none on a call's other steps). Without a control call (receive mode)
       the echo is the stock controller's, applied_set 0. */
    if (c->have_ctl) {
        /* The stock controller asks a gear once a call, at its first step: a request handed again within the call's
           steps is one the engine repeats on steps that consume none. */
        if (c->ctl_gear_in != AI_PLUGIN_GEAR_NONE) {
            if (c->req_seen && (int64_t)s->step - (int64_t)c->req_step < EXAMPLE_CALL_STEPS) e->req_again++;
            c->req_seen = 1;
            c->req_step = s->step;
        }
        if (s->applied_set != c->ctl_set || s->applied_steer != c->ctl_steer ||
            s->applied_throttle != c->ctl_throttle || s->applied_brake != c->ctl_brake ||
            s->applied_clutch != c->ctl_clutch || s->applied_handbrake != c->ctl_handbrake ||
            s->applied_gear_request != c->ctl_gear)
            e->echo_bad++;
        /* The driver's gear is the car's: the stock controller's own request is not followed while the plugin holds the
           gears, and the gear engaged is the plugin's (the one it gives at the step, or the last it asked: its change
           goes in while it holds), or neutral on the way. */
        if (c->ctl_set & AI_PLUGIN_CTRL_GEAR) {
            if (c->ctl_gear_in != AI_PLUGIN_GEAR_NONE && c->ctl_gear_in != c->ctl_gear) e->stock_against++;
            if (c->ctl_gear != AI_PLUGIN_GEAR_NONE) c->target = c->ctl_gear;
            if (s->gear != c->ctl_gear && s->gear != c->target && s->gear != 0) e->gear_off++;
        }
    } else if (s->applied_set != 0) {
        e->echo_bad++;
    }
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
    {
        char note[320], said[400];
        controls_said(e, note);
        snprintf(said, sizeof(said), EXAMPLE_NAME ": session %u: %s", e->session, note);
        e->log_line(said);
    }
    if (e->csv) fclose(e->csv);
    free(e);
    return AI_PLUGIN_OK;
}
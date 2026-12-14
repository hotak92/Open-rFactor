/* SPDX-License-Identifier: MPL-2.0 */
/* Copyright (c) 2026 retromodding90 and the Open-rFactor contributors */
/* The cars' states (phys_state_save, phys_state_load: one Car per car of the session, the loaded one g_car) and what
   the rest of the game reads of a car: its pose, telemetry, wheels, engine, gear, the force feedback's reference. */
#include "physics.h"
#include "gamerand.h"

#include "common.h"
#include "deform.h"
#include "mbody.h"
#include "fsutil.h"
#include "garage.h"
#include "port.h"
#include "settings.h"
#include "spin.h"
#include "track.h"
#include "upfile.h"
#include "vehrefs.h"
#include "water.h"

#ifndef PHYS_HARNESS
#include "prof.h"
#endif

#include <float.h>
#include <math.h>
#include <stdarg.h>
#include <strings.h>

#include "simmath.h" /* last: the C library's transcendental functions are poisoned after it */
#include "simreal.h"

/* The simulation's evaluation at 53 bits on the PC, its exact and transcendental functions on the value as evaluated
   (simeval.h, PORT_AI_FLOAT_EVAL). */
#include "simeval.h"
#include "simvec.h"

#include "physics_internal.h"

float phys_state_fuel(const void *buf) {
    return buf ? ((const Car *)buf)->fuel : 0;
}

float phys_state_lift(const void *buf) {
    return buf ? ((const Car *)buf)->ai_cl_now : 0;
}

void phys_state_tyre_use(const void *buf, float out[4]) {
    const Car *c = buf ? (const Car *)buf : &g_car;
    int i;
    for (i = 0; i < 4; i++) out[i] = c->w[i].tyre_use;
}

void phys_state_local_spin(const void *buf, float out[3]) {
    const Car *c = buf;
    int k;
    for (k = 0; k < 3; k++) out[k] = c ? sim_dot3(c->rot + k * 3, c->avel) : 0;
}

int phys_state_bytes(void) {
    return (int)sizeof(Car);
}

/* Port tool, the "prof ai:" line: state copies and the AI cars' collision passes (count, time) since the last call. */

void phys_prof_copies(unsigned *copies, unsigned *aic_passes, unsigned *aic_us) {
    if (copies) *copies = g_prof_copies;
    if (aic_passes) *aic_passes = g_prof_aic_n;
    if (aic_us) *aic_us = g_prof_aic_us;
    g_prof_copies = g_prof_aic_n = g_prof_aic_us = 0;
}

/* The check of phys_state_use (a test word, port): the buffer in use and its content at its use or its last save; at the
   next use, load or release it must still hold that content, else a change of the live car after its last save would
   stay in the buffer where phys_state_load would have dropped it. */
static int g_chk_on;
static Car *g_chk_buf, *g_chk_copy;
static unsigned g_chk_uses, g_chk_bad;
static char g_chk_first[96];

static void state_check_mark(void) {
    if (!g_chk_on || g_cp == &g_own) return;
    if (!g_chk_copy) g_chk_copy = malloc(sizeof(Car));
    if (!g_chk_copy) return;
    memcpy(g_chk_copy, g_cp, sizeof(Car));
    g_chk_buf = g_cp;
}

static void state_check_leave(const char *why) {
    if (!g_chk_buf) return;
    g_chk_uses++;
    if (memcmp(g_chk_buf, g_chk_copy, sizeof(Car)) != 0) {
        const unsigned char *a = (const unsigned char *)g_chk_buf, *b = (const unsigned char *)g_chk_copy;
        size_t k = 0;
        while (k < sizeof(Car) && a[k] == b[k]) k++;
        if (!g_chk_bad) snprintf(g_chk_first, sizeof(g_chk_first), "%s, byte %u", why, (unsigned)k);
        g_chk_bad++;
    }
    g_chk_buf = 0;
}

void phys_state_check(int on) {
    g_chk_on = on != 0;
    g_chk_buf = 0;
}

int phys_state_check_line(char *out, int cap) {
    if (!g_chk_on) return 0;
    snprintf(out, (size_t)cap, "state uses checked %u, changed after their last save %u%s%s", g_chk_uses, g_chk_bad,
             g_chk_bad ? ": first " : "", g_chk_bad ? g_chk_first : "");
    return 1;
}

void phys_state_save(void *buf) {
    if (!buf) return;
    if (buf == (void *)g_cp) {
        /* The buffer is the live car (phys_state_use): nothing to copy. */
        state_check_mark();
        return;
    }
    g_prof_copies++;
    memcpy(buf, g_cp, sizeof(Car));
}

void phys_state_load(const void *buf) {
    if (!buf) return;
    state_check_leave("load");
    g_prof_copies++;
    memcpy(&g_own, buf, sizeof(Car));
    g_cp = &g_own;
    D = g_car.def > 0 && g_car.def < g_def_n && g_defs[g_car.def] ? g_defs[g_car.def] : &g_def0;
}

void phys_state_use(void *buf) {
    if (!buf) return;
    state_check_leave("use");
    g_cp = buf;
    D = g_car.def > 0 && g_car.def < g_def_n && g_defs[g_car.def] ? g_defs[g_car.def] : &g_def0;
    state_check_mark();
}

void phys_state_release(void) {
    state_check_leave("release");
    if (g_cp == &g_own) return;
    g_prof_copies++;
    memcpy(&g_own, g_cp, sizeof(Car));
    g_cp = &g_own;
}

int phys_state_def(const void *buf) {
    return buf ? ((const Car *)buf)->def : 0;
}

void phys_halt(void) {
    int i;
    memset(g_car.vel, 0, sizeof(g_car.vel));
    memset(g_car.avel, 0, sizeof(g_car.avel));
    for (i = 0; i < 4; i++) g_car.w[i].omega = 0;
    if (mb_on(&g_car)) mb_halt(&g_car);
}

void phys_pose(float pos[3], float rot[9]) {
    memcpy(pos, g_car.pos, sizeof(g_car.pos));
    memcpy(rot, g_car.rot, sizeof(g_car.rot));
}

/* The player's object draws its model at its CG less R x the full model's whole-car CG (the object's offset of the
   model, +0xAF8, set by the preparation to the full model's less o): the full model's frame, pl_shift behind the
   object's own (phys_player_to_ai). */
int phys_trigger_bits(int *met) {
    if (met) *met = g_car.trig_edge;
    return g_car.trig;
}

int phys_trigger_take(double *tin, double *part) {
    int b = g_car.trig_seen, k;
    for (k = 0; k < TRIGGER_N; k++) {
        if (tin) tin[k] = g_car.seen_tin[k];
        if (part) part[k] = g_car.seen_part[k];
    }
    g_car.trig_seen = 0;
    return b;
}

double phys_trigger_part(int bit) {
    int k;
    for (k = 0; k < TRIGGER_N; k++) {
        if (bit == 1 << k) return g_car.trig_part[k];
    }
    return 0;
}

void phys_player_shift(float d[3]) {
    int k;
    for (k = 0; k < 3; k++) d[k] = g_car.ai_body && g_car.pl_car ? g_car.pl_shift[k] : 0;
}

int phys_telem(PhysTelem *out) {
    const Car *c = &g_car;
    float cgw[3];
    int i, k;
    memset(out, 0, sizeof(*out));
    if (!g_loaded || !c->ai_body) return 0;
    /* The AI object's point is its CG (the frame of its wheel points, the point its integration moves): world, and its
       velocity in the car's axes. */
    sim_to_world(c->rot, c->cg, cgw);
    for (k = 0; k < 3; k++) out->pos[k] = c->pos[k] + cgw[k];
    for (k = 0; k < 3; k++) {
        out->lvel[k] = sim_dot3(c->rot + 3 * k, c->vel);
        out->lacc[k] = sim_dot3(c->rot + 3 * k, c->ai_acc_l);
        out->lrot[k] = sim_dot3(c->rot + 3 * k, c->avel);
        /* Row k of the orientation matrix: the world axis k in the car's axes. */
        out->ori[3 * k] = c->rot[k];
        out->ori[3 * k + 1] = c->rot[3 + k];
        out->ori[3 * k + 2] = c->rot[6 + k];
    }
    out->rpm = c->eng_omega * 9.5492966f;
    /* The gear in mesh (+0x3218): neutral while a change runs (set to 0 at the request). */
    out->gear = c->shift_timer > 0 ? 0 : c->gear;
    out->fuel = c->fuel;
    out->pedal = c->ai_thr_fuel;
    for (i = 0; i < 4; i++) {
        const Wheel *w = &c->w[i];
        /* The game's spin is negative rolling forward. */
        out->w_rot[i] = -w->omega;
        out->w_defl[i] = w->ai_xr;
        out->w_load[i] = w->load;
        out->w_lat[i] = w->lat_force;
        out->w_grip[i] = w->grip_used;
        out->w_wear[i] = w->wear;
    }
    return 1;
}

void phys_body(float pos[3], float rot[9], float vel[3]) {
    if (pos) memcpy(pos, g_car.pos, sizeof(g_car.pos));
    if (rot) memcpy(rot, g_car.rot, sizeof(g_car.rot));
    if (vel && !g_car.ai_body) coll_vel40(&g_car, vel);
    else if (vel) memcpy(vel, g_car.vel, sizeof(g_car.vel));
}

void phys_wheels(float steer[4], float roll[4], float offset[4][3]) {
    int i;
    if (mb_on(&g_car)) {
        pl_take(&g_car);
        mb_wheels(&g_car, steer, offset);
        for (i = 0; i < 4; i++) roll[i] = g_car.w[i].roll;
        return;
    }
    for (i = 0; i < 4; i++) {
        const Wheel *w = &g_car.w[i];
        float x = w->contact ? w->x : -w->static_load / (w->spring > 1 ? w->spring : 1);
        steer[i] = w->front ? g_car.steer : 0;
        roll[i] = w->roll;
        offset[i][0] = w->hub[0] - w->visual[0];
        offset[i][1] = w->hub[1] - w->visual[1] + x;
        offset[i][2] = w->hub[2] - w->visual[2];
    }
    /* The player's car under the AI: the wheels where its object has them, against the model drawn pl_shift behind the
       object's frame (phys_player_shift). */
    if (g_car.ai_body && g_car.pl_car) {
        for (i = 0; i < 4; i++) {
            offset[i][0] += g_car.pl_shift[0];
            offset[i][1] += g_car.pl_shift[1];
            offset[i][2] += g_car.pl_shift[2];
        }
    }
}

void phys_steer_angles(float steer[4]) {
    float offset[4][3];
    int i;
    if (mb_player(&g_car)) {
        /* The model's wheels as they stand: phys_wheels takes the floats into the car first (pl_take), which a reader
           between two steps must not do. */
        mb_wheels(&g_car, steer, offset);
        return;
    }
    for (i = 0; i < 4; i++) steer[i] = g_car.w[i].front ? g_car.steer : 0;
}

float phys_speed(void) {
    return sqrtf(sim_dot3(g_car.vel, g_car.vel));
}

float phys_rpm(void) {
    return g_car.rpm;
}

float phys_rev_limit(void) {
    return g_car.rev_limit;
}

float phys_idle_rpm(void) {
    return g_car.idle_rpm;
}

float phys_fuel_burn(float throttle, float rpm) {
    if (throttle < 0) throttle = 0;
    if (rpm < 0) rpm = 0;
    return g_car.fuel_use * throttle * (rpm / 9.5492966f);
}

float phys_top_speed(void) {
    const Car *c = &g_car;
    int g = c->gear_count;
    float ratio, radius;
    if (g < 1) g = 1;
    if (g > PHYS_GEARS_MAX) g = PHYS_GEARS_MAX;
    ratio = c->gear_ratio[g] * c->final_drive;
    radius = c->w[2].roll_radius > 0.05f ? c->w[2].roll_radius : c->tyre[2].radius;
    if (!(ratio > 0.05f) || !(radius > 0.05f) || !(c->rev_limit > 100.0f)) return 40.0f;
    return (c->rev_limit / 9.5492966f) * radius / ratio;
}

void phys_ai_grip(float *lat, float *lon) {
    float la = 0, lo = 0;
    int i;
    for (i = 0; i < 4; i++) {
        const Tyre *t = &g_car.tyre[i];
        float m = t->ai_grip > 0 ? t->ai_grip : 1.0f;
        la += 0.25f * t->grip_lat * m;
        lo += 0.25f * t->grip_long * m;
    }
    if (lat) *lat = la;
    if (lon) *lon = lo;
}

int phys_ai_slick_tables(float *w, float g[4][4], int s[4]) {
    const Car *c = &g_car;
    /* ~AI Player Physics: the player's tyre (no AIGripMult), at the wetness its tables were built with (pl_phi: the
       car's last update; a template's 0) */
    int i, any = 0, pl = phys_ai_plans_player();
    *w = 0;
    for (i = 0; i < 4; i++) {
        const Tyre *t = &c->tyre[i];
        float m = !pl && t->ai_grip > 0 ? t->ai_grip : 1.0f;
        g[i][0] = m * t->grip_lat;
        g[i][1] = m * t->grip_long;
        g[i][2] = m * t->wet_lat;
        g[i][3] = m * t->wet_long;
        s[i] = t->slick;
        any |= t->slick;
        /* The tables carry ai_gf (ai_phi), set with the wetness of the wheels' last update: the same on the four */
        if ((!pl || c->ai_full) && c->w[i].ai_wet > *w) *w = c->w[i].ai_wet;
    }
    return g_slick && (c->ai_body || pl) && any && *w > 0;
}

float phys_slick_table_ratio(float w, const float g[4][4], const int s[4], float v) {
    float k = phys_slick_share(v), num = 0, den = 0;
    int i;
    for (i = 0; i < 4; i++) {
        float d = g[i][0] + g[i][1], h = g[i][2] + g[i][3];
        float e = s[i] ? sim_fminf(g[i][2], g[i][0] * k) + sim_fminf(g[i][3], g[i][1] * k) : h;
        num += d + (e - d) * w;
        den += d + (h - d) * w;
    }
    return den > 1e-6f ? num / den : 1.0f;
}

float phys_rev_logic(void) {
    return g_car.rev_logic;
}

/* An AI car's gear engaged; the player's gear asked for (shown and heard at the request, as the game sounds the
   shift then), the gear engaged being 0 during a shift's delay (spec_transmission_joueur 4.1). */
int phys_gear(void) {
    return g_car.ai_body ? g_car.gear : g_car.shift_target;
}

int phys_gear_shown(void) {
    /* An AI copy keeps its old gear in c->gear through the change (ratio 0); the game's AI is in neutral then. */
    return g_car.ai_body && g_car.shift_timer > 0 ? 0 : g_car.gear;
}

int phys_gear_count(void) {
    return g_car.gear_count;
}

void phys_probe(PhysProbe *out) {
    probe_car(&g_car, out);
}

/* The HUD's reads of the loaded car (spec_hud 5, spec_aiguilles 5.2): the upshift point U of its gearbox (rpm, the
   game's +0x3244 of the car's object, UpshiftAlgorithm[0] x the limiter, or the limiter's steps above its first +
   UpshiftAlgorithm[1]) and the launch control's state (0 off, 1 armed, 2 launching; the game's +0x293C of the engine
   object). Nothing changes. */
float phys_upshift_rpm(void) {
    return g_car.t.up_w * RAD_TO_RPM;
}

int phys_launch_state(void) {
    return g_car.lc_state;
}

void probe_car(const Car *c, PhysProbe *out) {
    int i, k;
    for (k = 0; k < 3; k++) {
        out->local_vel[k] = sim_dot3(c->rot + k * 3, c->vel);
        out->local_rot[k] = sim_dot3(c->rot + k * 3, c->avel);
    }
    out->rpm = c->rpm;
    out->gear = c->gear;
    out->fuel = c->fuel;
    for (i = 0; i < 4; i++) {
        const Wheel *w = &c->w[i];
        out->wheel_rot[i] = w->omega;
        out->wheel_load[i] = w->load;
        if (!w->contact) out->wheel_defl[i] = 0;
        else if (c->ai_body) out->wheel_defl[i] = w->x * w->tyre_rate / (w->spring + w->tyre_rate) * w->motion_ratio;
        else if (mb_on(c)) out->wheel_defl[i] = w->xs;
        else out->wheel_defl[i] = w->xs * w->motion_ratio;
        out->brake_temp[i] = (float)(w->brake_temp - PL_KELVIN); /* deg C, as the oil's below */
        out->tread_temp[i] = w->tread_temp;
        {
            int z;
            for (z = 0; z < 3; z++) out->tread_zone[i][z] = w->tz[z] > 0 ? (float)(w->tz[z] - KELVIN) : w->tread_temp;
        }
        out->wheel_lat[i] = w->lat_force;
        out->wheel_slip[i] = w->slip_sin;
        out->pressure[i] = w->pressure;
        out->roll_radius[i] = w->roll_radius;
        out->surface[i] = w->contact && w->terrain ? w->terrain->sound : -1;
    }
    out->idle_rpm = c->idle_rpm;
    {
        float spin = 0;
        int n = 0;
        for (i = 0; i < 4; i++) {
            if (c->w[i].driven) {
                spin += c->w[i].omega;
                n++;
            }
        }
        out->shaft_rpm = n ? fabsf(spin / (float)n * c->final_drive) * 9.5492966f : 0;
    }
    out->shaft_torque = c->shaft_torque;
    out->oil_temp = c->oil_temp - KELVIN;
    out->water_temp = c->water_temp - KELVIN;
    out->oil_kpa = c->oil_kpa;
    out->fuel_kpa = fuel_pressure(c->fuel, c->sim_time);
}

/* Force feedback (spec_pc_entrees 5.4, 5.5): the player's car as its last step left it; nothing of the car changes but
   the jolt's sum, emptied. */
/* The ground class under a wheel as the force feedback reads it: the material of the triangle the vehicle keeps for
   each wheel (the vehicle's wheel + 0x184, read by the effects at vehicle + 4 + 0x2AC8 + 488 i: the effects take the
   vehicle, its methods vehicle + 4). The player's is the copy of its tyre's ground triangle (the wheel body's + 0x2D4:
   the first corner's triangle off the ground, the one under the contact point after a contact), an AI's its last ground
   probe's triangle (the triangle under the hub, none more than 1.2 m above it): both kept off the ground, so a wheel in
   the air still reads the ground under it (rumble strip, dirt); only a wheel torn off or a wheel over no triangle reads
   none (-1). */
int ffb_surface(const Car *c, int i) {
    const Wheel *w = &c->w[i];
    const TrackTerrain *t;
    if (c->dmg.wheel_off[i]) return -1;
    t = mb_on(c) ? mb_of(c)->wheel_ter[i] : w->ground ? w->terrain : 0;
    return t ? t->sound : -1;
}

void phys_ffb_wheels(float omega[4], int contact[2], int surface[4]) {
    const Car *c = &g_car;
    int i;
    for (i = 0; i < 4; i++) {
        omega[i] = c->w[i].omega;
        surface[i] = ffb_surface(c, i);
        if (i < 2) contact[i] = c->w[i].contact;
    }
}

/* The AI's discs (spec_objets_etat 7, 8 times a second for a car of the AI's physics): one temperature an axle, dT/dt =
   0.5 H (P_left + P_right) + (C0 + C1 |v|)(T_amb - T), T_amb the mean of the air and the track; P = max(0, the wheel's
   brake torque - its rolling resistance) x |omega|; H, C0, C1: 0.53 x the sum of the axle's two BrakeHeating,
   BrakeCooling[0] and BrakeCooling[1] + BrakeDuctCooling x duct. In kelvins as the game's, its floats: T_amb = (track +
   air) / 2 + the float 273.16, T + ((P H) / 2 + (C1 |v| + C0)(T_amb - T)) dt, C0 and C1 each the axle's sum x 0.53. */
void phys_ai_discs(float dt) {
    Car *c = &g_car;
    float amb = (g_wx.track + g_wx.air) * 0.5f + KELVIN, v = sqrtf(sim_dot3(c->vel, c->vel));
    int a, k;
    for (a = 0; a < 2; a++) {
        const Wheel *l = &c->w[2 * a], *r = &c->w[2 * a + 1];
        float p = 0, heat = 0.53f * (l->ai_heat + r->ai_heat), cool0 = 0.53f * (l->ai_cool0 + r->ai_cool0), cool1 = 0.53f * (l->ai_cool1 + r->ai_cool1);
        for (k = 0; k < 2; k++) {
            int i = 2 * a + k;
            const Wheel *w = &c->w[i];
            float tq = w->ai_brake * c->ai_pedal_brake - c->tyre[i].rolling * w->load / ai_tyre_rate(c, i);
            if (tq > 0) p += tq * fabsf(w->omega);
        }
        c->ai_disc[a] = (p * heat * 0.5f + (cool1 * v + cool0) * (amb - c->ai_disc[a])) * dt + c->ai_disc[a];
    }
}

/* The discs of an AI's object in deg C (the glow's range and the replay's are), from its kelvins. */
void phys_ai_disc_temps(float out[4]) {
    const Car *c = &g_car;
    int i;
    for (i = 0; i < 4; i++) out[i] = c->ai_disc[i >> 1] - KELVIN;
}

void phys_wheel_spin(float omega[4]) {
    const Car *c = &g_car;
    int i;
    for (i = 0; i < 4; i++) omega[i] = c->w[i].omega;
}

/* The image of a compound's TREAD materials (by the game's category of the material): 1 intermediate, 2 wet, 3 monsoon,
   0 any other. */
static int tread_image_of(int compound) {
    int k = compound_category(phys_compound_name(compound));
    return k == 5 ? 1 : k == 6 ? 2 : k == 7 ? 3 : 0;
}

int phys_tread_image(void) {
    /* The compound set last on the car: the right rear's (the game sets the four wheels in order); the player's own may
       have been changed alone at the stall. */
    return tread_image_of(D == &g_def0 ? phys_wheel_compound(3) : g_car.compound_rear);
}

void phys_tread_wheels(int out[4]) {
    int i;
    for (i = 0; i < 4; i++) out[i] = tread_image_of(D == &g_def0 ? phys_wheel_compound(i) : i < 2 ? g_car.compound : g_car.compound_rear);
}

void phys_ffb(PhysFfb *out) {
    const Car *c = &g_car;
    const MbCar *m = &g_mb;
    int i, k;
    memset(out, 0, sizeof(*out));
    if (mb_player(c)) {
        for (k = 0; k < 4; k++) out->lat_mean += m->lat_hist[k];
        for (i = 0; i < 2; i++) {
            out->hub_t[i] = m->ffb_ut[i];
            out->hub_l[i] = m->ffb_ul[i];
        }
    }
    for (i = 0; i < 4; i++) {
        const Wheel *w = &c->w[i];
        if (i < 2) {
            out->g[i] = w->grip_used;
            out->contact[i] = w->contact;
            out->fmax[i] = w->fmax;
            out->min_speed[i] = c->tyre[i].min_speed;
        }
        out->omega[i] = w->omega;
        out->surface[i] = ffb_surface(c, i);
    }
    out->engine = c->eng_omega;
    out->brake = g_brake_in;
    out->speed = sqrtf(sim_dot3(c->vel, c->vel));
    out->lock_set = c->steer_lock;
    out->lock_max = c->steer_max;
    out->steer = c->steer_u;
    out->rpm = c->rpm;
    out->rpm_max = c->rev_limit;
    /* The sum in the car's axes, in double. */
    for (k = 0; k < 3; k++) {
        out->jolt[k] = (double)c->rot[k * 3] * g_ffb_jolt[0] + (double)c->rot[k * 3 + 1] * g_ffb_jolt[1] + (double)c->rot[k * 3 + 2] * g_ffb_jolt[2];
    }
    memset(g_ffb_jolt, 0, sizeof(g_ffb_jolt));
}

/* The car's reference for the port's force feedback (physics.h): the static pose of the build (the body at the origin,
   unturned; every body's pose px, pr), the static corner loads, the tyres mounted now on a dry road with new tyres. */
void phys_ffb_reference(PhysFfbRef *out) {
    const Car *c = &g_car;
    const MbCar *m = &g_mb;
    const MbSys *s = &m->s;
    int i, k;
    memset(out, 0, sizeof(*out));
    if (!mb_player(c) || !m->on) return;
    out->lock_set = (float)c->pl_steer_lock;
    out->lock_max = (float)c->steer_max;
    out->ok = 1;
    for (i = 0; i < 2; i++) {
        const Tyre *ty = &c->tyre[i];
        const MbCon *st = m->steer[i] >= 0 ? &s->c[m->steer[i]] : 0;
        MbBody cb, bb;
        double U[3], lo[3], u[3], len, C[3], P[3], a[3], n[3] = {0, 1, 0}, L[3], T[3], rt[3], pu[3], pe[3], ne[3], nb[3], su[3], ux[3], den, g0[3], q;
        double W = (double)m->wload[i], side = i == 0 ? 1.0 : -1.0, fmax, t;
        int j;
        if (!st || m->kp[i][0] < 0 || m->kp[i][1] < 0) {
            out->ok = 0;
            continue;
        }
        /* the carrier and the body at their static poses */
        memset(&cb, 0, sizeof(cb));
        memset(&bb, 0, sizeof(bb));
        memcpy(cb.x, m->px[m->carrier[i]], sizeof(cb.x));
        memcpy(cb.r, m->pr[m->carrier[i]], sizeof(cb.r));
        memcpy(bb.x, m->px[m->body], sizeof(bb.x));
        memcpy(bb.r, m->pr[m->body], sizeof(bb.r));
        for (j = 0; j < 2; j++) {
            const MbCon *cc = &s->c[m->kp[i][j]];
            ffb_point(&cb, cc->p == m->carrier[i] ? cc->lp : cc->ln, j ? lo : U);
        }
        for (k = 0; k < 3; k++) u[k] = U[k] - lo[k];
        len = sqrt(u[0] * u[0] + u[1] * u[1] + u[2] * u[2]);
        if (!(len > 0)) {
            out->ok = 0;
            continue;
        }
        for (k = 0; k < 3; k++) u[k] /= len;
        /* the contact under the static wheel centre, the tyre's axes as mb_tyre makes them on flat ground */
        for (k = 0; k < 3; k++) {
            C[k] = (double)m->px[m->wheel[i]][k];
            a[k] = (double)m->pr[m->wheel[i]][k];
        }
        for (k = 0; k < 3; k++) P[k] = C[k] - n[k] * ((double)m->wr[i] - (double)m->dp[i]);
        L[0] = a[1] * n[2] - a[2] * n[1];
        L[1] = a[2] * n[0] - a[0] * n[2];
        L[2] = a[0] * n[1] - a[1] * n[0];
        len = sqrt(L[0] * L[0] + L[1] * L[1] + L[2] * L[2]);
        if (len > 1e-9) {
            for (k = 0; k < 3; k++) L[k] /= len;
        }
        T[0] = n[1] * L[2] - n[2] * L[1];
        T[1] = n[2] * L[0] - n[0] * L[2];
        T[2] = n[0] * L[1] - n[1] * L[0];
        for (k = 0; k < 3; k++) {
            rt[k] = -T[k];
            pu[k] = P[k] - U[k];
        }
        /* Fmax(W) = p_lat(W) DryLat W (spec_pneu_joueur 3.8: mu_s 1, Phi 1, no speed); t = PneumaticTrail W (g = 1) */
        fmax = (double)load_cubic(c->w[i].ls[0], (preal)W) * (double)ty->pl_grip_lat * W;
        t = (double)ty->pl_trail * W;
        out->load[i] = (float)W;
        out->fmax[i] = (float)fmax;
        {
            /* the unsprung mode: sqrt((k_tyre + k c^2) / m) / 2 pi */
            const Wheel *w = &c->w[i];
            double mu = (double)s->b[m->wheel[i]].m + (m->carrier[i] != m->axle ? (double)s->b[m->carrier[i]].m : 0.0);
            double kk = (double)w->pl_tyre_rate + (double)w->leg.k * (double)w->leg.c * (double)w->leg.c;
            out->hop[i] = mu > 0 && kk > 0 ? (float)(sqrt(kk / mu) / 6.283185307179586) : 0.0f;
        }
        out->trail[i] = (float)t;
        out->moment[i] = (float)(fmax * (ffb_triple(pu, rt, u) + t * ffb_triple(L, rt, u)));
        /* the axis in the car's axes (x left, y up, z rearwards): caster, its top rearwards; inclination, its top
           inwards; where it meets the ground: the contact behind it (trail) and outboard of it (scrub) */
        out->caster[i] = sim_atan2f((float)u[2], (float)u[1]);
        out->inclination[i] = sim_atan2f((float)(-side * u[0]), (float)u[1]);
        q = u[1] != 0 ? (P[1] - U[1]) / u[1] : 0;
        for (k = 0; k < 3; k++) g0[k] = U[k] + u[k] * q;
        out->mech_trail[i] = (float)(P[2] - g0[2]);
        out->scrub[i] = (float)(side * (P[0] - g0[0]));
        /* the ratio at the rack's rest (x of its body end at rest) */
        {
            mbreal lp[3], ln[3];
            memcpy(lp, st->lp, sizeof(lp));
            memcpy(ln, st->ln, sizeof(ln));
            if (m->steer_side[i]) ln[0] = (mbreal)m->rack_x0[i];
            else lp[0] = (mbreal)m->rack_x0[i];
            ffb_point(st->p == m->carrier[i] ? &cb : &bb, lp, pe);
            ffb_point(st->n == m->carrier[i] ? &cb : &bb, ln, ne);
        }
        for (k = 0; k < 3; k++) nb[k] = pe[k] - ne[k];
        len = sqrt(nb[0] * nb[0] + nb[1] * nb[1] + nb[2] * nb[2]);
        if (!(len > 0)) continue;
        for (k = 0; k < 3; k++) {
            nb[k] /= len;
            su[k] = (st->p == m->carrier[i] ? pe[k] : ne[k]) - U[k];
        }
        ux[0] = u[1] * su[2] - u[2] * su[1];
        ux[1] = u[2] * su[0] - u[0] * su[2];
        ux[2] = u[0] * su[1] - u[1] * su[0];
        den = nb[0] * ux[0] + nb[1] * ux[1] + nb[2] * ux[2];
        out->ratio[i] = den != 0 ? (float)((double)m->rack_g[i] * (nb[0] * bb.r[0] + nb[1] * bb.r[1] + nb[2] * bb.r[2]) / den) : 0.0f;
        if (i == 0) {
            /* the front left bar's moment per unit of its multiplier (the force + on its posbody) times the ratio: the
               rack force (lambda_fl - lambda_fr) turns the wheel to the left with this sign */
            double fc[3], arm;
            for (k = 0; k < 3; k++) fc[k] = (st->p == m->carrier[i] ? 1.0 : -1.0) * nb[k];
            arm = ffb_triple(su, fc, u);
            out->rack_sign = arm * (double)out->ratio[i] >= 0 ? 1.0f : -1.0f;
        }
    }
}

float phys_hdv(const char *section, const char *key, int index, float fallback) {
    return hdv_f(section, key, index, fallback);
}

float drive_force(int gear, float v, float *rpm_out) {
    const Car *c = &g_car;
    float ratio = c->gear_ratio[gear] * c->final_drive;
    float r = c->w[2].roll_radius > 0.1f ? c->w[2].roll_radius : 0.3f;
    float rpm = v / r * ratio * 9.5492966f;
    float launch = c->idle_rpm + (c->rev_limit - c->idle_rpm) * 0.4f;
    if (rpm_out) *rpm_out = rpm;
    if (rpm > c->rev_limit) return -1.0f;
    if (rpm < launch) rpm = launch;
    return torque_at(rpm, 1.0f) * ratio / r;
}

float curve_unit(int index, float peak_slip_now) {
    float raw, stretch;
    if (D->curve_count <= 0) return 1.0f;
    if (index < 0 || index >= D->curve_count) index = 0;
    if (D->curves[index].count < 2) return 1.0f;
    raw = curve_peak_slip(index);
    stretch = raw > 1e-4f ? peak_slip_now / raw : 1.0f;
    return curve_at(index, 1.0f, stretch);
}

float g_pace_skill = 1.0f;

void phys_pace_skill(float skill) {
    if (!(skill > 0)) skill = 1.0f;
    g_pace_skill = skill;
}

float phys_gear_ratio(int gear) {
    if (gear < 0 || gear > PHYS_GEARS_MAX || gear > g_car.gear_count) return 0;
    return g_car.gear_ratio[gear];
}

/* AI launch: draw this copy's launch rpm between the two LaunchRPMLogic values (held between idle and the
   limiter) and its clutch rate (the clutch engage rate, plus 0..33 %). No key, no launch logic. */
float g_ai_tire_model = 0.4f;

int phys_ai_box_stuck(void) {
    return g_car.ai_body && g_car.ai_box_stuck;
}

void phys_ai_effects_off(void) {
    memset(g_car.life_fx, 0, sizeof(g_car.life_fx));
}

void phys_ai_jacks(const float lift[4]) {
    int i;
    for (i = 0; i < 4; i++) g_car.w[i].ai_lift = lift[i];
}

/* The merged vehicle of a car's saved state (physics.h PhysVehData): read from the state and its definition, the live
   car untouched. The settings-applied values come from the built car (its ratios, final drive, lock, rev limit, brake
   torque and pressure, the mounted radii and tyre), the geometry from the definition's merged HDV (no setting touches
   it). The slip curves are the definition's built ones (curve_hermite's peak), not the global D's (curve_of reads D,
   which is another car's here). */
int phys_veh_data(const void *car, PhysVehData *out) {
    const Car *c = car;
    VehDef *d;
    const Curve *lc, *nc;
    const Kv *bc;
    int i, n;
    memset(out, 0, sizeof(*out));
    if (!c) return 0;
    d = c->def > 0 && c->def < g_def_n && g_defs[c->def] ? g_defs[c->def] : &g_def0;
    out->mass_kg = c->mass;
    out->gear_count = c->gear_count;
    n = c->gear_count < PHYS_VEH_GEARS ? c->gear_count : PHYS_VEH_GEARS;
    for (i = 1; i <= n; i++) out->gear_ratio[i - 1] = c->gear_ratio[i];
    out->final_drive = c->final_drive;
    out->steer_lock_rad = c->steer_lock;
    out->wheelbase_m = kv_value(d->hdv, d->hdv_count, "SUSPENSION", "LeftWheelBase", 0, 0);
    out->track_front_m = kv_value(d->hdv, d->hdv_count, "SUSPENSION", "FrontWheelTrack", 0, 0);
    out->track_rear_m = kv_value(d->hdv, d->hdv_count, "SUSPENSION", "RearWheelTrack", 0, 0);
    out->cog_height_m = kv_value(d->hdv, d->hdv_count, "GENERAL", "CGHeight", 0, 0.2f);
    bc = kv_find(d->hdv, d->hdv_count, "BODYAERO", "BodyCenter");
    if (bc && bc->n >= 3) for (i = 0; i < 3; i++) out->body_center[i] = bc->v[i];
    out->rev_limit_rpm = c->rev_limit;
    for (i = 0; i < 4; i++) out->radius[i] = c->w[i].roll_radius;
    out->curve_n = c->torque_count < PHYS_VEH_CURVE ? c->torque_count : PHYS_VEH_CURVE;
    for (i = 0; i < out->curve_n; i++) {
        out->curve_rpm[i] = c->torque_rpm[i];
        out->curve_torque[i] = c->torque_full[i];
        out->curve_back[i] = c->torque_back[i];
    }
    out->semi_automatic = c->t.semi;
    out->clutch_present = (c->t.miss & 5) == 0; /* bits 0 ClutchTorque, 2 ClutchFriction found */
    out->upshift_delay_s = (float)c->t.delay[0];
    out->downshift_delay_s = (float)c->t.delay[1];
    out->aero_drag_base = c->aero[0].drag;
    for (i = 0; i < 6; i++) {
        out->aero_vec[i * 3] = c->body_dir[i][0];
        out->aero_vec[i * 3 + 1] = c->body_dir[i][1];
        out->aero_vec[i * 3 + 2] = c->body_dir[i][2];
    }
    out->load_sens[0] = c->tyre[0].load_sens[0];
    out->load_sens[1] = c->tyre[0].load_sens[1];
    out->load_sens[2] = c->tyre[0].load_sens[2];
    /* The load cubics the player's tyre applies (tyre_consts): LoadSensLat, else LoadSens, and LoadSensLong, else
       LoadSens, in the player's precision (double on the PC's build). */
    for (i = 0; i < 3; i++) {
        out->load_sens_lat[i] = (float)c->tyre[0].pl_lat_sens[i];
        out->load_sens_long[i] = (float)c->tyre[0].pl_long_sens[i];
    }
    out->dry_lat_long[0] = c->tyre[0].grip_lat;
    out->dry_lat_long[1] = c->tyre[0].grip_long;
    lc = c->tyre[0].lat_curve >= 0 && c->tyre[0].lat_curve < d->curve_count ? &d->curves[c->tyre[0].lat_curve] : 0;
    nc = c->tyre[0].long_curve >= 0 && c->tyre[0].long_curve < d->curve_count ? &d->curves[c->tyre[0].long_curve] : 0;
    out->slip_peak_lat = lc ? lc->ymax : 0;
    out->slip_peak_long = nc ? nc->ymax : 0;
    out->slip_at_peak = lc ? lc->xp * lc->step : 0;
    out->rolling_resistance = c->tyre[0].rolling;
    for (i = 0; i < 4; i++) {
        out->brake_torque[i] = c->w[i].brake;
        if (kv_find(d->hdv, d->hdv_count, k_corner_sec[i], "BrakeTorqueAI")) out->brake_torque_ai_present = 1;
    }
    out->brake_press_max = c->brake_pressure;
    return 1;
}

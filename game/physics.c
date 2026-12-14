/* SPDX-License-Identifier: MPL-2.0 */
/* Copyright (c) 2026 retromodding90 and the Open-rFactor contributors */
/* The physics of the cars (physics.h): the loaded car's state and the game's shared random draws, the maths the
   other files share, the placement on the track, the player's step (its commands, the jacks, the integrator) and the
   effects' view of the car. The rest is in the physics_*.c files, by system; physics_internal.h is what they share. */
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
#ifdef PHYS_HARNESS
/* The harness has no platform layer: one thread, one word of the game's generator (gamerand.h). */
unsigned long long *thread_rand_state(void) {
    static unsigned long long w = 1;
    return &w;
}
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

/* The session's weather (spec_annexes_physique 6.9), given at each call by phys_set_weather: air and track (deg C), the
   rain h, the wetnesses on and off the path and the lateral table. Before any call: 20 and 21.5 deg C, dry. */
PhysWeather g_wx = {20.0f, 21.5f, 0, 0, 0, {0}};
float g_ambient_air = 20.0f; /* deg C, the weather's air (engine, brakes, the player's tyres) */
/* Track minus air temperature of the weather. */
float g_track_temp_off = 1.5f;
/* The GDB's tyre heating multiplier of the front and rear wheels (spec_pneu_joueur 4.8): FrontTireHeatMult /
   RearTireHeatMult, else TireHeatMult, else 1. */
float g_heat_mult[2] = {1.0f, 1.0f};
HubRule g_hub;
/* ~Aquaplaning (port.h) with ~Standing Water's map, read at each car's load (hub_rule_read): the steps read this copy. */
int g_aqua;
/* ~Slicks In The Wet (port.h), read at each car's load (hub_rule_read) as g_aqua. */
int g_slick;
/* ~Dry Line (port.h) with ~Standing Water's map, read as g_aqua; the wetness of the AI car's line its once-a-second update
   reads (phys_ai_line_wet, ai.c: what its wheels met over its last lap's length), -1 the game's w_on. */
int g_dry;
float g_ai_wline = -1.0f;
char g_mb_why[96]; /* why mb_setup refused the PM */

/* The player's pairs (PR_PAIR, simreal.h; spec_multicorps 20): the pose and speeds the multibody gives the Car, the
   engine's and the wheels' speeds and angles, the fuel, the steering, the starter's timer and the session's time are the
   game's doubles for the player's car and floats for the AI's object. The player's step computes with the pl_ ones;
   the float ones are what the AI computes with and what the rest of the game reads. In double, pl_publish gives each
   float its double's rounding
   after every step of the player (and the multibody's pose after every stage, mb_sync_out); pl_take, at the entry
   of the player's step and of its readers outside it, takes a float that someone else wrote (a placement, a
   recovery, the switch from the AI, the harness): one that is no longer its double's rounding. In float the pairs
   are one field and both do nothing. */
void pl_take(Car *c) {
#if !PR_FLOAT
    int i, k;
#define PL_TAKE(f, p) do { if ((f) != (float)(p)) (p) = (f); } while (0)
    for (k = 0; k < 3; k++) {
        PL_TAKE(c->cg[k], c->pl_cg[k]);
        PL_TAKE(c->pos[k], c->pl_pos[k]);
        PL_TAKE(c->vel[k], c->pl_vel[k]);
        PL_TAKE(c->avel[k], c->pl_avel[k]);
    }
    for (k = 0; k < 9; k++) PL_TAKE(c->rot[k], c->pl_rot[k]);
    PL_TAKE(c->eng_omega, c->pl_eng_omega);
    PL_TAKE(c->fuel, c->pl_fuel);
    PL_TAKE(c->steer, c->pl_steer);
    PL_TAKE(c->starter_t, c->pl_starter_t);
    PL_TAKE(c->sim_time, c->pl_sim_time);
    for (i = 0; i < 4; i++) {
        PL_TAKE(c->w[i].omega, c->w[i].pl_omega);
        PL_TAKE(c->w[i].roll, c->w[i].pl_roll);
    }
#undef PL_TAKE
#else
    (void)c;
#endif
}

/* The pose's floats from the player's doubles (mb_sync_out, pl_publish). */
void pl_publish_pose(Car *c) {
#if !PR_FLOAT
    int k;
    for (k = 0; k < 3; k++) {
        c->pos[k] = (float)c->pl_pos[k];
        c->vel[k] = (float)c->pl_vel[k];
        c->avel[k] = (float)c->pl_avel[k];
    }
    for (k = 0; k < 9; k++) c->rot[k] = (float)c->pl_rot[k];
#else
    (void)c;
#endif
}

void pl_publish(Car *c) {
#if !PR_FLOAT
    int i;
    pl_publish_pose(c);
    for (i = 0; i < 3; i++) c->cg[i] = (float)c->pl_cg[i];
    c->eng_omega = (float)c->pl_eng_omega;
    c->fuel = (float)c->pl_fuel;
    c->steer = (float)c->pl_steer;
    c->starter_t = (float)c->pl_starter_t;
    c->sim_time = (float)c->pl_sim_time;
    for (i = 0; i < 4; i++) {
        c->w[i].omega = (float)c->w[i].pl_omega;
        c->w[i].roll = (float)c->w[i].pl_roll;
    }
#else
    (void)c;
#endif
}

/* The loaded car (port; PORTING "Cost of the simulation"): g_car is the car g_cp points to. g_own is the module's own
   place, where phys_state_load copies a state; in the AI's tick phys_state_use points g_cp at a car's own buffer, so
   that its save has nothing to copy. */
Car g_own;
Car *g_cp = &g_own;
int g_generation;

/* ---------- the game's shared draws ---------- The game draws its two tables of 256 when a mod loads (u = rand /
   32767, nu = rand x 2 / 32767 - 1: both uniform, nu in [-1, 1]) and walks them with one byte counter that every user
   advances: the effects at each frame, and the physics here (damage, parts thrown, failures and their effects, starter
   delay; the AI's failures). The misfires read the table u at an index of their own (session time), not the counter.
   Its "normal" draw is the number of set bits of a 32-bit word made from the clock, rand() and one u of the counter,
   less 16, plus half a nu, times 1/sqrt 8: the clock part cannot be had, the port takes its word from a sequence of its
   own (g_norm_word). The tables are the effects' (particles.c, phys_set_shared_tables); a caller without them (the
   harness) gets tables made the same way from the C run-time's rand() seeded with 1. Only the main thread draws here:
   the AI passes given to the workers draw nothing (tools/simscan.py). */
static const float *g_tab_u, *g_tab_nu;
static unsigned char *g_tab_count;
static float g_own_u[256], g_own_nu[256];
static unsigned char g_own_count;
static unsigned g_norm_word = 0x9E3779B9u;
/* The draws taken since the start, each of the tables (the re-simulation: a window of steps that drew is not judged,
   phys_rp_draws). */
unsigned g_rp_draws;

void phys_set_shared_tables(const float *u, const float *nu, unsigned char *count) {
    g_tab_u = u;
    g_tab_nu = nu;
    g_tab_count = count;
}

static void tab_ready(void) {
    if (!g_tab_u) {
        unsigned w = 1;
        int i;
        for (i = 0; i < 512; i++) {
            int r;
            w = w * 214013u + 2531011u;
            r = (int)((w >> 16) & 0x7FFF);
            if (i < 256) g_own_u[i] = (float)r * (1.0f / 32767.0f);
            else g_own_nu[i - 256] = (float)((double)r * (double)(2.0f / 32767.0f) - 1.0);
        }
        g_own_count = 0;
        g_tab_u = g_own_u;
        g_tab_nu = g_own_nu;
        g_tab_count = &g_own_count;
    }
}

/* The next u (table u, [0, 1]) and the next nu (table nu, [-1, 1]) of the shared counter. */
float tab_u(void) {
    tab_ready();
    g_rp_draws++;
    return g_tab_u[(*g_tab_count)++];
}

float tab_nu(void) {
    tab_ready();
    g_rp_draws++;
    return g_tab_nu[(*g_tab_count)++];
}

/* Table u at an index of the caller's (its low byte), the counter untouched. */
float tab_u_at(long i) {
    tab_ready();
    g_rp_draws++;
    return g_tab_u[(unsigned long)i & 255u];
}

/* The game's centred draw of unit spread: (bits set of a 32-bit word - 16 + nu / 2) / sqrt 8, the word taking one u of
   the counter as the game's does. */
float tab_normal(void) {
    unsigned w;
    int bits = 0;
    (void)tab_u();
    g_norm_word = g_norm_word * 1664525u + 1013904223u;
    for (w = g_norm_word; w; w &= w - 1u) bits++;
    return ((float)(bits - 16) + 0.5f * tab_nu()) * 0.35355338f;
}
char g_status[128];
int g_loaded;
/* What the reading of the player's vehicle could not take from its files, or took from a fallback of the port (port
   tool: the harness inventory, the log). Written at the load only, each note once. */
char g_notes[640];
VehDef g_def0 = {0};
VehDef *g_defs[PHYS_DEF_MAX] = {&g_def0};
int g_def_n = 1;
VehDef *D = &g_def0;

void load_note(const char *fmt, ...) {
    char one[160];
    size_t n = strlen(g_notes);
    va_list ap;
    if (D != &g_def0) return;
    va_start(ap, fmt);
    vsnprintf(one, sizeof(one), fmt, ap);
    va_end(ap);
    if (strstr(g_notes, one)) return;
    snprintf(g_notes + n, sizeof(g_notes) - n, "%s%s", n ? "; " : "", one);
}

const char *phys_load_notes(void) {
    return g_notes;
}

/* ---------- maths ---------- */

/* The other cars a step meets (phys_set_rivals): every car of the session but the stepping one, the safety car and the
   player, as many as the game's slots (spec_nombre_adversaires 1); and the impulses owed to them over the last steps,
   one entry per rival id. Both blocks grow to the longest list given (g_rival_room), on the steps' thread. */
PhysRival *g_rivals;
static PhysReaction *g_react;
int g_rival_n, g_rival_room, g_react_n;
int g_ai_spared; /* the AI cars take no damage now (phases 1 and 3, spec_contact 11.1), phys_set_ai_track */

void phys_set_rivals(const PhysRival *r, int n) {
    if (!r || n <= 0) {
        g_rival_n = 0;
        return;
    }
    if (n > g_rival_room) {
        g_rivals = xrealloc(g_rivals, sizeof(PhysRival) * (size_t)n);
        g_react = xrealloc(g_react, sizeof(PhysReaction) * (size_t)n);
        g_rival_room = n;
    }
    memcpy(g_rivals, r, (size_t)n * sizeof(PhysRival));
    g_rival_n = n;
}

/* The car of the next pass (phys_set_pass_self) and the AI's reaction to a car contact (phys_set_contact_hook). */
int g_self_id = -1, g_self_fixed;
void (*g_contact_hook)(int id, float z_local, int mech);

void phys_set_pass_self(int id, int fixed) {
    g_self_id = id;
    g_self_fixed = fixed != 0;
}

/* The front of the body (the model's front_z) of the car whose passes follow (phys_set_pass_front): its point R in the
   time of a line's crossing (trig_part_of); and the time into the player's call of its pass (integrate). */
float g_pass_fz;
preal g_pass_tin;

void phys_set_pass_front(float front_z) {
    g_pass_fz = front_z;
}

void phys_set_contact_hook(void (*hook)(int id, float z_local, int mech)) {
    g_contact_hook = hook;
}

void owe_reaction(int id, const float imp[3], const float pt[3]) {
    int i, k;
    for (i = 0; i < g_react_n; i++) {
        if (g_react[i].id == id) break;
    }
    if (i == g_react_n) {
        if (g_react_n >= g_rival_room) return;
        g_react_n++;
        g_react[i].id = id;
        for (k = 0; k < 3; k++) g_react[i].impulse[k] = g_react[i].move[k] = g_react[i].point[k] = 0;
    }
    for (k = 0; k < 3; k++) {
        if (imp) g_react[i].impulse[k] += imp[k];
        if (pt) g_react[i].point[k] = pt[k];
    }
}

/* A remote car's share of a contact's depth (the multiplayer's, spec_contact 9: the shown car's translation): owed with
   its impulse, never moved here. */
void owe_move(int id, const float bm[3]) {
    int i, k;
    owe_reaction(id, 0, 0);
    for (i = 0; i < g_react_n; i++) {
        if (g_react[i].id != id) continue;
        for (k = 0; k < 3; k++) g_react[i].move[k] += bm[k];
        return;
    }
}

int phys_take_reactions(PhysReaction *out, int cap) {
    int n = g_react_n < cap ? g_react_n : cap;
    if (out && n > 0) memcpy(out, g_react, (size_t)n * sizeof(PhysReaction));
    g_react_n = 0;
    return n;
}

/* Box of the HDV feelers in car space. Every car in this session shares that HDV. */
int feeler_extents(const Car *c, float lo[3], float hi[3]) {
    int a, f;
    if (c->feeler_count <= 0) return 0;
    for (a = 0; a < 3; a++) lo[a] = hi[a] = c->feeler[0][a];
    for (f = 1; f < c->feeler_count; f++) {
        for (a = 0; a < 3; a++) {
            if (c->feeler[f][a] < lo[a]) lo[a] = c->feeler[f][a];
            if (c->feeler[f][a] > hi[a]) hi[a] = c->feeler[f][a];
        }
    }
    return hi[0] > lo[0] || hi[1] > lo[1] || hi[2] > lo[2];
}

void phys_wheel_grip(float out[4]) {
    int i;
    for (i = 0; i < 4; i++) out[i] = g_car.w[i].grip_used;
}

void phys_wheel_use(float out[4]) {
    int i;
    for (i = 0; i < 4; i++) out[i] = g_car.w[i].tyre_use;
}

void phys_tyre_out(float g[4], float fmax[4], float u[4]) {
    int i;
    for (i = 0; i < 4; i++) {
        const Wheel *w = &g_car.w[i];
        if (g) g[i] = w->grip_used;
        if (fmax) fmax[i] = g_car.ai_body ? w->ai_fmax : w->fmax;
        if (u) u[i] = g_car.ai_body ? w->tyre_use : w->t_u;
    }
}

/* The damage radius of a body deformation of this depth (m) on the car loaded, as impact_damage gives it: the impulse
   its damage file turns into that depth (VertMult, AeroDiv), then RadiusAdd + RadiusMult x it, at most RadiusMax. For a
   replay's deformation (class 1, sub-type 7: the game's message keeps the point and the vector, not the impulse). */
float phys_deform_radius(float depth) {
    const Damage *d = &g_car.dmg;
    float a;
    if (!(d->vert_mult > 0) || !(d->aero_div > 0) || depth >= 1.0f) return d->radius_max;
    a = depth * depth / d->vert_mult;
    if (a >= 1.0f) return d->radius_max;
    return sim_fminf(d->radius_max, d->radius_add + d->radius_mult * (a / d->aero_div));
}

void phys_wheel_load(float out[4]) {
    int i;
    for (i = 0; i < 4; i++) out[i] = g_car.w[i].load;
}

int phys_box(float lo[3], float hi[3], float cg[3]) {
    if (cg) memcpy(cg, g_car.cg, sizeof(g_car.cg));
    return feeler_extents(&g_car, lo, hi);
}

float phys_feeler_reach(void) {
    float r2 = 0;
    int f;
    for (f = 0; f < g_car.feeler_count; f++) {
        const float *p = g_car.feeler[f];
        float d = p[0] * p[0] + p[1] * p[1] + p[2] * p[2];
        if (d > r2) r2 = d;
    }
    return sqrtf(r2);
}

void phys_body_span(float *length, float *width) {
    float lo[3], hi[3];
    if (length) *length = 0;
    if (width) *width = 0;
    if (!feeler_extents(&g_car, lo, hi)) return;
    if (length) *length = hi[2] - lo[2];
    if (width) *width = hi[0] - lo[0];
}

/* Inverse mass felt at a point r from the CG along n: 1/m + n . ((I^-1 (r x n)) x r), with a diagonal
   inertia in the body axes of rot. */
float point_inv_mass(float mass, const float inertia[3], const float rot[9], const float r[3], const float n[3]) {
    float rn[3], loc[3], w[3], q[3];
    int k;
    sim_cross3(r, n, rn);
    for (k = 0; k < 3; k++) loc[k] = sim_dot3(rot + k * 3, rn) / (inertia[k] > 1.0e-3f ? inertia[k] : 1.0e-3f);
    sim_to_world(rot, loc, w);
    sim_cross3(w, r, q);
    return 1.0f / mass + sim_dot3(n, q);
}
/* The object kind of the record being damaged (-1 none): a wing's (4) or a part's (5) cuts by TireCutSharp. */
int g_dmg_kind = -1;
/* The grid key of the car being damaged (the objects of its pieces), -1 none: the pass's own car, the rival it pushes. */
int g_dmg_grid = -1;
/* What the player's own collision record being applied met (PHYS_REC_*; the other car's or object's id), carried into
   its impact for the results' Incident stream; none for every other damage. */
int g_imp_kind = PHYS_REC_NONE, g_imp_id = -1;
double g_ffb_jolt[3]; /* the force feedback's jolt (below, phys_ffb) */

void phys_apply_impulse(const float impulse[3], const float point[3]) {
    Car *c = &g_car;
    float cgw[3], ra[3], tq[3], tl[3], al[3], aw[3], loc[3], j;
    int k;
    j = sqrtf(impulse[0] * impulse[0] + impulse[1] * impulse[1] + impulse[2] * impulse[2]);
    if (!(j > 0) || !(c->mass > 0)) return;
    sim_to_world(c->rot, c->cg, cgw);
    /* Its pieces knocked off are its own (its grid key). */
    g_dmg_grid = c->grid_key;
    if (!c->ai_body) {
        /* The player's car (spec_contact 8.4): a force 40 J at the point and its moment about the CG, added at each of
           the next 9 steps (what an earlier push still owes joins it); the damage of this impulse now, at the point in
           car space, the body pushed along it (spec_contact 11: one call per record). */
        float left = (float)c->ext_n / (float)COLL_STEPS, f[3], dl[3];
        for (k = 0; k < 3; k++) {
            ra[k] = point[k] - cgw[k] - c->pos[k];
            f[k] = COLL_RATE * impulse[k];
            loc[k] = point[k] - c->pos[k];
        }
        sim_cross3(ra, f, tq);
        for (k = 0; k < 3; k++) {
            c->ext_f[k] = (c->ext_n > 0 ? c->ext_f[k] * left : 0) + f[k];
            c->ext_t[k] = (c->ext_n > 0 ? c->ext_t[k] * left : 0) + tq[k];
            /* Another car's push is a jolt of the force feedback too (the human's car: not an AI car on the player's model). */
            if (!c->ai_full) g_ffb_jolt[k] += (double)f[k];
        }
        c->ext_n = COLL_STEPS;
        for (k = 0; k < 3; k++) {
            tl[k] = sim_dot3(c->rot + k * 3, loc);
            dl[k] = sim_dot3(c->rot + k * 3, impulse) / j;
        }
        /* The human's: reported to the results. An AI car on the player's model is spared as an AI car, and its impact
           is not the human's incident. */
        if (c->ai_full) {
            if (!g_ai_spared || c->pl_car) impact_damage(c, j, tl, dl, TERRAIN_SOUND_CAR, 0);
            return;
        }
        impact_damage(c, j, tl, dl, TERRAIN_SOUND_CAR, 1);
        return;
    }
    for (k = 0; k < 3; k++) {
        cgw[k] += c->pos[k];
        ra[k] = point[k] - cgw[k];
        c->vel[k] += impulse[k] / coll_mass(c);
    }
    sim_cross3(ra, impulse, tq);
    for (k = 0; k < 3; k++) tl[k] = sim_dot3(c->rot + k * 3, tq);
    for (k = 0; k < 3; k++) al[k] = tl[k] / (c->inertia0[k] > 1.0e-3f ? c->inertia0[k] : 1.0e-3f);
    sim_to_world(c->rot, al, aw);
    for (k = 0; k < 3; k++) c->avel[k] += aw[k];
    for (k = 0; k < 3; k++) loc[k] = point[k] - c->pos[k];
    {
        float pl[3], dl[3];
        for (k = 0; k < 3; k++) {
            pl[k] = sim_dot3(c->rot + k * 3, loc);
            dl[k] = sim_dot3(c->rot + k * 3, impulse) / j;
        }
        if (!g_ai_spared || c->pl_car) impact_damage(c, j, pl, dl, TERRAIN_SOUND_CAR, 0);
    }
}

void orthonormalize(float rot[9]) {
    float *x = rot, *y = rot + 3, *z = rot + 6;
    float d;
    sim_norm3(y);
    d = sim_dot3(z, y);
    z[0] -= y[0] * d; z[1] -= y[1] * d; z[2] -= y[2] * d;
    sim_norm3(z);
    sim_cross3(y, z, x);
}

/* The AI object's engine torque (spec_ai_physics 28). The game prepares a table every 8 rad/s from the vehicle's engine
   curve (the one of the player's table, engine_curve_pts: TorqueCurveShift, the general multipliers; no boost, no ram
   air), each entry the closed-throttle torque less ClutchFriction and the span full - closed: both ends of the curve
   lose ClutchFriction. AI Power Calibration's strength scales the full end of each entry (power_k), a failure its span
   (ai_eng_cut). At engine speed w (rad/s), pedal p and intake speed q: the two entries around w / 8, linear between
   them; when the full end is above 0 it takes (1 + q RamEffects[0]) (1 + b BoostTorque); the span then gains (w / 8) (q
   RamEffects[1] + 8 b BoostPower) (per rad/s, b the EngineBoost step); the torque is closed + p x span. *t0 and *d get
   the closed part and the span. */
static void ai_torque_parts(const Car *c, float w, float q, float *t0, float *d) {
    EngMults m;
    float x = w * 0.125f, t, c0, c1, e0, e1, k = c->power_k > 0 ? c->power_k : 1.0f;
    int i, seg;
    if (c->torque_count <= 0) {
        *t0 = *d = 0;
        return;
    }
    m.torque = c->eng_mul[0];
    m.power = c->eng_mul[1];
    m.brake = c->eng_mul[2];
    m.shift = c->eng_mul[3];
    m.w_power = c->eng_mul[4];
    m.sigma = c->eng_mul[5];
    i = (int)floorf(x);
    t = x - (float)i;
    /* The two entries in one search of the points (the higher speed's segment is found from the lower one's on). */
    seg = 0;
    engine_curve_seg(c->torque_rpm, c->torque_back, c->torque_full, c->torque_count, &m, 8.0f * (float)i, &seg, &c0, &e0);
    if (!(m.shift > 0)) seg = 0;
    engine_curve_seg(c->torque_rpm, c->torque_back, c->torque_full, c->torque_count, &m, 8.0f * (float)(i + 1), &seg, &c1, &e1);
    e0 -= c0;
    e1 -= c1;
    c0 -= (float)c->t.friction;
    c1 -= (float)c->t.friction;
    *t0 = c0 + (c1 - c0) * t;
    *d = e0 + (e1 - e0) * t;
    if (k != 1.0f) *d = (*t0 + *d) * k - *t0;
    *d *= 1.0f - c->ai_eng_cut;
    if (*t0 + *d > 0) *d = (*t0 + *d) * (1.0f + q * c->ram_effects[0]) * (1.0f + c->boost_step * c->boost_torque) - *t0;
    *d += x * (q * c->ram_effects[1] + 8.0f * c->boost_step * c->boost_power);
}

float ai_torque(const Car *c, float w, float p, float q) {
    float t0, d;
    ai_torque_parts(c, w, q, &t0, &d);
    return t0 + d * p;
}

/* The engine's file points, linear in rpm, held flat past the end points: the estimates of the player's car (drive_force)
   and the harness's print. The AI's is ai_torque, the player's engine_torque. */
static float torque_at_c(const Car *c, float rpm, float throttle) {
    int i = 0;
    float t, full, back;
    if (c->torque_count <= 0) return 0;
    if (rpm <= c->torque_rpm[0]) {
        full = c->torque_full[0];
        back = c->torque_back[0];
    } else if (rpm >= c->torque_rpm[c->torque_count - 1]) {
        full = c->torque_full[c->torque_count - 1];
        back = c->torque_back[c->torque_count - 1];
    } else {
        while (i + 1 < c->torque_count && c->torque_rpm[i + 1] < rpm) i++;
        t = (rpm - c->torque_rpm[i]) / (c->torque_rpm[i + 1] - c->torque_rpm[i]);
        full = c->torque_full[i] + (c->torque_full[i + 1] - c->torque_full[i]) * t;
        back = c->torque_back[i] + (c->torque_back[i + 1] - c->torque_back[i]) * t;
    }
    if (c->power_k > 0) full *= c->power_k;
    /* An AI engine failure (spec_annexes_physique 2.12): the full-throttle part x 0.9 after a partial one, 0 after a
       break. */
    return back + (full - back) * (1.0f - c->ai_eng_cut) * throttle;
}

/* The same for the loaded car. The functions an AI car's passes run (ai_call_passes) take their car as an argument
   instead (stage E: the passes of several cars at once, PORTING "Simulation spread over several threads"). */
float torque_at(float rpm, float throttle) {
    return torque_at_c(&g_car, rpm, throttle);
}

/* Normalised slip s (1 = peak) to normalised force. The curve is stretched so its peak lands on the
   current peak slip (stretch factor f); past the peak, DropoffFunction picks how much of that stretch
   the dropoff follows (1 = all of it, 0 = none, -1 = the inverse). */
float curve_at(int index, float s, float f) {
    const Curve *c = &D->curves[index < D->curve_count ? index : 0];
    float x;
    int i;
    float t;
    if (s <= 1.0f) {
        x = s * (float)c->peak;
    } else {
        x = (float)c->peak + (s - 1.0f) * (float)c->peak * sim_powf(f > 1e-4f ? f : 1e-4f, 1.0f - c->dropoff);
    }
    i = (int)x;
    if (i >= c->count - 1) return c->data[c->count - 1];
    t = x - (float)i;
    {
        float a = 1.0f - t;
        return a * c->data[i] + t * c->data[i + 1] + ((a * a * a - a) * c->d2[i] + (t * t * t - t) * c->d2[i + 1]) / 6.0f;
    }
}

/* Raw slip at which the curve has its peak, before any stretching. */
float curve_peak_slip(int index) {
    const Curve *c = &D->curves[index < D->curve_count ? index : 0];
    return (float)c->peak * c->step;
}

/* Peak slip runs from p0 at no load to p1 at the load/speed combination p2. Recorded rear side-force slopes
   at 4000 N match this linear range. */
float peak_slip(const float p[3], float load_speed) {
    float f = load_speed / (p[2] > 1.0f ? p[2] : 1.0f);
    return p[0] + (p[1] - p[0]) * (f < 1.0f ? f : 1.0f);
}

/* Grip multiplier with load: starts at 1 with the given slope and reaches the final multiplier at the final load. */
float load_sensitivity(const float ls[3], float load) {
    float lf = ls[2] > 1.0f ? ls[2] : 1.0f;
    float a = (ls[1] - 1.0f - ls[0] * lf) / (lf * lf);
    if (load >= lf) return ls[1];
    return 1.0f + ls[0] * load + a * load * load;
}

/* The AI strength S of a car's AI object, on its tyres' grip G and its tables (+0x3620): every object's preparation
   sets it to 1 and only the game's skill setter changes it, called by the controller's set-up for a car already of type
   1 when its vehicle is loaded. The player's car is loaded as the player's (type 0): its object keeps 1 when the AI
   takes it over (spec_controle_ia 4.2). */
float ai_skill_of(const Car *c) {
    return c->pl_car ? 1.0f : g_pace_skill;
}

/* AI load curve on the mean of LoadSensLat and LoadSensLong (a, b, F): a cubic with mu(0) = 1, slope -|a| at 0,
   mu(F) = b (held to 0..1) and a flat tangent at F; constant beyond F. */
float ai_load_curve(const float lat[3], const float lon[3], float load) {
    float a = -fabsf(0.5f * (lat[0] + lon[0])), b = 0.5f * (lat[1] + lon[1]), f = 0.5f * (lat[2] + lon[2]), x, c2, c3;
    if (b < 0) b = 0;
    if (b > 1.0f) b = 1.0f;
    if (!(f > 1.0f)) return 1.0f;
    if (load >= f) return b;
    if (load < 0) load = 0;
    /* mu = 1 + a x + c2 x^2 + c3 x^3 with mu(f) = b, mu'(f) = 0 */
    c2 = (3.0f * (b - 1.0f) - 2.0f * a * f) / (f * f);
    c3 = (a * f - 2.0f * (b - 1.0f)) / (f * f * f);
    x = load;
    return 1.0f + a * x + c2 * x * x + c3 * x * x * x;
}

/* AI pace tables (phys_pace): camber angle gains lateral grip up to the peak angle and loses it beyond; any camber costs
   longitudinal grip. The player's tyre has no grip gain (spec_pneu_joueur 3.10). */
void camber_effect(const float cp[3], float camber_deg, float *lat, float *lon) {
    float x = cp[0] > 0.01f ? camber_deg / cp[0] : 0;
    *lat = 1.0f + cp[1] * (2.0f * x - x * x);
    if (*lat < 0.5f) *lat = 0.5f;
    *lon = 1.0f - cp[2] * fabsf(camber_deg) / 90.0f;
}

/* AI two-wheel locking torque for one gear (spec_ai_physics 2.6; the player's differential is diff_half). Built
   once per gear from the peak of the
   torque curve, the overall ratio, and the diff settings — not from the axle torque
   of this step. Power uses 0.5*0.75 of peak*ratio, coast uses -0.5*0.25 of the coast
   sample at that same rpm (the sample is negative, so the term stays positive).
   The pump setting is inside this cap, times 2.5. A two-wheel drive then halves it. */
float diff_lock_cap(const Car *c, float overall) {
    float r = fabsf(overall);
    float lock = c->torque_peak * c->diff_power * r * 0.5f * 0.75f
        + c->diff_coast * r * c->torque_coast_peak * -0.5f * 0.25f
        + c->diff_preload
        + c->diff_pump * 2.5f;
    if (lock < 0) lock = 0;
    return lock * 0.5f;
}

/* ---------- simulation ---------- */

/* AI vertical tyre rate (which the AI's preparation and its tyre's fitting call with the setup's pressure): SpringBase
   + SpringkPa x the setup's pressure brought to the optimum temperature, P0 (Temperatures[0] + 273.16) /
   (Temperatures[1] + 273.16): the hot pressure, the AI having no tyre heating. The series spring, the rolling
   resistance, the effective radius's deflection and the tables read it. */
float ai_tyre_rate(const Car *c, int i) {
    const Wheel *w = &c->w[i];
    const Tyre *ty = &c->tyre[i];
    float hot = ty->start_temp + KELVIN > 0 ? (ty->opt_temp + KELVIN) * w->cold_press / (ty->start_temp + KELVIN) : w->cold_press;
    float kt = hot * ty->spring_kpa + ty->spring_base;
    return kt > 1000.0f ? kt : 1000.0f;
}

/* AI rolling radius at rest: the TBC radius less half the tyre's static deflection. */
float ai_radius_static(const Car *c, int i) {
    const Wheel *w = &c->w[i];
    float r = w->roll_radius - 0.5f * w->static_load / ai_tyre_rate(c, i);
    return r > 0.05f ? r : 0.05f;
}

/* AI effective radius as a tyre is mounted: 0.98 x the radius grown as at 50 m/s, Radius + RadiusRPM x 50 / Radius
   (RadiusRPM per rad/s); each call then moves it a quarter of the way to Radius + RadiusRPM |spin| - half the tyre's
   deflection under its load. */
float ai_radius_mount(const Car *c, int i) {
    const Wheel *w = &c->w[i];
    float r0 = w->roll_radius > 0.05f ? w->roll_radius : 0.05f;
    return 0.98f * (r0 + 50.0f * c->tyre[i].radius_rpm * 9.5492966f / r0);
}

static void place_core(const float pos[3], float yaw, float gy);

void phys_place(const float pos[3], float yaw) {
    float gy = pos[1];
    track_height(pos[0], pos[2], pos[1] + 2.0f, &gy, 0);
    place_core(pos, yaw, gy);
}

/* The point rFactor puts on a garage, grid or pit position, in the model frame: on the CG's lateral axis
   (CG without fuel), at the front of the body (front_z, the lowest z of its outside box, taken as it is),
   less the GraphicalOffset: Q = (CGx - GOx, -, front_z + CGz - GOz). */
void phys_aiw_q(float front_z, float q[2]) {
    const Car *c = &g_car;
    q[0] = c->aiw_cgx - c->go[0];
    q[1] = front_z + c->aiw_cgz - c->go[2];
}

/* Pose on an AIW position P with yaw b: the model origin goes to O = P - M Q, then the car is set on the
   ground found under its four wheels (the surface nearest each wheel, at most 1.2 m above P), the
   highest of them carrying the car. */
void phys_place_aiw(const float pos[3], float yaw, float front_z) {
    Car *c = &g_car;
    float q[2], o[3], cb = sim_cosf(yaw), sb = sim_sinf(yaw), best = -1.0e9f;
    int i, found = 0;
    phys_aiw_q(front_z, q);
    o[0] = pos[0] - q[0] * cb - q[1] * sb;
    o[1] = pos[1];
    o[2] = pos[2] + q[0] * sb - q[1] * cb;
    for (i = 0; i < 4; i++) {
        const Wheel *w = &c->w[i];
        float wx = o[0] + w->hub[0] * cb + w->hub[2] * sb;
        float wz = o[2] - w->hub[0] * sb + w->hub[2] * cb;
        float gy;
        int tri = 0;
        if (track_ground(wx, pos[1], wz, GROUND_UP, &tri, &gy, 0, 0)) {
            if (gy > best) best = gy;
            found = 1;
        }
    }
    place_core(o, yaw, found ? best : pos[1]);
}

static void place_core(const float pos[3], float yaw, float gy) {
    Car *c = &g_car;
    float lift = 0;
    int i;
    memset(c->vel, 0, sizeof(c->vel));
    memset(c->avel, 0, sizeof(c->avel));
    memset(c->rot, 0, sizeof(c->rot));
    /* A car placed touches nothing: no body scraping until its next pass (the game's parked car has its records
       treated, none, at every general pass, the monitor's included). Sound only. */
    c->scr_vol = 0;
    c->scr_pitch = 1.0f;
    /* A placement wakes an AI car. */
    c->ai_wake = 1;
    c->rot[0] = sim_cosf(yaw); c->rot[2] = -sim_sinf(yaw);
    c->rot[4] = 1;
    c->rot[6] = sim_sinf(yaw); c->rot[8] = sim_cosf(yaw);
    for (i = 0; i < 4; i++) {
        Wheel *w = &c->w[i];
        lift += w->radius - w->hub[1];
        w->omega = 0;
        w->x = w->x_prev = 0;
        w->ai_xk = w->ai_xinv = 0;
        w->load = w->static_load;
        /* The AI's discs at the air's temperature in kelvins, air + the float 273.16. */
        c->ai_disc[i >> 1] = g_ambient_air + KELVIN;
        if (c->ai_body) {
            w->brake_temp = AMBIENT + PL_KELVIN;
        } else {
            /* Brakes prepared with the car (spec_freins_moteur 3.2): the disc at the air's temperature with all of
               BrakeTorque usable, its thickness the setting's, the thickness it breaks at drawn once,
               BrakeFailure[0] + BrakeFailure[1] n held to 1..99 % of it. */
            preal e = w->pl_disc_set;
            w->brake_temp = g_ambient_air + PL_KELVIN;
            w->brake_cu = w->pl_brake_max;
            w->brake_applied = 0;
            w->disc = e;
            w->disc_fail = PR_FMIN(PR(0.99) * e, PR_FMAX(PR(0.01) * e, w->brake_fail[0] + w->brake_fail[1] * tab_normal()));
            w->spin_inertia = w->pl_spin_base + w->pl_disc_k * e;
        }
        /* The tyres as the physics is prepared (spec_pneu_joueur 2): at the start temperature with the setup's
           pressure; no static grip anchor yet. */
        tyre_fresh(c, i);
        w->grip_used = 1;
        w->tyre_use = 0;
        w->pa_on = 0;
        /* An AI car keeps its tyres' effective radius through a placement (set when they are mounted). */
        if (!c->ai_body || !(w->ai_radius > 0.05f)) w->ai_radius = ai_radius_mount(c, i);
        w->anchored = 0;
    }
    c->pos[0] = pos[0];
    c->pos[1] = gy + lift * 0.25f;
    c->pos[2] = pos[2];
    c->gear = 0;
    c->shift_target = 0;
    c->oil_temp = (g_ambient_air + KELVIN + c->oil_optimum) * 0.5f;
    c->water_temp = g_ambient_air + KELVIN;
    c->oil_kpa = 0;
    c->clutch = 0;
    c->steer = 0;
    c->steer_u = c->steer_u1 = 0;
    c->steer_l = c->pl_steer_lock;
    c->steer_phi = 1.0f;
    c->aid.rev_t = 0;
    c->aid.near_wp[0] = c->aid.near_wp[1] = c->aid.near_wp[2] = c->aid.wet_wp = -1;
    c->shift_timer = 0;
    c->ease_timer = 0;
    trans_reset(c);
    if (c->ai_body) {
        c->rpm = c->idle_hi;
        c->eng_omega = c->rpm / RAD_TO_RPM;
    } else {
        /* The car as loaded (spec_freins_moteur 2.6, 3.3, 5): engine stopped, ignition off, the pedal held until a
           gear goes in, the tank with its fuel only (the penalties come with the first step). Then the driver
           gets in: the starter, with its delay. */
        c->rpm = 0;
        c->eng_omega = 0;
        c->ignition = 0;
        c->starter_t = 0;
        c->gamma = 0;
        c->brake_hold = 1;
        c->tank_m = FUEL_DENSITY * c->fuel;
        pl_take(c);
        starter_launch(c, 0);
        pl_publish(c);
    }
    failure_prep(c);
    c->lc_state = 0;
    c->jacks_on = 0;
    if (mb_on(c)) mb_place_track(c, gy);
    aero_place(c);
    coll_place(c);
}

/* A placement (grid, garage, CrashRecovery) starts the collision segments at the CG where the car now is and drops the
   impulses still owed (spec_collisions_joueur 4.2): no segment from the old place. */
void coll_place(Car *c) {
    int k;
    float cg[3];
    memcpy(cg, c->cg, sizeof(cg));
    if (mb_on(c)) mb_body_cg_of(c, cg);
    sim_to_world(c->rot, cg, c->coll_s);
    for (k = 0; k < 3; k++) c->coll_s[k] += c->pos[k];
    memset(c->coll_f, 0, sizeof(c->coll_f));
    memset(c->coll_t, 0, sizeof(c->coll_t));
    c->coll_fric = c->coll_slide = 0;
    c->ext_n = 0;
    c->coll_at[0] = c->coll_at[1] = c->coll_at[2] = 1.0e9f;
    c->trig = c->trig_edge = c->trig_seen = 0;
    memset(c->trig_part, 0, sizeof(c->trig_part));
    memset(c->seen_part, 0, sizeof(c->seen_part));
    memset(c->seen_tin, 0, sizeof(c->seen_tin));
}

/* AI cars: oil and water temperatures (K), explicit Euler from the values at the start of the step: combustion and
   engine speed heat the oil, which loses heat to the air and passes some to the water; the radiator cools the water
   with forward speed (reversing counts a fifth). Oil pressure follows engine speed with a lag and sags past the
   optimum oil temperature. The player's: engine_heat_after. */
static void engine_heat(Car *c, float burn, float omega, float h) {
    float air = g_ambient_air + KELVIN;
    float to = c->oil_temp, tw = c->water_temp;
    float vz = sim_dot3(c->rot + 6, c->vel);
    float speed = vz < 0 ? -vz : 0.2f * vz;
    float k = c->oil_water[0] + (to > c->oil_optimum - 10.0f ? c->oil_water[1] * omega : 0.0f);
    float q = k * (to - tw);
    float radiator = c->radiator_cooling[0] + c->radiator_cooling[1] * c->radiator;
    float target = 0.5358549f * omega;
    c->oil_temp = to + (burn * c->combustion_heat + c->speed_heat * omega + c->oil_cooling * (air - to) - q) * h;
    c->water_temp = tw + (q + (speed * radiator + c->water_cooling) * (air - tw)) * h;
    if (to > c->oil_optimum) target *= sim_fmaxf(0.0f, sim_sinf(3.14159265f * c->oil_optimum / (2.0f * to)));
    c->oil_kpa += (target - c->oil_kpa) * 4.0f * h;
    c->sim_time += h;
}

/* Fuel pressure follows the fuel level: full above 4.4 litres, wandering towards empty below, 0 when dry. */
float fuel_pressure(float litres, float t) {
    float lo, hi, n;
    unsigned a, b;
    float f;
    if (litres >= 4.4f) return 58.5f;
    if (litres <= 0.0f) return 0.0f;
    lo = sim_fmaxf(0.0f, litres - 0.4f) / 4.0f;
    hi = sim_fminf(litres, 4.0f) / 4.0f;
    f = t * 4.0f;
    a = (unsigned)floorf(f);
    b = a + 1;
    a = (a * 2654435761u) >> 24;
    b = (b * 2654435761u) >> 24;
    n = ((float)a + ((float)b - (float)a) * (f - floorf(f))) / 255.0f;
    return (lo + (hi - lo) * n) * 58.5f;
}

void phys_set_weather(const PhysWeather *w) {
    if (!w) return;
    g_wx = *w;
    g_ambient_air = w->air;
    g_track_temp_off = w->track - w->air;
}

/* AI cars (ai_driveline): engine torque at engine speed omega (rad/s) and the pass's pedal, the table's as it is
   (spec_ai_physics 37.2): no idle logic (the AI has no IdleThrottle: a running engine is held at its idle by the end of
   the pass, ai_engine_follow and the free engine of ai_driveline) and no limiter here (the pass's pedal is already held
   under the limiter's band, ai_call_passes). Runs the oil and water temperatures on the burn of this pass; the tank
   itself empties once a second (phys_ai_second), not here. No fuel or a dead engine leaves the closed-throttle torque.
   The player's engine: throttle_chain, engine_torque, after_pass. */
/* An AI car on the player's model (physics_ai_full.c full_call_end): the closed part and the span of the object's table
   at its engine's speed, which the controller's tables read (phys_ai_hold, phys_ai_brake_max) as after an object's
   pass. */
void ai_torque_now(Car *c, float omega) {
    float t0, d;
    ai_torque_parts(c, omega, c->ram_speed, &t0, &d);
    c->ai_tq0 = t0;
    c->ai_tqd = d;
}

float engine_output(Car *c, float throttle, float omega, float h) {
    float te;
    {
        /* The object's table (ai_torque_parts) at this speed and the pass's intake speed; the closed part and the span
           stay with the car as the game's +0x3198 and +0x319C. */
        float t0, d;
        ai_torque_parts(c, omega, c->ram_speed, &t0, &d);
        c->ai_tq0 = t0;
        c->ai_tqd = d;
        te = t0 + d * throttle;
    }
    {
        /* The engine heat stays that of this pass's burn. */
        float burn = c->fuel > 0 ? c->fuel_use * throttle * omega : 0.0f; /* litres per second */
        engine_heat(c, burn, omega, h);
    }
    if (c->fuel <= 0 || c->dmg.engine_dead) te = c->ai_tq0;
    return te;
}

/* The material's wave number as the game keeps it: 2 pi / BumpWavelen worked out in double and kept as a float. The
   TDF's reader has already raised a BumpWavelen under 0.4 m to 0.4 (track.c); a block that gives BumpAmp without
   BumpWavelen keeps the game's default of 0.1 m. */
float relief_k(const TrackTerrain *t) {
    return t->bump_len > 0 ? (float)(1.0 / (double)t->bump_len * 6.283185307179586) : 0.0f;
}

/* The material's relief (spec_pneu_joueur 3.14): (BumpAmp / 4)(sin kz + sin kx). Sink is not here: the game lowers
   each triangle's surface by it once, when it builds the ground (spec_sol_hat 3.4), so the heights of track_surface
   and track_ground already hold it. The player's ground lattice raises its points by the relief (mb_probe), the body
   points theirs; an AI wheel the surface under its hub (the same two material fields, spec_ia_pneus 3.8). */
float ground_relief(const TrackTerrain *t, float x, float z) {
    float k;
    if (!t || t->bump_amp == 0) return 0;
    k = relief_k(t);
    return 0.25f * t->bump_amp * (sim_sinf(k * z) + sim_sinf(k * x));
}

/* ---------- pit jacks (spec_annexes_physique 7.1) ---------- The service lifts the player's car on four jacks under
   body points 0-3: at each new lift each point is anchored where it stands in x and z, and in y at the ground under it
   (its height above the ground taken off) plus its lift, plus the jack's own offset, plus m g / (4 x 160 000), m the
   body's mass (car +0x1E28, the placement's: the PM's Mass less the other bodies), and held there by a 3D spring of 160
   000 N/m and a damper of 6 500 N s/m at each evaluation. The jack's own offset (car +0x2114 + 8j) is written by the
   car's preparation (the loop that gives the 12 body points their first height: the same value goes to both): the
   setup's RideHeight of wheel j (spec_annexes_physique 7.1 ter). Taken as 0, it would pull a car whose points stand
   higher than the lift down onto its jacks. A point whose lift is 0 while others are up is held at the ground plus its
   ride height plus m g / 4k, as in the game. All lifts 0: jacks off. */
#define JACK_K 160000.0f
#define JACK_C 6500.0f

/* The same with one lift per side (the harness's call): the left points (x > 0) take `left`. */
void phys_set_jacks(float left, float right) {
    const PlayerAero *a = &g_car.pa;
    float l[4];
    int j;
    for (j = 0; j < 4; j++) l[j] = a->pl_pt[j][0] > 0 ? left : right;
    phys_set_jacks4(l);
}

/* Each point's own lift (points 0-3: FLUndertray, FRUndertray, RLUndertray, RRUndertray, as the wheels' order). */
void phys_set_jacks4(const float lift[4]) {
    Car *c = &g_car;
    const PlayerAero *a = &c->pa;
    int j;
    if (lift[0] == 0 && lift[1] == 0 && lift[2] == 0 && lift[3] == 0) {
        c->jacks_on = 0;
        return;
    }
    pl_take(c);
    for (j = 0; j < 4; j++) {
        preal p[3];
        PTO_WORLD(c->pl_rot, a->pl_pt[j], p);
        c->jack_base[j][0] = p[0] + c->pl_pos[0];
        c->jack_base[j][2] = p[2] + c->pl_pos[2];
#if PR_FLOAT
        /* The port's sum in float: the anchor's height and the lift apart, added at each evaluation. */
        c->jack_base[j][1] = p[1] + c->pl_pos[1] - a->h[j];
        c->jack_lift[j] = lift[j] + c->w[j].pl_ride_height + mb_body_mass_of(c) * GRAVITY / (4.0f * JACK_K);
#else
        /* The game's anchor, one double summed in its order: (((y - h) + lift) + ride height) + m x 1.5328125e-05, the
           last the game's one double for g / 4k (spec_multicorps 27, 29). */
        c->jack_base[j][1] = (((p[1] + c->pl_pos[1]) - a->h[j]) + lift[j] + c->w[j].pl_ride_height) + mb_body_mass_of(c) * PR(1.5328125e-05);
        c->jack_lift[j] = 0;
#endif
    }
    c->jacks_on = 1;
}

void jack_forces(const Car *c, const preal cgw[3], preal force[3], preal torque[3]) {
    int j, k;
    for (j = 0; j < 4; j++) {
        preal p[3], arm[3], v[3], f[3], t[3];
        PTO_WORLD(c->pl_rot, c->pa.pl_pt[j], p);
        for (k = 0; k < 3; k++) arm[k] = p[k] + c->pl_pos[k] - cgw[k];
        PCROSS3(c->pl_avel, arm, v);
        for (k = 0; k < 3; k++) f[k] = JACK_K * (c->jack_base[j][k] + (k == 1 ? c->jack_lift[j] : 0) - (p[k] + c->pl_pos[k])) - JACK_C * (v[k] + c->pl_vel[k]);
        PCROSS3(arm, f, t);
        for (k = 0; k < 3; k++) {
            force[k] += f[k];
            torque[k] += t[k];
        }
    }
}

void scalars_save(const Car *c, ScalarSave *s) {
    int i;
    for (i = 0; i < 4; i++) {
        const Wheel *w = &c->w[i];
        s->omega[i] = w->pl_omega;
        s->roll[i] = w->pl_roll;
        s->sang[i] = w->spin_angle;
        PMEMCPY(s->pa[i], w->pa, sizeof(w->pa));
        s->pa_t[i] = w->pa_t;
        s->pa_on[i] = w->pa_on;
    }
    s->eng = c->pl_eng_omega;
    s->ws = c->t.ws;
}

void scalars_load(Car *c, const ScalarSave *s) {
    int i;
    for (i = 0; i < 4; i++) {
        Wheel *w = &c->w[i];
        w->pl_omega = s->omega[i];
        w->pl_roll = s->roll[i];
        w->spin_angle = s->sang[i];
        PMEMCPY(w->pa, s->pa[i], sizeof(w->pa));
        w->pa_t = s->pa_t[i];
        w->pa_on = s->pa_on[i];
    }
    c->pl_eng_omega = s->eng;
    c->t.ws = s->ws;
}

static preal player_steer(Car *c, preal u, preal v, int pad);

/* Each wheel's brake command and capacity T_b for the step (player_controls): the pedal with Stability
   Control's k, the handbrake, ABS, a lost axle's wheels at 0, a damaged hub's drag. */
static void brake_commands(Car *c, preal brake, preal sc_k, StepCtl *ctl) {
    int i;
    preal u[4], fall = PR(1.0);
    int an = g_run[PHYS_AID_ABS];
    if (an > 0 && !c->abs4) {
        preal m = PR(1.0);
        for (i = 0; i < 4; i++) m = PR_FMIN(m, c->w[i].grip_used);
        fall = PR(1.0) + c->abs_lam[an] * (m * c->abs_grip[0] + c->abs_grip[1] - PR(1.0));
    }
    for (i = 0; i < 4; i++) {
        const Wheel *w = &c->w[i];
        preal up_b = w->pl_brake_u * brake;
        if (sc_k != 0) up_b = PR_FMIN(PR(1.0), PR_FMAX(PR(0.0), up_b + ((i & 1) ? sc_k : -sc_k)));
        u[i] = up_b + w->hb_u * c->handbrake;
        if (an > 0) {
            preal f = fall;
            if (c->abs4) f = PR(1.0) + (PR_FMIN(PR(1.0), PR_FMAX(PR(0.0), w->grip_used * c->abs_grip[0] + c->abs_grip[1])) - PR(1.0)) * c->abs_lam[an];
            u[i] *= f;
#ifdef PHYS_HARNESS
            g_aprobe.abs_f[i] = f;
#endif
        }
#ifdef PHYS_HARNESS
        else {
            g_aprobe.abs_f[i] = PR(1.0);
        }
#endif
        if (c->dmg.wheel_off[i & 2] || c->dmg.wheel_off[(i & 2) + 1]) u[i] = 0;
        ctl->tb[i] = u[i] * w->brake_cu + w->pl_friction;
        {
            /* ~Hub Damage (port choice): a rubbing or locked hub's torque against the spin, with the friction's. */
            float hd = hub_drag(c, i);
            if (hd > 0) ctl->tb[i] += hd;
        }
    }
}

/* The commands of a step of h, once before its integration (spec_integrateur 4, spec_aides 12): the steering at the
   speed now (L(v) and phi(v); a direct caller sets its own per call), the aids, the gearbox, the clutch and the shift,
   the throttle the engine takes, the brakes' capacities, the aids' efforts on the body. */
void player_controls(Car *c, const PhysInput *in, const PhysInput *req, preal h, preal throttle, preal brake, int direct,
                     StepCtl *ctl) {
    preal pedal_t = throttle, pedal_b = brake, driver, sc_k = 0, pull = 0;
    int autopit, use_pull = 0, i;
    PhysInput rq;
    if (!direct) c->pl_steer = player_steer(c, in->steer, PR_SQRT(PDOT3(c->pl_vel, c->pl_vel)), in->pad_column);
    ctl->spin_tau = ctl->push = 0;

    /* The aids of the step (spec_aides 12, steps 2 to 4). In the pit lane Autopit drives: its levels for this step,
       the throttle 1 - the driver's brake (the limiter forced, throttle_chain), the sequential requests ignored and a
       reverse engaged put back to neutral (a direct pick still goes in). Otherwise Auto Reverse swaps the pedals in
       reverse. The driver's throttle so given is what the automatic box, the auto clutch and the pit crew's push read. */
    autopit = g_pass_player && g_aid[PHYS_AID_AUTOPIT] && c->dmg.pit_lane;
    g_pass_autopit = autopit;
    aids_pass(autopit);
    g_pass_rev = g_pass_player && g_auto_reverse && g_run[PHYS_AID_SHIFT] == 3 && !autopit;
    if (autopit) {
        throttle = PR(1.0) - brake;
        if (req && req->shift) {
            rq = *req;
            rq.shift = 0;
            req = &rq;
        }
        if (c->gear == -1) trans_request(c, 0, 4);
    } else if (g_pass_rev && c->gear == -1) {
        throttle = pedal_b;
        brake = pedal_t;
    }
    driver = throttle;
    /* Pitcrew Push (spec_aides 10): out of fuel in the pit lane, not at the stall being serviced, the crew pushes the
       car along its long axis with (8 - v) 93.75 N x the driver's throttle, backwards with reverse in. */
    if (g_pass_player && c->pl_fuel <= 0 && g_push_key && c->dmg.pit_lane && g_ctx.pit_state != 3) {
        /* Only while it pushes: above 8 m/s nothing (spec_contact 16.12). */
        preal push = (PR(8.0) - PR_SQRT(PDOT3(c->pl_vel, c->pl_vel))) * PR(93.75);
        if (push > 0) ctl->push = push * PR_FMAX(PR(0.0), throttle) * (c->gear == -1 ? -PR(1.0) : PR(1.0));
    }

    /* Engine braking map (spec_reglages A.2), on the pedal before the aids: the value is a percentage of throttle
       per rpm. With q = value x rpm / 100 the pedal travel is spread from q / (1 + q) at rest to 1 at full
       throttle. */
    if (c->engine_brake_map > 0 && c->pl_eng_omega > 0) {
        preal q = c->engine_brake_map * c->pl_eng_omega * PR(9.5492966) * PR(0.01);
        throttle = (throttle + q) / (PR(1.0) + q);
    }
    /* The launch control (spec_annexes_physique 3.2), the player's only. */
    if (g_pass_player) launch_step(c, pedal_t, &req, &rq);
    /* The aids on the player's pedals and steering, in the game's order (spec_aides 12, steps 7 to 10): Brake Help's
       cap on the discs (875 deg C, 1148.16 K) and its pedals; Autopit at the stall and in traffic; Steering Help, which
       gives the rack's command u1 (else u phi' of the step); Spin Recovery's yaw torque. */
    if (g_pass_player) {
#if !PR_FLOAT
        /* The game looks at the aids' nearest waypoint once per step when Brake Help or Steering Help is on, before
           either: whether it looked for it again decides the CG's width of the line point (line_pt). */
        if (g_run[PHYS_AID_BRAKING] > 0 || g_run[PHYS_AID_STEERING] > 0) {
            line_near(c, 0);
            g_line_cg_f = g_near_new;
        }
#endif
        if (g_run[PHYS_AID_BRAKING] > 0) {
            for (i = 0; i < 4; i++) c->w[i].brake_temp = PR_FMIN(c->w[i].brake_temp, PR(1148.16));
            brake_help(c, g_run[PHYS_AID_BRAKING], &throttle, &brake);
        }
        if (autopit) use_pull = autopit_drive(c, &throttle, &brake, &pull);
        if (g_run[PHYS_AID_STEERING] > 0) {
            c->steer_u1 = steer_help(c, g_run[PHYS_AID_STEERING], use_pull, pull);
            c->pl_steer = c->steer_u1 * c->steer_l;
        }
        if (g_run[PHYS_AID_SPIN] > 0) ctl->spin_tau = spin_recovery(c, autopit, &throttle, &brake);
    }
    /* Traction control (spec_freins_moteur 4.2): f from the driven wheels' mean g of the last evaluation,
       f = TractionControlGrip[0] g + [1] held to [0, 1], throttle x (1 + (f - 1) Lambda_n). */
    /* TC Override held (spec_commandes 4.5): no traction control at this step (the level itself unchanged). The cut, the
       throttle taken off, is what the sound 58 reads (spec_son 4). */
    c->tc_cut = 0;
    if (g_run[PHYS_AID_TC] > 0 && !(g_pass_cmd && g_pass_cmd->tc_override)) {
        preal g = 0, lam = c->tc_lam[g_run[PHYS_AID_TC]], before = throttle;
        int n = 0;
        for (i = 0; i < 4; i++) {
            if (c->w[i].driven) { g += c->w[i].grip_used; n++; }
        }
        g = n ? g / (preal)n : PR(1.0);
        g = PR_FMIN(PR(1.0), PR_FMAX(PR(0.0), g * c->tc_grip[0] + c->tc_grip[1]));
        throttle *= PR(1.0) + (g - PR(1.0)) * lam;
        c->tc_cut = before - throttle;
#ifdef PHYS_HARNESS
        g_aprobe.tc_f = PR(1.0) + (g - PR(1.0)) * lam;
#endif
    }
    /* Stability Control (spec_aides 5): its k on the brakes below, and a throttle floor min(1.75 |k|, 0.175) after the
       traction control. */
    if (g_run[PHYS_AID_STABILITY] > 0) {
        sc_k = stability_k(c, g_run[PHYS_AID_STABILITY]);
        if (sc_k != 0) throttle = PR_FMAX(throttle, PR_FMIN(PR(1.75) * PR_FABS(sc_k), PR(0.175)));
    }
#ifdef PHYS_HARNESS
    g_aprobe.sc_k = sc_k;
    g_aprobe.sc_floor = sc_k != 0 ? PR_FMIN(PR(1.75) * PR_FABS(sc_k), PR(0.175)) : 0;
    g_aprobe.sh_u1 = c->steer_u1;
    g_aprobe.bh_b = brake;
    g_aprobe.bh_t = throttle;
    g_aprobe.sr_tau = ctl->spin_tau;
    g_aprobe.push = ctl->push;
    g_aprobe.rev_t = c->aid.rev_t;
    g_aprobe.autopit = autopit;
#endif
    /* The automatic box, the gear requests, the clutch and the shift in progress with its lift / blip
       (spec_transmission_joueur 4); then the limiters, idle, the starter and ignition (spec_freins_moteur 2.5): the
       engine's throttle for the step. Its torque is read at each stage's start (player_drive), at the engine speed of
       the step's start. */
    throttle = trans_controls(c, req, driver, throttle, h, pedal_t, pedal_b);
    c->gamma = throttle_chain(c, throttle, h);

    /* Brake command, once per step (spec_freins_moteur 3.3): the pedal held at load until a gear goes in; pressure
       times the axle's share; Stability Control's -k on the left wheels and +k on the right, each command held to
       [0, 1]; the handbrake on each rear wheel, unbounded; ABS (4.3); none on an axle that lost a wheel. The capacity
       T_b is the command times the disc's usable torque, plus FrictionTorque, held for the step (spec_transmission 5.1).
       ABS takes the g of the last evaluation: with ABS4Wheel one factor per wheel, f = ABSGrip[0] g + [1] held to [0, 1],
       u (1 + (f - 1) Lambda_n); without it one factor for the four, 1 + Lambda_n (m ABSGrip[0] + [1] - 1) with
       m = min(1, g0..g3), not bounded, handbrake included. At every step, braking or not. */
    if (g_ctx.arcade_hold && !c->ai_full) {
        /* ArcadeSupport's hold (mode 3, spec_petits_systemes 1): the brake held fully; the game keeps one mode, so the
           pedal held at load (mode 1) is gone once this one has been set. */
        c->brake_hold = 0;
        brake = PR(1.0);
    } else if (c->brake_hold) {
        /* The launch control's hold (mode 1) also lasts while it is armed (spec_annexes_physique 3.3 point 2). */
        if (c->gear != 0 && c->lc_state != 1) c->brake_hold = 0;
        else brake = PR(1.0);
    }
    brake_commands(c, brake, sc_k, ctl);
}

#ifdef PHYS_HARNESS
long g_integ_trials, g_integ_cuts;
#endif

/* One step of the player's car over h0 (1/360 s), as the game's (spec_integrateur 2.1): the multibody model's. A car whose
   PM the model cannot run does not get here (phys_load refuses it). */
static void player_step(Car *c, const PhysInput *in, const PhysInput *req, preal h0, preal throttle, preal brake, int direct) {
    if (mb_on(c)) mb_step(c, in, req, h0, throttle, brake, direct);
}

#ifdef PHYS_HARNESS
/* Trials of the player's integrator and those done again shorter, since the start. */
void phys_harness_integ(long *trials, long *cuts) {
    if (trials) *trials = g_integ_trials;
    if (cuts) *cuts = g_integ_cuts;
}
#endif


float phys_brake_input(void) {
    return g_brake_in;
}

float phys_throttle_input(void) {
    return g_throttle_in;
}

/* A gear change leaves the driveline in neutral for the shift delay, then the auto clutch eases in. brake_in: the call's
   brake command; fx: the call's events; first_timer: an AI first gear's timer at the green (PhysInput.ai_first_timer). */
void request_gear(Car *c, int gear, float brake_in, PhysFxEvents *fx, float first_timer) {
    if (gear == c->shift_target || gear < -1 || gear > c->gear_count) return;
    /* Effects (spec_effets 7.1): an AI car backfires at a downshift order (to a forward gear) while it brakes, with fuel,
       above half its limiter (the port's reading of its maximum speed). */
    if (c->ai_body && gear >= 1 && gear <= c->gear && brake_in > 0 && c->fuel > 0 && c->rpm > 0.5f * c->rev_limit) fx_backfire_post_to(c, fx);
    /* The AI's change: neutral for UpshiftDelay + UpshiftClutchTime / 2, or DownshiftDelay + DownshiftClutchTime / 2
       (the times the AI's preparation sets); an upshift (to a gear other than neutral, above the one engaged) raises
       its flag, which the driveline reads. First gear from neutral in a race in the second after the green: the
       controller's 0.22 + 0.03 nu instead of the upshift time (spec_ai_physics 19). */
    c->shift_timer = gear > c->gear ? c->upshift_delay + 0.5f * c->upshift_clutch : c->downshift_delay + 0.5f * c->downshift_clutch;
    if (c->ai_body && first_timer > 0 && gear == 1 && c->gear == 0) c->shift_timer = first_timer;
    c->shift_up = gear != 0 && gear > c->gear;
    c->ease_time = gear > c->gear ? c->upshift_clutch : c->downshift_clutch;
    c->shift_target = gear;
    /* Every request ends a launch (the clutch fraction back to 1, the launch's flag cleared); a launch into first
       starts one again below. */
    if (c->ai_body) {
        c->launch_on = 0;
        c->launch_c = 1.0f;
    }
    /* The launch (the clutch from 0) only from neutral: from reverse the game's engaged gear is -1, not 0. */
    if (c->launch_w > 0 && gear == 1 && c->gear == 0) {
        c->launch_on = 1;
        c->launch_c = 0;
    }
}

int phys_ai_first_gear_ready(void) {
    const Car *c = &g_car;
    return c->ai_body && !c->ai_box_stuck && c->shift_timer <= 0 && c->gear == 0 && c->shift_target != 1 && c->gear_count >= 1;
}

/* Gear requests from the input. A gear picked during a change retargets it; otherwise a gear, a shift up or
   down, or, with shift_mode 1 to 3, the player's automatic box. brake_in, fx: as request_gear. */
void gear_input(Car *c, const PhysInput *in, int shift_mode, float brake_in, PhysFxEvents *fx) {
    /* An AI gearbox failure keeps the gear it is in (spec_annexes_physique 2.12). */
    if (c->ai_body && c->ai_box_stuck) return;
    if (c->shift_timer > 0 && in->select_gear != PHYS_NO_GEAR && in->select_gear >= -1 && in->select_gear <= c->gear_count) {
        c->shift_target = in->select_gear;
    } else if (c->shift_timer <= 0) {
        if (in->select_gear != PHYS_NO_GEAR) {
            request_gear(c, in->select_gear, brake_in, fx, in->ai_first_timer);
        } else if (in->shift > 0) {
            request_gear(c, c->gear + 1, brake_in, fx, 0);
        } else if (in->shift < 0) {
            request_gear(c, c->gear - 1, brake_in, fx, 0);
        } else if (c->gear > 0 && c->ease_timer <= 0 && c->clutch > 0.99f) {
            /* Auto shifting waits for the driven wheels to have AutoUp/DownshiftGripThresh of grip. */
            if ((shift_mode == 1 || shift_mode == 3) && c->rpm > c->rev_limit - c->rev_logic && c->gear < c->gear_count &&
                driven_grip_at_least(c, c->up_grip)) {
                request_gear(c, c->gear + 1, brake_in, fx, 0);
            } else if ((shift_mode == 2 || shift_mode == 3) && c->gear > 1 && driven_grip_at_least(c, c->down_grip)) {
                float lower = c->rpm * c->gear_ratio[c->gear - 1] / c->gear_ratio[c->gear];
                if (lower < c->rev_limit * 0.82f && c->rpm < c->rev_limit * 0.55f) {
                    request_gear(c, c->gear - 1, brake_in, fx, 0);
                }
            }
        }
    }
}

/* End of a call: the fuel burnt lightens the car (Mass + 0.74 kg/L: the AI's, and the car as other code sees it
   between the player's calls); the scraping of the call as a mean force. */
void end_of_call(Car *c, preal dt) {
    c->mass = c->body_mass + c->ballast + c->fuel * FUEL_DENSITY;
    c->dmg.scrape_force /= dt;
}

/* The player's wheel angle from the steering command u (-1 left .. 1 right), spec_reglages B.5:
   - lock L(v): below Steer Ratio Speed V_r (controller file, m/s, 0 = off) it opens from the setup's lock toward
     the top of SteerLockRange, L = L_set + (L_max - L_set) (1 + cos(pi v / V_r)) / 2: the full range at rest;
   - Speed Sensitive Steering (controller file) S = 0.95 x the key scales the command by
     phi = 1 - S (1 - cos(pi v / 64)) / 2 below 64 m/s, 1 - S beyond, on a wheel as on keys;
   - the Opposite Lock aid lets a command in the direction of the slide reach the slide's angle;
   v is the body's speed now: computed at each step of 1/360 s (spec_integrateur 4), with the controller keys read once
   per call (steer_keys). The rack takes the result at once (no filter): angle = u1 L(v). The step's u, L(v), the
   factor phi' (phi, or what Opposite Lock lets through) and u1 = u phi' are kept for Steering Help and Stability
   Control, which work on them in the same step. */
static float g_steer_vr = 20.0f, g_steer_sens = 0.57f;

static void steer_keys(void) {
    g_steer_vr = settings_value("Steer Ratio Speed", PR(20.0));
    g_steer_sens = PR(0.95) * settings_value("Speed Sensitive Steering", PR(0.6));
}

static preal player_steer(Car *c, preal u, preal v, int pad) {
    /* The pad's column (PhysInput.pad_column): no Speed Sensitive Steering. */
    preal vr = g_steer_vr, sens = pad ? PR(0.0) : g_steer_sens;
    preal lock = c->pl_steer_lock, phi = PR(1.0), u1, fac;
    if (u > PR(1.0)) u = PR(1.0);
    if (u < -PR(1.0)) u = -PR(1.0);
    /* The lock's law takes cos((v / V_r) pi); in float the port's pi v / V_r, to the bit. The sensitivity's v pi / 64
       is the game's v x (pi / 64), the same double. */
    if (vr > 0 && v < vr) lock += (c->steer_max - c->pl_steer_lock) * PR(0.5) * (PR(1.0) + PR_COS(PL_FD(PR(3.141592653589793) * v / vr, v / vr * PL_PI)));
    if (sens > 0) phi = v < PR(64.0) ? PR(1.0) - sens * PR(0.5) * (PR(1.0) - PR_COS(PR(3.141592653589793) * v / PR(64.0))) : PR(1.0) - sens;
    u1 = u * phi;
    fac = phi;
    if (g_aid[PHYS_AID_OPPOSITE] > 0 && lock > PR(1e-4)) {
        /* Velocity in the body frame (+x left, +z back): b is the command that lines the front wheels up with it. */
        preal vx = PDOT3(c->pl_vel, c->pl_rot), vz = PDOT3(c->pl_vel, c->pl_rot + 6);
        if (vz < 0 && vx * vx + vz * vz > PR(9.0)) {
            preal b = PR_ATAN2(-vx, -vz) / lock;
            if (((u > 0 && b > 0) || (u < 0 && b < 0)) && PR_FABS(b) > phi) {
                fac = PR_FMIN(PR_FABS(b), PR(1.0));
                u1 = u * fac;
            }
        }
    }
    c->steer_u = u;
    c->steer_l = lock;
    c->steer_phi = fac;
    c->steer_u1 = u1;
    return u1 * lock;
}

/* A call of the player's physics over dt in `passes` steps of 1/360 s (spec_integrateur 1): the commands of the call
   (one value per frame: the Vita has no input thread, as Fixed Rate Inputs 0) are read by each step for its own end
   (player_step); after each step its slow quantities (after_pass), the head, and every 9th step the collision pass. */
/* The game's general collision pass (spec_contact 16.1, phys_set_general_pass): the hook the player's step calls at its
   9th step, the call's effects and commands kept aside meanwhile (the other cars' calls run in between), the player
   steps counted for the caller's clock. */
static int (*g_general)(float t_into_call);
static int g_in_general, g_player_steps;
static PhysFxEvents g_fx_player;
static float g_gp_brake, g_gp_throttle;

void phys_set_general_pass(int (*hook)(float t_into_call)) {
    g_general = hook;
}

int phys_take_player_steps(void) {
    int n = g_player_steps;
    g_player_steps = 0;
    return n;
}

/* The player's collision pass on its car, and the effects' pass that follows it (spec_effets 1): the bottom's sparks of
   the player's body points. */
static void player_pass_here(Car *c, int direct_steer) {
    coll_pass(c);
    pp_lap(PP_COLL);
    g_fx_ev.pass = 1;
    if (!direct_steer) fx_bottom_sparks(c);
}

static int general_pass(preal t) {
    preal brake = g_brake_in, throttle = g_throttle_in;
    int pass_player = g_pass_player, r;
    if (!g_general || g_in_general) return 0;
    g_fx_player = g_fx_ev;
    g_gp_brake = brake;
    g_gp_throttle = throttle;
    /* The rest of the human's call that a car on the player's model steps in the tick rewrites (physics_ai_full.c).
       Without the choice the tick touches none of it: the same values go back. */
    full_keep();
    g_in_general = 1;
    r = g_general(t);
    g_in_general = 0;
    full_restore();
    g_fx_ev = g_fx_player;
    g_brake_in = brake;
    g_throttle_in = throttle;
    g_pass_player = pass_player;
    return r;
}

void phys_player_pass(void) {
    PhysFxEvents keep;
    float brake = g_brake_in, throttle = g_throttle_in;
    if (!g_loaded || g_car.ai_body) return;
    if (!g_in_general) {
        player_pass_here(&g_car, 0);
        return;
    }
    /* The player's commands and effects of its call, those of the AI car stepped before put aside. */
    keep = g_fx_ev;
    g_fx_ev = g_fx_player;
    g_brake_in = g_gp_brake;
    g_throttle_in = g_gp_throttle;
    player_pass_here(&g_car, 0);
    g_fx_player = g_fx_ev;
    g_fx_ev = keep;
    g_brake_in = brake;
    g_throttle_in = throttle;
}

void integrate(const PhysInput *in, preal dt, int passes, int direct_steer) {
    Car *c = &g_car;
    preal throttle = in->throttle, brake = in->brake;
    float v0[3];
    int i;
    fx_events_clear();
    if (!g_loaded) {
        return;
    }
    pl_take(c);
    pp_mark();
    if (dt > PR(0.05)) dt = PR(0.05);
    if (passes < 1) passes = 1;
    g_brake_in = brake;
    g_throttle_in = throttle;
    /* This call's aid levels (the toggles come between calls, spec_aides 1.2): the steering's Opposite Lock, the weight
       penalty in the tank (spec_aides 2.3), the aids of each step; Failure Rate 0 wears no brakes, 2 and 3 wear them
       s times faster (spec_annexes_physique 2.2, 2.9). The tank's mass, CG and inertia are the player's
       during the steps. A direct caller (not the player) has no driving aid. */
    aids_read(direct_steer);
    g_pass_player = !direct_steer;
    if (direct_steer == 2) {
        /* An AI car on the player's model (physics_ai_full.c): its steering is set at each step below. */
    } else if (direct_steer) {
        /* A direct caller asks for a fraction of the lock, per call. */
        c->pl_steer += (in->steer * c->pl_steer_lock - c->pl_steer) * PR_FMIN(PR(1.0), dt * PR(10.0));
        c->steer_u1 = c->pl_steer_lock > 0 ? c->pl_steer / c->pl_steer_lock : 0;
    } else {
        steer_keys();
    }
    c->handbrake = in->handbrake;
    c->dmg.scrape_force = c->dmg.scrape_speed = 0;
    c->pen_mass = aid_penalty(c);
    {
        int fr = failure_rate();
        g_brake_wear_k = fr == 0 ? PR(0.0) : fr >= 2 ? g_fail_scale : PR(1.0);
    }
    if (mb_on(c)) mb_sync_in(c);
    tank_apply(c);
    if (mb_on(c)) mb_call(c, 1);
    if (mb_on(c) && !direct_steer) tyre_lanes_begin();
    pp_lap(PP_CALL);
    PCOPY(v0, c->pl_vel, 3);
    if (direct_steer == 2) PCOPY(g_full_v0, v0, 3);
    pl_publish(c);
    for (i = 0; i < passes; i++) {
        preal h, fuel0;
        PhysInput pin;
        const PhysInput *pi = in;
        int takes; /* what the step's external driver takes over for the car (PHYS_TAKE_*), 0 without one */
        /* What the collision pass and the other cars wrote since the last step. */
        pl_take(c);
        h = dt / (preal)passes;
        fuel0 = c->pl_fuel;
        /* The player's commands of this step (the game's input layer at each step, PhysInput.pass); the port's test
           requests of the call go with its first step; the steering, the aids, the box, the clutch and the shift run at
           every step (spec_integrateur 4, spec_transmission_joueur 3). */
        if (in->pass && !direct_steer) {
            pin = *in;
            in->pass(in->pass_ctx, h, &pin);
            pi = &pin;
            throttle = pin.throttle;
            brake = pin.brake;
            c->handbrake = pin.handbrake;
            g_brake_in = brake;
            g_throttle_in = throttle;
        }
        if (direct_steer == 2) {
            /* An AI car on the player's model: the hook of an external driver (PhysStepHook, phys_set_step_hook) gives
               the controls of this step from a copy of the call's (a hook that changes nothing changes nothing); then
               the steering, a share of the AI's lock (SteerLockRange's top, the AI object's), taken at once. */
            if (g_step_hook.before) {
                pin = *in;
                /* The call's gear request (select_gear) is the first step's: a later step consumes none, and the copy says
                   so (PHYS_NO_GEAR: the stock controller asked no gear of this step). */
                if (i) pin.select_gear = PHYS_NO_GEAR;
                g_step_hook.before(g_step_hook.ctx, c->mb_id, &pin, c->clock);
                pi = &pin;
                throttle = pin.throttle;
                brake = pin.brake;
                c->handbrake = pin.handbrake;
            }
            c->pl_steer = (preal)(pi->steer < -1.0f ? -1.0f : pi->steer > 1.0f ? 1.0f : pi->steer) * (preal)c->steer_lock;
            c->steer_u1 = c->pl_steer_lock > 0 ? c->pl_steer / c->pl_steer_lock : 0;
        }
        /* What the driver takes over for the car at this step (the step hook's latch, its last answer, read after the
           hook of the step). */
        takes = direct_steer == 2 && g_step_hook.aids ? g_step_hook.aids(g_step_hook.ctx, c->mb_id) : 0;
        g_pass_cmd = direct_steer ? 0 : pi;
        /* An AI car on the player's model whose driver takes its commands: the merged copy is read as the player's
           commands of the step (the clutch pedal and the direct gear among them). */
        if (takes & PHYS_TAKE_CMD) g_pass_cmd = pi;
        /* The call's request goes with its first step. A driver that takes the car's gears owns them, a gear of its own
           that it asks again included: the stock controller's gear request is then left out of the request, that it never
           overrides the driver's (the direct gear stays in the merged copy). */
        if (i == 0 && (takes & PHYS_TAKE_GEAR) && pi->select_gear != PHYS_NO_GEAR) {
            if (pi != &pin) pin = *pi;
            pin.select_gear = PHYS_NO_GEAR;
            pi = &pin;
        }
        player_step(c, pi, i == 0 ? pi : 0, h, throttle, brake, direct_steer);
        g_pass_cmd = 0;
        if (!direct_steer && g_head.on) head_step(c, h);
        after_pass(c, h, fuel0);
        pl_publish(c);
        if (direct_steer == 2 && g_step_hook.after) g_step_hook.after(g_step_hook.ctx, c->mb_id, c->clock);
        pp_lap(PP_PASS);
        /* Effects (spec_effets 7.1): the player's backfire, checked at every step of a gear change. */
        if (!direct_steer) fx_backfire_player(c);
        /* The collision pass after every 9th step, counted over the session, not the call (spec_collisions_joueur 2.1);
           the player's in the game's general pass when one is set (spec_contact 16.1): the other cars advance to this
           step and every car runs its pass in the game's order (phys_set_general_pass). */
        if (!direct_steer) g_player_steps++;
        if (++c->coll_steps % COLL_STEPS == 0) {
            preal t_in = h * (preal)(i + 1);
            /* The instant of its step, into the call: a line its pass meets is timed from it (trig_part_of). */
            /* A car on the player's model: its pass waits for its turn in the tick (physics_ai_full.c full_call_end). */
            if (direct_steer != 2) g_pass_tin = t_in;
            if (direct_steer != 2 && (direct_steer || !general_pass(t_in))) {
                /* No general pass (no field): the objects' advance and their pass around the player's. */
                if (!direct_steer && g_obj_advance) g_obj_advance(t_in);
                player_pass_here(c, direct_steer);
                if (!direct_steer && g_obj_pass) g_obj_pass(t_in);
            }
            /* The AI's tick closes the workers' cycle: open again for the tyres (nothing when they are on one thread). */
            tyre_lanes_again();
        }
    }
    tyre_lanes_end();
    /* A car on the player's model: the rest of its call at its turn in the tick (full_call_end). */
    if (direct_steer == 2) return;
    car_accel_end(c, dt, v0);
    end_of_call(c, dt);
    /* Between calls the car keeps Mass + fuel at the setup's CG and the HDV inertia, as the AI copies and the AI
       tables read it. */
    PMEMCPY(c->cg, c->cg_set, sizeof(c->cg));
    PR_PL_N(c->pl_cg, c->pl_cg_set, 3);
    PMEMCPY(c->inertia, c->inertia0, sizeof(c->inertia));
    /* The multibody body's velocity as the Car gives it, at this CG; its own feelers given back. */
    if (mb_on(c)) mb_call(c, 0);
    pp_lap(PP_CALL);
    g_pp_calls++;
}

/* The game integrates the player's car in steps of 1/360 s (spec_perf 2.3); a 1/60 s call is six of them. */
#define PLAYER_HZ 360.0f

void phys_step(const PhysInput *in, float dt) {
    int passes = (int)(dt * PLAYER_HZ + 0.5f);
    integrate(in, dt, passes < 1 ? 1 : passes, 0);
}

/* ---------- effects (spec_effets 3): what the effects pass reads of the loaded car; nothing here moves it ---------- */

void phys_take_fx(PhysFxEvents *out) {
    if (!out) return;
    *out = g_fx_ev;
}

int phys_fx_places(const void *buf, float places[25][3], float rim_r[4], float engine_at[3]) {
    const Car *c = buf ? (const Car *)buf : &g_car;
    int j, k;
    if (!g_loaded || !places) return 0;
    for (j = 0; j < PHYS_FX_FEELERS; j++) {
        for (k = 0; k < 3; k++) places[j][k] = c->cg[k] + c->pf[j][k];
    }
    for (j = 0; j < BODY_POINTS; j++) memcpy(places[PHYS_FX_BOTTOM + j], c->pa.pt[j], sizeof(places[0]));
    if (rim_r) {
        for (j = 0; j < 4; j++) rim_r[j] = c->tyre[j].rim[0] > 0 ? c->tyre[j].rim[0] : 0.5f * c->tyre[j].radius;
    }
    if (engine_at) memcpy(engine_at, c->fx_engine_at, sizeof(c->fx_engine_at));
    return 1;
}


void phys_sound(PhysSound *out) {
    const Car *c = &g_car;
    float spin = 0, lim = c->rev_limit / RAD_TO_RPM, top = fabsf(gear_ratio_c(c, c->gear_count)), f;
    int i, n = 0;
    if (!out) return;
    memset(out, 0, sizeof(*out));
    for (i = 0; i < 4; i++) {
        out->wheel_spin[i] = c->w[i].omega;
        if (c->w[i].driven) {
            spin += c->w[i].omega;
            n++;
        }
    }
    if (n) spin /= (float)n;
    out->shaft_rpm = fabsf(spin * c->final_drive) * RAD_TO_RPM;
    if (c->ai_body) {
        float rho = gear_ratio_c(c, c->gear);
        out->torque = c->gear != 0 && rho != 0 ? c->shaft_torque * c->final_drive / rho : 0;
    } else {
        out->torque = c->shaft_torque;
    }
    f = lim > 0 ? fabsf(spin) * top / lim : 0;
    out->speed_frac = f < 0 ? 0 : f > 1.0f ? 1.0f : f;
    out->cranking = c->starter_t > c->starter_timing[2];
}

void phys_sound_remote(const float spin[4], float throttle, PhysSound *out) {
    const Car *c = &g_car;
    float mean = 0, lim = c->rev_limit / RAD_TO_RPM, top = fabsf(gear_ratio_c(c, c->gear_count)), f;
    int i, n = 0;
    if (!out) return;
    memset(out, 0, sizeof(*out));
    for (i = 0; i < 4; i++) {
        out->wheel_spin[i] = spin[i];
        if (c->w[i].driven) {
            mean += spin[i];
            n++;
        }
    }
    if (n) mean /= (float)n;
    out->shaft_rpm = fabsf(mean * c->final_drive) * RAD_TO_RPM;
    out->torque = throttle < 0 ? 0 : throttle > 1.0f ? 1.0f : throttle;
    f = lim > 0 ? fabsf(mean) * top / lim : 0;
    out->speed_frac = f < 0 ? 0 : f > 1.0f ? 1.0f : f;
}

void phys_fx(PhysFx *out) {
    const Car *c = &g_car;
    int i, k;
    if (!out) return;
    memset(out, 0, sizeof(*out));
    out->ai = c->ai_body;
    memcpy(out->vel, c->vel, sizeof(out->vel));
    for (i = 0; i < 4; i++) {
        const Wheel *w = &c->w[i];
        float arm[3], r[3];
        out->g[i] = w->grip_used;
        out->fmax[i] = c->ai_body ? (w->contact ? w->ai_fmax : 0) : w->fmax;
        out->vc[i] = c->ai_body && !w->contact ? 0 : w->vc;
        out->wet[i] = c->ai_body ? 0 : w->wet;
        out->ter[i] = w->terrain;
        if (mb_on(c)) {
            const MbBody *wb = &mb_of(c)->s.b[mb_of(c)->wheel[i]];
            mbr3(wb->x, out->hub[i]);
            mbr3(wb->v, out->hub_vel[i]);
            continue;
        }
        sim_to_world(c->rot, w->hub, r);
        for (k = 0; k < 3; k++) {
            out->hub[i][k] = c->pos[k] + r[k];
            arm[k] = r[k];
        }
        {
            float cgw[3];
            sim_to_world(c->rot, c->cg, cgw);
            for (k = 0; k < 3; k++) arm[k] -= cgw[k];
        }
        sim_cross3(c->avel, arm, out->hub_vel[i]);
        for (k = 0; k < 3; k++) out->hub_vel[i][k] += c->vel[k];
    }
    /* The engine's emission point (spec_effets_restants 7.2): EngineEmission from the rear axle's reference. */
    memcpy(out->pos, c->pos, sizeof(out->pos));
    memcpy(out->rot, c->rot, sizeof(out->rot));
    phys_fx_places(0, out->places, out->rim_r, 0);
    sim_to_world(c->rot, c->fx_engine_at, out->engine);
    for (k = 0; k < 3; k++) out->engine[k] += c->pos[k];
    memcpy(out->p, c->life_fx, sizeof(out->p));
    {
        float lim = c->rev_limit / RAD_TO_RPM;
        float lam = lim > 0 ? c->gamma * c->eng_omega / lim : 0;
        out->lambda = lam < 0 ? 0 : lam > 1.0f ? 1.0f : lam;
    }
    if (!c->ai_body) {
        out->oil = (float)c->oil_temp - 273.16f;
        out->oil_warn = c->life_oil[1] > 0 ? c->life_oil[0] + 3.0f / c->life_oil[1] - 273.16f : 0;
    } else {
        /* An AI car's partial failure (spec_effets 3.2): the game keeps a sentinel in its effects, the intensity being
           half its throttle times (w / w_max)^3; the port's AI marks it by its torque cut of 0.1. */
        out->ai_w_frac = c->rev_limit > 0 ? c->rpm / c->rev_limit : 0;
        if (c->ai_eng_cut > 0 && c->ai_eng_cut < 1.0f) {
            for (k = 0; k < 3; k++) {
                if (out->p[k] != 0) out->p[k] = -789.0f;
            }
        }
    }
}

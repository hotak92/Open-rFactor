/* SPDX-License-Identifier: MPL-2.0 */
/* Copyright (c) 2026 retromodding90 and the Open-rFactor contributors */
/* The AI cars on the player's model (docs/AI_PLAYER_PHYSICS.md): the choice, their models made and freed between steps,
   their call (the player's step at 360 Hz, split as an AI body's for the game's general pass), the state of the human's
   call kept across the tick, and the hook an external driver sets at each of their steps. What the controller's calls
   answer for them is beside the AI's own (physics_service.c, physics_state.c, physics_tyres.c). */
#include "physics.h"
#include "gamerand.h"

#include "common.h"
#include "deform.h"
#include "mbody.h"
#include "fsutil.h"
#include "garage.h"
#include "plat.h"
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

/* ---------- the choice ---------- */

int phys_full_wanted(void) {
    /* Not on the Vita: one such car costs about what the human's car does (docs/AI_PLAYER_PHYSICS.md, "Cost"). */
    return plat_id() != PLAT_VITA && port_on(PORT_AI_PLAYER_PHYSICS);
}

/* ---------- the models (between steps only) ---------- */

static char g_full_why[160]; /* the first PM the model could not run, with its reason */
static int g_full_cars;      /* the cars on the player's model in the session's field */

static MbCar *full_model_new(void) {
    int slot = 0, room;
    MbCar **grown;
    MbCar *m;
    while (slot < g_mb_room && g_mb_models[slot]) slot++;
    if (slot == g_mb_room) {
        room = g_mb_room ? 2 * g_mb_room : 16;
        grown = realloc(g_mb_models, (size_t)room * sizeof(*grown));
        if (!grown) return 0;
        g_mb_models = grown;
        g_mb_gen = realloc(g_mb_gen, (size_t)room * sizeof(*g_mb_gen));
        if (!g_mb_gen) return 0;
        memset(g_mb_models + g_mb_room, 0, (size_t)(room - g_mb_room) * sizeof(*grown));
        memset(g_mb_gen + g_mb_room, 0, (size_t)(room - g_mb_room) * sizeof(*g_mb_gen));
        g_mb_room = room;
    }
    m = calloc(1, sizeof(*m));
    if (!m) return 0;
    /* The slot's generation (11 bits) is in the id above its number: a Car that kept an old id finds no model
       (mb_of). */
    m->id = 2 + slot + ((int)(g_mb_gen[slot]++ & 0x7ffu) << 20);
    g_mb_models[slot] = m;
    g_mb_made++;
    return m;
}

static void full_model_free(MbCar *m) {
    int slot = (m->id - 2) & 0xfffff;
    if (slot < g_mb_room && g_mb_models[slot] == m) g_mb_models[slot] = 0;
    free(m);
    g_mb_freed++;
}

int phys_full_make(float u, float nu) {
    Car *c = &g_car;
    MbCar *m;
    if (!g_loaded || c->ai_body) return 0;
    /* A template copied from the human's car carries the human's model (1): never this car's. */
    c->mb_id = 0;
    c->mb = 0;
    c->ai_full = 0;
    m = full_model_new();
    if (!m) return 0;
    c->mb_id = m->id;
    c->ai_full = 1;
    if (!mb_setup(c) || !g_loaded) {
        if (!g_full_why[0]) snprintf(g_full_why, sizeof(g_full_why), "vehicle %d: %s", c->def, g_mb_why);
        c->ai_full = 0;
        c->mb_id = 0;
        c->mb = 0;
        full_model_free(m);
        return 0;
    }
    ai_full_prepare(c, u, nu);
    mb_place(c);
    g_full_cars++;
    return 1;
}

void phys_full_free(void *car) {
    Car *c = car;
    MbCar *m = c ? mb_of(c) : 0;
    if (!m || c->mb_id < 2) return;
    full_model_free(m);
    c->mb_id = 0;
    c->ai_full = 0;
    if (g_full_cars > 0) g_full_cars--;
}

int phys_full_id(const void *car) {
    const Car *c = car;
    return c && c->ai_full && c->mb_id >= 2 ? c->mb_id : 0;
}

int phys_full_note(char *out, size_t cap) {
    if (!cap || !g_mb_made) return 0;
    snprintf(out, cap, "ai physics: %d cars on the player's model; models made %d, freed %d%s%s", g_full_cars,
             g_mb_made, g_mb_freed, g_full_why[0] ? "; refused, kept on the AI's model: " : "",
             g_full_why[0] ? g_full_why : "");
    return 1;
}

/* ---------- the call ---------- */

float g_full_v0[3]; /* the body's velocity before the steps of the call in two parts (physics.c integrate) */
PhysStepHook g_step_hook;

/* The steps of a call of dt for a car on the player's model: the player's rule (physics.c PLAYER_HZ). */
int full_passes(float dt) {
    int n = (int)(dt * 360.0f + 0.5f);
    if (n < 1) n = 1;
    return n > SUBSTEPS ? SUBSTEPS : n;
}

/* Asleep, as the AI object is (spec_ai_physics 12): the engine stopped, the brake at 1, nothing since the last call (a
   placement, a contact's move, an impulse still to take), the body still. A parked car then costs nothing. */
static int full_asleep(const Car *c, const PhysInput *in) {
    if (c->ai_wake || c->ext_n > 0 || in->throttle > 0.0f || in->brake < 1.0f) return 0;
    if (c->pl_eng_omega > pl_idle0(c) / PR(128.0)) return 0;
    return sim_dot3(c->vel, c->vel) < 2.5e-7f && sim_dot3(c->avel, c->avel) < 4.0e-8f;
}

/* What a call of a car on the player's model takes before its steps: the controller's engine cut (the AI object's),
   and the wake of the call (phys_set_ai_wake) as the player's aero reads it (its two samples: here the one). */
static void full_call_begin(Car *c, const PhysInput *in) {
    if (in->ai_engine_cut) {
        c->pl_eng_omega = 0;
        c->rpm = 0;
        c->ignition = 0;
        c->pl_starter_t = 0;
    }
    PCOPY(c->pa.wake[0], g_ai_wake, 3);
    PCOPY(c->pa.wake[1], g_ai_wake, 3);
    c->pa.wake_on = sim_dot3(g_ai_wake, g_ai_wake) > 0;
}

/* The first part of a call of dt (physics_ai.c phys_step_ai, phys_step_ai_move): the player's steps at 360 Hz, the
   collision pass left for full_call_end. Asleep, no step: the Car takes its model's frame of a call all the same, so
   the second part finds the car as after steps. v0: the body's velocity before the steps. */
void full_move(Car *c, const PhysInput *in, float dt, float v0[3]) {
    int asleep;
    full_call_begin(c, in);
    asleep = full_asleep(c, in);
    c->ai_wake = 0;
    if (!asleep) {
        integrate(in, dt, full_passes(dt), 2);
        memcpy(v0, g_full_v0, 3 * sizeof(float));
        return;
    }
    fx_events_clear();
    pl_take(c);
    if (mb_on(c)) mb_sync_in(c);
    tank_apply(c);
    if (mb_on(c)) mb_call(c, 1);
    PCOPY(v0, c->pl_vel, 3);
    pl_publish(c);
}

/* The second part of the call, at the car's turn in the game's order: its collision pass (the human's own, without the
   bottom's sparks), then what integrate does after its steps (physics.c). */
void full_call_end(Car *c, float dt, const float v0[3]) {
    coll_pass(c);
    g_fx_ev.pass = 1;
    car_accel_end(c, dt, v0);
    end_of_call(c, dt);
    /* Between calls the car keeps Mass + fuel at the setup's CG and the HDV inertia, as the AI copies and the AI
       tables read it. */
    PMEMCPY(c->cg, c->cg_set, sizeof(c->cg));
    PR_PL_N(c->pl_cg, c->pl_cg_set, 3);
    PMEMCPY(c->inertia, c->inertia0, sizeof(c->inertia));
    /* The multibody body's velocity as the Car gives it, at this CG; its own feelers given back. */
    if (mb_on(c)) mb_call(c, 0);
    /* What the controller reads of an object's last pass: its engine's torque parts at the engine's speed. */
    ai_torque_now(c, (float)c->pl_eng_omega);
    g_pp_calls++;
}

/* ---------- the human's call across the tick ---------- */

static struct {
    int aid[AID_COUNT], run[AID_COUNT];
    int auto_clutch, liftblip, shift_mode, pass_rev, pass_autopit, tl_open, tl_ab;
    int repeat_shifts, hold_key, push_key, auto_reverse;
    preal brake_wear_k, pass_tin;
} g_full_keep;

/* The state of the human's call that a car on the player's model steps in the tick rewrites (physics.c integrate,
   aids_read, aids_pass): the aid levels and the gearbox's profile of the call, the human's keys a direct caller reads
   as 0 (Repeat Shifts, Hold Clutch On Start, Pitcrew Push, Auto Reverse), the brake wear's factor, the instant of the
   human's collision pass; and the tyre lanes, closed for the tick (the human's tyres are not evaluated in it: a car on
   the player's model runs on one thread). Kept when the tick begins, put back when it ends (tools/simscan.py's closure
   of full_move and full_call_end, every global written, checked against this list). Without the choice the tick
   touches none of it: the same values go back. */
void full_keep(void) {
    PMEMCPY(g_full_keep.aid, g_aid, sizeof(g_aid));
    PMEMCPY(g_full_keep.run, g_run, sizeof(g_run));
    g_full_keep.auto_clutch = g_call_auto_clutch;
    g_full_keep.liftblip = g_call_liftblip;
    g_full_keep.shift_mode = g_call_shift_mode;
    g_full_keep.pass_rev = g_pass_rev;
    g_full_keep.pass_autopit = g_pass_autopit;
    g_full_keep.repeat_shifts = g_repeat_shifts;
    g_full_keep.hold_key = g_hold_key;
    g_full_keep.push_key = g_push_key;
    g_full_keep.auto_reverse = g_auto_reverse;
    g_full_keep.brake_wear_k = g_brake_wear_k;
    g_full_keep.pass_tin = g_pass_tin;
    g_full_keep.tl_open = g_tl_open;
    g_full_keep.tl_ab = g_tl_ab;
    /* (only while a model lives: without the choice the tick runs as the game's, the lanes' state untouched) */
    if (g_mb_made > g_mb_freed) {
        g_tl_open = 0;
        g_tl_ab = 0;
    }
}

void full_restore(void) {
    PMEMCPY(g_aid, g_full_keep.aid, sizeof(g_aid));
    PMEMCPY(g_run, g_full_keep.run, sizeof(g_run));
    g_call_auto_clutch = g_full_keep.auto_clutch;
    g_call_liftblip = g_full_keep.liftblip;
    g_call_shift_mode = g_full_keep.shift_mode;
    g_pass_rev = g_full_keep.pass_rev;
    g_pass_autopit = g_full_keep.pass_autopit;
    g_repeat_shifts = g_full_keep.repeat_shifts;
    g_hold_key = g_full_keep.hold_key;
    g_push_key = g_full_keep.push_key;
    g_auto_reverse = g_full_keep.auto_reverse;
    g_brake_wear_k = g_full_keep.brake_wear_k;
    g_pass_tin = g_full_keep.pass_tin;
    g_tl_open = g_full_keep.tl_open;
    g_tl_ab = g_full_keep.tl_ab;
}

/* ---------- the hook of an external driver ---------- */

void phys_set_step_hook(const PhysStepHook *hook) {
    if (hook) g_step_hook = *hook;
    else memset(&g_step_hook, 0, sizeof(g_step_hook));
}

/* SPDX-License-Identifier: MPL-2.0 */
/* Copyright (c) 2026 retromodding90 and the Open-rFactor contributors */
/* An AI car made from a vehicle (its object's mark and launch) and Toggle AI Control (spec_controle_ia): the
   player's car driven by the AI and given back, and the AI's pace. */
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

/* The object's upshift speed (+0x3244), the launch's ceiling: the stored limit (+0x317C) times UpshiftAlgorithm[0] as
   the reader keeps it (a double: the file's text), stored as a float. With UpshiftAlgorithm[1] in rpm (above 1) the
   port's rpm rule, converted (the game's adds the RevLimit setting's steps to it: not read further). */
static float ai_upshift_w(const Car *c) {
    float frac = hdv_f("CONTROLS", "UpshiftAlgorithm", 0, 0.975f), rpm = hdv_f("CONTROLS", "UpshiftAlgorithm", 1, 0);
    if (rpm > 1.0f) return ai_upshift_rpm() / 9.5492966f;
    return (float)((double)c->ai_lim_w * (frac > 0.1f ? hdv_d("CONTROLS", "UpshiftAlgorithm", 0.975) : 0.975));
}

static void ai_consts(Car *c);
static void launch_prepare(Car *c, float u, float nu);

static void ai_mark(Car *c) {
    c->ai_body = 1;
    c->pl_car = 0;
    /* No model of the player's kind: a state copied from one (the player's, as a template) never reaches it (mb_of). */
    c->mb_id = 0;
    /* The object's CG (ai_cg): its passes, its collisions and its pose turn about it. */
    memcpy(c->cg, c->ai_cg, sizeof(c->cg));
    {
        /* The AI suspension's state as the car is prepared: nothing kept, the axles' travel history at 0, no jack, the
           tyres just mounted. */
        int i, k;
        memset(c->ai_ring, 0, sizeof(c->ai_ring));
        c->ai_ring_i = 0;
        for (i = 0; i < 4; i++) {
            Wheel *w = &c->w[i];
            w->ai_xk = w->ai_xinv = w->ai_lift = 0;
            for (k = 0; k < 3; k++) w->ai_cp[k] = w->hub[k] - (k == 1 ? w->radius : 0);
            w->ai_radius = ai_radius_mount(c, i);
        }
    }
    ai_consts(c);
}

/* What the AI's controller and tables read of an AI car beside its object: the AI tyre model, the object's engine
   speeds, the fuel's factor, the AI's steering lock. An AI car on the player's model has them too (ai_full_prepare). */
static void ai_consts(Car *c) {
    g_ai_tire_model = settings_value("AI Tire Model", 0.4f);
    {
        /* The object's engine speeds (spec_ai_physics 28.6), in rad/s from the file's values the game converts at the
           reading (x pi / 30, in double: spec_freins_moteur 2.1), each worked out in double and stored as a float: the
           idle, the mean of IdleRPMLogic; the top, the limit plus the larger of half RevLimitLogic and 0.01; the
           boost's step, BoostEffects[0]. */
        const double k = 3.14159265358979323846 / 30.0;
        double half = (double)c->rev_logic * k * 0.5;
        double lim = (double)c->rev_limit * k, hm = half >= 0.01 ? half : 0.01;
        c->ai_idle_w = (float)(((double)c->idle_lo * k + (double)c->idle_hi * k) * 0.5);
        c->ai_top_w = (float)(lim + hm);
        /* The bottom of the limiter's band (+0x3180): the stored limit (+0x317C) less the same half. */
        c->ai_lim_w = (float)lim;
        c->ai_lo_w = (float)((double)c->ai_lim_w - hm);
        c->ai_up_w = ai_upshift_w(c);
        c->ai_boost_w = (float)((double)c->boost_effects[0] * k);
        /* The launch's run-down divides by the inertia as the object keeps its inverse (+0x3170, a float). */
        c->ai_inv_i = (float)(1.0 / ((double)c->engine_inertia + (double)c->clutch_inertia));
    }
    /* The AI's consumption has the Fuel Consumption Multiplier too (spec_reglages D.7.2); ai.c scales the burn by
       the rest of its factor (AI Fuel Mult, AIFuelMult, calibration). */
    c->fuel_mult = settings_value("Fuel Consumption Multiplier", 1.0f);
    {
        float lo = hdv_f("CONTROLS", "SteerLockRange", 0, 0), st = hdv_f("CONTROLS", "SteerLockRange", 1, 0);
        float cnt = hdv_f("CONTROLS", "SteerLockRange", 2, 0);
        float top = lo + st * (cnt - 1.0f);
        if (top > 1.0f) c->steer_lock = top * 3.14159265f / 180.0f;
    }
}

/* The AI's launch (as it prepares the car; spec_ai_physics 18), with the caller's u and nu (the game's: the shared
   table's next u, then its next nu): the launch speed u across LaunchRPMLogic, held between idle and the limiter; the
   clutch's rate ClutchEngageRate x ClutchTorque / the largest full-throttle torque of the engine's table (every 8
   rad/s) x (1 + nu / 3). */
static void launch_prepare(Car *c, float u, float nu) {
    const double kw = 3.14159265358979323846 / 30.0;
    float n, peak = 0, rate;
    int k;
    /* The launch speed in rad/s (+0x3174): u x (top - bottom) + bottom of LaunchRPMLogic, both as the reader keeps them
       (rpm x pi / 30, in double; the constructor's 300 and 400 rad/s without the key), stored as a float; then the idle
       (+0x3188) when it is above it, else the stored limit (+0x317C) when it is below it. */
    const Kv *lk = D->engine_kv ? kv_find(D->engine_kv, D->engine_count, 0, "LaunchRPMLogic") : 0;
    double lo = lk && lk->n >= 1 ? (double)c->launch_lo * kw : 300.0, hi = lk && lk->n >= 2 ? (double)c->launch_hi * kw : 400.0;
    n = (float)((double)u * (hi - lo) + lo);
    if (c->ai_idle_w > n) n = c->ai_idle_w;
    else if (c->ai_lim_w < n) n = c->ai_lim_w;
    c->launch_w = c->launch_hi > 0 ? n : 0;
    for (k = 0; c->torque_count > 0 && k < 4096; k++) {
        float rpm = (float)k * 8.0f * 9.5492966f, full;
        int i = 0;
        if (rpm <= c->torque_rpm[0]) full = c->torque_full[0];
        else if (rpm >= c->torque_rpm[c->torque_count - 1]) full = c->torque_full[c->torque_count - 1];
        else {
            while (i + 1 < c->torque_count && c->torque_rpm[i + 1] < rpm) i++;
            full = c->torque_full[i] + (c->torque_full[i + 1] - c->torque_full[i]) * (rpm - c->torque_rpm[i]) / (c->torque_rpm[i + 1] - c->torque_rpm[i]);
        }
        if (full > peak) peak = full;
        if (rpm >= c->torque_rpm[c->torque_count - 1]) break;
    }
    rate = c->clutch_rate * c->clutch_torque / sim_fmaxf(peak, 0.001f);
    c->launch_rate = rate * (1.0f + nu * 0.33333334f);
    c->launch_on = 0;
}

/* An AI car on the player's model (physics_ai_full.c phys_full_make): the AI's constants and its launch draws, its
   body left the player's kind. */
void ai_full_prepare(Car *c, float u, float nu) {
    ai_consts(c);
    launch_prepare(c, u, nu);
}

void phys_ai_launch(float u, float nu) {
    /* Called only for AI copies. */
    ai_mark(&g_car);
    launch_prepare(&g_car, u, nu);
}

/* The player's vehicle prepared for the session: its object's launch draws, kept until the object is made
   (phys_player_to_ai). */
static float g_pl_launch_u, g_pl_launch_nu;

void phys_player_launch(float u, float nu) {
    g_pl_launch_u = u;
    g_pl_launch_nu = nu;
}

/* ---------- Toggle AI Control: the player's car driven by the AI (spec_controle_ia) ---------- The game keeps two
   models of the player's car: the full one (the multibody, 1/360 s) and the vehicle's 40 Hz object, which the full
   model's step overwrites with its pose, speeds, wheels, gear, rpm and fuel (spec 10.1) and which the AI physics
   integrates once the car is the AI's (spec 3, 4.1). Here the full model is the live car while the player drives; while
   the AI drives, the live car is the object (an AI copy of the player's car, def 0, integrated by phys_step_ai) and the
   full model waits in g_pl_full, frozen (the multibody g_mb is not stepped: its car is not live). The object is kept
   from one switch to the next for the session (its wear between switches, its warm-up, its damage and timers: spec
   10.8). */
static Car g_pl_full;
static Car g_pl_obj;
static int g_pl_on, g_pl_obj_ok;

/* /setmass (spec_multijoueur 4.3, on every machine): the car in use (the player's, or the AI state phys_state_use gave)
   takes the penalty mass kg; an AI object's mass takes the change at once, the player's tank at its next call
   (aid_penalty). player: the player's car (its full model kept while the AI drives it takes it too). */
void phys_set_ballast(float kg, int player) {
    Car *c = &g_car;
    float was = c->ballast;
    if (!(kg >= 0.0f)) kg = 0.0f;
    if (kg > 255.0f) kg = 255.0f;
    c->ballast = kg;
    c->mass += kg - was;
    if (!c->ai_body) c->tank_m += (preal)(kg - was);
    if (player && g_pl_on) {
        g_pl_full.ballast = kg;
        g_pl_full.tank_m += (preal)(kg - was);
    }
}

float phys_ballast(void) {
    return g_car.ballast;
}

int phys_player_ai(void) {
    return g_pl_on;
}

/* A new session: the object is prepared again at the next switch. A car still driven by the AI goes back to the full
   model without any transfer (the end of the real time, only the type changes). */
void phys_player_ai_session(void) {
    if (g_pl_on) memcpy(&g_car, &g_pl_full, sizeof(Car));
    g_pl_on = 0;
    g_pl_obj_ok = 0;
}

static void car_fuel_set(Car *c, float litres) {
    c->fuel = litres > 0 ? litres : 0;
    c->mass = c->body_mass + c->ballast + c->fuel * FUEL_DENSITY;
    if (!c->ai_body) c->tank_m = c->pen_mass + PL_FUEL_DENSITY * c->fuel;
}

int phys_player_to_ai(float back, float even, float spring, float damper) {
    Car *c = &g_car;
    const Car *f = &g_pl_full;
    int i, k;
    if (g_pl_on || c->ai_body || c->def != 0 || !g_loaded) return 0;
    memcpy(&g_pl_full, c, sizeof(Car));
    /* The head's offsets of the last frame of type 0 (Head.held_dp). */
    pl_take(c);
    if (g_head.on) head_offset(c, g_head.held_dp, g_head.held_dr, 1);
    if (!g_pl_obj_ok) {
        /* The object as the game prepares it with the car, from the player's car (port: at the first switch of the
           session; nothing of it is read before): the AI suspension of its vehicle, tyres mounted for the AI tyre
           (warm-up from cold), the AI brakes at the air's temperature, its launch speed and clutch rate as every
           vehicle's object, from the draws of the player's vehicle's preparation at the session's load
           (phys_player_launch; spec_ai_physics 36.3), no AI failure timer (the car was prepared as the player's,
           failure_prep), the AI Power Calibration not applied (spec 4.2). */
        ai_mark(c);
        c->pl_car = 1;
        launch_prepare(c, g_pl_launch_u, g_pl_launch_nu);
        phys_ai_rates(even, spring, damper);
        phys_new_tyres(15);
        for (i = 0; i < 4; i++) c->w[i].brake_temp = AMBIENT + PL_KELVIN;
        g_pl_obj_ok = 1;
    } else {
        memcpy(c, &g_pl_obj, sizeof(Car));
    }
    /* What the full model's step writes into the object (spec 10.1): pose, velocity, spin, each wheel's spin, the gear
       engaged, the engine speed held to the object's table (the switch's own bound, 8 rad/s points: eng_cap), the fuel
       and its mass. */
    memcpy(c->pos, f->pos, sizeof(c->pos));
    memcpy(c->rot, f->rot, sizeof(c->rot));
    memcpy(c->vel, f->vel, sizeof(c->vel));
    memcpy(c->avel, f->avel, sizeof(c->avel));
    for (i = 0; i < 4; i++) c->w[i].omega = f->w[i].omega;
    c->gear = c->shift_target = f->gear;
    c->shift_timer = 0;
    c->eng_omega = sim_fmaxf(0.0f, sim_fminf(f->eng_omega, (float)D->eng_cap));
    c->rpm = c->eng_omega * RAD_TO_RPM;
    car_fuel_set(c, f->fuel);
    /* The object's starter takes the full model's time left (the object's +0x31E0 from the full model's +0x291C, at
       every switch; both are the starter's timer, run down by the AI's and the full model's steps, set by their
       starters; spec_controle_ia 10.2 took them for the launch rpm): an engine the player's starter was cranking
       catches under the AI when that time runs out (ai_driveline). Real game's recording 021 (rTrainer, StarterTiming
       1.5 s, handed over at 1.17 s with the engine off): the engine runs at 1.52 s. */
    c->starter_t = f->starter_t;
    /* The switch (spec 3.1 point 1): the pose and the clock moved back to the AI's last 40 Hz pass, back seconds ago;
       each wheel's tread W (its wear grip from the curve) and its drawn angle; the wheels lost with the vehicle (spec
       10.7, deduced). */
    for (k = 0; k < 3; k++) c->pos[k] -= c->vel[k] * back;
    {
        /* The object's CG is the full model's whole-car CG (the game writes the object's position, its CG, as the
           body's CG + R o at every step of the full model and places the object there, keeping the point R; the
           preparation gives the player's object the model's offset less o): the object, whose wheels, body and contacts
           hang from its own CG (the AI's, ai_cg), stands with that CG where the full model's whole CG is, so its frame
           is moved by R (whole - ai_cg), kept for the way back (pl_shift). */
        float wc[3], dl[3], dw[3];
        mb_whole_cg(f, wc);
        for (k = 0; k < 3; k++) dl[k] = wc[k] - c->cg[k];
        sim_to_world(c->rot, dl, dw);
        for (k = 0; k < 3; k++) {
            c->pos[k] += dw[k];
            c->pl_shift[k] = dl[k];
        }
    }
    c->sim_time = f->sim_time - back;
    for (i = 0; i < 4; i++) {
        Wheel *w = &c->w[i];
        w->wear = f->w[i].wear;
        w->wear_grip = wear_grip_at(&c->tyre[i], w->wear);
        w->roll = f->w[i].roll;
        c->dmg.wheel_off[i] = f->dmg.wheel_off[i];
    }
    coll_place(c);
    g_pl_on = 1;
    return 1;
}

/* The full model posed in motion (spec 3.2 point 4, 10.3) with the body at the Car's pose and velocity: every body of
   the multibody moved with the body and given its velocity, no rotation; each wheel turning at the rolling speed; the
   gear by the rule f = min(0.85, 0.45 + 0.01 |v|) (the lowest gear under f x the limiter's speed, the top gear when
   none, neutral at idle under the idle speed), engaged at once; the starter immediate, the brake hold off. */
static void pose_moving(Car *c) {
    float vl = -sim_dot3(c->rot + 6, c->vel), f, wt = 0, ref, wsel;
    int i, g, sel;
    memset(c->avel, 0, sizeof(c->avel));
    for (i = 0; i < 4; i++) {
        float r = c->w[i].radius > 0.05f ? c->w[i].radius : 0.05f;
        c->w[i].omega = vl / r;
    }
    pl_take(c);
    f = sim_fminf(0.85f, sim_fmaxf(0.0f, 0.45f + 0.01f * fabsf(vl)));
    if (c->driven_count > 0) wt = driven_sum(c) / (float)c->driven_count;
    ref = f * c->rev_limit / RAD_TO_RPM;
    sel = c->gear_count;
    wsel = fabsf(gear_ratio_c(c, sel) * wt);
    for (g = c->gear_count; g >= 1; g--) {
        float w = fabsf(gear_ratio_c(c, g) * wt);
        if (w < ref) {
            sel = g;
            wsel = w;
        }
    }
    if (wsel < c->idle_lo / RAD_TO_RPM) {
        sel = 0;
        wsel = c->idle_lo / RAD_TO_RPM;
    }
    c->gear = c->shift_target = sel;
    c->t.dir = c->t.dir_copy = 0;
    c->t.timer = 0;
    c->t.c = 1.0f;
    c->t.ws = trans_q(c) * driven_sum(c);
    c->eng_omega = wsel;
    c->rpm = wsel * RAD_TO_RPM;
    pl_take(c);
    starter_launch(c, 1);
    pl_publish(c);
    c->brake_hold = 0;
    if (mb_on(c)) {
        MbSys *s = &mb_of(c)->s;
        static const mbreal zero[3] = {0, 0, 0};
        /* The frozen bodies moved as one onto the new pose, then each given the body's velocity and no spin. */
        mb_sync_in(c);
        for (i = 0; i < s->nb; i++) {
            MbBody *b = &s->b[i];
            int k;
            for (k = 0; k < 3; k++) b->v[k] = (mbreal)c->vel[k];
            mb_set_w(b, zero);
        }
        mb_repose(c);
        mb_sync_out(c);
    }
    coll_place(c);
}

int phys_player_from_ai(float fwd) {
    Car *c = &g_car;
    const Car *o = &g_pl_obj;
    int i, k;
    if (!g_pl_on || !c->ai_body) return 0;
    memcpy(&g_pl_obj, c, sizeof(Car));
    memcpy(c, &g_pl_full, sizeof(Car));
    /* The object's pose moved on to the current step (spec 3.2 point 3), its velocity; then the transfers: fuel, tread
       and drawn angle of each wheel (points 5, 7). The limiter and the brakes held at the stall are race.c's. */
    {
        /* The full model's whole-car CG put at the object's CG (the game moving the full model onto the object's
           position): the frame back by the switch's shift. */
        float dw[3];
        sim_to_world(o->rot, o->pl_shift, dw);
        for (k = 0; k < 3; k++) c->pos[k] = o->pos[k] + o->vel[k] * fwd - dw[k];
    }
    memcpy(c->rot, o->rot, sizeof(c->rot));
    memcpy(c->vel, o->vel, sizeof(c->vel));
    c->sim_time = o->sim_time + fwd;
    pose_moving(c);
    car_fuel_set(c, o->fuel);
    for (i = 0; i < 4; i++) {
        Wheel *w = &c->w[i];
        w->wear = o->w[i].wear;
        w->wear_grip = wear_grip_at(&c->tyre[i], w->wear);
        w->roll = o->w[i].roll;
    }
    g_pl_on = 0;
    return 1;
}

/* The inner state of a driver swap (spec_multijoueur 6.2; packed on the driver's machine): each wheel's detached byte
   (+0x1EC) and burst byte (+0x53C), the bends' sum (+0x208) times 180 / (10 pi), its three tread zones and its carcass
   (+0x404 to +0x41C, K), its tread left (+0x454), its disc's temperature, thickness and breaking thickness; the fuel
   (+0x358), the aero damage (the port's additions to the wings', the body's and the diffuser's terms: the game sends
   the terms themselves, the same HDV on both machines) and the engine's life (+0x29C4). The corner's own byte (+0x228)
   the port does not keep apart from the wheel's. */
static void inner_of(const Car *c, PhysInner *o);
int phys_inner_get(PhysInner *o) {
    const Car *c = &g_car;
    memset(o, 0, sizeof(*o));
    if (!g_loaded || g_pl_on || c->ai_body) return 0;
    inner_of(c, o);
    return 1;
}

int phys_ai_inner_get(PhysInner *o) {
    memset(o, 0, sizeof(*o));
    if (!g_loaded || !g_car.ai_body) return 0;
    inner_of(&g_car, o);
    return 1;
}

static void inner_of(const Car *c, PhysInner *o) {
    const Damage *d = &c->dmg;
    int i, k;
    for (i = 0; i < 4; i++) {
        const Wheel *w = &c->w[i];
        o->off[i] = d->wheel_off[i] != 0;
        o->flat[i] = d->flat[i] != 0;
        o->bend[i] = (float)(d->bend_sum[i] * PR(5.729577951308232));
        for (k = 0; k < 3; k++) o->tread[i][k] = (float)w->tz[k];
        o->carcass[i] = (float)w->tc;
        o->wear[i] = w->wear;
        o->brake_temp[i] = (float)w->brake_temp;
        o->disc[i] = (float)w->disc;
        o->disc_fail[i] = (float)w->disc_fail;
    }
    o->fuel = c->fuel;
    o->aero[0] = d->lift_add[1];
    o->aero[1] = d->drag_add[1];
    o->aero[2] = d->lift_add[0];
    o->aero[3] = d->drag_add[0];
    o->aero[4] = d->diffuser_add;
    o->aero[5] = d->lift_add[2];
    o->aero[6] = d->drag_add[2];
    o->life = c->life;
}

/* The inner state put back on the car: the bytes, each wheel's bends made again by the game's rule (a bend of 5 degrees
   times the value sent, in a direction drawn from the shared table as a hit's, the sum and its retirement reason with
   it; none: the wheel straight), the tyres' zones, carcass and tread with the pressure and the rate that follow, the
   discs (a disc at or under its breaking thickness gives no brake), the fuel, the aero damage, the engine's life. */
static void inner_put(Car *c, const PhysInner *in) {
    Damage *d = &c->dmg;
    int i, k;
    for (i = 0; i < 4; i++) {
        Wheel *w = &c->w[i];
        if (in->off[i] && !d->wheel_off[i]) {
            d->wheel_off[i] = 1;
            d->detached |= PHYS_PART_WHEEL << i;
        }
        d->flat[i] = in->flat[i] != 0;
        if (in->bend[i] >= 0) {
            preal theta = (preal)in->bend[i] * WHEEL_BEND_MAX, phi = tab_u() * PR(3.141592653589793);
            preal toe_sign = i == 0 || i == 3 ? PR(1.0) : PR(-1.0);
            d->bend[i] = PR_FMAX(-WHEEL_BEND_LIMIT, PR_FMIN(WHEEL_BEND_LIMIT, d->bend[i] + toe_sign * PR_SIN(phi) * theta));
            d->bend_camber[i] = PR_FMAX(-WHEEL_BEND_LIMIT, PR_FMIN(WHEEL_BEND_LIMIT, d->bend_camber[i] + PR_COS(phi) * theta));
            d->bend_sum[i] += theta;
            if (d->bend_sum[i] > PR(0.015) && !c->dnf_reason) c->dnf_reason = 4;
        } else {
            d->bend[i] = d->bend_camber[i] = d->bend_sum[i] = 0;
        }
        for (k = 0; k < 3; k++) w->tz[k] = in->tread[i][k];
        w->tc = in->carcass[i];
        w->wear = in->wear[i];
        w->wear_acc = w->wear;
        w->wear_grip = wear_grip_at(&c->tyre[i], w->wear);
        w->pressure = (preal)(tyre_ratio(c, i) * w->tc);
        tyre_rate_set(w, tyre_rate_at(c, i, w->pressure));
        w->brake_temp = (preal)in->brake_temp[i];
        w->disc = (preal)in->disc[i];
        w->disc_fail = (preal)in->disc_fail[i];
        if (w->disc > w->disc_fail) {
            w->brake_cu = brake_fade(w, w->brake_temp) * w->pl_brake_max;
        } else {
            w->disc = 0;
            w->brake_cu = 0;
        }
        w->spin_inertia = w->pl_spin_base + w->pl_disc_k * w->disc;
    }
    car_fuel_set(c, in->fuel);
    d->lift_add[1] = in->aero[0];
    d->drag_add[1] = in->aero[1];
    d->lift_add[0] = in->aero[2];
    d->drag_add[0] = in->aero[3];
    d->diffuser_add = in->aero[4];
    d->lift_add[2] = in->aero[5];
    d->drag_add[2] = in->aero[6];
    c->life = in->life;
}

int phys_take_moving(const float pos[3], const float rot[9], const float vel[3], const PhysInner *in) {
    Car *c = &g_car;
    if (!g_loaded || g_pl_on || c->ai_body) return 0;
    memcpy(c->pos, pos, sizeof(c->pos));
    memcpy(c->rot, rot, sizeof(c->rot));
    memcpy(c->vel, vel, sizeof(c->vel));
    pose_moving(c);
    if (in) inner_put(c, in);
    return 1;
}

int phys_ai_resume_moving(int gear, const PhysInner *in) {
    Car *c = &g_car;
    float v, wt = 0, top;
    int i, n = 0;
    if (!g_loaded || !c->ai_body) return 0;
    v = -sim_dot3(c->rot + 6, c->vel);
    for (i = 0; i < 4; i++) {
        Wheel *w = &c->w[i];
        float r = w->ai_radius > 0.05f ? w->ai_radius : (w->roll_radius > 0.05f ? w->roll_radius : 0.05f);
        w->omega = v / r;
        if (c->four_wheel || w->driven) {
            wt += w->omega;
            n++;
        }
    }
    if (n > 0) wt /= (float)n;
    if (gear > c->gear_count) gear = c->gear_count;
    if (gear < -1) gear = 0;
    if (gear < 0 && v > 1.0f) gear = 1;
    c->gear = c->shift_target = gear;
    c->shift_timer = 0;
    c->launch_on = 0;
    c->brake_hold = 0;
    top = c->rev_limit / RAD_TO_RPM;
    c->eng_omega = sim_fmaxf(c->ai_idle_w, fabsf(gear_ratio_c(c, gear) * wt));
    if (top > 0 && c->eng_omega > top) c->eng_omega = top;
    c->rpm = c->eng_omega * RAD_TO_RPM;
    if (in) {
        /* What an AI body keeps of it: the wheels off and burst, the tread left, the fuel, the aero damage, the engine's
           life (its tyres' zones and its brakes are its own model's). */
        Damage *d = &c->dmg;
        for (i = 0; i < 4; i++) {
            Wheel *w = &c->w[i];
            if (in->off[i] && !d->wheel_off[i]) {
                d->wheel_off[i] = 1;
                d->detached |= PHYS_PART_WHEEL << i;
            }
            d->flat[i] = in->flat[i] != 0;
            w->wear = in->wear[i];
            w->wear_acc = w->wear;
        }
        car_fuel_set(c, in->fuel);
        d->lift_add[1] = in->aero[0];
        d->drag_add[1] = in->aero[1];
        d->lift_add[0] = in->aero[2];
        d->drag_add[0] = in->aero[3];
        d->diffuser_add = in->aero[4];
        d->lift_add[2] = in->aero[5];
        d->drag_add[2] = in->aero[6];
        c->life = in->life;
    }
    return 1;
}
void phys_probe_full(PhysProbe *out) {
    probe_car(g_pl_on ? &g_pl_full : &g_car, out);
}

/* Throttle that gives no drive and no engine braking: -t0 / d of the AI's last torque evaluation in a pass (ai_tq0,
   ai_tqd: ClutchFriction, the boost and the ram air in them, spec_ai_physics 28.3), held to [0, 1]; 0 with no span. */
float phys_neutral_throttle(void) {
    const Car *c = &g_car;
    float t;
    if (c->ai_tqd == 0) return 0;
    t = -c->ai_tq0 / c->ai_tqd;
    return t < 0 ? 0 : (t > 1.0f ? 1.0f : t);
}

/* AI Power Calibration bit 1: the full-throttle torque times skill^0.45; the closed-throttle torque
   (engine braking) is unchanged. 1 restores the file's curve. */
void phys_power_skill(float skill) {
    if (!(skill > 0)) skill = 1.0f;
    g_car.power_k = sim_powf(skill, 0.45f);
}

void phys_gear_skill(float skill) {
    Car *c = &g_car;
    float k;
    int i;
    if (!D->gear_base_ok) {
        memcpy(D->gear_base, c->gear_ratio, sizeof(D->gear_base));
        D->gear_base_ok = 1;
    }
    if (!(skill > 0)) skill = 1.0f;
    k = sim_powf(skill, 0.27f);
    if (!(k > 1.0e-4f)) k = 1.0f;
    k = 1.0f / k;
    for (i = 1; i <= c->gear_count && i <= PHYS_GEARS_MAX; i++) c->gear_ratio[i] = D->gear_base[i] * k;
}

void phys_pace(float speed, float ay_demand, float *lat, float *drive, float *brake) {
    const Car *c = &g_car;
    float v = speed > 0 ? speed : 0;
    float v2 = v * v;
    float drag = c->aero[0].drag + c->aero[1].drag + c->aero[2].drag;
    float lift = c->aero[0].lift + c->aero[1].lift + c->aero[2].lift;
    float down = lift < 0 ? -lift * v2 : 0;
    float weight = 0, lat_f = 0, long_f = 0, driven_f = 0, rolling = 0;
    float best, bt, wheel_load[4];
    float shift[2] = {0, 0};
    int i, g;
    if (!(c->mass > 1.0f)) {
        if (lat) *lat = 0;
        if (drive) *drive = 0;
        if (brake) *brake = 0;
        return;
    }
    for (i = 0; i < 4; i++) weight += c->w[i].static_load;
    if (!(weight > 1.0f)) weight = c->mass * GRAVITY;
    if (ay_demand > 0 && c->cg[1] > 0.02f) {
        float stiff[2] = {0, 0}, sum = 0, tavg = 0;
        int ax, ntr = 0;
        for (ax = 0; ax < 2; ax++) {
            float tw = c->track[ax];
            if (!(tw > 0.5f)) continue;
            tavg += tw;
            ntr++;
            stiff[ax] = 0.25f * (c->w[ax * 2].spring + c->w[ax * 2 + 1].spring) * tw * tw + c->arb[ax] * tw * tw;
            if (stiff[ax] < 1.0f) stiff[ax] = 1.0f;
            sum += stiff[ax];
        }
        if (ntr > 0 && sum > 0) {
            float moved = c->mass * ay_demand * c->cg[1] / (tavg / (float)ntr);
            for (ax = 0; ax < 2; ax++) {
                if (c->track[ax] > 0.5f) shift[ax] = moved * stiff[ax] / sum;
            }
        }
    }
    for (i = 0; i < 4; i++) {
        int ax = i < 2 ? 0 : 1;
        float share = c->w[i].static_load > 0 ? c->w[i].static_load / weight : 0.25f;
        wheel_load[i] = c->w[i].static_load + down * share + ((i & 1) ? -shift[ax] : shift[ax]);
    }
    for (i = 0; i < 2; i++) {
        int a = i * 2, b = a + 1;
        if (wheel_load[a] < 0) {
            wheel_load[b] += wheel_load[a];
            wheel_load[a] = 0;
        }
        if (wheel_load[b] < 0) {
            wheel_load[a] += wheel_load[b];
            wheel_load[b] = 0;
        }
    }
    for (i = 0; i < 4; i++) {
        const Wheel *w = &c->w[i];
        const Tyre *ty = &c->tyre[i];
        float load = wheel_load[i];
        float mu, cam_lat, cam_lon, pk_lat, pk_long, r, fy, fx, fd;
        float ai = (ty->ai_grip > 0 ? ty->ai_grip : 1.0f) * ai_skill_of(c);
        if (load < 0) load = 0;
        camber_effect(ty->camber, fabsf(w->camber), &cam_lat, &cam_lon);
        pk_lat = peak_slip(ty->lat_peak, load);
        pk_long = peak_slip(ty->long_peak, load);
        mu = load_sensitivity(ty->lat_sens, load);
        {
            float mu_long = load_sensitivity(ty->long_sens, load);
            float spd = ty->speed_half > 1.0f ? ty->speed_half / (ty->speed_half + v) : 1.0f;
            mu *= spd;
            mu_long *= spd;
            fx = mu_long * load * ty->grip_long * ai * cam_lon * curve_unit(ty->brake_curve, pk_long);
            fd = mu_long * load * ty->grip_long * ai * cam_lon * curve_unit(ty->long_curve, pk_long);
        }
        /* The AI reads the lateral curve at a slip between AIPeakSlip and the player's
           load-dependent peak. AITireModel is that blend: 0 is the AI slip, 1 is the
           player peak. A compound that omits it uses the PLR value. */
        {
            float model = ty->ai_model;
            float slip = pk_lat;
            float s = 1.0f, raw, stretch, unit = 1.0f;
            if (!(model >= 0.0f)) model = settings_value("AI Tire Model", 0.4f);
            if (model < 0.0f) model = 0.0f;
            if (model > 1.0f) model = 1.0f;
            if (ty->ai_peak > 1.0e-4f) slip = (1.0f - model) * ty->ai_peak + model * pk_lat;
            if (pk_lat > 1.0e-4f) s = slip / pk_lat;
            if (s < 0.0f) s = 0.0f;
            if (D->curve_count > 0 && ty->lat_curve >= 0 && ty->lat_curve < D->curve_count &&
                D->curves[ty->lat_curve].count >= 2) {
                raw = curve_peak_slip(ty->lat_curve);
                stretch = raw > 1.0e-4f ? pk_lat / raw : 1.0f;
                unit = curve_at(ty->lat_curve, s, stretch);
            }
            fy = mu * load * ty->grip_lat * ai * cam_lat * unit;
        }
        lat_f += fy;
        long_f += fx;
        if (w->driven) driven_f += fd;
        r = w->roll_radius > 0.1f ? w->roll_radius : 0.3f;
        rolling += ty->rolling * (w->static_load / (w->tyre_rate > 1.0f ? w->tyre_rate : 1.0f)) / r + w->friction / r;
    }
    if (lat) *lat = lat_f / c->mass;
    best = 0;
    for (g = 1; g <= c->gear_count; g++) {
        float force = drive_force(g, v, 0);
        if (force > best) best = force;
    }
    best -= drag * v2 + rolling;
    if (best > driven_f) best = driven_f;
    if (best < 0) best = 0;
    if (drive) *drive = best / c->mass;
    bt = 0;
    for (i = 0; i < 4; i++) {
        float r = c->w[i].roll_radius > 0.1f ? c->w[i].roll_radius : 0.3f;
        bt += c->w[i].brake / r;
    }
    if (bt > long_f) bt = long_f;
    if (brake) *brake = bt / c->mass;
}

float phys_hold_throttle(float speed) {
    const Car *c = &g_car;
    float v = speed > 0 ? speed : 0;
    float drag = c->aero[0].drag + c->aero[1].drag + c->aero[2].drag;
    float rolling = 0, best = 0, resist, need;
    int i, g;
    if (!(c->mass > 1.0f)) return 0;
    for (i = 0; i < 4; i++) {
        const Wheel *w = &c->w[i];
        const Tyre *ty = &c->tyre[i];
        float r = w->roll_radius > 0.1f ? w->roll_radius : 0.3f;
        float rate = w->tyre_rate > 1.0f ? w->tyre_rate : 1.0f;
        rolling += ty->rolling * (w->static_load / rate) / r + w->friction / r;
    }
    resist = drag * v * v + rolling;
    for (g = 1; g <= c->gear_count; g++) {
        float force = drive_force(g, v, 0);
        if (force > best) best = force;
    }
    if (!(best > 1.0f)) return 1.0f;
    need = resist / best;
    if (need < 0) need = 0;
    if (need > 1.0f) need = 1.0f;
    return need;
}

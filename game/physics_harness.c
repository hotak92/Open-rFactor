/* SPDX-License-Identifier: MPL-2.0 */
/* Copyright (c) 2026 retromodding90 and the Open-rFactor contributors */
/* The physics harness's view of the car (tools/simtest, built with PHYS_HARNESS only): the stand-ins of the race
   model the harness has not, and the functions that print or set what each system of the physics computes, for the
   reference runs (tools/simtest/refs.sh). */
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

#ifdef PHYS_HARNESS
/* The harness has no race model (it lends the wheels): a feeler the HDV does not give stays off, and a car has no
   collision hull. */
int spin_body_feeler_shape(int body, SpinFeelShape *out) {
    (void)body;
    if (out) memset(out, 0, sizeof(*out));
    return 0;
}
int spin_body_sparks(int body) {
    (void)body;
    return 0;
}
/* Nor its detachable instances: no piece comes off a harness car. */
int spin_part_model(int body, PhysPartModel *out) {
    (void)body;
    if (out) memset(out, 0, sizeof(*out));
    return 0;
}
int spin_body_hull(int body, SpinHull *out) {
    (void)body;
    if (out) memset(out, 0, sizeof(*out));
    return 0;
}
#endif

#ifdef PHYS_HARNESS
#include <stdio.h>
void phys_harness_geometry(void) {
    int i;
    printf("pm items %d  player's multibody %d\n", D->pm_count, g_car.mb);
    for (i = 0; i < 4; i++) {
        const Wheel *w = &g_car.w[i];
        printf("  wheel %d  AI: motion ratio %.3f  wheel rate %.0f  camber %.2f deg  toe %.2f deg\n", i, w->motion_ratio, w->spring, w->camber,
               w->toe * 180.0f / 3.14159265f);
    }
}

/* Phase 0 reading of the loaded car: merged upgrade levels, files, aero values, brakes, tyres, dampers, stops. */
void phys_harness_upgrades(void) {
    const Car *c = &g_car;
    int i;
    for (i = 0; i < 4; i++) {
        const Leg *g = &c->w[i].leg;
        printf("leg %d: c %.6f len %.5f k %.0f  dampers %.0f/%.0f/%.0f/%.0f  stage %.4f/%.4f  xb %.3f xr %.3f mm  stops %.0f %.4g %.0f %.4g\n",
               i, g->c, g->len, g->k, g->slow_b, g->fast_b, g->slow_r, g->fast_r, g->stage_b, g->stage_r, g->xb * 1000.0f, g->xr * 1000.0f, g->kb,
               g->kbm, g->cb, g->cbm);
    }
    for (i = 0; i < 2; i++) {
        const Leg *t = &c->third[i];
        printf("axle %d: bar K %.0f N/m on leg lengths  third %s k %.0f dampers %.0f/%.0f/%.0f/%.0f stage %.4f/%.4f xb %.3f xr %.3f mm\n", i,
               c->bar_k[i], c->third_on ? "on" : "off", t->k, t->slow_b, t->fast_b, t->slow_r, t->fast_r, t->stage_b, t->stage_r, t->xb * 1000.0f,
               t->xr * 1000.0f);
    }
    printf("cg %.4f %.4f %.4f  mass %.2f\n", c->cg[0], c->cg[1], c->cg[2], c->mass);
    printf("track \"%s\" plate %d  upgrade levels %s  TireBrand %s  engine %s  PM %s\n", g_track_name, g_track_plate, D->upg,
           hdv_s("GENERAL", "TireBrand"), hdv_s("ENGINE", g_track_plate && hdv_s("ENGINE", "RestrictorPlate")[0] ? "RestrictorPlate" : "Normal"),
           hdv_s("SUSPENSION", "PhysicalModelFile"));
    printf("[FRONTWING] %s  FW drag %.4f lift %.4f  RW drag %.4f lift %.4f  body drag %.4f lift %.4f  radiator %.1f  duct %.1f  mass %.2f\n",
           kv_find(D->hdv, D->hdv_count, "FRONTWING", "FWDragParams") ? "present" : "absent", c->aero[1].drag, c->aero[1].lift,
           c->aero[2].drag, c->aero[2].lift, c->aero[0].drag, c->aero[0].lift, c->radiator, set_val("BODYAERO", "BrakeDuct", 0),
           hdv_f("GENERAL", "Mass", 0, 0));
    printf("centres body %.3f %.3f %.3f  fw %.3f %.3f %.3f  rw %.3f %.3f %.3f  body max h %.2f  cg x %.4f  compound %s / %s\n",
           c->aero[0].center[0], c->aero[0].center[1], c->aero[0].center[2], c->aero[1].center[0], c->aero[1].center[1],
           c->aero[1].center[2], c->aero[2].center[0], c->aero[2].center[1], c->aero[2].center[2], c->body_max_height, c->cg[0],
           phys_compound_name(c->compound), phys_compound_name(c->compound_rear));
    for (i = 0; i < 4; i++) {
        const Wheel *w = &c->w[i];
        const Tyre *t = &c->tyre[i];
        printf(" w%d BrakeTorque %.1f brake %.0f opt %.0f-%.0f  radius %.4f minspeed %.1f curves %d/%d/%d  bump %.0f fast %.0f reb %.0f fast %.0f"
               "  bump stop %.4f reb stop %.4f  toe %.4f deg  load %.0f\n", i, hdv_f(k_corner_sec[i], "BrakeTorque", 0, 0), w->brake,
               w->brake_tmin - KELVIN, w->brake_tmax - KELVIN, w->roll_radius, t->min_speed, t->lat_curve, t->brake_curve, t->long_curve, w->bump, w->fast_bump, w->rebound,
               w->fast_rebound, w->bump_travel, w->rebound_travel, w->toe * 180.0f / 3.14159265f, w->static_load);
    }
}

/* Every zone and the carcass of the player's tyres at t deg C, with the pressure and rate that follow. */
void phys_harness_tyre_temp(float t) {
    int i;
    for (i = 0; i < 4; i++) {
        Wheel *w = &g_car.w[i];
        w->tz[0] = w->tz[1] = w->tz[2] = w->tc = (double)t + KELVIN;
        w->tread_temp = w->air_temp = t;
        w->pressure = (preal)(tyre_ratio(&g_car, i) * w->tc);
        tyre_rate_set(w, tyre_rate_at(&g_car, i, w->pressure));
    }
}

/* A burst tyre on wheel i, as from wear, overheating or an impact. */
void phys_harness_burst(int i) {
    g_car.dmg.flat[i & 3] = 1;
}

/* One player tyre now: g, u, Fmax, anchor set (1/0), anchor distance from under the hub (m), zones' mean (C), tread,
   Phi, omega, load. */
void phys_harness_tyre_state(int i, float out[10]) {
    const Wheel *w = &g_car.w[i];
    float hub[3];
    sim_to_world(g_car.rot, w->hub, hub);
    out[0] = w->grip_used;
    out[1] = w->t_u;
    out[2] = w->fmax;
    out[3] = (float)w->pa_on;
    out[4] = sqrtf((w->pa[0] - hub[0] - g_car.pos[0]) * (w->pa[0] - hub[0] - g_car.pos[0]) +
                   (w->pa[2] - hub[2] - g_car.pos[2]) * (w->pa[2] - hub[2] - g_car.pos[2]));
    out[5] = w->tread_temp;
    out[6] = w->wear;
    out[7] = w->phi;
    out[8] = w->pl_omega;
    out[9] = w->load;
}

/* Tyre control values (spec_pneu_joueur 8) on the loaded car's laws. */
void phys_harness_curves(void) {
    int i;
    for (i = 0; i < D->curve_count; i++) {
        const Curve *c = &D->curves[i];
        printf("curve %d %-16s N %3d step %.4f D %+.2f  ymax %.6f  xp %.4f (slip %.4f)  m0/ymax %.5f  c8 %.4f\n", i, c->name,
               c->count, c->step, c->dropoff, c->ymax, c->xp, c->xp * c->step, c->seg[0][2], c->c8);
    }
}

int phys_harness_curve_find(const char *name) {
    int i;
    for (i = 0; i < D->curve_count; i++) {
        if (strcasecmp(D->curves[i].name, name) == 0) return i;
    }
    return -1;
}

/* The curve at slip s for the peak sp; sp <= 0: the normalised curve at the abscissa X = s. */
float phys_harness_curve(int index, float s, float sp) {
    const Curve *c = curve_of(index);
    if (sp <= 0) {
        int last = c->count > 1 ? c->count - 1 : 0, i = (int)s;
        float t = s - (float)i;
        if (i >= last) return c->seg[last][3];
        return ((c->seg[i][0] * t + c->seg[i][1]) * t + c->seg[i][2]) * t + c->seg[i][3];
    }
    return slip_curve(c, s, sp);
}

void phys_harness_tyre_info(int i) {
    const Wheel *w = &g_car.w[i];
    const Tyre *ty = &g_car.tyre[i];
    printf("wheel %d: curves %d/%d/%d  K %.6f (1/K %.4f)  P0 %.2f kPa  T0 %.2f K  k %.0f N/m  MinSpeed %.1f  S0 %.0f S1 %.1f"
           "  camber %.3f deg (C1 %.3f, C2 %.3f)  setup camber %.2f deg  r %.4f  rim %.4f  trail %.3g  Width %.3f\n", i,
           ty->lat_curve, ty->brake_curve, ty->long_curve, w->wear_k, w->wear_k > 0 ? 1.0f / w->wear_k : 0, w->p0, w->t_dep,
           w->tyre_rate, ty->min_speed, ty->speed_half, ty->speed_equiv, ty->camber[0], ty->camber[1], ty->camber[2],
           w->camber, w->roll_radius, w->rim_r, ty->trail, ty->width);
}

/* mu over the dry grip (lateral, longitudinal) at fz, and the peak slips at the peak load fp. */
void phys_harness_tyre_point(int i, float fz, float fp, float out[4]) {
    const Wheel *w = &g_car.w[i];
    out[0] = load_cubic(w->ls[0], fz);
    out[1] = load_cubic(w->ls[1], fz);
    out[2] = peak_at(w->pk[0], fp);
    out[3] = peak_at(w->pk[1], fp);
}

/* out: lam, sp, F_T, F_L, F^, g, mu, Fmax, fx, fy, u */
void phys_harness_tyre_force(int i, float sx, float sy, float fz, float v, float uf, float gamma, float mus, float phi, float out[11]) {
    TyreOut o;
    tyre_eval(&g_car, i, sx, sy, fz, v, uf, gamma, mus, phi, &o);
    out[0] = o.lam; out[1] = o.sp; out[2] = o.ft; out[3] = o.fl; out[4] = o.fh; out[5] = o.g; out[6] = o.mu;
    out[7] = o.fmax; out[8] = o.fx; out[9] = o.fy; out[10] = o.u;
}

float phys_harness_pressure(int i, float tc) {
    return (float)(tyre_ratio(&g_car, i) * ((double)tc + KELVIN));
}

/* Phi with every zone and the carcass at t (deg C), load fz, new tread: one step at rest without heat changes it by
   nothing measurable; computed by the same law as tyre_after. */
float phys_harness_phi(int i, float t, float fz) {
    Wheel *w = &g_car.w[i];
    Wheel keep = *w;
    float phi, h = 1e-9f;
    w->tz[0] = w->tz[1] = w->tz[2] = w->tc = (double)t + KELVIN;
    w->pressure = (float)(tyre_ratio(&g_car, i) * w->tc);
    w->t_fz = fz;
    w->t_d = 0;
    w->t_u = 1.0f;
    w->t_mus = 1.0f;
    w->wear_r = 0;
    tyre_after(&g_car, i, h, 0);
    phi = w->phi;
    *w = keep;
    return phi;
}

/* Thermal balance of one tyre under steady inputs, as spec_pneu_joueur 8.6: steps of 1/360 s for secs, load fz at
   speed v (the spin v / (r - d/2), d = fz / k from the pressure), camber gamma (deg, the game's sign), demand u, air and
   track in deg C; no wear. out: zones 1-3, carcass (deg C), P (kPa), Popt, k, Phi, Qr, Qg (K/s). */
void phys_harness_tyre_balance(int i, float fz, float v, float gamma, float u, float secs, float air, float track, float out[10]) {
    Car *c = &g_car;
    Wheel *w = &c->w[i];
    const Tyre *ty = &c->tyre[i];
    Wheel keep = *w;
    float air0 = g_ambient_air, off0 = g_track_temp_off;
    int n = (int)(secs * 360.0f + 0.5f), s;
    double qr = 0, qg = 0;
    g_ambient_air = air;
    g_track_temp_off = track - air;
    tyre_fresh(c, i);
    w->wear_r = 0;
    w->gamma = gamma * 0.0174532925f;
    w->t_fz = fz;
    w->t_u = u;
    w->t_mus = 1.0f;
    w->terrain = 0;
    for (s = 0; s < n; s++) {
        double d = fz / w->tyre_rate;
        w->t_d = (float)d;
        w->pl_omega = (float)(v / (ty->radius - 0.5 * d));
        qr = fabs(w->pl_omega) * w->heat[0] * d;
        qg = (1.0 - sqrt(u < 1.0f ? u : 1.0f)) * fz * w->heat[1];
        tyre_after(c, i, 1.0f / 360.0f, v);
    }
    out[0] = (float)(w->tz[0] - KELVIN);
    out[1] = (float)(w->tz[1] - KELVIN);
    out[2] = (float)(w->tz[2] - KELVIN);
    out[3] = (float)(w->tc - KELVIN);
    out[4] = w->pressure;
    out[5] = ty->opt_press[1] * fz + ty->opt_press[0];
    out[6] = w->tyre_rate;
    out[7] = w->phi;
    out[8] = (float)qr;
    out[9] = (float)qg;
    *w = keep;
    g_ambient_air = air0;
    g_track_temp_off = off0;
}

void phys_harness_ai_dump(void) {
    const Car *c = &g_car;
    float cgw[3];
    int i, k;
    sim_to_world(c->rot, c->cg, cgw);
    for (k = 0; k < 3; k++) cgw[k] += c->pos[k];
    printf("  cg world %.3f %.3f %.3f  up %.3f %.3f %.3f  pos y %.3f\n", cgw[0], cgw[1], cgw[2], c->rot[3], c->rot[4], c->rot[5], c->pos[1]);
    for (i = 0; i < 4; i++) {
        float hub[3];
        sim_to_world(c->rot, c->w[i].hub, hub);
        printf("  wheel %d hub-cg %.3f %.3f %.3f  x %.4f  omega %.2f  r %.4f\n", i, hub[0] + c->pos[0] - cgw[0], hub[1] + c->pos[1] - cgw[1],
               hub[2] + c->pos[2] - cgw[2], c->w[i].x, c->w[i].omega, c->w[i].ai_radius);
    }
}
#endif

#ifdef PHYS_HARNESS
#include <stdio.h>
/* Control values of spec_freins_moteur 8 for the loaded car (setup as read): engine table, limiters, idle, starter,
   fuel flow, brake fade, torques, heating, cooling, inertia, masses, oil and water at equilibrium. pit_kph: the
   lane limit for the speed limiter line (0: none). */
void phys_harness_engine_brakes(float pit_kph) {
    static Car t;
    const Car *c = &g_car;
    static const float rpms[] = {1000, 3000, 3500, 5500, 6200, 7000, 9000, 9600, 10000, 10500, 11000, 12500};
    size_t r;
    int i, k;
    printf("engine: %d points, table %d entries, cap %.0f rpm  SpeedLimiter %d OnboardStarter %d StarterTiming (%.2f %.2f %.2f)\n",
           c->torque_count, D->eng_n, D->eng_cap * RAD_TO_RPM, c->speed_limiter, c->onboard_starter, c->starter_timing[0],
           c->starter_timing[1], c->starter_timing[2]);
    printf("  mults torque %.3f power %.3f brake %.3f shift %.3f  inertia %.4f  idle %.1f/%.1f rpm x %.3f  limit %.1f logic %.1f rpm\n",
           phys_engine("GeneralTorqueMult", 0, 1), phys_engine("GeneralPowerMult", 0, 1), phys_engine("GeneralEngineBrakeMult", 0, 1),
           phys_engine("TorqueCurveShift", 0, 1), c->engine_inertia, c->idle_lo, c->idle_hi, c->idle_throttle, c->rev_limit, c->rev_logic);
    for (r = 0; r < sizeof(rpms) / sizeof(rpms[0]); r++) {
        float w = rpms[r] / RAD_TO_RPM;
        printf("  %6.0f rpm  full %8.2f  half %8.2f  closed %8.2f   (AI curve full %8.2f closed %8.2f)\n", rpms[r],
               engine_torque(c, w, 1), engine_torque(c, w, 0.5f), engine_torque(c, w, 0), ai_torque(c, w, 1, 0), ai_torque(c, w, 0, 0));
    }
    printf("  near 0: 1 rad/s full %.2f closed %.2f   0 rad/s full %.2f closed %.2f\n", engine_torque(c, 1, 1), engine_torque(c, 1, 0),
           engine_torque(c, 0, 1), engine_torque(c, 0, 0));
    /* The chain on a copy: no fuel limit, ignition on, nothing cranking. */
    memcpy(&t, c, sizeof(t));
    t.fuel = 50;
    t.ignition = 1;
    t.starter_t = 0;
    t.gear = 0;
    {
        float lim = c->rev_limit, half = 0.5f * c->rev_logic, mid = 0.5f * (c->idle_lo + c->idle_hi), g[5];
        float at[5];
        at[0] = lim - half - 0.01f;
        at[1] = lim;
        at[2] = lim + half + 0.01f;
        at[3] = mid;
        at[4] = c->idle_lo;
        for (k = 0; k < 5; k++) {
            t.eng_omega = at[k] / RAD_TO_RPM;
            g[k] = throttle_chain(&t, k < 3 ? 1.0f : 0.0f, 1 / 360.0f);
        }
        printf("  rev limiter: full pedal gives %.3f at %.2f rpm, %.3f at %.2f, %.3f at %.2f   idle floor %.3f at %.1f rpm, %.3f at %.1f\n",
               g[0], at[0], g[1], at[1], g[2], at[2], g[3], at[3], g[4], at[4]);
    }
    if (pit_kph > 0) {
        float rr = 0, rho;
        int n = 0, was = g_limiter_on;
        float wasv = g_pit_speed;
        for (i = 0; i < 4; i++) {
            if (c->w[i].driven) {
                rr += c->w[i].roll_radius;
                n++;
            }
        }
        rr /= (float)(n ? n : 1);
        g_limiter_on = 1;
        g_pit_speed = game_kph_ms(pit_kph); /* the lane's limit as the game keeps it (race_pit_vp) */
        t.gear = c->gear_count; /* top gear, under the rev limiter */
        rho = fabsf(gear_ratio_c(&g_car, t.gear));
        printf("  speed limiter %.0f km/h (available %d): ", pit_kph, c->speed_limiter);
        for (k = 0; k < 5; k++) {
            float vm = g_pit_speed - 0.75f + 0.25f * (float)k;
            t.eng_omega = vm * rho / rr;
            printf("v_m %.2f -> %.3f  ", vm, throttle_chain(&t, 1, 1 / 360.0f));
        }
        printf("\n");
        g_limiter_on = was;
        g_pit_speed = wasv;
    }
    printf("  starter delay %.2f s + %.2f n, rise to idle at most %.3f s; fuel at full throttle: %.4f L/s at 9000 rpm, %.4f at 5500;"
           " air %.1f C, track %+.1f C\n", c->starter_timing[0] + c->starter_timing[2], c->starter_timing[1], 1.0f / 9.0f,
           c->fuel_use * 9000.0f / RAD_TO_RPM, c->fuel_use * 5500.0f / RAD_TO_RPM, g_ambient_air, g_track_temp_off);
    for (i = 0; i < 4; i += 2) {
        const Wheel *w = &c->w[i];
        static const float temps[] = {20, 100, 160, 250, 400, 600, 750, 900};
        size_t j;
        printf("  wheel %d: brake %.1f Nm, command %.4f (hand %.3f), optimum %.0f..%.0f, half at %.0f and %.0f; f(T):", i, w->pl_brake_max,
               w->pl_brake_u, w->hb_u, w->brake_tmin - KELVIN, w->brake_tmax - KELVIN, w->brake_cold - KELVIN, w->brake_hot - KELVIN);
        for (j = 0; j < sizeof(temps) / sizeof(temps[0]); j++) printf(" %.0f:%.3f", temps[j], brake_fade(w, temps[j] + PL_KELVIN));
        printf("\n    full pedal %.1f Nm hot, %.1f at 20 C; handbrake %.1f x f; inertia %.4f; disc %.4f (e0 %.4f) breaks at %.5f\n",
               w->pl_brake_u * w->pl_brake_max, w->pl_brake_u * w->pl_brake_max * brake_fade(w, PR(20.0) + PL_KELVIN), w->hb_u * w->pl_brake_max, w->spin_inertia,
               w->disc, w->brake_h > 0 ? w->brake_h / hdv_f(k_corner_sec[i], "BrakeHeating", 0, 0.00122f) : 0, w->disc_fail);
        printf("    cooling time constant %.1f / %.1f / %.1f s at 0 / 100 / 200 km/h\n", w->disc / w->brake_a0,
               w->disc / (w->brake_a0 + w->brake_a1 * 100 / 3.6f), w->disc / (w->brake_a0 + w->brake_a1 * 200 / 3.6f));
    }
    {
        preal m = PL_FUEL_DENSITY * c->pl_fuel, big = c->pl_body_mass, mu = big * m / (big + m), d[3];
        for (k = 0; k < 3; k++) d[k] = c->pl_tank_at[k] - c->pl_cg_dry[k];
        printf("  mass %.2f + %.2f L x 0.74 = %.2f kg; penalties now %.2f kg; tank %.3f %.3f %.3f from the dry CG, mu %.1f kg: "
               "pitch +%.1f yaw +%.1f roll +%.1f kg m2 (HDV %.1f %.1f %.1f)\n", big, c->pl_fuel, big + m, (aids_read(0), aid_penalty(c)),
               d[0], d[1], d[2], mu, mu * (d[1] * d[1] + d[2] * d[2]), mu * (d[0] * d[0] + d[2] * d[2]), mu * (d[0] * d[0] + d[1] * d[1]),
               c->inertia0[0], c->inertia0[1], c->inertia0[2]);
    }
}

/* Oil and water at a held engine speed, full throttle and forward speed, after an hour (spec 8.5). */
void phys_harness_engine_heat(float rpm, float speed) {
    static Car t;
    float w = rpm / RAD_TO_RPM;
    int i, k;
    memcpy(&t, &g_car, sizeof(t));
    for (k = 0; k < 3; k++) t.vel[k] = -t.rot[6 + k] * speed;
    t.oil_temp = (g_ambient_air + KELVIN + t.oil_optimum) * 0.5f;
    t.water_temp = g_ambient_air + KELVIN;
    for (i = 0; i < 360 * 3600; i++) engine_heat_after(&t, t.fuel_use * w, w, 1 / 360.0f);
    printf("  heat at %.0f rpm, %.0f m/s, radiator %.1f: oil %.1f C water %.1f C, oil pressure %.1f\n", rpm, speed, t.radiator,
           t.oil_temp - KELVIN, t.water_temp - KELVIN, t.oil_kpa);
}

/* Engine life at a held speed and oil temperature (spec_annexes_physique 2.15): the two terms, the wear rate (life per
   second), the mean life LifetimeAvg / rate and that over 5; then nlife lives run at that speed and oil from a prepared
   life (Failure Rate and the scale s as set): the mean time to the first failure, partial failures and clean breaks. */
void phys_harness_life(float rpm, float oil_c, int nlife) {
    static Car t;
    float w = rpm / RAD_TO_RPM, fr, fh, rate;
    long partial = 0, breaks = 0, n, firsts = 0;
    double first = 0;
    memcpy(&t, &g_car, sizeof(t));
    t.ai_body = 0;
    fr = sim_exp2f((w - t.life_rpm[0]) * t.life_rpm[1]);
    fh = sim_exp2f((oil_c + KELVIN - t.life_oil[0]) * t.life_oil[1]);
    rate = 0.5f * (fr + fh);
    printf("  life at %.0f rpm, oil %.1f C: R0 %.1f rad/s 1/R1 %.5f, H0 %.2f K 1/H1 %.4f, avg %.0f var %.0f: f_r %.4g f_h %.4g rate %.4g, "
           "mean life %.0f s (%.1f min), / 5 %.0f s\n",
           rpm, oil_c, t.life_rpm[0], t.life_rpm[1], t.life_oil[0], t.life_oil[1], t.life_avg, t.life_var, fr, fh, rate,
           t.life_avg / rate, t.life_avg / rate / 60.0f, t.life_avg / rate / 5.0f);
    for (n = 0; n < nlife; n++) {
        double clock = 0;
        int k;
        failure_prep(&t);
        t.oil_temp = oil_c + KELVIN;
        memset(t.vel, 0, sizeof(t.vel));
        for (k = 0; k < 100000000 && !t.eng_full_off; k++) {
            int had = t.life_fx[0] != 0 || t.life_fx[1] != 0 || t.life_fx[2] != 0, why = t.dnf_reason;
            engine_life_after(&t, w, 1.0f / 360.0f);
            clock += 1.0 / 360.0;
            if (!why && t.dnf_reason) {
                first += clock;
                firsts++;
            }
            if (!had && !t.eng_full_off && (t.life_fx[0] != 0 || t.life_fx[1] != 0 || t.life_fx[2] != 0)) partial++;
            if (t.life == DBL_MAX) break;
        }
        if (t.eng_full_off) breaks++;
    }
    if (nlife > 0) printf("  %d lives: first failure after %.0f s on average, %ld partial failures, %ld clean breaks\n", nlife,
                          firsts ? first / (double)firsts : 0.0, partial, breaks);
}

/* The engine of the loaded player car after a hit that breaks it (spec 2.8): n hits from a fresh life, at the given speed
   and oil; how many give a partial failure first, and its misfire factor over 1 s. */
void phys_harness_life_hit(float rpm, float oil_c, int n) {
    static Car t;
    float w = rpm / RAD_TO_RPM;
    int i, partial = 0;
    for (i = 0; i < n; i++) {
        memcpy(&t, &g_car, sizeof(t));
        failure_prep(&t);
        t.ai_body = 0;
        t.oil_temp = oil_c + KELVIN;
        engine_hit(&t);
        engine_life_after(&t, w, 1.0f / 360.0f);
        if (!t.eng_full_off) partial++;
        if (i == 0 || (i < 40 && !t.eng_full_off && t.life_sev > 0)) {
            float lim = t.rev_limit / RAD_TO_RPM, lo = 1, sum = 0;
            int k;
            for (k = 0; k < 360; k++) {
                float m = misfire_table((double)(k / 360.0f) / (double)lim * (double)w * 11.5), f = 1.0f - t.life_sev * m * m;
                lo = sim_fminf(lo, f);
                sum += f;
            }
            printf("  hit %d: %s, life %.1f s, severity %.3f, effects %.2f %.2f %.2f, throttle factor over 1 s: mean %.3f min %.3f\n", i,
                   t.eng_full_off ? "clean break" : "partial failure", t.life, t.life_sev, t.life_fx[0], t.life_fx[1], t.life_fx[2],
                   sum / 360.0f, lo);
        }
    }
    printf("  %d hits: %d partial failures (%.1f %%)\n", n, partial, 100.0f * partial / (float)n);
}

/* A straight braking as in spec 8.3: full pedal, brake-limited (no lock, no ABS), the setup's fuel, no aero or rolling,
   steps of 1/360 s, every disc starting at t0 (deg C), air and track at 20 C (the discs in kelvins). */
void phys_harness_brake_run(float v0_kmh, float v1_kmh, float t0) {
    static Car t;
    float v = v0_kmh / 3.6f, h = 1 / 360.0f, time = 0, rate0 = -1;
    int i;
    memcpy(&t, &g_car, sizeof(t));
    for (i = 0; i < 4; i++) {
        t.w[i].brake_temp = t0 + PL_KELVIN;
        t.w[i].brake_cu = brake_fade(&t.w[i], t.w[i].brake_temp) * t.w[i].pl_brake_max;
    }
    while (v > v1_kmh / 3.6f && time < 60) {
        float decel = 0;
        for (i = 0; i < 4; i++) {
            Wheel *w = &t.w[i];
            float cap = w->pl_brake_u * w->brake_cu, wo = v / w->roll_radius, t_before = w->brake_temp;
            decel += cap / w->roll_radius;
            brake_disc(w, wo * cap, v, PR(20.0) + PL_KELVIN, h);
            if (i == 0 && rate0 < 0) rate0 = (w->brake_temp - t_before) / h;
        }
        v -= decel / t.mass * h;
        time += h;
    }
    printf("  braking %.0f -> %.0f km/h from %.0f C (%.1f kg): %.2f s, front %.0f C, rear %.0f C, first front rate %.0f K/s\n", v0_kmh, v1_kmh, t0,
           t.mass, time, t.w[0].brake_temp - PL_KELVIN, t.w[2].brake_temp - PL_KELVIN, rate0);
}
#endif
#ifdef PHYS_HARNESS
int g_coll_print;
void phys_harness_coll_print(int on) {
    const Car *c = &g_car;
    int k;
    g_coll_print = on;
    if (on != 2) return;
    /* The feelers of the pass: relative to the CG, and above the reference plane / ground at the static pose. */
    printf("feelers: cg (%.3f %.3f %.3f) car space, reference plane y %.3f at mid-wheelbase, R_max %.3f\n", c->cg[0], c->cg[1], c->cg[2],
           0.5f * (c->pa.mf[1] + c->pa.mr[1]), c->pf_rmax);
    for (k = 0; k < FEELER_MAX; k++) {
        if (!(c->pf_on >> k & 1)) continue;
        printf("  feeler %2d (%+.3f %+.3f %+.3f) from the CG, %.3f m above the plane\n", k, c->pf[k][0], c->pf[k][1], c->pf[k][2],
               c->pf[k][1] + c->cg[1] - 0.5f * (c->pa.mf[1] + c->pa.mr[1]));
    }
}
#endif

#ifdef PHYS_HARNESS
/* The placement's control values (spec_multicorps 15) and the solver's shape, for the loaded car. */
void phys_harness_mb(void) {
    const MbCar *m = &g_mb;
    const MbSys *s = &m->s;
    const Car *c = &g_car;
    int i, k;
    if (!m->on) {
        printf("multibody: off\n");
        return;
    }
    printf("multibody: %d bodies, %d links, %d rows, %d nonzeros below the diagonal (fill %d), half band %d, %d + %d assembly pairs, "
           "unrolled solver %d\n", s->nb, s->nc, s->n, s->nnz, s->fill, s->band, s->npair, s->napair, s->unrolled_pattern);
    printf("  body mass %.2f kg, residual inertia %.1f %.1f %.1f%s, B (car space) %.4f %.4f %.4f, plane %.4f, CGHeight %.4f\n", m->mb_body,
           m->inertia[0], m->inertia[1], m->inertia[2], m->neg_inertia ? " (zero or negative inertia)" : "", m->bm[0], m->bm[1], m->bm[2],
           m->plane, m->cgh);
    printf("  base roll %.5f rad\n", m->base_roll);
    for (i = 0; i < 4; i++) {
        const MbBody *wb = &s->b[m->wheel[i]], *cb = &s->b[m->carrier[i]];
        const Leg *g = &c->w[i].leg;
        float a[3], cam, toe;
        mbr3(wb->r, a);
        /* In the body's axes at the static pose: camber < 0 with the top towards the car, toe in > 0. */
        {
            float side = (i & 1) ? -1.0f : 1.0f;
            cam = -side * sim_asinf(a[1]) * 180.0f / 3.14159265f;
            toe = side * sim_atan2f(-a[2], a[0]) * 180.0f / 3.14159265f;
        }
        printf("  wheel %d: W %.1f N  dp %.2f mm  centre / B %.4f %.4f %.4f  R %.4f  camber %+.3f deg  toe %+.4f deg  carrier %.2f kg\n", i,
               m->wload[i], m->dp[i] * 1000.0f, m->px[m->wheel[i]][0], m->px[m->wheel[i]][1], m->px[m->wheel[i]][2], m->wr[i], cam, toe,
               (float)cb->m);
        printf("    leg c %.5f k %.0f L %.5f L0 %.5f (x %.2f mm) xb %.2f xr %.2f mm  spin inertia %.3f\n", g->c, g->k, m->leg[i].lst,
               m->leg[i].l0, (m->leg[i].l0 - m->leg[i].lst) * 1000.0f, g->xb * 1000.0f, g->xr * 1000.0f, (float)wb->in[0]);
    }
    for (i = 0; i < 2; i++) {
        if (m->steer[i] < 0) continue;
        printf("  rack %d: rest x %.4f gain %.5f m\n", i, m->rack_x0[i], m->rack_g[i]);
    }
    printf("  rows:");
    for (k = 0; k < s->nc; k++) printf(" %d:%c%d", s->c[k].row, s->c[k].type == MB_BALL ? 'J' : s->c[k].type == MB_HINGE ? 'H' : 'B', k);
    printf("\n");
    for (k = 0; k < s->nc; k++) {
        const MbCon *q = &s->c[k];
        if (q->type == MB_BAR) {
            mbreal a[3], b[3];
            mb_to_world(s->b[q->p].r, q->lp, a);
            mb_to_world(s->b[q->n].r, q->ln, b);
            printf("    bar %2d (%d-%d) P %.4f %.4f %.4f  N %.4f %.4f %.4f  L %.4f\n", k, q->p, q->n, (float)(a[0] + s->b[q->p].x[0]),
                   (float)(a[1] + s->b[q->p].x[1]), (float)(a[2] + s->b[q->p].x[2]), (float)(b[0] + s->b[q->n].x[0]), (float)(b[1] + s->b[q->n].x[1]),
                   (float)(b[2] + s->b[q->n].x[2]), (float)q->len);
        }
    }
}

/* State of the bodies now (harness): each body's CG height and speed, each link's error. */
void phys_harness_mb_state(const char *tag) {
    const MbCar *m = &g_mb;
    const MbSys *s = &m->s;
    float worst = 0, orth = 0;
    int i, k, j;
    if (!m->on) return;
    for (k = 0; k < s->nc; k++) {
        const MbCon *q = &s->c[k];
        const MbBody *bp = &s->b[q->p], *bn = &s->b[q->n];
        mbreal a[3], b[3], d[3];
        float e;
        if (q->type == MB_HINGE) continue;
        mb_to_world(bp->r, q->lp, a);
        mb_to_world(bn->r, q->ln, b);
        for (j = 0; j < 3; j++) d[j] = (bp->x[j] + a[j]) - (bn->x[j] + b[j]);
        e = sqrtf((float)(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]));
        if (q->type == MB_BAR) e = fabsf(e - (float)q->len);
        if (e > worst) worst = e;
    }
    for (i = 0; i < s->nb; i++) {
        const mbreal *r = s->b[i].r;
        for (j = 0; j < 3; j++) {
            for (k = 0; k < 3; k++) {
                float d = (float)(r[3 * j] * r[3 * k] + r[3 * j + 1] * r[3 * k + 1] + r[3 * j + 2] * r[3 * k + 2]) - (j == k ? 1.0f : 0.0f);
                if (fabsf(d) > orth) orth = fabsf(d);
            }
        }
    }
    printf("%s worst link error %.3g m, |R^T R - I| %.3g, wheels y %.4f %.4f %.4f %.4f, body y %.4f, loads %.0f %.0f %.0f %.0f\n", tag, worst, orth,
           (float)s->b[m->wheel[0]].x[1], (float)s->b[m->wheel[1]].x[1], (float)s->b[m->wheel[2]].x[1], (float)s->b[m->wheel[3]].x[1],
           (float)s->b[m->body].x[1], g_car.w[0].load, g_car.w[1].load, g_car.w[2].load, g_car.w[3].load);
}

/* Motion ratios, camber gain, wheel rates and roll stiffness of the static pose (spec_multicorps 15.4). */
void phys_harness_mb_kin(void) {
    const MbCar *m = &g_mb;
    const Car *c = &g_car;
    double e = 1e-4, kroll[2] = {0, 0};
    int ax;
    if (!m->on) return;
    for (ax = 0; ax < 2; ax++) {
        int il = 2 * ax, ir = il + 1;
        double t = fabs((double)m->wc[il][0] - m->wc[ir][0]), K = c->bar_k[ax];
        if (m->carrier[il] == m->carrier[ir]) {
            /* The rigid axle: heave, one wheel, roll (wheels +-t/2 phi). */
            int w2[2] = {il, ir};
            double up[2] = {e, e}, dn[2] = {-e, -e}, lu[4], ld[4], rl[2], rr2[2];
            double phi = 1e-4, ru[2] = {0.5 * t * phi, -0.5 * t * phi}, rd[2] = {-0.5 * t * phi, 0.5 * t * phi};
            if (!kin_carrier(&g_car, m->carrier[il], w2, up, 2, lu, 0, 0) || !kin_carrier(&g_car, m->carrier[il], w2, dn, 2, ld, 0, 0)) continue;
            rl[0] = -(lu[il] - ld[il]) / (2 * e);
            rl[1] = -(lu[ir] - ld[ir]) / (2 * e);
            if (!kin_carrier(&g_car, m->carrier[il], w2, ru, 2, lu, 0, 0) || !kin_carrier(&g_car, m->carrier[il], w2, rd, 2, ld, 0, 0)) continue;
            rr2[0] = (lu[il] - ld[il]) / (2 * phi);
            rr2[1] = (lu[ir] - ld[ir]) / (2 * phi);
            kroll[ax] = c->w[il].leg.k * rr2[0] * rr2[0] + c->w[ir].leg.k * rr2[1] * rr2[1] + K * (rr2[1] - rr2[0]) * (rr2[1] - rr2[0]);
            printf("  axle %d: heave MR L %.4f R %.4f (MR/c %.4f %.4f), wheel rate %.0f %.0f N/m; roll dL/dphi L %.4f R %.4f m/rad (/(t/2) %.3f %.3f)\n", ax, rl[0],
                   rl[1], rl[0] / c->w[il].leg.c, rl[1] / c->w[ir].leg.c, c->w[il].leg.k * rl[0] * rl[0], c->w[ir].leg.k * rl[1] * rl[1], rr2[0], rr2[1],
                   fabs(rr2[0]) / (0.5 * t), fabs(rr2[1]) / (0.5 * t));
        } else {
            double mr[2], cam[2];
            int k2;
            for (k2 = 0; k2 < 2; k2++) {
                int w = il + k2;
                double lu[4], ld[4], au[4][3], ad[4][3], up = e, dn = -e;
                if (!kin_carrier(&g_car, m->carrier[w], &w, &up, 1, lu, au, 0) || !kin_carrier(&g_car, m->carrier[w], &w, &dn, 1, ld, ad, 0)) break;
                mr[k2] = -(lu[w] - ld[w]) / (2 * e);
                /* Negative camber gained in bump, degrees per cm (the top towards the car is negative camber). */
                cam[k2] = ((w & 1) ? -1.0 : 1.0) * (sim_asin(au[w][1]) - sim_asin(ad[w][1])) / (2 * e) * (180.0 / 3.14159265358979) / 100.0;
                printf("  wheel %d: kinematic MR %.4f (c %.5f, MR/c %.4f)  wheel rate %.0f N/m  camber %+.3f deg/cm\n", w, mr[k2], c->w[w].leg.c,
                       mr[k2] / c->w[w].leg.c, c->w[w].leg.k * mr[k2] * mr[k2], cam[k2]);
            }
            if (k2 < 2) continue;
            {
                double bar = (mr[0] + mr[1]) * 0.5 * t; /* squared as the compilers did with pow (bar, 2) */
                kroll[ax] = (c->w[il].leg.k * mr[0] * mr[0] + c->w[ir].leg.k * mr[1] * mr[1]) * (0.5 * t) * (0.5 * t) + K * (bar * bar);
            }
        }
        printf("  axle %d: bar K %.1f N/m on the legs, roll stiffness %.0f N m/rad\n", ax, K, kroll[ax]);
    }
    if (kroll[0] + kroll[1] > 0) printf("  roll stiffness front share %.3f\n", kroll[0] / (kroll[0] + kroll[1]));
}

/* The loaded car's multibody system (harness: mbgen, mbpat), 0 without one. */
const void *phys_harness_mb_sys(void) {
    return g_mb.on ? &g_mb.s : 0;
}

/* Its shape (harness inventory): bodies, links, rows, off-diagonal entries of L, fill, unrolled pattern (-1 none),
   vector form (0/1); all 0 without one. */
void phys_harness_mb_shape(int out[7]) {
    const MbSys *s = &g_mb.s;
    memset(out, 0, 7 * sizeof(int));
    if (!g_mb.on) return;
    out[0] = s->nb;
    out[1] = s->nc;
    out[2] = s->n;
    out[3] = s->nnz;
    out[4] = s->fill;
    out[5] = s->unrolled_pattern;
    out[6] = s->vec;
}

void phys_harness_mb_counts(unsigned *solves, unsigned *probes) {
    if (solves) *solves = g_mb.solves;
    if (probes) *probes = g_mb.probes;
}
#endif

#ifdef PHYS_HARNESS
void phys_harness_aids(PhysAidProbe *out) {
    if (out) *out = g_aprobe;
}
#endif

#ifdef PHYS_HARNESS
void phys_harness_velocity(float x, float y, float z) {
    g_car.vel[0] = x;
    g_car.vel[1] = y;
    g_car.vel[2] = z;
}

/* The gear put in at once, as if asked for and done: the player's input shaft is meshed with the wheels, and the
   shift's direction kept as the request would have set it (first from neutral: the auto clutch's progressive
   take-up). */
void phys_force_gear(int gear) {
    Car *c = &g_car;
    int old = c->gear;
    c->gear = c->shift_target = gear;
    if (!c->ai_body) {
        Trans *t = &c->t;
        preal q;
        pl_take(c);
        q = trans_q(c);
        t->dir = 0;
        t->timer = 0;
        if (gear == -1 || gear > old) t->dir_copy = 1;
        else if (gear < old) t->dir_copy = -1;
        if (q != 0) t->ws = q * driven_sum(c);
    }
}

/* The player's transmission as prepared (spec_transmission_joueur 8): constants, automatic box speeds, losses, inertia
   at the axle, the auto clutch's take-up. */
void phys_harness_trans_info(void) {
    const Car *c = &g_car;
    const Trans *t = &c->t;
    preal r = c->w[2].driven ? c->w[2].roll_radius : c->w[0].roll_radius, iw = 0, idle0 = c->idle_lo / RAD_TO_RPM;
    preal top = (c->rev_limit + PR(0.5) * c->rev_logic) / RAD_TO_RPM - idle0;
    static const preal rpms[4] = {3000, 5000, 7000, 9000};
    int g, i;
    for (i = 0; i < 4; i++) iw += c->w[i].driven ? c->w[i].spin_inertia : 0;
    printf("trans: ClutchTorque %.2f ClutchInertia %.5f ClutchFriction %.3f BaulkTorque %.2f EngineInertia %.5f ClutchEngageRate %.3f"
           "  missing bits %d\n", t->clutch_max, t->i_s, t->friction, t->baulk, c->engine_inertia, t->engage, t->miss);
    printf("  SemiAutomatic %d AllowManualOverride %d  delays %.4f / %.4f s  clutch times %.4f / %.4f s  lift %.3f blip %.3f  grip %.3f / %.3f\n",
           t->semi, t->manual_ok, t->delay[0], t->delay[1], t->ctime[0], t->ctime[1], t->lift, t->blip, t->up_grip, t->down_grip);
    printf("  limiter %.1f rpm logic %.1f  idle %.1f / %.1f rpm  oval %d  U %.2f rad/s (%.0f rpm)\n", c->rev_limit, c->rev_logic, c->idle_lo,
           c->idle_hi, g_track_oval, t->up_w, t->up_w * RAD_TO_RPM);
    printf("  differential: P %.2f N m/(rad/s)  DiffPower %.4f  DiffCoast %.4f  DiffPreload %.2f N m  driven %d four %d\n", t->pump, t->power,
           t->coast, t->preload, c->driven_count, c->four_wheel);
    printf("  shaft friction %.3f N m in gear, %.3f in neutral\n", t->friction, PR(0.35) * t->friction);
    for (g = -1; g <= c->gear_count; g++) {
        preal rho = trans_ratio(&g_car, g);
        if (g == 0) continue;
        printf("  gear %2d  ratio %8.4f  D_g %7.1f rad/s (%5.0f rpm)  friction at the ground %6.1f N  inertia at the axle %6.2f kg m2 (%5.0f kg)\n",
               g, rho, g >= 2 ? t->down_w[g <= PHYS_GEARS_MAX ? g : PHYS_GEARS_MAX] : PR(0.0), g >= 2 ? t->down_w[g <= PHYS_GEARS_MAX ? g : PHYS_GEARS_MAX] * RAD_TO_RPM : PR(0.0),
               r > 0 ? t->friction * PR_FABS(rho) / r : PR(0.0), (c->engine_inertia + t->i_s) * rho * rho + iw,
               r > 0 ? ((c->engine_inertia + t->i_s) * rho * rho + iw) / (r * r) : PR(0.0));
    }
    for (i = 0; i < 4; i++) {
        preal w = rpms[i] / RAD_TO_RPM, f = top > 0 ? (w - idle0) / top : 0;
        printf("  take-up at %.0f rpm: factor %.4f  dc/dt %.4f /s  per step %.6f\n", rpms[i], f, -t->engage * f, -t->engage * f / PR(360.0));
    }
}

/* The oval flag of the player's automatic downshift points, with the setup applied again. */
void phys_harness_trans_oval(int oval) {
    g_track_oval = oval != 0;
    trans_setup(&g_car);
}

/* The differential's locking torque per wheel for a last-segment A, a speed difference delta (left - right, no tyre
   torque) over a stage a, the driven wheels' inertias. */
float phys_harness_trans_diff(float axle, float delta, float a) {
    Trans t = g_car.t;
    int l = g_car.w[0].driven ? 0 : 2;
    t.axle = axle;
    return diff_half(&t, a, delta, 0, 0, 0, g_car.w[l].spin_inertia, g_car.w[l + 1].spin_inertia);
}

/* The four-wheel drive's law (spec_annexes_physique 5.6): torque A of the last segment, speed differences of the centre
   (front minus rear), front and rear axles (left minus right) as the locks predict them at mid-stage after the split,
   stage a (s), handbrake hb, inertia 1 kg m2 on every wheel, no tyre torque: the split per wheel and L of the three
   differentials. */
/* Boost and ram (spec_annexes_physique 3.8) at rpm and an intake speed (km/h): the full-throttle torque factor and the
   power term at boost steps 0, 1 and 9, the ram's, the limiter, fuel and life factors. */
void phys_harness_boost(float rpm, float ram_kmh) {
    static Car t;
    preal w = rpm / RAD_TO_RPM, vr = ram_kmh / PR(3.6), t0, d, base;
    int b;
    static const int steps[3] = {0, 1, 9};
    memcpy(&t, &g_car, sizeof(t));
    t.ram_speed = 0;
    t.boost_step = 0;
    engine_parts(&t, w, &t0, &d);
    base = t0 + d;
    printf("  boost: BoostPower %.4e N m per rad/s, BoostTorque %.4f, BoostEffects %.1f rpm %.4f %.4f, RamEffects %.2e %.3e %.2e %.2e, step of the setup %.0f\n",
           t.boost_power, t.boost_torque, t.boost_effects[0], t.boost_effects[1], t.boost_effects[2], t.ram_effects[0], t.ram_effects[1],
           t.ram_effects[2], t.ram_effects[3], g_car.boost_step);
    for (b = 0; b < 3; b++) {
        t.boost_step = (preal)steps[b];
        engine_parts(&t, w, &t0, &d);
        printf("  boost %d at %.0f rpm: full %.2f N m (base %.2f): factor %.4f, power term %+.2f N m, limiter %+.0f rpm, fuel x %.4f, life x %.4f\n",
               steps[b], rpm, t0 + d, base, PR(1.0) + t.boost_step * t.boost_torque, w * t.boost_step * t.boost_power,
               t.boost_step * t.boost_effects[0], PR(1.0) + t.boost_step * t.boost_effects[1], PR(1.0) + t.boost_step * t.boost_effects[2]);
    }
    t.boost_step = 0;
    t.ram_speed = vr;
    engine_parts(&t, w, &t0, &d);
    printf("  ram at %.0f km/h (%.2f m/s), %.0f rpm: full %.2f N m: factor %.5f, term %+.3f N m, fuel x %.5f, life x %.5f\n", ram_kmh, vr, rpm,
           t0 + d, PR(1.0) + vr * t.ram_effects[0], w * PR(0.125) * vr * t.ram_effects[1], PR(1.0) + vr * t.ram_effects[2], PR(1.0) + vr * t.ram_effects[3]);
}

/* The launch control of the loaded car at rest as placed (spec_annexes_physique 3.8): rho_1, ClutchTorque, each driven
   wheel's r - d, load and Fmax of the last evaluation, S, the clutch c, its capacity and the torque at the wheels; the
   throttle window at some speeds. */
void phys_harness_launch(void) {
    const Car *c = &g_car;
    preal r1 = trans_ratio(&g_car, 1), sum = 0, cc;
    static const preal rpm[4] = {7800, 9400, 10500, 11000};
    int i;
    printf("  launch: efficiency %.3f variables %d window %.0f..%.0f rpm, rho_1 %.3f, ClutchTorque %.0f, fuel %.1f L\n", c->lc_eff, c->lc_vars,
           c->lc_lo * RAD_TO_RPM, c->lc_hi * RAD_TO_RPM, r1, c->t.clutch_max, c->pl_fuel);
    for (i = 0; i < 4; i++) {
        const Wheel *w = &c->w[i];
        if (!w->driven) continue;
        printf("    wheel %d: r %.4f d %.4f r - d %.4f Fz %.0f N Fmax %.0f N\n", i, w->roll_radius, w->t_d, w->roll_radius - w->t_d, w->t_fz, w->fmax);
        sum += (w->roll_radius - w->t_d) * w->fmax;
    }
    cc = PR_FMIN(PR(1.0), PR_FMAX(PR(0.0), PR(1.0) - sum * c->lc_eff / (r1 * c->t.clutch_max)));
    printf("  S %.0f N m, c %.4f, capacity %.1f N m, at the wheels %.0f N m\n", sum, cc, (PR(1.0) - cc) * c->t.clutch_max,
           (PR(1.0) - cc) * c->t.clutch_max * r1);
    printf("  window:");
    for (i = 0; i < 4; i++) {
        preal we = rpm[i] / RAD_TO_RPM, g = PR(1.0);
        if (we >= c->lc_hi) g = 0;
        else if (we > c->lc_lo) g = PR_FMIN(g, (c->lc_hi - we) / (c->lc_hi - c->lc_lo));
        printf("  %.0f rpm %.3f", rpm[i], g);
    }
    printf("\n");
}

void phys_harness_trans_4wd(float axle, float dc, float df, float dr, float a, float hb) {
    Trans t = g_car.t;
    preal w[4], tau[4] = {0, 0, 0, 0}, ia[4] = {1, 1, 1, 1}, L[3];
    t.axle = axle;
    w[0] = PR(0.5) * dc + PR(0.5) * df;
    w[1] = PR(0.5) * dc - PR(0.5) * df;
    w[2] = -PR(0.5) * dc + PR(0.5) * dr;
    w[3] = -PR(0.5) * dc - PR(0.5) * dr;
    {
        /* The speeds given as the mid-stage differences the locks see after the split. */
        preal sh = PR(0.5) * a * (t.split - PR(0.5)) * axle * PR(0.5);
        int i;
        for (i = 0; i < 4; i++) w[i] += i < 2 ? sh : -sh;
    }
    diff_4wd(&t, a, w, tau, ia, hb, L);
    printf("4wd: P %.1f power %.2f coast %.2f preload %.1f s_R %.3f R %.3f effects pump %.2f %.2f %.2f power %.2f %.2f %.2f; A %.0f d %.3f %.3f %.3f a %.6f hb %.3f"
           " -> split %.2f per wheel, L centre %.2f (%.2f per wheel) front %.2f (%.2f) rear %.2f (%.2f)\n",
           t.pump, t.power, t.coast, t.preload, t.split, t.hb_release, t.e4[0][0], t.e4[0][1], t.e4[0][2], t.e4[1][0], t.e4[1][1],
           t.e4[1][2], axle, dc, df, dr, a, hb, (t.split - PR(0.5)) * axle * PR(0.5), L[0], PR(0.25) * L[0], L[1], PR(0.5) * L[1], L[2], PR(0.5) * L[2]);
}

/* Wheels held (spec 8.4): the driven wheels turn at a fixed speed (no tyre, no brake, inertia 1e30), the gear `from`
   meshed and the clutch stuck at engine speed we0; at step 1 the request of `to` (origin 0: one sequential step, 1:
   direct), the driver's pedal held. Each step as the integrator does it: stage 1 over h/2, the engine and shaft
   speeds restored, stage 2 over h. Every step until `steps`: the gear, the timer, c, c_s, the throttle, the engine
   torque, the speeds and the locks; then the steps in neutral, the speeds when the gear went in, when the clutch and
   the gear locked in stage 2 (from the request step's start) and the step the shift ended. */
void phys_harness_trans_held(int from, int to, float we0, int origin, float driver, int steps) {
    Car *c = &g_car;
    Trans *t = &c->t;
    const preal h = PR(1.0) / PR(360.0);
    preal wheel = we0 / trans_ratio(&g_car, from), lock_c = -1, lock_b = -1, in_we = 0, in_ws = 0, in_t = -1;
    int shift_mode, k, i, neutral = 0, end = -1, started = 0;
    aids_read(0);
    aids_pass(0);
    shift_mode = g_call_shift_mode;
    for (i = 0; i < 4; i++) c->w[i].pl_omega = c->w[i].driven ? wheel : 0;
    c->gear = c->shift_target = from;
    t->dir = t->dir_copy = 0;
    t->timer = 0;
    t->ws = trans_q(c) * driven_sum(c);
    c->pl_eng_omega = t->ws;
    t->c = t->cs = 0;
    t->last_type = 6;
    t->axle = 0;
    c->ignition = 1;
    c->starter_t = 0;
    c->dmg.engine_dead = 0;
    if (c->pl_fuel < PR(10.0)) c->pl_fuel = PR(10.0);
    printf("held: gear %d -> %d (origin %d) at %.2f rad/s (%.0f rpm), wheels %.4f rad/s, r* %.2f rad/s (%.0f rpm), pedal %.2f, Shift Mode %d,"
           " auto clutch %d, lift/blip %d\n", from, to, origin, we0, we0 * RAD_TO_RPM, wheel, wheel * trans_ratio(&g_car, to), wheel * trans_ratio(&g_car, to) * RAD_TO_RPM,
           driver, shift_mode, g_call_auto_clutch, g_call_liftblip);
    for (k = 1; k <= steps; k++) {
        PhysInput req;
        TransIn ti;
        TransOut to_w;
        preal g, we = c->pl_eng_omega, ws = t->ws;
        memset(&req, 0, sizeof(req));
        req.select_gear = PHYS_NO_GEAR;
        if (origin == 1) req.select_gear = to;
        else req.shift = to > from ? 1 : -1;
        g = trans_controls(c, k == 1 ? &req : 0, driver, driver, h, driver, 0);
        c->gamma = throttle_chain(c, g, h);
        for (i = 0; i < 4; i++) {
            ti.tau[i] = 0;
            ti.ia[i] = PR(1.0e30);
            ti.tb[i] = 0;
        }
        if (c->gear == 0) neutral = k;
        if (c->gear != 0 && in_t < 0 && k > 1) {
            in_t = (preal)(k - 1) * h;
            in_we = we;
            in_ws = ws;
        }
        we = c->pl_eng_omega;
        ws = t->ws;
        ti.te = engine_torque(c, c->pl_eng_omega, c->gamma);
        ti.fr = trans_friction(c);
        trans_pass(c, PR(0.5) * h, &ti, &to_w);
        c->pl_eng_omega = we;
        t->ws = ws;
        for (i = 0; i < 4; i++) c->w[i].pl_omega = c->w[i].driven ? wheel : 0;
        ti.te = engine_torque(c, c->pl_eng_omega, c->gamma);
        ti.fr = trans_friction(c);
        trans_pass(c, h, &ti, &to_w);
        for (i = 0; i < 4; i++) c->w[i].pl_omega = c->w[i].driven ? wheel : 0;
        if (to_w.lock_t[0] >= 0 && lock_c < 0) lock_c = (preal)(k - 1) * h + to_w.lock_t[0];
        if (to_w.lock_t[1] >= 0 && lock_b < 0) lock_b = (preal)(k - 1) * h + to_w.lock_t[1];
        if (t->dir != 0) started = 1;
        if (started && t->dir == 0 && end < 0) end = k;
        printf("  step %3d t %.4f  gear %2d/%2d dir %+d timer %+.5f  c %.4f c_s %.4f  throttle %.3f  T_e %8.2f  T_g %8.2f  w_e %8.2f  w_s %8.2f"
               "  clutch %d box %d\n", k, (preal)k * h, c->gear, c->shift_target, t->dir, t->timer, t->c, t->cs, c->gamma, ti.te, t->tg, c->pl_eng_omega,
               t->ws, c->pl_eng_omega == t->ws, trans_meshed(c));
        if (end > 0 && k >= end + 2) break;
    }
    printf("held result: %d steps in neutral; gear in at %.4f s with w_e %.2f w_s %.2f; clutch locked at %.4f s, gear meshed at %.4f s;"
           " shift over at step %d\n", neutral, in_t, in_we, in_ws, lock_c, lock_b, end);
}

/* The player's transmission state: shaft speed, clutch command, c_s, direction, timer, gear meshed, gear engaged,
   gear asked for, T_g, A, engine speed, clutch stuck; then the counts since the start: wheels and clutch released,
   events, passes. */
void phys_harness_trans_state(float out[16]) {
    const Car *c = &g_car;
    out[12] = (preal)g_trans_count[0];
    out[13] = (preal)g_trans_count[1];
    out[14] = (preal)g_trans_count[2];
    out[15] = (preal)g_trans_count[3];
    out[0] = c->t.ws;
    out[1] = c->t.c;
    out[2] = c->t.cs;
    out[3] = (preal)c->t.dir;
    out[4] = c->t.timer;
    out[5] = (preal)trans_meshed(c);
    out[6] = (preal)c->gear;
    out[7] = (preal)c->shift_target;
    out[8] = c->t.tg;
    out[9] = c->t.axle;
    out[10] = c->pl_eng_omega;
    out[11] = (preal)(c->pl_eng_omega == c->t.ws);
}

/* Wheels rolling at the body's forward speed. */
void phys_harness_roll_wheels(void) {
    float v = -sim_dot3(g_car.rot + 6, g_car.vel);
    int i;
    for (i = 0; i < 4; i++) {
        Wheel *w = &g_car.w[i];
        w->omega = v / (w->ai_radius > 0.05f ? w->ai_radius : w->roll_radius);
    }
}

/* The player's aero as prepared (spec_aero_joueur 13): reference plane, centres, points, coefficients. */
void phys_harness_aero_info(void) {
    const Car *c = &g_car;
    const PlayerAero *a = &c->pa;
    int j, e;
    printf("aero: mid front axle (%.4f %.4f %.4f) rear (%.4f %.4f %.4f) wheelbase %.4f  cg (%.4f %.4f %.4f)\n", a->pl_mf[0], a->pl_mf[1],
           a->pl_mf[2], a->pl_mr[0], a->pl_mr[1], a->pl_mr[2], a->pl_mr[2] - a->pl_mf[2], c->cg[0], c->cg[1], c->cg[2]);
    printf("  body: Fore.y %.5f T0 %.5f +%.4f avg +%.4f |diff|  max h %.3f  draft %.2f  rot %.3f %.3f %.3f  at (%.3f %.3f %.3f)\n",
           c->aero[0].pl_lift, c->aero[0].pl_drag, c->pl_drag_height_avg, c->pl_drag_height_diff, c->body_max_height, a->body.draft, a->body.rot[0],
           a->body.rot[1], a->body.rot[2], a->body.at[0], a->body.at[1], a->body.at[2]);
    for (e = 0; e < 2; e++) {
        const AeroTable *t = &a->wing[e];
        printf("  %s wing: on %d  C_L %.5f C_D %.5f  draft %.2f  S %.3f peak %.2f deg M %.3f  rot %.3f %.3f %.3f  Fore.x %.3f  at (%.3f %.3f %.3f)\n",
               e ? "rear" : "front", t->on, c->aero[1 + e].pl_lift, c->aero[1 + e].pl_drag, t->draft, t->yaw.side,
               t->yaw.peak2 * 0.5f * 180.0f / 3.14159265f, 1.0f + 2.0f * t->yaw.half, t->rot[0], t->rot[1], t->rot[2], t->pl_dir[5][0], t->at[0],
               t->at[1], t->at[2]);
    }
    printf("  front wing: LiftHeight %.3f MaxHeight %.3f\n", a->pl_fw_lift_height, a->fw_max_height);
    printf("  diffuser: on %d  B %.4f %.4f %.4f  F_H %.4f  R %.4f %.4f %.4f  L %.4f %.4g %.4g  S0 %.3f  g = %.4f + %.4f h + %.4f h2  draft %.2f"
           "  S %.3f peak %.2f deg M %.3f  at (%.3f %.3f %.3f)\n",
           a->diff_on, a->pl_diff_base[0], a->pl_diff_base[1], a->pl_diff_base[2], a->pl_diff_front, a->pl_diff_rake[0], a->pl_diff_rake[1],
           a->pl_diff_rake[2], a->pl_diff_lim[0], a->pl_diff_lim[1], a->pl_diff_lim[2], a->diff_s0, a->diff_a[0], a->diff_a[1], a->diff_a[2], a->diff_draft,
           a->diff_yaw.side, a->diff_yaw.peak2 * 0.5f * 180.0f / 3.14159265f, 1.0f + 2.0f * a->diff_yaw.half, a->diff_at[0], a->diff_at[1],
           a->diff_at[2]);
    for (e = 0; e < 2; e++) {
        printf("  %s fender: on %d  flare %.5f m  C_L %.6f C_D %.6f  draft %.2f  S %.3f  at (%.3f %.3f %.3f)\n", e ? "right" : "left",
               a->fender_on[e], a->fender_flare[e], a->pl_fender_lift[e], a->pl_fender_drag[e], a->fender_draft[e], a->fender_yaw[e].side,
               a->fender_at[e][0], a->fender_at[e][1], a->fender_at[e][2]);
    }
    printf("  intake at (%.3f %.3f %.3f) draft %.2f  DraftBalanceMult %.2f  UndertrayParams %.0f %.0f %.2f\n", a->ram_at[0], a->ram_at[1],
           a->ram_at[2], a->pl_ram_draft, a->draft_balance, a->ut_k, a->ut_c, a->ut_mu);
    for (j = 0; j < BODY_POINTS; j++) {
        printf("  point %2d (%.4f %.4f %.4f) from the middle of the wheelbase (%.4f %.4f %.4f)  same %d count %d\n", j, a->pl_pt[j][0],
               a->pl_pt[j][1], a->pl_pt[j][2], a->pl_pt[j][0] - PR(0.5) * (a->pl_mf[0] + a->pl_mr[0]),
               a->pl_pt[j][1] - PR(0.5) * (a->pl_mf[1] + a->pl_mr[1]), a->pl_pt[j][2] - PR(0.5) * (a->pl_mf[2] + a->pl_mr[2]), a->same[j],
               a->count[j]);
    }
}

static void aero_print(const Car *c, const AeroOut *o, float v) {
    static const char *const name[6] = {"body", "diffuser", "left fender", "right fender", "front wing", "rear wing"};
    const PlayerAero *a = &c->pa;
    const preal *at[6] = {a->body.at, a->diff_at, a->fender_at[0], a->fender_at[1], a->wing[0].at, a->wing[1].at};
    float lift = 0, front = 0, wb = a->pl_mr[2] - a->pl_mf[2];
    int e;
    printf("    v %.0f: C_L,FW %.4f  body drag %.5f  diffuser C %.5f  intake %.2f m/s\n", v, o->cl_fw, o->body_drag, o->diff_c, o->ram);
    for (e = 0; e < 6; e++) {
        if (o->f[e][0] == 0 && o->f[e][1] == 0 && o->f[e][2] == 0) continue;
        printf("      %-12s lift %9.1f  drag %8.1f  side %7.2f  yaw f %.4f\n", name[e], o->f[e][1], o->f[e][2], o->f[e][0], o->yaw[e]);
        lift += o->f[e][1];
        front += o->f[e][1] * (a->pl_mr[2] - at[e][2]) / wb;
    }
    printf("      vertical %.1f N, %.1f %% on the front axle\n", lift, lift != 0 ? 100.0f * front / lift : 0);
}

/* The element laws from given heights (h_F, h_R held, h4 raw, h_FW held) at speed v and yaw psi (deg), the car
   level at the origin, air straight along the body's axes. */
void phys_harness_aero_direct(float hf, float hr, float h4, float hfw, float v, float yaw_deg) {
    Car *c = &g_car;
    preal u[3], cgw[3], f[3] = {0, 0, 0}, t[3] = {0, 0, 0}, psi = yaw_deg * PR(3.14159265) / PR(180.0);
    AeroOut o;
    int k;
    memset(c->pl_rot, 0, sizeof(c->pl_rot));
    c->pl_rot[0] = c->pl_rot[4] = c->pl_rot[8] = PR(1.0);
    memset(c->pl_pos, 0, sizeof(c->pl_pos));
    memset(c->pl_avel, 0, sizeof(c->pl_avel));
    u[0] = -v * PR_SIN(psi);
    u[1] = 0;
    u[2] = -v * PR_COS(psi);
    PTO_WORLD(c->pl_rot, u, c->pl_vel);
    PTO_WORLD(c->pl_rot, c->pl_cg, cgw);
    for (k = 0; k < 3; k++) cgw[k] += c->pl_pos[k];
    aero_forces(c, cgw, hf, hr, h4, hfw, f, t, &o);
    printf("  heights F %.5f R %.5f h4 %.5f FW %.4f  yaw %.1f deg\n", hf, hr, h4, hfw, yaw_deg);
    aero_print(c, &o, v);
}

/* Any local air speed u and rotation w (car axes), heights as above: forces and the total torque in car axes. */
void phys_harness_aero_motion(const float u[3], const float w[3], float hf, float hr, float h4, float hfw) {
    Car *c = &g_car;
    preal cgw[3], f[3] = {0, 0, 0}, t[3] = {0, 0, 0}, tl[3], fl[3];
    AeroOut o;
    int k;
    memset(c->pl_rot, 0, sizeof(c->pl_rot));
    c->pl_rot[0] = c->pl_rot[4] = c->pl_rot[8] = PR(1.0);
    memset(c->pl_pos, 0, sizeof(c->pl_pos));
    PTO_WORLD(c->pl_rot, u, c->pl_vel);
    PTO_WORLD(c->pl_rot, w, c->pl_avel);
    PTO_WORLD(c->pl_rot, c->pl_cg, cgw);
    for (k = 0; k < 3; k++) cgw[k] += c->pl_pos[k];
    /* The velocity is the CG's: the points add w x r. */
    aero_forces(c, cgw, hf, hr, h4, hfw, f, t, &o);
    for (k = 0; k < 3; k++) {
        fl[k] = PDOT3(c->pl_rot + 3 * k, f);
        tl[k] = PDOT3(c->pl_rot + 3 * k, t);
    }
    printf("  u (%.2f %.2f %.2f) w (%.2f %.2f %.2f): force (%.4f %.4f %.4f) torque (%.4f %.4f %.4f)\n", u[0], u[1], u[2], w[0], w[1], w[2],
           fl[0], fl[1], fl[2], tl[0], tl[1], tl[2]);
    for (k = 0; k < 6; k++) {
        if (o.f[k][0] != 0 || o.f[k][1] != 0 || o.f[k][2] != 0) {
            printf("    element %d force (%.4f %.4f %.4f)\n", k, o.f[k][0], o.f[k][1], o.f[k][2]);
        }
    }
}

/* The car posed over flat ground with its reference plane rh_f above it under the front axle and rh_r under the rear
   (pitch only), the air along the body's axis turned by psi (deg): measured heights, then the elements. */
void phys_harness_aero_pose(float rh_f, float rh_r, float v, float yaw_deg) {
    Car *c = &g_car;
    PlayerAero *a = &c->pa;
    preal dy = a->pl_mr[1] - a->pl_mf[1], dz = a->pl_mr[2] - a->pl_mf[2], rho = PR_SQRT(dy * dy + dz * dz), th, ct, st, cgw[3], u[3];
    preal f[3] = {0, 0, 0}, t[3] = {0, 0, 0}, psi = yaw_deg * PR(3.14159265) / PR(180.0);
    AeroOut o;
    int k;
    /* world y of a car-space point: pos_y + y cos(th) - z sin(th); the two axle points at rh_f and rh_r. */
    th = PR_ACOS((rh_r - rh_f) / rho) - PR_ATAN2(dz, dy);
    ct = PR_COS(th);
    st = PR_SIN(th);
    memset(c->pl_rot, 0, sizeof(c->pl_rot));
    c->pl_rot[0] = PR(1.0);
    c->pl_rot[4] = ct;
    c->pl_rot[5] = st;
    c->pl_rot[7] = -st;
    c->pl_rot[8] = ct;
    c->pl_pos[0] = c->pl_pos[2] = 0;
    c->pl_pos[1] = rh_f - (a->pl_mf[1] * ct - a->pl_mf[2] * st);
    memset(c->pl_avel, 0, sizeof(c->pl_avel));
    u[0] = -v * PR_SIN(psi);
    u[1] = 0;
    u[2] = -v * PR_COS(psi);
    PTO_WORLD(c->pl_rot, u, c->pl_vel);
    aero_heights(c);
    PTO_WORLD(c->pl_rot, c->pl_cg, cgw);
    for (k = 0; k < 3; k++) cgw[k] += c->pl_pos[k];
    player_aero(c, cgw, f, t, &o);
    printf("  pose RH_F %.4f RH_R %.4f (pitch %.4f deg): points 0-3 %.5f %.5f %.5f %.5f  h_F %.5f h_R %.5f h4 %.5f  h_FW %.5f\n", rh_f,
           rh_r, th * PR(180.0) / PR(3.14159265), a->h[0], a->h[1], a->h[2], a->h[3], PR_FMIN(PR_FMAX(PR(0.5) * (a->h[0] + a->h[1]), 0), c->body_max_height),
           PR_FMIN(PR_FMAX(PR(0.5) * (a->h[2] + a->h[3]), 0), c->body_max_height), PR(0.25) * (a->h[0] + a->h[1] + a->h[2] + a->h[3]), a->h_fw);
    aero_print(c, &o, v);
}

/* Heights now: points 0-3, the lowest point, the front wing, the intake speed. */
void phys_harness_aero_state(void) {
    const PlayerAero *a = &g_car.pa;
    float lo = 1e9f;
    int j, at = 0;
    for (j = 0; j < BODY_POINTS; j++) {
        if (a->h[j] < lo) {
            lo = a->h[j];
            at = j;
        }
    }
    printf("    points 0-3 %.4f %.4f %.4f %.4f  lowest %d at %.4f  h_FW %.4f  intake %.1f m/s\n", a->h[0], a->h[1], a->h[2], a->h[3], at, lo,
           a->h_fw, g_car.ram_speed);
}

/* The reference plane at rest: heights of the middles of the axles over the ground (flat, y = 0) against the
   setup's ride heights. */
void phys_harness_aero_rest(void) {
    const Car *c = &g_car;
    const PlayerAero *a = &c->pa;
    preal pf[3], pr[3];
    int k;
    PTO_WORLD(c->pl_rot, a->pl_mf, pf);
    PTO_WORLD(c->pl_rot, a->pl_mr, pr);
    for (k = 0; k < 3; k++) {
        pf[k] += c->pl_pos[k];
        pr[k] += c->pl_pos[k];
    }
    printf("  at rest: plane over the ground front %.5f rear %.5f  setup ride heights %.5f %.5f  wheel x %.4f %.4f %.4f %.4f  points 0-3 %.4f %.4f %.4f %.4f\n",
           pf[1], pr[1], 0.5f * (c->w[0].ride_height + c->w[1].ride_height), 0.5f * (c->w[2].ride_height + c->w[3].ride_height), c->w[0].x,
           c->w[1].x, c->w[2].x, c->w[3].x, a->h[0], a->h[1], a->h[2], a->h[3]);
}

/* The weather's laws in the physics (spec_annexes_physique 6.5, 6.6, 6.10): the wetness of each wheel at the last
   evaluation; a wheel's wetness set by hand (tyre tests); the four tyres' dry and wet grips set by hand (lateral and
   longitudinal) with the car's wet / dry ratio again; the ground's grip of a material; the lateral table read at d;
   the car's wet / dry ratio. */
void phys_harness_wheel_wet(float out[4]) {
    int i;
    for (i = 0; i < 4; i++) out[i] = g_car.w[i].wet;
}

void phys_harness_set_wet(int i, float w) {
    g_car.w[i].wet = w;
}

void phys_harness_tyre_grip(float dry, float wet) {
    int i;
    for (i = 0; i < 4; i++) {
        g_car.tyre[i].grip_lat = g_car.tyre[i].grip_long = dry;
        g_car.tyre[i].wet_lat = g_car.tyre[i].wet_long = wet;
        PR_PL(g_car.tyre[i].pl_grip_lat, dry);
        PR_PL(g_car.tyre[i].pl_grip_long, dry);
        PR_PL(g_car.tyre[i].pl_wet_lat, wet);
        PR_PL(g_car.tyre[i].pl_wet_long, wet);
    }
    wet_ratio_set(&g_car);
}

float phys_harness_ground_grip(float dry, float wet, float w) {
    TrackTerrain t;
    memset(&t, 0, sizeof(t));
    t.dry = dry;
    t.wet = wet;
    return ground_grip(&t, w);
}

float phys_harness_wet_lookup(float d) {
    return wet_lookup(g_wx.lat, d);
}

float phys_harness_wet_ratio(void) {
    return g_car.wet_ratio;
}

/* n calls of the wheels' wetness on the placed car (its cost). */
void phys_harness_wet_bench(int n) {
    int i;
    for (i = 0; i < n; i++) wheel_wetness(&g_car);
}
#endif

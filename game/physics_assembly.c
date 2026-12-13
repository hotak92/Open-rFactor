/* SPDX-License-Identifier: MPL-2.0 */
/* Copyright (c) 2026 retromodding90 and the Open-rFactor contributors */
/* Building a car from its definition and its setup: the corners' geometry, the engine's torque table, the
   player's aero (spec_aero_joueur), the AI's aero and tank, and phys_apply_settings, which gives the car the
   values of its garage's settings. */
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

/* ---------- car assembly ---------- */

const char *const k_corner_sec[4] = {"FRONTLEFT", "FRONTRIGHT", "REARLEFT", "REARRIGHT"};

static float gear_from_list(int index, float fallback) {
    return index >= 0 && index < D->gear_list_count ? D->gear_list[index] : fallback;
}

static void geometry(void) {
    Car *c = &g_car;
    float track_f = hdv_f("SUSPENSION", "FrontWheelTrack", 0, 0);
    float track_r = hdv_f("SUSPENSION", "RearWheelTrack", 0, 0);
    float wheelbase = hdv_f("SUSPENSION", "LeftWheelBase", 0, 0);
    int align = (int)hdv_f("SUSPENSION", "AlignWheels", 0, 0);
    int i;
    for (i = 0; i < 4; i++) {
        Wheel *w = &c->w[i];
        float center[3], radius;
        if (spin_body_wheel_geom(D->body, i, center, &radius) && radius > 0.1f) {
            memcpy(w->visual, center, sizeof(center));
            w->radius = radius;
        } else {
            load_note("wheel %d missing from the 3D model: fallback position and radius", i);
            w->visual[0] = (i & 1) ? -0.75f : 0.75f;
            w->visual[1] = 0.3f;
            w->visual[2] = i < 2 ? -1.3f : 1.3f;
            w->radius = 0.32f;
        }
        memcpy(w->hub, w->visual, sizeof(w->hub));
        w->front = i < 2;
    }
    if (align) {
        float mid = (c->w[0].visual[2] + c->w[2].visual[2]) * 0.5f;
        for (i = 0; i < 4; i++) {
            float half = (i < 2 ? track_f : track_r) * 0.5f;
            if (half > 0.2f) c->w[i].hub[0] = (i & 1) ? -half : half;
            if (wheelbase > 0.5f) c->w[i].hub[2] = i < 2 ? mid - wheelbase * 0.5f : mid + wheelbase * 0.5f;
        }
    }
    c->track[0] = c->w[0].hub[0] - c->w[1].hub[0];
    c->track[1] = c->w[2].hub[0] - c->w[3].hub[0];
}

/* A spring-damper's damping (spec_suspension_coins 0.1): slow up to the stage speed, then fast, continuous; the
   rebound stage is signed. */
preal leg_damper(const Leg *g, preal v) {
    if (v > 0) return v <= g->stage_b ? g->slow_b * v : g->fast_b * v + (g->slow_b - g->fast_b) * g->stage_b;
    return v >= g->stage_r ? g->slow_r * v : g->fast_r * v + (g->slow_r - g->fast_r) * g->stage_r;
}

/* Its stops (spec_suspension_coins 2): (kb + kbm e) e + v (cb + cbm e) past xb, kept only while it pushes; below xr
   the same coefficients, kept only while it pulls. */
preal leg_stops(const Leg *g, preal x, preal v) {
    if (x > g->xr) {
        preal e = x - g->xb;
        if (e > 0) {
            preal f = (g->kb + g->kbm * e) * e + v * (g->cb + g->cbm * e);
            return f > 0 ? f : 0;
        }
    } else {
        preal e = g->xr - x;
        if (e > 0) {
            preal f = v * (g->cb + g->cbm * e) - (g->kb + g->kbm * e) * e;
            return f < 0 ? f : 0;
        }
    }
    return 0;
}

/* Garage rules at the end of the reading and after each change (spec_garage_moniteur 3): one function for the
   garage and the physics, in garage.c (gear order, ApplySlowToFastDampers or LimitFastDampers, CompoundRestrictions,
   the stock car rules). */
void garage_rules(void) {
    garage_rules_vehicle();
}

/* Closed (t0) and full (t1) throttle torque at omega, rad/s (spec_freins_moteur 2.2, 2.3): the speed divided by
   TorqueCurveShift, linear between the two RPMTorque points around it and along the end segments past them; the
   engine brake multiplier on negative values (the full-throttle one below 200 rad/s); both the mean when closed
   exceeds full; then the bell of GeneralTorqueMult / GeneralPowerMult around the power peak, on positive full
   throttle. *seg: the segment the search starts from (0, or one found for a lower speed: the same segment is found), and
   the one found. */
void engine_curve_seg(const float *rpm, const float *back, const float *full, int n, const EngMults *m, float w, int *seg,
                      float *t0_out, float *t1_out) {
    float x = m->shift != 0.0f ? w / m->shift : w, t0, t1;
    if (n <= 0) {
        *t0_out = *t1_out = 0;
        return;
    }
    if (n == 1) {
        t0 = back[0];
        t1 = full[0];
    } else {
        int i;
        float a, b, t;
        for (i = *seg > 0 ? *seg : 0; i < n - 2; i++) {
            if (x < rpm[i + 1] / RAD_TO_RPM) break;
        }
        *seg = i;
        a = rpm[i] / RAD_TO_RPM;
        b = rpm[i + 1] / RAD_TO_RPM;
        t = b != a ? (x - a) / (b - a) : 0;
        t0 = back[i] + (back[i + 1] - back[i]) * t;
        t1 = full[i] + (full[i + 1] - full[i]) * t;
    }
    if (m->brake != 1.0f) {
        if (t0 < 0) t0 *= m->brake;
        if (t1 < 0 && x < 200.0f) t1 *= m->brake;
    }
    if (t0 > t1) t0 = t1 = 0.5f * (t0 + t1);
    if ((m->torque != 1.0f || m->power != 1.0f) && t1 > 0 && m->sigma > 0) {
        float d = x - m->w_power, g = sim_expf(-d * d / (2.0f * m->sigma * m->sigma));
        t1 *= x <= m->w_power ? 1.0f + (1.0f - g) * (m->torque - 1.0f) + g * (m->power - 1.0f) : 1.0f + g * (m->power - 1.0f);
    }
    *t0_out = t0;
    *t1_out = t1;
}

void engine_curve_pts(const float *rpm, const float *back, const float *full, int n, const EngMults *m, float w, float *t0_out,
                      float *t1_out) {
    int seg = 0;
    engine_curve_seg(rpm, back, full, n, m, w, &seg, t0_out, t1_out);
}

#if PR_FLOAT
/* The player's table in float (the Vita's): the car's float points (engine_table). */
static void engine_curve(const Car *c, const EngMults *m, float w, float *t0_out, float *t1_out) {
    engine_curve_pts(c->torque_rpm, c->torque_back, c->torque_full, c->torque_count, m, w, t0_out, t1_out);
}
#endif

/* The general multipliers from an engine's key list and the bell's peak and width from its raw points (speeds not
   shifted): full-throttle torque and power (spec_freins_moteur 2.3). */
void engine_mults(const Kv *kv, int kn, const float *rpm, const float *full, int count, EngMults *m) {
    float w_torque = 0, best_t = -1.0e30f, best_p = -1.0e30f;
    int k;
    m->torque = kv ? kv_value(kv, kn, 0, "GeneralTorqueMult", 0, 1.0f) : 1.0f;
    m->power = kv ? kv_value(kv, kn, 0, "GeneralPowerMult", 0, 1.0f) : 1.0f;
    m->brake = kv ? kv_value(kv, kn, 0, "GeneralEngineBrakeMult", 0, 1.0f) : 1.0f;
    m->shift = kv ? kv_value(kv, kn, 0, "TorqueCurveShift", 0, 1.0f) : 1.0f;
    m->w_power = m->sigma = 0;
    for (k = 0; k < count; k++) {
        float w = rpm[k] / RAD_TO_RPM;
        if (full[k] > best_t) {
            best_t = full[k];
            w_torque = w;
        }
        if (full[k] * w > best_p) {
            best_p = full[k] * w;
            m->w_power = w;
        }
    }
    m->sigma = 0.5f * (m->w_power - w_torque + 0.12f * m->w_power);
}

#if !PR_FLOAT
/* The player's curve in double (engine_curve_seg's rule): the file's points read in double, their speeds converted x pi
   / 30 as the game's reader does, the general multipliers read in double, the bell in double (sim_exp). */
typedef struct EngMultsPl {
    double torque, power, brake, shift, w_power, sigma;
} EngMultsPl;

static void engine_mults_pl(const Kv *kv, int kn, EngMultsPl *m) {
    double w_torque = 0, best_t = -1.0e30, best_p = -1.0e30;
    int k;
    m->torque = kv ? kv_pr(kv, kn, 0, "GeneralTorqueMult", 0, 1.0) : 1.0;
    m->power = kv ? kv_pr(kv, kn, 0, "GeneralPowerMult", 0, 1.0) : 1.0;
    m->brake = kv ? kv_pr(kv, kn, 0, "GeneralEngineBrakeMult", 0, 1.0) : 1.0;
    m->shift = kv ? kv_pr(kv, kn, 0, "TorqueCurveShift", 0, 1.0) : 1.0;
    m->w_power = m->sigma = 0;
    for (k = 0; k < D->eng_pts_n; k++) {
        double w = PR_RPM_W(D->eng_pts[k][0]), full = D->eng_pts[k][2];
        if (full > best_t) {
            best_t = full;
            w_torque = w;
        }
        if (full * w > best_p) {
            best_p = full * w;
            m->w_power = w;
        }
    }
    m->sigma = 0.5 * (m->w_power - w_torque + 0.12 * m->w_power);
}

static void engine_curve_pl(const EngMultsPl *m, double w, double *t0_out, double *t1_out) {
    int n = D->eng_pts_n;
    double x = m->shift != 0.0 ? w / m->shift : w, t0, t1;
    if (n <= 0) {
        *t0_out = *t1_out = 0;
        return;
    }
    if (n == 1) {
        t0 = D->eng_pts[0][1];
        t1 = D->eng_pts[0][2];
    } else {
        int i;
        double a, b, t;
        for (i = 0; i < n - 2; i++) {
            if (x < PR_RPM_W(D->eng_pts[i + 1][0])) break;
        }
        a = PR_RPM_W(D->eng_pts[i][0]);
        b = PR_RPM_W(D->eng_pts[i + 1][0]);
        t = b != a ? (x - a) / (b - a) : 0;
        t0 = D->eng_pts[i][1] + (D->eng_pts[i + 1][1] - D->eng_pts[i][1]) * t;
        t1 = D->eng_pts[i][2] + (D->eng_pts[i + 1][2] - D->eng_pts[i][2]) * t;
    }
    if (m->brake != 1.0) {
        if (t0 < 0) t0 *= m->brake;
        if (t1 < 0 && x < 200.0) t1 *= m->brake;
    }
    if (t0 > t1) t0 = t1 = 0.5 * (t0 + t1);
    if ((m->torque != 1.0 || m->power != 1.0) && t1 > 0 && m->sigma > 0) {
        double d = x - m->w_power, g = sim_exp(-d * d / (2.0 * m->sigma * m->sigma));
        t1 *= x <= m->w_power ? 1.0 + (1.0 - g) * (m->torque - 1.0) + g * (m->power - 1.0) : 1.0 + g * (m->power - 1.0);
    }
    *t0_out = t0;
    *t1_out = t1;
}
#endif

/* The player's torque table (spec_freins_moteur 2.2), built with the car: entry k at 8k rad/s up to twice the last
   RPMTorque point (2 + last / 4 entries), keeping closed throttle and full minus closed; boost and ram at 0. In double
   from the file's values read in double (engine_curve_pl), the game's table for the player. */
static void engine_table(void) {
    const Car *c = &g_car;
    EngMults m;
    float w_last = c->torque_count ? c->torque_rpm[c->torque_count - 1] / RAD_TO_RPM : 0;
    int k, n;
    engine_mults(D->engine_kv, D->engine_count, c->torque_rpm, c->torque_full, c->torque_count, &m);
    g_car.eng_mul[0] = m.torque;
    g_car.eng_mul[1] = m.power;
    g_car.eng_mul[2] = m.brake;
    g_car.eng_mul[3] = m.shift;
    g_car.eng_mul[4] = m.w_power;
    g_car.eng_mul[5] = m.sigma;
    n = 2 + (int)floorf(w_last / 4.0f);
    if (n < 2) n = 2;
    if (n > ENG_TAB) n = ENG_TAB;
#if PR_FLOAT
    for (k = 0; k < n; k++) {
        float t0, t1;
        engine_curve(c, &m, 8.0f * (float)k, &t0, &t1);
        D->eng_t0[k] = t0;
        D->eng_d[k] = t1 - t0;
    }
    D->eng_n = n;
    D->eng_cap = sim_fminf(2.0f * w_last, 8.0f * (float)(n - 1));
#else
    {
        EngMultsPl mp;
        double wl = D->eng_pts_n ? PR_RPM_W(D->eng_pts[D->eng_pts_n - 1][0]) : 0;
        engine_mults_pl(D->engine_kv, D->engine_count, &mp);
        n = 2 + (int)floor(wl / 4.0);
        if (n < 2) n = 2;
        if (n > ENG_TAB) n = ENG_TAB;
        for (k = 0; k < n; k++) {
            double t0, t1;
            engine_curve_pl(&mp, 8.0 * (double)k, &t0, &t1);
            D->eng_t0[k] = t0;
            D->eng_d[k] = t1 - t0;
        }
        D->eng_n = n;
        D->eng_cap = sim_fmin(2.0 * wl, 8.0 * (double)(n - 1));
    }
#endif
    {
        /* The boost's step b (spec_annexes_physique 3.4): the EngineBoost setting's, 0 without its range. */
        const PhysSetting *s = phys_setting_find("ENGINE.EngineBoost");
        g_car.boost_step = s ? (float)s->setting : 0;
        g_car.boost_n = s ? s->count : 0;
        g_car.boost_chosen = s ? s->setting : 0;
    }
}

/* ---------- the player's aero: setup (spec_aero_joueur 1.2-1.5, 2.1, 2.2, 3-8) ---------- */

static void hdv_vec(const char *sec, const char *key, const float def[3], float out[3]) {
    int k;
    for (k = 0; k < 3; k++) out[k] = hdv_f(sec, key, k, def[k]);
}

/* The same as the player's preal: the HDV's doubles, as the game reads them with %lf (in float hdv_vec's). */
static void hdv_vec_pr(const char *sec, const char *key, const preal def[3], preal out[3]) {
    int k;
    for (k = 0; k < 3; k++) out[k] = hdv_pr(sec, key, k, def[k]);
}

/* A point fixed to the body: a base on the reference plane (0 the middle of the front axle, 1 of the rear one, 2 of
   the wheelbase) plus a key. The plane is ride height above the ground under each axle at the static pose without
   fuel (spec 12.2, control 13.1); in car space its height follows z between the two axles. */
static void ref_point(const PlayerAero *a, int base, const float key[3], float out[3]) {
    float dz = a->mr[2] - a->mf[2], t;
    int k;
    for (k = 0; k < 3; k += 2) out[k] = (base == 0 ? a->mf[k] : base == 1 ? a->mr[k] : 0.5f * (a->mf[k] + a->mr[k])) + key[k];
    t = dz > 0.1f ? (out[2] - a->mf[2]) / dz : 0.5f;
    out[1] = a->mf[1] + (a->mr[1] - a->mf[1]) * t + key[1];
}

/* The same point as the player's preal, from the plane's points in double (in float ref_point's, to the bit). */
static void ref_point_pl(const PlayerAero *a, int base, const preal key[3], preal out[3]) {
    preal dz = a->pl_mr[2] - a->pl_mf[2], t;
    int k;
    for (k = 0; k < 3; k += 2) out[k] = (base == 0 ? a->pl_mf[k] : base == 1 ? a->pl_mr[k] : PR(0.5) * (a->pl_mf[k] + a->pl_mr[k])) + key[k];
    t = dz > PR(0.1) ? (out[2] - a->pl_mf[2]) / dz : PR(0.5);
    out[1] = a->pl_mf[1] + (a->pl_mr[1] - a->pl_mf[1]) * t + key[1];
}

/* ...Sideways and ...PeakYaw (degrees, multiplier; converted only when read): in double the reader's x
   0.017453292519943295, in float the port's x pi / 180, to the bit. */
static void yaw_read(AeroYaw *y, const char *sec, const char *side_key, const char *peak_key) {
    preal psi = 0, m = PR(1.0);
    y->side = hdv_pr(sec, side_key, 0, 0);
    if (kv_find(D->hdv, D->hdv_count, sec, peak_key)) {
#if PR_FLOAT
        psi = hdv_f(sec, peak_key, 0, 0) * 3.14159265f / 180.0f;
#else
        psi = hdv_pr(sec, peak_key, 0, 0) * 0.017453292519943295;
#endif
        m = hdv_pr(sec, peak_key, 1, PR(1.0));
    }
    y->peak2 = PR(2.0) * psi;
    y->k = psi > 0 ? PR(3.141592653589793) / psi : 0;
    y->half = PR(0.5) * (m - PR(1.0));
}

/* Fender flare of a side (settings 10 and 11): the section's FenderFlareRange and [SUSPENSION]'s
   Left/RightFenderFlareRange write the same setting, the line read last wins (spec 1.3). */
static const PhysSetting *fender_flare_setting(int side) {
    const Kv *a = kv_find(D->hdv, D->hdv_count, side ? "RIGHTFENDER" : "LEFTFENDER", "FenderFlareRange");
    const Kv *b = kv_find(D->hdv, D->hdv_count, "SUSPENSION", side ? "RightFenderFlareRange" : "LeftFenderFlareRange");
    const PhysSetting *s = 0;
    if (a && (!b || a > b)) s = phys_setting_find(side ? "RIGHTFENDER.FenderFlare" : "LEFTFENDER.FenderFlare");
    else if (b) s = phys_setting_find(side ? "SUSPENSION.RightFenderFlare" : "SUSPENSION.LeftFenderFlare");
    return s;
}

/* Everything the player's aero reads, at load and at every setup change; the wings' C_L and C_D and the body's
   prepared lift and base drag are aero[] (phys_apply_settings). */
/* The player's multibody placement gives the reference plane and the wheels (spec_multicorps 7): when set, the axles'
   middles on it, which player_aero_setup takes instead of the hubs'; the player's in double (the placement's). */
float g_ref_mid[2][3];
#if !PR_FLOAT
preal g_ref_mid_pl[2][3];
#endif
int g_ref_mid_on;

/* The aero tables' six directions as the HDV's keys name them, and the default vector (player_aero_setup). */
static const char *const k_aero_sides[6] = {"Left", "Right", "Up", "Down", "Aft", "Fore"};
static const float k_aero_zero[3] = {0, 0, 0};
static const preal k_aero_zero_pl[3] = {0, 0, 0};

/* The wings' tables (player_aero_setup). */
static void wing_tables(PlayerAero *a) {
    char key[48];
    int e, i, k;
    for (e = 0; e < 2; e++) {
        static const char *const sec[2] = {"FRONTWING", "REARWING"}, *const pre[2] = {"FW", "RW"};
        AeroTable *t = &a->wing[e];
        preal v[3];
        snprintf(key, sizeof(key), "%sDragParams", pre[e]);
        t->on = kv_find(D->hdv, D->hdv_count, sec[e], key) != 0;
        for (i = 0; i < 6; i++) {
            snprintf(key, sizeof(key), "%s%s", pre[e], k_aero_sides[i]);
            hdv_vec(sec[e], key, k_aero_zero, t->dir[i]);
            hdv_vec_pr(sec[e], key, k_aero_zero_pl, t->pl_dir[i]);
        }
        snprintf(key, sizeof(key), "%sRot", pre[e]);
        hdv_vec_pr(sec[e], key, k_aero_zero_pl, t->rot);
        for (k = 0; k < 3; k++) t->rot[k] = PR_FABS(t->rot[k]);
        snprintf(key, sizeof(key), "%sDraftLiftMult", pre[e]);
        t->draft = hdv_pr(sec[e], key, 0, PR(1.0));
        {
            char peak[48];
            snprintf(key, sizeof(key), "%sLiftSideways", pre[e]);
            snprintf(peak, sizeof(peak), "%sLiftPeakYaw", pre[e]);
            yaw_read(&t->yaw, sec[e], key, peak);
        }
        snprintf(key, sizeof(key), "%sCenter", pre[e]);
        hdv_vec_pr(sec[e], key, k_aero_zero_pl, v);
        ref_point_pl(a, e, v, t->at);
    }
}

/* The diffuser (player_aero_setup). */
static void diffuser_setup(PlayerAero *a) {
    preal v[3], l0, s1;
    a->diff_on = kv_find(D->hdv, D->hdv_count, "DIFFUSER", "DiffuserBase") != 0;
    hdv_vec("DIFFUSER", "DiffuserBase", k_aero_zero, a->diff_base);
    hdv_vec_pr("DIFFUSER", "DiffuserBase", k_aero_zero_pl, a->pl_diff_base);
    a->diff_front = hdv_f("DIFFUSER", "DiffuserFrontHeight", 0, 0);
    PR_PL(a->pl_diff_front, hdv_pr("DIFFUSER", "DiffuserFrontHeight", 0, 0));
    hdv_vec("DIFFUSER", "DiffuserRake", k_aero_zero, a->diff_rake);
    hdv_vec_pr("DIFFUSER", "DiffuserRake", k_aero_zero_pl, a->pl_diff_rake);
    a->diff_lim[0] = hdv_f("DIFFUSER", "DiffuserLimits", 0, 0);
    a->diff_lim[1] = hdv_f("DIFFUSER", "DiffuserLimits", 1, FLT_MAX);
    a->diff_lim[2] = hdv_f("DIFFUSER", "DiffuserLimits", 2, FLT_MAX);
    PR_PL(a->pl_diff_lim[0], hdv_pr("DIFFUSER", "DiffuserLimits", 0, 0));
    PR_PL(a->pl_diff_lim[1], hdv_pr("DIFFUSER", "DiffuserLimits", 1, (preal)FLT_MAX));
    PR_PL(a->pl_diff_lim[2], hdv_pr("DIFFUSER", "DiffuserLimits", 2, (preal)FLT_MAX));
    a->diff_s0 = hdv_pr("DIFFUSER", "DiffuserStall", 0, 0);
    s1 = hdv_pr("DIFFUSER", "DiffuserStall", 1, 0);
    if (a->diff_lim[0] <= 0) a->diff_lim[0] = 0;
    l0 = a->pl_diff_lim[0];
    if (l0 <= 0) {
        a->pl_diff_lim[0] = 0;
        a->diff_a[0] = PR(1.0);
        a->diff_a[1] = a->diff_a[2] = 0;
    } else {
        a->diff_a[0] = PR(1.0) - s1;
        a->diff_a[1] = PR(2.0) * s1 / l0;
        a->diff_a[2] = -s1 / (l0 * l0);
    }
    a->diff_draft = hdv_pr("DIFFUSER", "DiffuserDraftLiftMult", 0, PR(1.0));
    yaw_read(&a->diff_yaw, "DIFFUSER", "DiffuserSideways", "DiffuserPeakYaw");
    hdv_vec_pr("DIFFUSER", "DiffuserCenter", k_aero_zero_pl, v);
    ref_point_pl(a, 1, v, a->diff_at);
}

/* The fenders (player_aero_setup). */
static void fender_setup(PlayerAero *a) {
    int e;
    for (e = 0; e < 2; e++) {
        const char *sec = e ? "RIGHTFENDER" : "LEFTFENDER";
        const PhysSetting *fs = fender_flare_setting(e);
        float phi = fs ? phys_setting_value(fs) : 0;
        preal v[3], phi_pl = fs ? setting_value_pr(fs) : 0;
        a->fender_on[e] = kv_find(D->hdv, D->hdv_count, sec, "FenderCenter") != 0;
        a->fender_flare[e] = phi_pl;
        a->fender_lift[e] = hdv_f(sec, "FenderLiftParams", 0, 0) + hdv_f(sec, "FenderLiftParams", 1, 0) * phi +
                            hdv_f(sec, "FenderLiftParams", 2, 0) * phi * phi;
        a->fender_drag[e] = hdv_f(sec, "FenderDragParams", 0, 0) + hdv_f(sec, "FenderDragParams", 1, 0) * phi +
                            hdv_f(sec, "FenderDragParams", 2, 0) * phi * phi;
        PR_PL(a->pl_fender_lift[e], hdv_pr(sec, "FenderLiftParams", 0, 0) + hdv_pr(sec, "FenderLiftParams", 1, 0) * phi_pl +
                                        hdv_pr(sec, "FenderLiftParams", 2, 0) * phi_pl * phi_pl);
        PR_PL(a->pl_fender_drag[e], hdv_pr(sec, "FenderDragParams", 0, 0) + hdv_pr(sec, "FenderDragParams", 1, 0) * phi_pl +
                                        hdv_pr(sec, "FenderDragParams", 2, 0) * phi_pl * phi_pl);
        a->fender_draft[e] = hdv_pr(sec, "FenderDraftLiftMult", 0, PR(1.0));
        yaw_read(&a->fender_yaw[e], sec, "FenderSideways", "FenderPeakYaw");
        hdv_vec_pr(sec, "FenderCenter", k_aero_zero_pl, v);
        ref_point_pl(a, 0, v, a->fender_at[e]);
    }
}

/* The body points and the undertray's parameters (player_aero_setup). */
static void body_points_setup(PlayerAero *a) {
    char key[48];
    int i, j;
    static const char *const corner[4] = {"FLUndertray", "FRUndertray", "RLUndertray", "RRUndertray"};
    static const float def[3] = {0, 0.1f, 0};
    static const preal def_pl[3] = {0, PR(0.1), 0};
    int numbered = 0;
    for (i = 0; i < D->hdv_count; i++) {
        const Kv *kv = &D->hdv[i];
        if (strcasecmp(kv->sec, "GENERAL") == 0 && strncasecmp(kv->key, "Undertray", 9) == 0 && isdigit((unsigned char)kv->key[9]) &&
            isdigit((unsigned char)kv->key[10]) && !kv->key[11] && atoi(kv->key + 9) < BODY_POINTS) {
            numbered = 1;
        }
    }
    for (j = 0; j < BODY_POINTS; j++) {
        const char *name = key;
        float v[3];
        preal vp[3];
        int base = numbered ? 2 : j < 2 ? 0 : j < 4 ? 1 : 2;
        snprintf(key, sizeof(key), "Undertray%02d", j);
        if (j < 4) {
            const Kv *kn = kv_find(D->hdv, D->hdv_count, "GENERAL", key);
            const Kv *kc = kv_find(D->hdv, D->hdv_count, "GENERAL", corner[j]);
            if (kc && (!kn || kc > kn)) name = corner[j];
        }
        hdv_vec("GENERAL", name, def, v);
        ref_point(a, base, v, a->pt[j]);
        hdv_vec_pr("GENERAL", name, def_pl, vp);
        ref_point_pl(a, base, vp, a->pl_pt[j]);
    }
    /* The same place in the player's values, in double as the game compares them. */
    for (j = 0; j < BODY_POINTS; j++) {
        a->same[j] = (unsigned char)j;
        a->count[j] = 1;
        for (i = 0; i < j; i++) {
            if (a->same[i] == i && memcmp(a->pl_pt[i], a->pl_pt[j], sizeof(a->pl_pt[j])) == 0) {
                a->same[j] = (unsigned char)i;
                a->count[i]++;
                break;
            }
        }
    }
    a->ut_k = PR_FABS(hdv_pr("GENERAL", "UndertrayParams", 0, PR(385000.0)));
    a->ut_c = PR_FABS(hdv_pr("GENERAL", "UndertrayParams", 1, PR(17500.0)));
    a->ut_mu = PR_FABS(hdv_pr("GENERAL", "UndertrayParams", 2, PR(2.0)));
}

/* The player's values are read in double, as the game reads its HDV's aero with %lf and keeps them for its car
   (spec_multicorps 20); those the AI's preparation, its step, the feelers or the effects read are pairs, their floats
   read and worked out as before, to the bit (in float the pairs are one field: once). */
void player_aero_setup(Car *c) {
    PlayerAero *a = &c->pa;
    int e, k;
    /* Middle of each axle on the reference plane: the mean x and z of its hubs, the ground under them at the static
       pose (x = 0: hub - radius) plus the axle's mean ride height. */
    for (e = 0; e < 2; e++) {
        float *m = e ? a->mr : a->mf;
#if !PR_FLOAT
        preal *mp = e ? a->pl_mr : a->pl_mf;
#endif
        const Wheel *l = &c->w[e * 2], *r = &c->w[e * 2 + 1];
        if (g_ref_mid_on) {
            memcpy(m, g_ref_mid[e], 3 * sizeof(float));
            PR_PL_N(mp, g_ref_mid_pl[e], 3);
            continue;
        }
        m[0] = 0.5f * (l->hub[0] + r->hub[0]);
        m[1] = 0.5f * (l->hub[1] - l->radius + l->ride_height + r->hub[1] - r->radius + r->ride_height);
        m[2] = 0.5f * (l->hub[2] + r->hub[2]);
        PR_PL(mp[0], PR(0.5) * ((preal)l->hub[0] + (preal)r->hub[0]));
        PR_PL(mp[1], PR(0.5) * ((preal)l->hub[1] - (preal)l->radius + l->pl_ride_height + (preal)r->hub[1] - (preal)r->radius + r->pl_ride_height));
        PR_PL(mp[2], PR(0.5) * ((preal)l->hub[2] + (preal)r->hub[2]));
    }
    /* Body: the table read with the HDV (body_dir, body_rot), Rot as absolute values, no yaw factor. */
    {
        AeroTable *t = &a->body;
        preal v[3];
        memcpy(t->dir, c->body_dir, sizeof(t->dir));
#if !PR_FLOAT
        memcpy(t->pl_dir, c->pl_body_dir, sizeof(t->pl_dir));
#endif
        for (k = 0; k < 3; k++) t->rot[k] = PR_FABS(c->body_rot[k]);
        t->draft = hdv_pr("BODYAERO", "BodyDraftLiftMult", 0, PR(1.0));
        memset(&t->yaw, 0, sizeof(t->yaw));
        t->on = 1;
        hdv_vec_pr("BODYAERO", "BodyCenter", k_aero_zero_pl, v);
        ref_point_pl(a, 1, v, t->at);
        a->draft_balance = hdv_pr("BODYAERO", "DraftBalanceMult", 0, PR(1.0));
    }
    /* Wings: on once ...DragParams was read; the whole table, |Rot|, the lift's yaw factor, the centre from the middle
       of the front (rear) axle. */
    wing_tables(a);
    a->fw_lift_height = hdv_f("FRONTWING", "FWLiftHeight", 0, 0);
    PR_PL(a->pl_fw_lift_height, hdv_pr("FRONTWING", "FWLiftHeight", 0, 0));
    a->fw_max_height = hdv_pr("FRONTWING", "FWMaxHeight", 0, 0);
    /* Diffuser: on once DiffuserBase was read. Limits default to no stall and no caps; the stall's
       g = 1 - S1 (1 - h / L0)^2 as a polynomial in h. */
    diffuser_setup(a);
    /* Fenders: on once FenderCenter was read; lift and drag are polynomials of the flare (m). */
    fender_setup(a);
    /* Intake: the engine reader's RamCenter (from the middle of the rear axle) and RamDraftMult. */
    {
        static const preal ram_def[3] = {0, PR(0.25), PR(1.5)};
        preal v[3];
        for (k = 0; k < 3; k++) v[k] = engine_pr("RamCenter", k, ram_def[k]);
        ref_point_pl(a, 1, v, a->ram_at);
        a->ram_draft = phys_engine("RamDraftMult", 0, 1.0f);
        PR_PL(a->pl_ram_draft, engine_pr("RamDraftMult", 0, PR(1.0)));
    }
    /* Body points: FLUndertray .. RRUndertray and Undertray00..03 write points 0-3 (the line read last wins),
       Undertray04..11 the others, default (0, 0.1, 0). Without any UndertrayNN line, points 0-1 hang from the middle
       of the front axle and 2-3 from the rear one; with one, all twelve from the middle of the wheelbase. */
    body_points_setup(a);
    /* Effects only (spec_effets_restants 7.2). The engine's emission point: EngineEmission of the engine file ("relative
       to ref frame at rear axle"), (0, 0.6, 0) without the key. */
    {
        static const float ee_def[3] = {0, 0.6f, 0};
        float v[3];
        for (k = 0; k < 3; k++) v[k] = phys_engine("EngineEmission", k, ee_def[k]);
        ref_point(a, 1, v, c->fx_engine_at);
    }
}

/* The AI's aero elements (spec_ai_physics 16), from the player's reading of the HDV and the setup (player_aero_setup,
   aero[]): where the preparation puts them, about the CG: on the AI's reference plane, the fenders and the front wing
   from the middle of the front axle, the rear wing, the body and the diffuser from the rear one; both fenders at the
   left one's centre (the game reads it for the right one too). */
static void ai_aero_read(Car *c) {
    static const float zero[3] = {0, 0, 0};
    const PlayerAero *a = &c->pa;
    AiAero *e = &c->ai_ae;
    float v[3], zf = 0.5f * (c->w[0].hub[2] + c->w[1].hub[2]), zr = 0.5f * (c->w[2].hub[2] + c->w[3].hub[2]);
    float yp = c->ai_plane - c->ai_cg[1];
    int k;
    memset(e, 0, sizeof(*e));
    hdv_vec("LEFTFENDER", "FenderCenter", zero, v);
    e->y[0] = e->y[1] = yp + v[1];
    e->z[0] = e->z[1] = zf + v[2] - c->ai_cg[2];
    for (k = 0; k < 2; k++) {
        e->fender_on[k] = a->fender_on[k];
        e->fender_drag[k] = a->fender_drag[k];
        e->fender_lift[k] = a->fender_lift[k];
    }
    hdv_vec("FRONTWING", "FWCenter", zero, v);
    e->y[2] = yp + v[1];
    e->z[2] = zf + v[2] - c->ai_cg[2];
    e->fw_cy = v[1];
    e->fw_on = a->wing[0].on;
    e->fw_drag = c->aero[1].drag;
    e->fw_lift = c->aero[1].lift;
    e->fw_lift_h = a->fw_lift_height;
    hdv_vec("REARWING", "RWCenter", zero, v);
    e->y[3] = yp + v[1];
    e->z[3] = zr + v[2] - c->ai_cg[2];
    e->rw_on = a->wing[1].on;
    e->rw_drag = c->aero[2].drag;
    e->rw_lift = c->aero[2].lift;
    hdv_vec("BODYAERO", "BodyCenter", zero, v);
    e->y[4] = yp + v[1];
    e->z[4] = zr + v[2] - c->ai_cg[2];
    e->body_drag = c->aero[0].drag;
    e->body_lift = c->aero[0].lift;
    hdv_vec("DIFFUSER", "DiffuserCenter", zero, v);
    e->z[5] = zr + v[2] - c->ai_cg[2];
    e->diff_on = a->diff_on;
    for (k = 0; k < 3; k++) {
        e->diff_base[k] = a->diff_base[k];
        e->diff_rake[k] = a->diff_rake[k];
    }
    e->diff_front = a->diff_front;
    e->diff_cap = a->diff_lim[2];
    /* Lateral and vertical drag: the Right triplet's x and the Down triplet's y of each table, as magnitudes (the
       wings' only when they are on). */
    e->side = fabsf(a->body.dir[1][0]) + (e->fw_on ? fabsf(a->wing[0].dir[1][0]) : 0) + (e->rw_on ? fabsf(a->wing[1].dir[1][0]) : 0);
    e->up = fabsf(a->body.dir[3][1]) + (e->fw_on ? fabsf(a->wing[0].dir[3][1]) : 0) + (e->rw_on ? fabsf(a->wing[1].dir[3][1]) : 0);
    e->rh[0] = 0.5f * (c->w[0].ride_height + c->w[1].ride_height);
    e->rh[1] = 0.5f * (c->w[2].ride_height + c->w[3].ride_height);
    e->zarm = hdv_f("GENERAL", "AIDownforceZArm", 0, 0.225f);
    e->zbias = hdv_f("GENERAL", "AIDownforceBias", 0, 1.0f);
    /* The undertray's points 0-1 and 2-3 between the axles (the AI's heights, spec_ia_suspension 3). */
    if (zf == zr) {
        c->ai_uf = 1.0f;
        c->ai_ur = 0;
    } else {
        c->ai_uf = (0.5f * (a->pt[0][2] + a->pt[1][2]) - zr) / (zf - zr);
        c->ai_ur = (0.5f * (a->pt[2][2] + a->pt[3][2]) - zr) / (zf - zr);
    }
    c->ai_hf = c->ai_hr = 0;
}

/* The body's longitudinal drag at front and rear heights hf, hr (base, radiator, ducts, BodyDragHeightAvg and Diff). */
static float ai_body_drag(const Car *c, float hf, float hr) {
    return c->ai_ae.body_drag + fabsf(hf - hr) * c->drag_height_diff + 0.5f * (hf + hr) * c->drag_height_avg;
}

/* The AI's aero at front and rear heights hf, hr: longitudinal drag, downforce, drag height and centre of downforce
   (before AIDownforceZArm's blend; 0 without downforce), lateral and vertical drags. */
static void ai_aero_at(Car *c, float hf, float hr, float *cd, float *df, float *dfd, float *hd, float *zd) {
    const AiAero *e = &c->ai_ae;
    float drag[5] = {0, 0, 0, 0, 0}, lift[6] = {0, 0, 0, 0, 0, 0}, sd = 0, sl = 0, sh = 0, sz = 0;
    int k;
    for (k = 0; k < 2; k++) {
        if (!e->fender_on[k]) continue;
        drag[k] = e->fender_drag[k];
        lift[k] = e->fender_lift[k];
    }
    if (e->fw_on) {
        drag[2] = e->fw_drag;
        lift[2] = e->fw_lift + (hf + e->fw_cy) * e->fw_lift_h;
    }
    if (e->rw_on) {
        drag[3] = e->rw_drag;
        lift[3] = e->rw_lift;
    }
    drag[4] = ai_body_drag(c, hf, hr);
    lift[4] = e->body_lift;
    if (e->diff_on) {
        float r = hr - hf - e->diff_rake[0];
        if (r < -e->diff_cap) r = -e->diff_cap;
        else if (r > e->diff_cap) r = e->diff_cap;
        lift[5] = e->diff_base[0] + e->diff_base[1] * hr + e->diff_base[2] * hr * hr + e->diff_front * hf + e->diff_rake[1] * r +
                  e->diff_rake[2] * r * r;
    }
    for (k = 0; k < 5; k++) {
        sd += drag[k];
        sh += drag[k] * e->y[k];
    }
    for (k = 0; k < 6; k++) {
        sl += lift[k];
        sz += lift[k] * e->z[k];
    }
    *cd = sd;
    *df = -sl;
    *dfd = -(lift[4] + lift[5]);
    *hd = sd != 0 ? sh / sd : 0;
    *zd = sl != 0 ? sz / sl : 0;
}

/* The AI's aero preparation (spec_ai_physics 16): three rounds; the first at 0.4 x the static ride heights (front and
   rear means of RideHeight); then each axle carries its share of the last round's downforce at 60 m/s (1/2 x 60^2, by
   the centre of downforce between the axles) and the pitch of its drag (60^2 x drag x the drag's height over the ground
   at the driven axle, the mean of both with four driven wheels, over the wheelbase, half on each axle), and sinks by
   that load over the mean of its two wheels' AI rates: the height, from the static one, is held to 0 .. twice the
   static one. The last round gives the coefficients; the base of the longitudinal drag leaves out the body's height
   terms, which the passes add at their heights. */
void ai_aero_setup(Car *c) {
    const AiAero *e = &c->ai_ae;
    float hf = 0.4f * e->rh[0], hr = 0.4f * e->rh[1], cd = 0, df = 0, dfd = 0, hd = 0, zd = 0, zarm = 0;
    float zf = 0.5f * (c->w[0].hub[2] + c->w[1].hub[2]) - c->ai_cg[2], zr = 0.5f * (c->w[2].hub[2] + c->w[3].hub[2]) - c->ai_cg[2];
    float wb = zr - zf, hcg = c->ai_cg[1] - c->ai_plane;
    int f = c->w[0].driven || c->w[1].driven, r = c->w[2].driven || c->w[3].driven, it, i;
    if (!(wb >= 0.001f)) wb = 0.001f;
    for (it = 0; it < 3; it++) {
        if (it > 0) {
            float k[4], sf = (zr - zarm) / wb, lf, lr, hgt, m, nf, nr;
            for (i = 0; i < 4; i++) {
                k[i] = ai_wheel_rate(c, i);
                if (!(k[i] >= 0.001f)) k[i] = 0.001f;
            }
            hgt = f && r ? 0.5f * ((hcg + hf) + (hcg + hr)) : f ? hcg + hf : hcg + hr;
            m = (hgt + hd) * cd * 3600.0f / wb;
            lf = -0.5f * m + sf * df * 1800.0f;
            lr = 0.5f * m + (1.0f - sf) * df * 1800.0f;
            nf = e->rh[0] - 0.5f * (lf / k[0] + lf / k[1]);
            nr = e->rh[1] - 0.5f * (lr / k[2] + lr / k[3]);
            hf = nf >= 0 ? sim_fminf(nf, 2.0f * e->rh[0]) : 0;
            hr = nr >= 0 ? sim_fminf(nr, 2.0f * e->rh[1]) : 0;
        }
        ai_aero_at(c, hf, hr, &cd, &df, &dfd, &hd, &zd);
        zarm = zd + (e->zarm - zd) * e->zbias;
    }
    c->ai_side_drag = e->side;
    c->ai_up_drag = e->up;
    c->ai_cd = cd;
    c->ai_df = df;
    /* The damage's references: the drag and the downforce as prepared, and the damaged downforce, the body's and the
       diffuser's lift of the last round (spec_degats_ia 1). */
    c->ai_cd0 = cd;
    c->ai_df0 = df;
    c->ai_dfd = dfd;
    c->ai_hdrag = hd;
    c->ai_zarm = zarm;
    c->ai_cbase = cd - ai_body_drag(c, hf, hr) + ai_body_drag(c, 0, 0);
    c->ai_cl_now = df;
}

/* Wheel i's share of the dry weight (the AI object's wheel +0x1AC): the setup's CGRear for the axle, CGRight for the
   side (the right wheels' share), as they are: the fuel's place does not enter. */
static float ai_dry_share(int i) {
    float rear = set_val("GENERAL", "CGRear", 0.5f), right = set_val("GENERAL", "CGRight", 0.5f);
    return (i < 2 ? 1.0f - rear : rear) * ((i & 1) ? right : 1.0f - right);
}

/* The CG height of the AI's tables (the object's +0x3CC0, set by the preparation; spec_ia_suspension 2): over the
   reference plane, the mean of the HDV's Mass at CGHeight, the fuel of 40 % of the tank (the setup's FuelRange at its
   top, 0.74 kg/l, plus 0.5 kg) at FuelTankPos's height, and the unsprung bodies the PM file names (fl_wheel, fl_spindle
   ... rr_spindle; rear_axle) at the height of their corner's AI wheel point before its static sink (the effective
   radius at the tyre's mounting less RideHeight; the rear axle at its own height above the rear wheels' in the PM
   file), those masses taken out of Mass; then 0.75 of the ride heights weighted by the wheels' dry shares is added. The
   tables (phys_ai_caps) take it for every load transfer; h40, the height without the ride heights' term, is the AI
   object's CG (ai_cg). */
static float ai_table_cg(const Car *c, float *h40) {
    static const char *const pre[4] = {"fl_", "fr_", "rl_", "rr_"};
    float cap = phys_fuel_capacity(), fuel = cap * 0.4f * FUEL_DENSITY + 0.5f, mass = c->body_mass, m_u = 0, mom = 0;
    float y[4], ride = 0, wy[2] = {0, 0}, h;
    int i, k;
    for (i = 0; i < 4; i++) {
        float rh = set_val(k_corner_sec[i], "RideHeight", 0);
        y[i] = ai_radius_mount(c, i) - rh;
        ride += ai_dry_share(i) * rh;
    }
    for (k = 0; k < D->pm_count; k++) {
        const PmItem *b = &D->pm[k];
        if (b->kind != PM_BODY) continue;
        for (i = 0; i < 4; i++) {
            char wheel[16], spindle[16];
            snprintf(wheel, sizeof(wheel), "%swheel", pre[i]);
            snprintf(spindle, sizeof(spindle), "%sspindle", pre[i]);
            if (strcasecmp(b->name, wheel) == 0) {
                if (i >= 2) wy[i - 2] = b->pos[1];
            } else if (strcasecmp(b->name, spindle) != 0) {
                continue;
            }
            m_u += b->mass;
            mom += b->mass * y[i];
        }
    }
    for (k = 0; k < D->pm_count; k++) {
        const PmItem *b = &D->pm[k];
        if (b->kind != PM_BODY || strcasecmp(b->name, "rear_axle") != 0) continue;
        m_u += b->mass;
        mom += b->mass * (b->pos[1] - 0.5f * (wy[0] + wy[1]) + 0.5f * (y[2] + y[3]));
    }
    h = (fuel * c->fuel_tank[1] + (mass - m_u) * hdv_f("GENERAL", "CGHeight", 0, 0.2f) + mom) / (fuel + mass);
    if (h40) *h40 = h;
    return h + 0.75f * ride;
}

#if !PR_FLOAT
/* The car's CG without the multibody model and its tank in double for the player (spec_freins_moteur 5; spec_multicorps
   20: the game keeps its car's in double): the CG without fuel, the tank's anchor and the CG of the setup's fuel, worked
   out as phys_apply_settings does in float (the hubs and the radii the shared floats), from the files' values read in
   double: Mass, CGHeight, CGRear, CGRight, FuelTankPos, FuelTankMotion, the PM's masses, the ride heights, the fuel
   (x the game's 0.74). Their floats, which the AI's tables and the shared state read, stay as they are. */
static void pl_tank_setup(Car *c) {
    double rear0 = set_val_pr("GENERAL", "CGRear", PR(0.5)), right = set_val_pr("GENERAL", "CGRight", PR(0.5)), left0 = 1.0 - right;
    double xl = c->w[0].hub[0], xr = c->w[1].hub[0], zf = c->w[0].hub[2], zr = c->w[2].hub[2];
    double wb = zr - zf, tr = xl - xr, fm = c->pl_fuel * PL_FUEL_DENSITY, mass = c->pl_body_mass + fm;
    double fuel_rear = wb > 0.5 ? 1.0 + c->pl_fuel_tank[2] / wb : 0.5, fuel_left = tr > 0.5 ? 0.5 + c->pl_fuel_tank[0] / tr : 0.5;
    double rear = (c->pl_body_mass * rear0 + fm * fuel_rear) / mass, left = (c->pl_body_mass * left0 + fm * fuel_left) / mass;
    double ground = 0, ride = 0, unsprung[4] = {0, 0, 0, 0}, unsprung_all = 0, plane, assigned = 0, moment = 0, avg_hub = 0;
    double body, tank, motion = hdv_pr("GENERAL", "FuelTankMotion", 0, PR(560.0)), ty;
    int k;
    for (k = 0; k < 4; k++) {
        ground += (double)c->w[k].hub[1] - (double)c->w[k].radius;
        ride += c->w[k].pl_ride_height;
    }
    plane = ground * 0.25 + ride * 0.25;
    for (k = 0; k < D->pm_count; k++) {
        const PmItem *b = &D->pm[k];
        static const char *const pre[4] = {"fl_", "fr_", "rl_", "rr_"};
        int corner;
        if (b->kind != PM_BODY || !(b->mass > 0) || strcasecmp(b->name, "body") == 0 || strcasecmp(b->name, "driver_head") == 0 ||
            strcasecmp(b->name, "fuel_tank") == 0) {
            continue;
        }
        unsprung_all += b->pl_mass;
        for (corner = 0; corner < 4; corner++) {
            if (strncasecmp(b->name, pre[corner], 3) == 0) {
                unsprung[corner] += b->pl_mass;
                break;
            }
        }
        if (corner == 4 && strcasecmp(b->name, "rear_axle") == 0) {
            unsprung[2] += 0.5 * b->pl_mass;
            unsprung[3] += 0.5 * b->pl_mass;
        } else if (corner == 4 && strcasecmp(b->name, "front_axle") == 0) {
            unsprung[0] += 0.5 * b->pl_mass;
            unsprung[1] += 0.5 * b->pl_mass;
        }
    }
    for (k = 0; k < 4; k++) {
        moment += unsprung[k] * ((double)c->w[k].hub[1] - plane);
        assigned += unsprung[k];
        avg_hub += 0.25 * ((double)c->w[k].hub[1] - plane);
    }
    moment += (unsprung_all - assigned) * avg_hub;
    body = c->pl_body_mass - unsprung_all - 0.5;
    if (!(body > 1.0)) body = c->pl_body_mass - 0.5;
    tank = 0.5 + fm;
    moment += body * hdv_pr("GENERAL", "CGHeight", 0, PR(0.2));
    ty = c->pl_fuel_tank[1] - (motion > 1.0 ? (double)PL_GRAVITY / motion : 0);
    c->pl_cg_dry[0] = xr + left0 * (xl - xr);
    c->pl_cg_dry[1] = plane + (moment + 0.5 * ty) / (body + unsprung_all + 0.5);
    c->pl_cg_dry[2] = zf + rear0 * (zr - zf);
    c->pl_tank_at[0] = xr + (tr > 0.5 ? 0.5 + c->pl_fuel_tank[0] / tr : 0.5) * (xl - xr);
    c->pl_tank_at[1] = plane + ty;
    c->pl_tank_at[2] = zf + (wb > 0.5 ? 1.0 + c->pl_fuel_tank[2] / wb : 0.5) * (zr - zf);
    moment += tank * ty;
    c->pl_cg_set[0] = xr + left * (xl - xr);
    c->pl_cg_set[1] = plane + moment / (body + unsprung_all + tank);
    c->pl_cg_set[2] = zf + rear * (zr - zf);
}
#endif

/* What the steps of phys_apply_settings share: the setup's values read at its start (the weight's shares, the brakes'
   pressure and bias) and the sums of its corners (the reference plane's heights, the unsprung masses). */
typedef struct {
    float fuel, rear, right, left, aiw_right, pressure, bias;
#if !PR_FLOAT
    preal pl_pressure, pl_bias;
#endif
    preal pl_hb_press;
    float ground, ride, weight;
    float unsprung[4], unsprung_all;
    preal third_raw[2];
} SetupValues;

/* The onboard brake bias (spec_commandes 6.1): the setup's step is the garage's, and the one in use again. */
static void brake_bias_settings(Car *c, const SetupValues *setup) {
    const PhysSetting *rb = phys_setting_find("CONTROLS.RearBrake");
    c->bias_n = rb ? rb->count : 0;
    c->bias_base = rb ? rb->base : 0;
    c->bias_width = rb ? rb->step : 0;
    PR_PL(c->pl_bias_base, rb ? setting_base_pl(rb) : 0);
    PR_PL(c->pl_bias_width, rb ? setting_dstep_pl(rb) : 0);
    c->bias_garage = c->bias_cur = rb ? rb->setting : 0;
    c->bias_onboard = hdv_f("CONTROLS", "OnboardBrakeBias", 0, 1.0f) != 0;
    c->brake_pressure = setup->pressure;
    PR_PL(c->pl_brake_pressure, setup->pl_pressure);
}

/* Weight penalties of the aids (spec_aides 2.1, 2.2), per level: the [AIDPENALTIES] value held to [0, 0.1],
   times Mass. TC's three values are levels 0, 1 and 3, level 2 their mean when the line was read; nothing
   written is 0 but Steering level 3, 0.02. */
static void aid_penalties(Car *c) {
    static const char *const keys[AID_COUNT] = {"TC", "ABS", "Stability", "Autoshift", "Clutch", "Invulnerable", "Opposite",
                                                "Steering", "Braking", "SpinRecovery", "AutoPit", "AutoLift", "AutoBlip"};
    static const int levels[AID_COUNT] = {4, 3, 3, 4, 2, 2, 2, 4, 3, 2, 2, 2, 2};
    int a, l;
    memset(c->pen, 0, sizeof(c->pen));
    for (a = 0; a < AID_COUNT; a++) {
        preal v[4];
        for (l = 0; l < 4; l++) v[l] = 0;
        if (a == 0) {
            v[0] = hdv_pr("AIDPENALTIES", "TC", 0, 0);
            v[1] = hdv_pr("AIDPENALTIES", "TC", 1, 0);
            v[3] = hdv_pr("AIDPENALTIES", "TC", 2, 0);
            if (kv_find(D->hdv, D->hdv_count, "AIDPENALTIES", "TC")) v[2] = PR(0.5) * (v[1] + v[3]);
        } else {
            for (l = 0; l < levels[a]; l++) v[l] = hdv_pr("AIDPENALTIES", keys[a], l, a == 7 && l == 3 ? PR(0.02) : 0);
        }
        for (l = 0; l < 4; l++) c->pen[a][l] = PR_FMIN(PR(0.1), PR_FMAX(PR(0.0), v[l])) * c->pl_body_mass;
    }
}

static void body_aero_settings(Car *c) {
    int i;
    static const char *const keys[6] = {"BodyLeft", "BodyRight", "BodyUp", "BodyDown", "BodyAft", "BodyFore"};
    int k;
    for (i = 0; i < 6; i++) {
        for (k = 0; k < 3; k++) {
            c->body_dir[i][k] = hdv_f("BODYAERO", keys[i], k, 0);
            PR_PL(c->pl_body_dir[i][k], hdv_pr("BODYAERO", keys[i], k, 0));
        }
    }
    for (k = 0; k < 3; k++) c->body_rot[k] = hdv_pr("BODYAERO", "BodyRot", k, 0);
    c->drag_height_avg = hdv_f("BODYAERO", "BodyDragHeightAvg", 0, 0);
    c->drag_height_diff = hdv_f("BODYAERO", "BodyDragHeightDiff", 0, 0);
    PR_PL(c->pl_drag_height_avg, hdv_pr("BODYAERO", "BodyDragHeightAvg", 0, 0));
    PR_PL(c->pl_drag_height_diff, hdv_pr("BODYAERO", "BodyDragHeightDiff", 0, 0));
    c->body_max_height = hdv_pr("BODYAERO", "BodyMaxHeight", 0, 0); /* game default 0 (spec 4.14.4) */
}

/* Traction control and ABS (spec_freins_moteur 4.2, 4.3), constructor defaults (1, 0.2) and (0.3, 0.9): the
   level shares held to [0, 1], traction control's level 2 the mean of levels 1 and 3 even without the key. In
   double as the game's preparation copies them from its HDV's doubles. */
static void traction_and_abs(Car *c) {
    int i;
    preal t1 = hdv_pr("CONTROLS", "TractionControlLevel", 0, PR(0.3)), t3 = hdv_pr("CONTROLS", "TractionControlLevel", 1, PR(0.9));
    for (i = 0; i < 2; i++) {
        c->tc_grip[i] = hdv_pr("CONTROLS", "TractionControlGrip", i, i ? PR(0.2) : PR(1.0));
        c->abs_grip[i] = hdv_pr("CONTROLS", "ABSGrip", i, i ? PR(0.2) : PR(1.0));
        c->abs_lam[i + 1] = PR_FMIN(PR(1.0), PR_FMAX(PR(0.0), hdv_pr("CONTROLS", "ABSLevel", i, i ? PR(0.9) : PR(0.3))));
    }
    c->tc_lam[0] = c->abs_lam[0] = 0;
    c->tc_lam[1] = PR_FMIN(PR(1.0), PR_FMAX(PR(0.0), t1));
    c->tc_lam[2] = PR_FMIN(PR(1.0), PR_FMAX(PR(0.0), PR(0.5) * (t1 + t3)));
    c->tc_lam[3] = PR_FMIN(PR(1.0), PR_FMAX(PR(0.0), t3));
    c->abs4 = hdv_f("CONTROLS", "ABS4Wheel", 0, 1.0f) != 0;
}

/* Front and rear compounds are separate indices into the same TBC list. */
static void tyre_compounds(Car *c, int *mount) {
    int i;
    int front = (int)set_val("GENERAL", "FrontTireCompound", 0);
    int rear = (int)set_val("GENERAL", "RearTireCompound", (float)front);
    if (front < 0 || front >= D->compound_count) front = 0;
    if (rear < 0 || rear >= D->compound_count) rear = front;
    /* Another compound on an axle is a new set of tyres there (mounted at the end, with the setup's pressures). */
    *mount = (front != c->compound ? 3 : 0) | (rear != c->compound_rear ? 12 : 0);
    c->compound = front;
    c->compound_rear = rear;
    /* Wheel i takes block i of its axle's compound (spec 4.13.1), with its constants (spec_pneu_joueur 2); a
       compound the pit crew mounted on that wheel alone replaces it (spec_stands 8.10). */
    for (i = 0; i < 4; i++) {
        int k = D == &g_def0 && g_pit_cmp[i] >= 0 && g_pit_cmp[i] < D->compound_count ? g_pit_cmp[i] : i < 2 ? front : rear;
        c->tyre[i] = D->compounds[k].tyre[i];
        tyre_consts(c, i);
    }
}

/* CGRear/CGRight describe the body without fuel; the fuel sits at FuelTankPos. */
static void fuel_weight_shares(const Car *c, SetupValues *setup) {
    float wb = c->w[2].hub[2] - c->w[0].hub[2];
    float tr = c->w[0].hub[0] - c->w[1].hub[0];
    float fm = setup->fuel * FUEL_DENSITY;
    float fuel_rear = wb > 0.5f ? 1.0f + c->fuel_tank[2] / wb : 0.5f;
    float fuel_left = tr > 0.5f ? 0.5f + c->fuel_tank[0] / tr : 0.5f;
    setup->rear = (c->body_mass * setup->rear + fm * fuel_rear) / c->mass;
    /* The AIW pose point (below) keeps the mix it had before spec 4.2 was applied. */
    setup->aiw_right = (c->body_mass * setup->right + fm * fuel_left) / c->mass;
    setup->left = (c->body_mass * setup->left + fm * fuel_left) / c->mass;
}

/* What Mass carries besides the sprung body (spec 4.2, spec_suspension_coins 7): the PM bodies but the body,
   the driver's head and the fuel tank, whose 0.5 kg stays sprung. A corner's bodies by their name, an axle
   half on each side. */
static void unsprung_masses(SetupValues *setup) {
    int k;
    setup->unsprung_all = 0;
    for (k = 0; k < 4; k++) setup->unsprung[k] = 0;
    for (k = 0; k < D->pm_count; k++) {
        const PmItem *b = &D->pm[k];
        static const char *const pre[4] = {"fl_", "fr_", "rl_", "rr_"};
        int corner;
        if (b->kind != PM_BODY || !(b->mass > 0) || strcasecmp(b->name, "body") == 0 || strcasecmp(b->name, "driver_head") == 0 ||
            strcasecmp(b->name, "fuel_tank") == 0) {
            continue;
        }
        setup->unsprung_all += b->mass;
        for (corner = 0; corner < 4; corner++) {
            if (strncasecmp(b->name, pre[corner], 3) == 0) {
                setup->unsprung[corner] += b->mass;
                break;
            }
        }
        if (corner == 4 && strcasecmp(b->name, "rear_axle") == 0) {
            setup->unsprung[2] += 0.5f * b->mass;
            setup->unsprung[3] += 0.5f * b->mass;
        } else if (corner == 4 && strcasecmp(b->name, "front_axle") == 0) {
            setup->unsprung[0] += 0.5f * b->mass;
            setup->unsprung[1] += 0.5f * b->mass;
        }
    }
    setup->third_raw[0] = set_val_pr("SUSPENSION", "Front3rdSpring", 0);
    setup->third_raw[1] = set_val_pr("SUSPENSION", "Rear3rdSpring", 0);
}

/* The player's corner as the game sets it up (spec_suspension_coins 0.1, 2, 3, 5, 6): everything on the
   leg from PushrodSpindle to PushrodBody, s = 1/c^2 with AdjustSuspRates (default 1); its values read in
   double (hdv_pr, set_val_pr), as the game keeps them for the player (spec_multicorps 20). */
static void corner_leg(Wheel *w, const char *sec) {
    Leg *g = &w->leg;
    preal d[3], len, cc, sf, spring = set_val_pr(sec, "Spring", PR(50000.0));
    preal smult = hdv_pr(sec, "SpringMult", 0, PR(1.0)), rubber = 0, dmult = hdv_pr(sec, "DamperMult", 0, PR(1.0));
    static const preal sp_def[3] = {0, PR(-0.1), 0}, bd_def[3] = {0, PR(0.2), 0};
    int k;
    for (k = 0; k < 3; k++) d[k] = hdv_pr(sec, "PushrodBody", k, bd_def[k]) - hdv_pr(sec, "PushrodSpindle", k, sp_def[k]);
    len = PR_SQRT(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    cc = len > PR(1e-4) ? PR_FABS(d[1]) / len : PR(1.0);
    if (cc < PR(0.05)) cc = PR(0.05);
    sf = (int)hdv_f("SUSPENSION", "AdjustSuspRates", 0, 1.0f) ? PR(1.0) / (cc * cc) : PR(1.0);
    {
        /* SpringRubber: its first step is "detached" (0); it does not move the free length. */
        char key[48];
        PhysSetting *rs;
        snprintf(key, sizeof(key), "%s.SpringRubber", sec);
        rs = phys_setting_find(key);
        if (rs && pit_option(rs) != 0) rubber = set_val_pr(sec, "SpringRubber", 0);
    }
    memset(g, 0, sizeof(*g));
    g->c = cc;
    g->len = len;
    g->k = sf * smult * (spring + rubber);
    /* The free length, the wedge and the stops' thresholds come with the placement's corner loads (mb_setup). */
    g->slow_b = set_val_pr(sec, "SlowBump", PR(3000.0)) * dmult * sf;
    g->slow_r = set_val_pr(sec, "SlowRebound", PR(6000.0)) * dmult * sf;
    g->fast_b = set_val_pr(sec, "FastBump", set_val_pr(sec, "SlowBump", PR(3000.0)) * PR(0.5)) * dmult * sf;
    g->fast_r = set_val_pr(sec, "FastRebound", set_val_pr(sec, "SlowRebound", PR(6000.0)) * PR(0.5)) * dmult * sf;
    g->stage_b = sf * hdv_pr(sec, "BumpStage2", 0, 0);
    g->stage_r = sf * hdv_pr(sec, "ReboundStage2", 0, 0);
    g->kb = hdv_pr(sec, "BumpStopSpring", 0, 0) * sf;
    g->kbm = hdv_pr(sec, "BumpStopRisingSpring", 0, 0) * sf;
    g->cb = hdv_pr(sec, "BumpStopDamper", 0, 0) * sf;
    g->cbm = hdv_pr(sec, "BumpStopRisingDamper", 0, 0) * sf;
}

/* The AI car's corner: the settings as they are. */
static void ai_corner(const Car *c, Wheel *w, int i, const char *sec, float damper_mult) {
    static const char *const third[2][5] = {
        {"Front3rdSpring", "Front3rdSlowBump", "Front3rdFastBump", "Front3rdSlowRebound", "Front3rdFastRebound"},
        {"Rear3rdSpring", "Rear3rdSlowBump", "Rear3rdFastBump", "Rear3rdSlowRebound", "Rear3rdFastRebound"}};
    const char *const *t3 = third[i < 2 ? 0 : 1];
    float rubber_ai = 0, sb = set_val(sec, "SlowBump", 3000.0f), sr = set_val(sec, "SlowRebound", 6000.0f);
    char key[48];
    PhysSetting *rs;
    snprintf(key, sizeof(key), "%s.SpringRubber", sec);
    rs = phys_setting_find(key);
    if (rs && pit_option(rs) != 0) rubber_ai = rs->base + rs->step * (float)pit_option(rs);
    w->ai_ks = (set_val(sec, "Spring", 50000.0f) + rubber_ai) * hdv_f(sec, "SpringMult", 0, 1.0f) + 0.5f * set_val("SUSPENSION", t3[0], 0);
    w->ai_slope[0] = sb * damper_mult + 0.5f * set_val("SUSPENSION", t3[1], 0);
    w->ai_slope[1] = set_val(sec, "FastBump", sb * 0.5f) * damper_mult + 0.5f * set_val("SUSPENSION", t3[2], 0);
    w->ai_slope[2] = sr * damper_mult + 0.5f * set_val("SUSPENSION", t3[3], 0);
    w->ai_slope[3] = set_val(sec, "FastRebound", sr * 0.5f) * damper_mult + 0.5f * set_val("SUSPENSION", t3[4], 0);
    w->ai_stage[0] = -hdv_f(sec, "BumpStage2", 0, 0.1f);
    w->ai_stage[1] = -hdv_f(sec, "ReboundStage2", 0, -0.1f);
    /* The dry weight by the setup's CG settings alone: the fuel's place does not move it, though it moves the
       player's static loads. */
#if AI_FLOAT_EVAL
    w->ai_share = ai_dry_share(i);
    w->ai_w0 = c->body_mass * GRAVITY * w->ai_share;
#else
    {
        /* At the AI's 53 bits as the game's preparation: the HDV's Mass and the CG settings as its doubles
           (preal, the files' %lf values), the dry weight W = Mass x 9.81 in double, each wheel's share ((1 -
           rear) or rear) x ((1 - right) or right) kept in the register and its float stored, the load the share
           x W stored as a float; the rear left's share is read back from its float before its product (the game
           stores it first). */
        preal rear = set_val_pr("GENERAL", "CGRear", PR(0.5)), right = set_val_pr("GENERAL", "CGRight", PR(0.5));
        preal share = (i < 2 ? PR(1.0) - rear : rear) * ((i & 1) ? right : PR(1.0) - right);
        w->ai_share = share;
        w->ai_w0 = (i == 2 ? (preal)w->ai_share : share) * (c->pl_body_mass * AI_PREP_GRAVITY);
    }
#endif
}

/* The wheel block's brakes (spec_freins_moteur 3.1, 3.2), with the constructor's defaults. Command per
   unit of pedal: pressure x the axle's share (RearBrake is the rear one); handbrake: HandbrakePress on
   each rear wheel, with its own BrakeTorque. */
static void corner_brakes(Wheel *w, int i, const char *sec, const SetupValues *setup) {
    float share = i < 2 ? 1.0f - setup->bias : setup->bias;
    float e, duct = set_val("BODYAERO", "BrakeDuct", 0);
    /* The player's in double (spec_multicorps 20): the wheel block's %lf values, the settings' ranges in double. */
    preal tmin = PR(500.0), tmax = PR(500.0), cold = PR(-2.0e18), hot = PR(-2.0e18);
    preal fade = hdv_pr(sec, "BrakeFadeRange", 0, PR(1250.0)), p_duct = set_val_pr("BODYAERO", "BrakeDuct", 0);
    preal e0, e_pl, tmid;
    const PhysSetting *ds;
    char key[48];
    int k;
    w->friction = hdv_f(sec, "FrictionTorque", 0, 1.0f);
    PR_PL(w->pl_friction, hdv_pr(sec, "FrictionTorque", 0, PR(1.0)));
    w->ai_heat = hdv_f(sec, "BrakeHeating", 0, 0.00122f);
    w->ai_cool0 = hdv_f(sec, "BrakeCooling", 0, 0.011f);
    w->ai_cool1 = hdv_f(sec, "BrakeCooling", 1, 0.00016f) + hdv_f(sec, "BrakeDuctCooling", 0, 0.00015f) * duct;
    w->brake_max = hdv_f(sec, "BrakeTorque", 0, 1000.0f);
    w->brake_u = setup->pressure * share;
    w->brake = w->brake_max * w->brake_u;
    PR_PL(w->pl_brake_max, hdv_pr(sec, "BrakeTorque", 0, PR(1000.0)));
    PR_PL(w->pl_brake_u, setup->pl_pressure * (i < 2 ? PR(1.0) - setup->pl_bias : setup->pl_bias));
    w->hb_u = i < 2 ? 0 : setup->pl_hb_press;
    /* BrakeOptimumTemp writes tmin and tmax, BrakeResponseCurve (cold, tmin, tmax, hot) all four, each line
       over the one before; a curve's cold and hot left unwritten (the sentinel) are tmin - BrakeFadeRange
       and tmax + BrakeFadeRange. */
    for (k = 0; k < D->hdv_count; k++) {
        const Kv *b = &D->hdv[k];
        if (strcasecmp(b->sec, sec) != 0 || b->op) continue;
        if (strcasecmp(b->key, "BrakeOptimumTemp") == 0 && b->n >= 1) {
            tmin = tmax = kv_entry_pr(b, 0);
        } else if (strcasecmp(b->key, "BrakeResponseCurve") == 0 && b->n >= 4) {
            cold = kv_entry_pr(b, 0);
            tmin = kv_entry_pr(b, 1);
            tmax = kv_entry_pr(b, 2);
            hot = kv_entry_pr(b, 3);
        }
    }
    /* The bounds in kelvins as the game prepares them (the disc's temperature is kept in kelvins): each value
       read + 273.16; a curve's cold and hot left unwritten are T_min - BrakeFadeRange and BrakeFadeRange +
       T_max of those, the sentinel's test as the game's, against -1e18 as a float (the double
       -9.999999843067494e17); the slopes pi / (cold - T_min) and pi / (hot - T_max) of the differences in
       kelvins, with the double pi. */
    {
        preal tmin_k = tmin + PL_KELVIN, tmax_k = tmax + PL_KELVIN;
        preal cold_k = cold >= PR(-9.999999843067494e17) ? cold + PL_KELVIN : tmin_k - fade;
        preal hot_k = hot >= PR(-9.999999843067494e17) ? hot + PL_KELVIN : fade + tmax_k;
        w->brake_tmin = tmin_k;
        w->brake_tmax = tmax_k;
        w->brake_cold = cold_k;
        w->brake_hot = hot_k;
        w->brake_cf = cold_k - tmin_k < 0 ? PL_PI / (cold_k - tmin_k) : 0;
        w->brake_cc = hot_k - tmax_k > 0 ? PL_PI / (hot_k - tmax_k) : 0;
    }
    /* Disc thickness: the setting's, and e0 that of the range's last step; the heating and cooling rates are
       given for e0 (the duct's with the speed term). */
    snprintf(key, sizeof(key), "%s.BrakeDisc", sec);
    ds = phys_setting_find(key);
    e = ds ? phys_setting_value(ds) : 0;
    e_pl = ds ? setting_value_pr(ds) : 0;
#if PR_FLOAT
    e0 = ds ? ds->base + ds->step * (float)(ds->count - 1) : 0;
#else
    e0 = ds ? (double)(ds->count - 1) * setting_dstep_pl(ds) + setting_base_pl(ds) : 0;
#endif
    w->brake_h = hdv_pr(sec, "BrakeHeating", 0, PR(0.00122)) * e0;
    w->brake_a0 = hdv_pr(sec, "BrakeCooling", 0, PR(0.011)) * e0;
    w->brake_a1 = (hdv_pr(sec, "BrakeCooling", 1, PR(0.00016)) + hdv_pr(sec, "BrakeDuctCooling", 0, PR(0.00015)) * p_duct) * e0;
    /* Wear in P (T / Tmid)^3: BrakeWearRate is per watt at the middle of the optimum (K): the game's middle of
       the two bounds in kelvins. */
    tmid = (w->brake_tmax + w->brake_tmin) * PR(0.5);
    w->brake_wear = tmid > PR(1.0) ? hdv_pr(sec, "BrakeWearRate", 0, PR(2.6e-5)) / (tmid * tmid * tmid) : 0;
    w->brake_fail[0] = hdv_pr(sec, "BrakeFailure", 0, PR(0.0065));
    w->brake_fail[1] = hdv_pr(sec, "BrakeFailure", 1, PR(0.0005));
    w->spin_base = hdv_f(sec, "SpinInertia", 0, 1.0f);
    w->disc_k = hdv_f(sec, "BrakeDiscInertia", 0, 0.7f);
    PR_PL(w->pl_spin_base, hdv_pr(sec, "SpinInertia", 0, PR(1.0)));
    PR_PL(w->pl_disc_k, hdv_pr(sec, "BrakeDiscInertia", 0, PR(0.7)));
    if (e != w->disc_set || !g_loaded) {
        /* A new disc thickness is a new disc (its failure thickness is drawn when the car is placed). */
        w->disc_set = e;
        PR_PL(w->pl_disc_set, e_pl);
        w->disc = w->pl_disc_set;
        w->disc_fail = 0;
        w->brake_cu = w->pl_brake_max;
    }
    w->spin_inertia = w->pl_spin_base + w->pl_disc_k * e_pl;
}

/* Corner i of the player's and the AI's car: its ride height, springs, dampers, stops, leg, tyre, AI
   corner and brakes; its heights and ride height summed into setup. */
static void corner_settings(Car *c, int i, SetupValues *setup) {
    Wheel *w = &c->w[i];
    const char *sec = k_corner_sec[i];
    float rh = set_val(sec, "RideHeight", 0);
    float rh0 = hdv_f(sec, "RideHeightRange", 0, rh);
    float axle = i < 2 ? 1.0f - setup->rear : setup->rear;
    float side = (i & 1) ? 1.0f - setup->left : setup->left;
    float damper_mult = hdv_f(sec, "DamperMult", 0, 1.0f);
    const Tyre *ty = &c->tyre[i];
    float mr = 1.0f, mr2, mr4;
    w->hub[1] = w->visual[1] - (rh - rh0);
    w->ride_height = rh;
    PR_PL(w->pl_ride_height, set_val_pr(sec, "RideHeight", 0));
    /* Spring and damper act along the pushrod; without AdjustSuspRates the wheel feels the motion ratio. */
    {
        const Kv *ps = kv_find(D->hdv, D->hdv_count, sec, "PushrodSpindle");
        const Kv *pb = kv_find(D->hdv, D->hdv_count, sec, "PushrodBody");
        if (ps && pb && ps->n >= 3 && pb->n >= 3 && !(int)hdv_f("SUSPENSION", "AdjustSuspRates", 0, 1.0f)) {
            float d[3] = {pb->v[0] - ps->v[0], pb->v[1] - ps->v[1], pb->v[2] - ps->v[2]};
            float len = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
            if (len > 1e-3f) mr = fabsf(d[1]) / len;
        }
    }
    mr2 = mr * mr;
    mr4 = mr2 * mr2;
    w->motion_ratio = mr;
    w->spring = set_val(sec, "Spring", 50000.0f) * hdv_f(sec, "SpringMult", 0, 1.0f) * mr2;
    w->bump = set_val(sec, "SlowBump", 3000.0f) * damper_mult;
    w->rebound = set_val(sec, "SlowRebound", 6000.0f) * damper_mult;
    /* ApplySlowToFastDampers acts on the fast steps (garage_rules), not on these values. */
    w->fast_bump = set_val(sec, "FastBump", w->bump * 0.5f) * damper_mult;
    w->fast_rebound = set_val(sec, "FastRebound", w->rebound * 0.5f) * damper_mult;
    w->bump *= mr2;
    w->rebound *= mr2;
    w->fast_bump *= mr2;
    w->fast_rebound *= mr2;
    /* Stage speeds and travels are measured at the damper; everything below is in wheel terms. */
    w->bump_stage = hdv_f(sec, "BumpStage2", 0, 0.1f) / mr;
    w->rebound_stage = fabsf(hdv_f(sec, "ReboundStage2", 0, -0.1f)) / mr;
    /* Stops, as wheel travel from the static pose (spec 4.7): the bump stop after BumpTravel + ride height - Packer,
       the rebound stop past ReboundTravel + ride height (negative: droop). Game defaults 0. */
    w->bump_travel = (hdv_f(sec, "BumpTravel", 0, 0) + rh - set_val(sec, "Packer", 0)) / mr;
    w->rebound_travel = (hdv_f(sec, "ReboundTravel", 0, 0) + rh) / mr;
    w->stop_spring = hdv_f(sec, "BumpStopSpring", 0, 0) * mr2;
    w->stop_rising = hdv_f(sec, "BumpStopRisingSpring", 0, 0) * mr4;
    w->stop_damper = hdv_f(sec, "BumpStopDamper", 0, 0) * mr2;
    w->stop_rising_damper = hdv_f(sec, "BumpStopRisingDamper", 0, 0) * mr4;
    corner_leg(w, sec);
    /* ToeIn is the axle's total toe: half on each wheel (spec 4.4). */
    w->toe = 0.5f * set_val("SUSPENSION", i < 2 ? "FrontToeIn" : "RearToeIn", 0) * 3.14159265f / 180.0f;
    w->cold_press = set_val(sec, "Pressure", 150.0f);
    w->tyre_rate = ty->spring_base + ty->spring_kpa * w->cold_press;
    PR_PL(w->pl_cold_press, set_val_pr(sec, "Pressure", PR(150.0)));
    PR_PL(w->pl_tyre_rate, ty->pl_spring_base + ty->pl_spring_kpa * w->pl_cold_press);
    /* Once mounted the player's tyre keeps the rate of its pressure now, the setup's pressure counting at the next
       mount (spec_pneu_joueur 2). */
    if (g_loaded && !c->ai_body) tyre_rate_set(w, tyre_rate_at(c, i, w->pressure));
    w->camber = set_val(sec, "Camber", 0);
    w->static_load = setup->weight * axle * side;
    ai_corner(c, w, i, sec, damper_mult);
    corner_brakes(w, i, sec, setup);
    w->roll_radius = ty->radius > 0.1f ? ty->radius : w->radius;
    PR_PL(w->pl_roll_radius, ty->pl_radius > PR(0.1) ? ty->pl_radius : (preal)w->radius);
    setup->ground += w->hub[1] - w->radius;
    setup->ride += rh;
}

/* The AI car's bump stops, one per axle: it gives when the travel left falls under the mean of max(Packer, half
   the third packer) - BumpTravel of its two wheels. */
static void ai_bump_stops(Car *c) {
    int ax, j;
    for (ax = 0; ax < 2; ax++) {
        float pk3 = 0.5f * set_val("SUSPENSION", ax ? "Rear3rdPacker" : "Front3rdPacker", 0);
        c->ai_stop_at[ax] = c->ai_stop_k[ax] = c->ai_stop_k2[ax] = 0;
        for (j = 0; j < 2; j++) {
            const char *sec = k_corner_sec[2 * ax + j];
            float sm = hdv_f(sec, "SpringMult", 0, 1.0f);
            c->ai_stop_at[ax] += 0.5f * (sim_fmaxf(set_val(sec, "Packer", 0), pk3) - hdv_f(sec, "BumpTravel", 0, 0));
            c->ai_stop_k[ax] += 0.25f * hdv_f(sec, "BumpStopSpring", 0, 0) * sm;
            c->ai_stop_k2[ax] += 0.25f * hdv_f(sec, "BumpStopRisingSpring", 0, 0) * sm;
        }
    }
}

/* CGHeight is the sprung body's own height over the reference plane (spec 4.2, spec_suspension_coins 7,
   default 0.2); the unsprung bodies sit at their wheel centres, the tank (0.5 kg + fuel) at FuelTankPos
   less its spring's static sag. */
static void cg_height(Car *c, const SetupValues *setup) {
    float plane = setup->ground + setup->ride, assigned = 0, moment = 0, body, tank, avg_hub = 0;
    c->ai_plane = plane;
    float motion = hdv_f("GENERAL", "FuelTankMotion", 0, 560.0f);
    int k;
    for (k = 0; k < 4; k++) {
        moment += setup->unsprung[k] * (c->w[k].hub[1] - plane);
        assigned += setup->unsprung[k];
        avg_hub += 0.25f * (c->w[k].hub[1] - plane);
    }
    moment += (setup->unsprung_all - assigned) * avg_hub;
    body = c->body_mass - setup->unsprung_all - 0.5f;
    if (!(body > 1.0f)) body = c->body_mass - 0.5f;
    tank = 0.5f + (c->mass - c->body_mass);
    moment += body * hdv_f("GENERAL", "CGHeight", 0, 0.2f);
    {
        /* The CG without fuel (the tank's 0.5 kg kept) and the tank's anchor, for the player's tank mass
           (spec_freins_moteur 5): the anchor sits mid rear axle on the reference plane + FuelTankPos. */
        float ty = c->fuel_tank[1] - (motion > 1.0f ? GRAVITY / motion : 0);
        c->cg_dry[1] = plane + (moment + 0.5f * ty) / (body + setup->unsprung_all + 0.5f);
        c->tank_at[1] = plane + ty;
    }
    moment += tank * (c->fuel_tank[1] - (motion > 1.0f ? GRAVITY / motion : 0));
    c->cg[1] = plane + moment / (body + setup->unsprung_all + tank);
}

/* The AI object's CG: between the means of the left and right wheels by CGRight, of the front and rear ones
   by CGRear, the setup's values as they are; at 40 % of the tank's height over the reference plane. */
static void ai_centre_of_gravity(Car *c) {
    float h40 = 0, lx = 0.5f * (c->w[0].hub[0] + c->w[2].hub[0]), rx = 0.5f * (c->w[1].hub[0] + c->w[3].hub[0]);
    float fz = 0.5f * (c->w[0].hub[2] + c->w[1].hub[2]), rz = 0.5f * (c->w[2].hub[2] + c->w[3].hub[2]);
    c->ai_hcg = ai_table_cg(c, &h40);
    c->ai_cg[0] = lx + (rx - lx) * set_val("GENERAL", "CGRight", 0.5f);
    c->ai_cg[1] = c->ai_plane + h40;
    c->ai_cg[2] = fz + (rz - fz) * set_val("GENERAL", "CGRear", 0.5f);
    if (c->ai_body) memcpy(c->cg, c->ai_cg, sizeof(c->cg));
}

static void aero_centres(Car *c, const SetupValues *setup, float zf, float zr) {
    static const char *const sec[3] = {"BODYAERO", "FRONTWING", "REARWING"};
    static const char *const pre[3] = {"Body", "FW", "RW"};
    int e;
    for (e = 0; e < 3; e++) {
        Wing *a = &c->aero[e];
        char key[32];
        snprintf(key, sizeof(key), "%sCenter", pre[e]);
        a->center[0] = hdv_f(sec[e], key, 0, 0);
        a->center[1] = setup->ground + setup->ride + hdv_f(sec[e], key, 1, 0);
        a->center[2] = (e == 1 ? zf : zr) + hdv_f(sec[e], key, 2, 0);
        /* The coefficients take each setting's value, min + step x setting (spec 4.14.1), not its step. */
        if (e == 0) {
            PhysSetting *rs = phys_setting_find("BODYAERO.Radiator");
            c->radiator = hdv_f("BODYAERO", "RadiatorRange", 0, 0) +
                          hdv_f("BODYAERO", "RadiatorRange", 1, 1) * (rs ? (float)rs->setting : hdv_f("BODYAERO", "RadiatorSetting", 0, 0));
            PR_PL(c->pl_radiator, hdv_pr("BODYAERO", "RadiatorRange", 0, 0) +
                                      hdv_pr("BODYAERO", "RadiatorRange", 1, PR(1.0)) *
                                          (rs ? (preal)rs->setting : hdv_pr("BODYAERO", "RadiatorSetting", 0, 0)));
            body_aero_set(c);
        } else {
            float s = set_val(sec[e], pre[e], 0);
#if !PR_FLOAT
            preal ps = set_val_pr(sec[e], pre[e], 0);
#endif
            snprintf(key, sizeof(key), "%sDragParams", pre[e]);
            /* A wing acts only once its DragParams were read (spec 4.14.2). */
            if (!kv_find(D->hdv, D->hdv_count, sec[e], key)) {
                a->drag = a->lift = 0;
                PR_PL(a->pl_drag, 0);
                PR_PL(a->pl_lift, 0);
                continue;
            }
            a->drag = hdv_f(sec[e], key, 0, 0) + hdv_f(sec[e], key, 1, 0) * s + hdv_f(sec[e], key, 2, 0) * s * s;
            PR_PL(a->pl_drag, hdv_pr(sec[e], key, 0, 0) + hdv_pr(sec[e], key, 1, 0) * ps + hdv_pr(sec[e], key, 2, 0) * ps * ps);
            snprintf(key, sizeof(key), "%sLiftParams", pre[e]);
            a->lift = hdv_f(sec[e], key, 0, 0) + hdv_f(sec[e], key, 1, 0) * s + hdv_f(sec[e], key, 2, 0) * s * s;
            PR_PL(a->pl_lift, hdv_pr(sec[e], key, 0, 0) + hdv_pr(sec[e], key, 1, 0) * ps + hdv_pr(sec[e], key, 2, 0) * ps * ps);
        }
    }
}

/* The centres of gravity (the player's, without fuel, the AI's, the AIW pose point's), the graphical
   offset and the aero centres, from the corners' places and the setup's shares. */
static void centres_of_gravity(Car *c, const SetupValues *setup) {
    float xl = c->w[0].hub[0], xr = c->w[1].hub[0];
    float zf = c->w[0].hub[2], zr = c->w[2].hub[2];
    c->cg[0] = xr + setup->left * (xl - xr);
    cg_height(c, setup);
    c->cg[2] = zf + setup->rear * (zr - zf);
    {
        float wb = zr - zf, tr = xl - xr;
        float rear0 = set_val("GENERAL", "CGRear", 0.5f), left0 = 1.0f - set_val("GENERAL", "CGRight", 0.5f);
        c->cg_dry[0] = xr + left0 * (xl - xr);
        c->cg_dry[2] = zf + rear0 * (zr - zf);
        c->tank_at[0] = xr + (tr > 0.5f ? 0.5f + c->fuel_tank[0] / tr : 0.5f) * (xl - xr);
        c->tank_at[2] = zf + (wb > 0.5f ? 1.0f + c->fuel_tank[2] / wb : 0.5f) * (zr - zf);
        memcpy(c->cg_set, c->cg, sizeof(c->cg_set));
    }
#if !PR_FLOAT
    pl_tank_setup(c);
#endif
    ai_centre_of_gravity(c);
    /* The AIW pose point uses the CG without fuel, with CGRight as the share on the right wheels
       (+x is left in the model frame). */
    c->aiw_cgx = xl + setup->aiw_right * (xr - xl);
    c->aiw_cgz = zf + setup->rear * (zr - zf);
    c->go[0] = hdv_f("GENERAL", "GraphicalOffset", 0, 0);
    c->go[1] = hdv_f("GENERAL", "GraphicalOffset", 1, 0);
    c->go[2] = hdv_f("GENERAL", "GraphicalOffset", 2, 0);
    /* Aero centres on the reference plane: FWCenter from the middle of the front axle, BodyCenter and
       RWCenter from the middle of the rear one (the HDV comments, and the game: spec_reglages A.1). A missing
       centre is 0 there (spec 4.14.4). */
    aero_centres(c, setup, zf, zr);
}

static void ai_bar_values(Car *c) {
    int i;
    for (i = 0; i < 2; i++) {
        /* The bars' values, which the AI object takes as its bars (the AI's preparation, front and rear, by the
           player's law: spec_suspension_coins 4; then x AISpringRate x 0.5, pulled to their mean by AIEvenSuspension,
           ai_bars): the setting's value v + Base with SpringBasedAntiSway, else Rate[0] v^Rate[1] + Base (Rate (0, 0)
           by default); the front one none at v = 0 with AllowNoAntiSway (default 1), the rear one never. */
        const char *pre = i ? "RearAntiSway" : "FrontAntiSway";
        char key[48];
        float v = set_val("SUSPENSION", pre, 0), value;
        snprintf(key, sizeof(key), "%sBase", pre);
        value = hdv_f("SUSPENSION", key, 0, 0);
        if ((int)hdv_f("SUSPENSION", "SpringBasedAntiSway", 0, 0)) {
            value += v;
        } else {
            snprintf(key, sizeof(key), "%sRate", pre);
            value += hdv_f("SUSPENSION", key, 0, 0) * sim_powf(v, hdv_f("SUSPENSION", key, 1, 0));
        }
        if (i == 0 && v == 0.0f && (int)hdv_f("SUSPENSION", "AllowNoAntiSway", 0, 1.0f)) value = 0;
        c->arb[i] = value;
    }
}

/* The player's anti-roll bars and third elements (spec_suspension_coins 1, 4): a = (1/c_L^2 + 1/c_R^2)/2 of
   the axle's legs with AdjustSuspRates, else 1. */
static void bars_and_third_elements(Car *c, const SetupValues *setup) {
    int adjust = (int)hdv_f("SUSPENSION", "AdjustSuspRates", 0, 1.0f);
    int ax;
    c->third_on = 0;
    for (ax = 0; ax < 2; ax++) {
        const Wheel *wl = &c->w[ax * 2], *wr = &c->w[ax * 2 + 1];
        preal a = adjust ? PR(0.5) * (PR(1.0) / (wl->leg.c * wl->leg.c) + PR(1.0) / (wr->leg.c * wr->leg.c)) : PR(1.0);
        const char *pre = ax ? "Rear" : "Front";
        char key[48];
        preal v, value;
        Leg *t = &c->third[ax];
        /* Bar value: v + Base when spring based, else Rate0 v^Rate1 + Base; the front one is none at v = 0 with
           AllowNoAntiSway (default 1). Read in double for the player, as its legs. */
        snprintf(key, sizeof(key), "%sAntiSway", pre);
        v = set_val_pr("SUSPENSION", key, 0);
        snprintf(key, sizeof(key), "%sAntiSwayBase", pre);
        value = hdv_pr("SUSPENSION", key, 0, 0);
        if ((int)hdv_f("SUSPENSION", "SpringBasedAntiSway", 0, 0)) {
            value += v;
        } else {
            snprintf(key, sizeof(key), "%sAntiSwayRate", pre);
            value += hdv_pr("SUSPENSION", key, 0, 0) * PR_POW(v, hdv_pr("SUSPENSION", key, 1, 0));
        }
        if (ax == 0 && v == PR(0.0) && (int)hdv_f("SUSPENSION", "AllowNoAntiSway", 0, 1.0f)) value = 0;
        c->bar_k[ax] = PR(0.5) * value * a;
        /* Third element: the corner law on the mean leg compression, times a, without SpringMult or DamperMult;
           its zero is the corners' free lengths, its stops use the axle's mean ride height and deflection. */
        memset(t, 0, sizeof(*t));
        t->c = PR(1.0);
#define THIRD_KEY(name) (snprintf(key, sizeof(key), "%s3rd%s", pre, name), key)
        t->k = setup->third_raw[ax] * a;
        t->slow_b = set_val_pr("SUSPENSION", THIRD_KEY("SlowBump"), 0) * a;
        t->fast_b = set_val_pr("SUSPENSION", THIRD_KEY("FastBump"), 0) * a;
        t->slow_r = set_val_pr("SUSPENSION", THIRD_KEY("SlowRebound"), 0) * a;
        t->fast_r = set_val_pr("SUSPENSION", THIRD_KEY("FastRebound"), 0) * a;
        t->stage_b = hdv_pr("SUSPENSION", THIRD_KEY("BumpStage2"), 0, 0) * a;
        t->stage_r = hdv_pr("SUSPENSION", THIRD_KEY("ReboundStage2"), 0, 0) * a;
        t->kb = hdv_pr("SUSPENSION", THIRD_KEY("BumpStopSpring"), 0, 0) * a;
        t->kbm = hdv_pr("SUSPENSION", THIRD_KEY("BumpStopRisingSpring"), 0, 0) * a;
        t->cb = hdv_pr("SUSPENSION", THIRD_KEY("BumpStopDamper"), 0, 0) * a;
        t->cbm = hdv_pr("SUSPENSION", THIRD_KEY("BumpStopRisingDamper"), 0, 0) * a;
        /* Its stops' thresholds come with the placement (mb_setup); its zero is the mean of the corners' free
           lengths (spec_suspension_coins 1). */
        if (t->k != 0 || t->slow_b != 0 || t->fast_b != 0 || t->slow_r != 0 || t->fast_r != 0 || t->kb != 0 ||
            t->kbm != 0 || t->cb != 0 || t->cbm != 0) {
            c->third_on = 1;
        }
    }
}

static void driveline_settings(Car *c) {
    int i;
    const char *wd = hdv_s("DRIVELINE", "WheelDrive");
    int n = (int)hdv_f("DRIVELINE", "ForwardGears", 0, 5);
    int fwd = strcasecmp(wd, "FRONT") == 0 || strcasecmp(wd, "FOUR") == 0;
    int rwd = strcasecmp(wd, "FRONT") != 0;
    c->driven_count = 0;
    c->four_wheel = fwd && rwd;
    for (i = 0; i < 4; i++) {
        c->w[i].driven = i < 2 ? fwd : rwd;
        c->driven_count += c->w[i].driven;
    }
    if (n < 1) n = 1;
    if (n > PHYS_GEARS_MAX) n = PHYS_GEARS_MAX;
    c->gear_count = n;
    D->gear_base_ok = 0;
    for (i = 1; i <= n; i++) {
        char key[24];
        snprintf(key, sizeof(key), "Gear%d", i);
        c->gear_ratio[i] = gear_from_list((int)set_val("DRIVELINE", key, (float)i), 3.0f / (float)i);
    }
    c->reverse_ratio = gear_from_list((int)set_val("DRIVELINE", "Reverse", 0), 3.2f);
    {
        int fi = (int)set_val("DRIVELINE", "FinalDrive", 0);
        c->final_drive = fi >= 0 && fi < D->final_list_count ? D->final_list[fi] : 4.0f;
    }
    c->clutch_torque = hdv_f("DRIVELINE", "ClutchTorque", 0, 400.0f);
    c->clutch_inertia = hdv_f("DRIVELINE", "ClutchInertia", 0, 0.02f);
    c->clutch_rate = hdv_f("DRIVELINE", "ClutchEngageRate", 0, 0.4f);
    c->upshift_delay = hdv_f("DRIVELINE", "UpshiftDelay", 0, 0.2f);
    c->downshift_delay = hdv_f("DRIVELINE", "DownshiftDelay", 0, 0.2f);
    c->upshift_clutch = hdv_f("DRIVELINE", "UpshiftClutchTime", 0, 0.3f);
    c->downshift_clutch = hdv_f("DRIVELINE", "DownshiftClutchTime", 0, 0.3f);
    c->blip = hdv_f("DRIVELINE", "DownshiftBlipThrottle", 0, 0.5f);
    c->diff_power = set_val("DRIVELINE", "DiffPower", 0);
    c->diff_coast = set_val("DRIVELINE", "DiffCoast", 0);
    c->diff_preload = set_val("DRIVELINE", "DiffPreload", 0);
    c->diff_pump = hdv_f("DRIVELINE", "DiffPumpTorque", 0, 0) * set_val("DRIVELINE", "DiffPump", 0);
}

/* AI physics: brakes are the mean of the axle's two corners times the axle share, without the
   setup's pressure; BrakeTorqueAI and SpinInertiaAI replace the player's values when the HDV has them. */
static void ai_brakes(Car *c, const SetupValues *setup) {
    int i;
    float s;
    for (i = 0; i < 4; i++) {
        Wheel *w = &c->w[i];
        int a = i & 2;
        float share = i < 2 ? 1.0f - setup->bias : setup->bias;
        /* The axle's two BrakeTorqueAI when both are above 0, else its two BrakeTorque. */
        float t0 = hdv_f(k_corner_sec[a], "BrakeTorqueAI", 0, 0), t1 = hdv_f(k_corner_sec[a + 1], "BrakeTorqueAI", 0, 0);
        if (!(t0 > 0) || !(t1 > 0)) {
            t0 = hdv_f(k_corner_sec[a], "BrakeTorque", 0, 1500.0f);
            t1 = hdv_f(k_corner_sec[a + 1], "BrakeTorque", 0, 1500.0f);
        }
        w->ai_brake = 0.5f * (t0 + t1) * share;
        /* Twice SpinInertiaAI, or twice SpinInertia when it is 0 or absent (the wheel block's inertia, to which the
           pass adds the engine's share in gear); no disc term. */
        w->ai_inertia = hdv_f(k_corner_sec[i], "SpinInertiaAI", 0, 0);
        if (w->ai_inertia == 0) w->ai_inertia = w->spin_base;
        w->ai_inertia *= 2.0f;
        if (!(w->ai_inertia > 0.01f)) w->ai_inertia = 0.01f;
    }
    for (i = 0; i < 3; i++) {
        s = hdv_f("GENERAL", "AITorqueStab", i, 1.0f);
        if (i == 2 && s < 1.0f) s = sim_fminf(1.5f * s, 1.0f);
        c->ai_stab[i] = s > 0.01f ? s : 0.01f;
    }
}

void phys_apply_settings(void) {
    Car *c = &g_car;
    SetupValues setup;
    /* A setting without its range is 0 (spec_freins_moteur 3.1): fuel, brake pressure, rear share, handbrake. */
    setup.fuel = set_val("GENERAL", "Fuel", 0);
    setup.rear = set_val("GENERAL", "CGRear", 0.5f);
    /* CGRight is the share of the weight on the right wheels (spec 4.2); the port used it for the left ones. */
    setup.right = set_val("GENERAL", "CGRight", 0.5f);
    setup.left = 1.0f - setup.right;
    setup.aiw_right = setup.right;
    setup.pressure = set_val("CONTROLS", "BrakePressure", 0);
    setup.bias = set_val("CONTROLS", "RearBrake", 0);
    /* The player's in double, as the game's ranges (spec_freins_moteur 3.2: min + step x notch); the handbrake's the
       player's alone. */
#if !PR_FLOAT
    setup.pl_pressure = set_val_pr("CONTROLS", "BrakePressure", 0);
    setup.pl_bias = set_val_pr("CONTROLS", "RearBrake", 0);
#endif
    setup.pl_hb_press = set_val_pr("CONTROLS", "HandbrakePress", 0);
    brake_bias_settings(c, &setup);
    int i, mount;
    setup.ground = 0;
    setup.ride = 0;
    garage_rules();
    c->body_mass = hdv_f("GENERAL", "Mass", 0, 1000.0f);
    PR_PL(c->pl_body_mass, hdv_pr("GENERAL", "Mass", 0, PR(1000.0)));
    c->fuel = setup.fuel;
    PR_PL(c->pl_fuel, set_val_pr("GENERAL", "Fuel", 0));
    c->mass = c->body_mass + setup.fuel * FUEL_DENSITY;
    c->tank_m = c->pen_mass + c->pl_fuel * PL_FUEL_DENSITY;
    c->inertia[0] = hdv_f("GENERAL", "Inertia", 0, 1500.0f);
    c->inertia[1] = hdv_f("GENERAL", "Inertia", 1, 1700.0f);
    c->inertia[2] = hdv_f("GENERAL", "Inertia", 2, 400.0f);
    memcpy(c->inertia0, c->inertia, sizeof(c->inertia0));
    for (i = 0; i < 3; i++) {
        c->fuel_tank[i] = hdv_f("GENERAL", "FuelTankPos", i, 0);
        PR_PL(c->pl_fuel_tank[i], hdv_pr("GENERAL", "FuelTankPos", i, 0));
    }
    aid_penalties(c);
    body_aero_settings(c);
    c->up_grip = hdv_f("CONTROLS", "AutoUpshiftGripThresh", 0, 0.6f);
    c->down_grip = hdv_f("CONTROLS", "AutoDownshiftGripThresh", 0, 0.6f);
    traction_and_abs(c);
    {
        PhysSetting *eb = phys_setting_find("ENGINE.EngineBrakingMap");
        c->engine_brake_map = eb ? setting_value_pr(eb) : 0;
    }
    c->steer_lock = set_val("CONTROLS", "SteerLock", 15.0f) * 3.14159265f / 180.0f;
    {
        const PhysSetting *sl = phys_setting_find("CONTROLS.SteerLock");
#if PR_FLOAT
        c->steer_max = sl && sl->count > 0 ? (sl->base + sl->step * (float)(sl->count - 1)) * 3.14159265f / 180.0f : c->steer_lock;
#else
        /* The player's in double as the game's range reader and its notch rule (steer_lock_pl). */
        c->pl_steer_lock = sl ? steer_lock_pl(sl, pit_option(sl)) : 15.0 * 0.017453292519943295;
        c->steer_max = sl && sl->count > 0 ? steer_lock_pl(sl, sl->count - 1) : c->pl_steer_lock;
#endif
        if (c->steer_max < c->pl_steer_lock) c->steer_max = c->pl_steer_lock;
    }
    tyre_compounds(c, &mount);
    {
        float limit = c->rev_limit;
        PhysSetting *s = phys_setting_find("ENGINE.RevLimit");
        if (s) limit = phys_setting_value(s);
        c->rev_limit = limit;
        if (s) PR_PL(c->pl_rev_limit, setting_value_pr(s));
    }
    setup.weight = c->mass * GRAVITY;
    geometry();
    fuel_weight_shares(c, &setup);
    unsprung_masses(&setup);
    for (i = 0; i < 4; i++) {
        corner_settings(c, i, &setup);
    }
    setup.ground *= 0.25f;
    setup.ride *= 0.25f;
    ai_bump_stops(c);
    centres_of_gravity(c, &setup);
    ai_bar_values(c);
    bars_and_third_elements(c, &setup);
    driveline_settings(c);
    trans_setup(c);
    engine_table();
    ai_brakes(c, &setup);
    player_aero_setup(c);
    /* The AI's aero (spec_ai_physics 16): its elements from the player's reading, then the preparation (again when the
       car takes its vehicle's AI rates, phys_ai_rates: the heights hang on the AI's wheel rates). */
    ai_aero_read(c);
    ai_aero_setup(c);
    load_feelers();
    /* A new compound on an axle: new tyres there, with the setup's pressures. */
    if (mount && g_loaded) tyre_mount(c, mount);
    /* The player's multibody model, at the load and at every setup change (spec_multicorps 7): built again and
       put at its static pose about the body where it stands. */
    if ((D == &g_def0 || c->ai_full) && !c->ai_body && mb_setup(c) && g_loaded) mb_place(c);
}

const char *const k_feelers[] = {
    "FeelerFrontLeft", "FeelerFrontRight", "FeelerRearLeft", "FeelerRearRight",
    "FeelerFront", "FeelerRear", "FeelerRight", "FeelerLeft",
    "FeelerTopFrontLeft", "FeelerTopFrontRight", "FeelerTopRearLeft", "FeelerTopRearRight", "FeelerBottom",
};

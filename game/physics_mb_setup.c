/* SPDX-License-Identifier: MPL-2.0 */
/* Copyright (c) 2026 retromodding90 and the Open-rFactor contributors */
/* The player's multibody model built from the PM and the car (spec_multicorps 7): its bodies, joints, legs and
   their placement. */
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

int mb_player(const Car *c) {
    return c->mb_id == 1 && mb_on(c);
}

/* ---------- placement (spec 7) ---------- */

static int pm_index(const char *name) {
    int i;
    if (!name || !name[0]) return -1;
    for (i = 0; i < D->pm_count; i++) {
        if (D->pm[i].kind == PM_BODY && strcasecmp(D->pm[i].name, name) == 0) return i;
    }
    return -1;
}

/* 3x3 helpers in double, columns = axes (the spec's R): m[3 r + c]. */
void m3_rotvec(const double v[3], double m[9]) {
    double a = sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]), x = 0, y = 0, z = 0, c = sim_cos(a), s = sim_sin(a), t = 1.0 - c;
    if (a > 0) {
        x = v[0] / a;
        y = v[1] / a;
        z = v[2] / a;
    }
    m[0] = c + x * x * t;     m[1] = x * y * t - z * s; m[2] = x * z * t + y * s;
    m[3] = y * x * t + z * s; m[4] = c + y * y * t;     m[5] = y * z * t - x * s;
    m[6] = z * x * t - y * s; m[7] = z * y * t + x * s; m[8] = c + z * z * t;
}

static void m3_mul(const double a[9], const double b[9], double o[9]) {
    double t[9];
    int r, c;
    for (r = 0; r < 3; r++) {
        for (c = 0; c < 3; c++) t[3 * r + c] = a[3 * r] * b[c] + a[3 * r + 1] * b[3 + c] + a[3 * r + 2] * b[6 + c];
    }
    memcpy(o, t, sizeof(t));
}

static void m3_vec(const double m[9], const double v[3], double o[3]) {
    double x = m[0] * v[0] + m[1] * v[1] + m[2] * v[2];
    double y = m[3] * v[0] + m[4] * v[1] + m[5] * v[2];
    double z = m[6] * v[0] + m[7] * v[1] + m[8] * v[2];
    o[0] = x;
    o[1] = y;
    o[2] = z;
}

/* The spec's R (columns = axes) as the port's rows. */
static void m3_rows(const double m[9], mbreal r[9]) {
    int i, k;
    for (i = 0; i < 3; i++) {
        for (k = 0; k < 3; k++) r[3 * i + k] = (mbreal)m[3 * k + i];
    }
}

static double d3_len(const double v[3]) {
    return sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
}

/* Which corner a body name belongs to: fl_ fr_ rl_ rr_, else -1. */
static int corner_of(const char *name) {
    static const char *const pre[4] = {"fl_", "fr_", "rl_", "rr_"};
    int i;
    for (i = 0; i < 4; i++) {
        if (strncasecmp(name, pre[i], 3) == 0) return i;
    }
    return -1;
}

/* The wheel positions in the model frame (spec 7 point 1, spec_placement 3.1, spec_physique_inventaire 9.4): the
   model's tyre centres; AlignWheels (default 1) averages each axle's z; with AlignWheels or CenterWheelsOnBodyX the x
   are recentred keeping each axle's half track, on the middle of the race model's root box ((min + max) / 2 of the
   vertices of the root instance's meshes of the best mark, the box the feeler generation reads, SpinFeelShape) with
   CenterWheelsOnBodyX, on the mean of the four x without it; then FrontWheelTrack, RearWheelTrack, LeftWheelBase,
   RightWheelBase impose their value around the current middle, whatever AlignWheels. No installed car has
   CenterWheelsOnBodyX; without a race model (the harness) the mean stays. */
static void mb_wheel_xz(const Car *c, double wx[4], double wz[4]) {
    int i;
    double v;
    for (i = 0; i < 4; i++) {
        wx[i] = c->w[i].visual[0];
        wz[i] = c->w[i].visual[2];
    }
    if ((int)hdv_pr("SUSPENSION", "AlignWheels", 0, 1.0f)) {
        wz[0] = wz[1] = 0.5 * (wz[0] + wz[1]);
        wz[2] = wz[3] = 0.5 * (wz[2] + wz[3]);
    }
    if ((int)hdv_pr("SUSPENSION", "AlignWheels", 0, 1.0f) || (int)hdv_pr("SUSPENSION", "CenterWheelsOnBodyX", 0, 0)) {
        double mx = 0.25 * (wx[0] + wx[1] + wx[2] + wx[3]), hf = 0.5 * (wx[0] - wx[1]), hr = 0.5 * (wx[2] - wx[3]);
        if ((int)hdv_pr("SUSPENSION", "CenterWheelsOnBodyX", 0, 0)) {
            /* The log says what was taken (no installed car has the key). */
            if (D->shape.ok && D->shape.lo[0] <= D->shape.hi[0]) {
                double box = 0.5 * ((double)D->shape.hi[0] + (double)D->shape.lo[0]);
                load_note("CenterWheelsOnBodyX: x of the middle %.4f m (box of the model %.4f to %.4f, mean of the wheels %.4f)", box, D->shape.lo[0],
                          D->shape.hi[0], mx);
                mx = box;
            } else {
                load_note("CenterWheelsOnBodyX without a race model: mean of the wheels %.4f m", mx);
            }
        }
        wx[0] = mx + hf;
        wx[1] = mx - hf;
        wx[2] = mx + hr;
        wx[3] = mx - hr;
    }
    if ((v = hdv_pr("SUSPENSION", "FrontWheelTrack", 0, 0)) != 0) {
        double d = 0.5 * (v - (wx[0] - wx[1]));
        wx[0] += d;
        wx[1] -= d;
    }
    if ((v = hdv_pr("SUSPENSION", "RearWheelTrack", 0, 0)) != 0) {
        double d = 0.5 * (v - (wx[2] - wx[3]));
        wx[2] += d;
        wx[3] -= d;
    }
    if ((v = hdv_pr("SUSPENSION", "LeftWheelBase", 0, 0)) != 0) {
        double d = 0.5 * (v - (wz[2] - wz[0]));
        wz[2] += d;
        wz[0] -= d;
    }
    if ((v = hdv_pr("SUSPENSION", "RightWheelBase", 0, 0)) != 0) {
        double d = 0.5 * (v - (wz[3] - wz[1]));
        wz[3] += d;
        wz[1] -= d;
    }
}

/* Where a PM body ends up after the placement (body CG frame), from its pose: x, the axes (columns). */
typedef struct MbPose {
    double x[3], r[9];
    int moved;
} MbPose;

/* A PM point given on body bi (PM coordinates) after the placement. */
static void mb_place_point(const MbPose *pose, int bi, const float p[3], double out[3]) {
    const PmItem *b = &D->pm[bi];
    double d[3];
    int k;
    for (k = 0; k < 3; k++) d[k] = p[k] - b->pl_pos[k];
    m3_vec(pose[bi].r, d, out);
    for (k = 0; k < 3; k++) out[k] += pose[bi].x[k];
}

/* mb_setup's failure: why the PM gives no car the model can run (g_mb_why), and 0 returned. */
#define MB_FAIL(...) do { snprintf(g_mb_why, sizeof(g_mb_why), __VA_ARGS__); return 0; } while (0)

/* What the steps of mb_setup share: the PM's bodies and their places in the system, the placement's wheels, plane,
   CG and corner loads, the poses of the bodies. */
typedef struct {
    MbCar *m; /* the model built: the player's, or an AI car's (physics_ai_full.c) */
    MbPose *pose;
    int pb_body, pb_tank, pb_axle, pb_wheel[4], pb_carrier[4], map[PM_MAX], bar_ci[PM_MAX], live;
    double wx[4], wz[4], plane, cgh, rh[4], R[4], kp[4], wy[4], mbody;
    double xl, xr, zf, zr, T[3], B[3], d[3], Wc[4], dp[4], wc[4][3];
    double ftp[3], ftm, tank_m[3], roll0, axle_r[9], dmean[3];
} MbPlacement;

/* Steps 1 to 6 of the placement (spec 7): the wheels, the reference plane, the tyres at the setup's
   pressure, the masses, the CG aimed at T and the body's CG B. */
static int mb_aim_cg(Car *c, MbPlacement *place) {
    /* 1-3: wheels, reference plane, tyres at the setup's pressure. */
    double mass, others, U[3] = {0, 0, 0}, mu = 0;
    double go[3], cg_right, cg_rear;
    int i, k;
    mb_wheel_xz(c, place->wx, place->wz);
    for (k = 0; k < 3; k++) go[k] = hdv_pr("GENERAL", "GraphicalOffset", k, 0);
    place->plane = -go[1];
    place->cgh = hdv_pr("GENERAL", "CGHeight", 0, PR(0.2));
    for (i = 0; i < 4; i++) {
        const Tyre *ty = &c->tyre[i];
        place->rh[i] = c->w[i].pl_ride_height;
        place->R[i] = ty->pl_radius > PR(0.1) ? ty->pl_radius : 0.325;
        place->kp[i] = ty->pl_spring_base + ty->pl_spring_kpa * c->w[i].pl_cold_press;
        if (!(place->kp[i] > 1.0)) place->kp[i] = 275000.0;
        place->wy[i] = place->R[i] + place->plane - place->rh[i];
    }
    /* 4: masses; the tank at 0.5 kg. */
    mass = hdv_pr("GENERAL", "Mass", 0, 1000.0f);
    others = 0.5;
    for (i = 0; i < D->pm_count; i++) {
        const PmItem *b = &D->pm[i];
        if (b->kind != PM_BODY || i == place->pb_body || i == place->pb_tank || strcasecmp(b->name, "driver_head") == 0) continue;
        others += b->pl_mass;
    }
    place->mbody = mass - others;
    if (!(place->mbody > 1.0)) MB_FAIL("body mass %.1f kg", place->mbody);
    /* 5, 6: the CG aimed at T (everything but the fuel), the body's CG B; the unsprung bodies at their provisional
       places, the axle at its PM position moved by the rear wheels' mean move, the tank at its sagged place. */
    for (k = 0; k < 3; k++) place->ftp[k] = hdv_pr("GENERAL", "FuelTankPos", k, 0);
    place->ftm = hdv_pr("GENERAL", "FuelTankMotion", 0, 560.0f);
    place->tank_m[0] = 0.5 * (place->wx[2] + place->wx[3]) + place->ftp[0];
    place->tank_m[1] = place->plane + place->ftp[1] - (place->ftm > 0 ? PL_GRAVITY / place->ftm : 0);
    place->tank_m[2] = 0.5 * (place->wz[2] + place->wz[3]) + place->ftp[2];
    for (i = 0; i < D->pm_count; i++) {
        const PmItem *b = &D->pm[i];
        double p[3];
        int corner = corner_of(b->name);
        if (b->kind != PM_BODY || i == place->pb_body || i == place->pb_tank || strcasecmp(b->name, "driver_head") == 0) continue;
        if (corner >= 0) {
            p[0] = place->wx[corner];
            p[1] = place->wy[corner];
            p[2] = place->wz[corner];
        } else if (i == place->pb_axle) {
            for (k = 0; k < 3; k++) {
                double wl[3] = {place->wx[2], place->wy[2], place->wz[2]}, wr[3] = {place->wx[3], place->wy[3], place->wz[3]};
                p[k] = b->pl_pos[k] + 0.5 * ((wl[k] - D->pm[place->pb_wheel[2]].pl_pos[k]) + (wr[k] - D->pm[place->pb_wheel[3]].pl_pos[k]));
            }
        } else {
            for (k = 0; k < 3; k++) p[k] = b->pl_pos[k];
        }
        for (k = 0; k < 3; k++) U[k] += b->pl_mass * p[k];
        mu += b->pl_mass;
    }
    for (k = 0; k < 3; k++) U[k] = (U[k] + 0.5 * place->tank_m[k]) / (mu + 0.5);
    mu += 0.5;
    cg_right = set_val_pr("GENERAL", "CGRight", 0.5f);
    cg_rear = set_val_pr("GENERAL", "CGRear", 0.5f);
    place->xl = 0.5 * (place->wx[0] + place->wx[2]);
    place->xr = 0.5 * (place->wx[1] + place->wx[3]);
    place->zf = 0.5 * (place->wz[0] + place->wz[1]);
    place->zr = 0.5 * (place->wz[2] + place->wz[3]);
    place->T[0] = place->xl + cg_right * (place->xr - place->xl);
    place->T[1] = place->plane + ((U[1] - place->plane) * mu + place->mbody * place->cgh) / (place->mbody + mu);
    place->T[2] = place->zf + cg_rear * (place->zr - place->zf);
    for (k = 0; k < 3; k++) place->B[k] = place->T[k] - (mu / place->mbody) * (U[k] - place->T[k]);
    place->d[0] = go[0] - place->B[0];
    place->d[1] = -place->B[1];
    place->d[2] = go[2] - place->B[2];
    return 1;
}

/* Steps 7 and 8 of the placement (spec 7): the corner loads of the sprung weight, the tyres'
   deflections and the wheel centres. */
static void mb_corner_loads(MbPlacement *place) {
    /* 7: corner loads of the sprung weight (body + 0.5 kg), the sprung CG estimated as the game does; in double in its
       order too: each moment times the weight's inverse, each corner's two shares multiplied before the weight (in
       float the port's order, to the bit). */
    double W, xs, zs, rear, right, mns[4];
    int i;
    W = (place->mbody + 0.5) * PL_GRAVITY;
#if PR_FLOAT
    zs = 0.5 * PL_GRAVITY * place->tank_m[2] / W - place->d[2];
    xs = 0.5 * PL_GRAVITY * place->tank_m[0] / W - place->d[0];
#else
    {
        double inv_w = 1.0 / W;
        zs = 0.5 * PL_GRAVITY * place->tank_m[2] * inv_w - place->d[2];
        xs = 0.5 * PL_GRAVITY * place->tank_m[0] * inv_w - place->d[0];
    }
#endif
    rear = (place->zf - zs) / (place->zf - place->zr);
    right = (place->xl - xs) / (place->xl - place->xr);
#if PR_FLOAT
    place->Wc[0] = W * (1 - rear) * (1 - right);
    place->Wc[1] = W * (1 - rear) * right;
    place->Wc[2] = W * rear * (1 - right);
    place->Wc[3] = W * rear * right;
#else
    place->Wc[0] = (1 - rear) * (1 - right) * W;
    place->Wc[1] = (1 - rear) * right * W;
    place->Wc[2] = (1 - right) * rear * W;
    place->Wc[3] = rear * right * W;
#endif
    /* 8: tyre deflections and wheel centres, relative to B. */
    for (i = 0; i < 4; i++) {
        mns[i] = D->pm[place->pb_wheel[i]].pl_mass + (place->live && i >= 2 ? 0.5 * D->pm[place->pb_axle].pl_mass : D->pm[place->pb_carrier[i]].pl_mass);
        place->dp[i] = (PL_GRAVITY * mns[i] + place->Wc[i]) / place->kp[i];
        place->wc[i][0] = place->wx[i] + place->d[0];
        place->wc[i][1] = place->R[i] - place->rh[i] - place->cgh - place->dp[i];
        place->wc[i][2] = place->wz[i] + place->d[2];
    }
}

/* Every PM body at its PM place, unmoved; then step 9 of the placement (spec 7): the rigid axle. */
static void mb_place_axle(MbPlacement *place) {
    double axle_x[3] = {0, 0, 0};
    int i, j, k;
    for (i = 0; i < D->pm_count; i++) {
        memset(&place->pose[i], 0, sizeof(place->pose[i]));
        for (k = 0; k < 3; k++) place->pose[i].x[k] = D->pm[i].pl_pos[k];
        place->pose[i].r[0] = place->pose[i].r[4] = place->pose[i].r[8] = 1.0;
    }
    memset(place->pose[place->pb_body].x, 0, sizeof(place->pose[place->pb_body].x));
    /* 9: the rigid axle, moved by its wheels' mean move and turned by them, its x axis from the right wheel to the left,
       its reference the body point of a body-axle ball joint (moved the same) or 1 m ahead. */
    m3_rotvec((double[3]){0, 0, 0}, place->axle_r);
    if (place->live) {
        double u[3], f[3], w[3], t[3], ref[3], len;
        int jb = -1;
        for (k = 0; k < 3; k++) place->dmean[k] = 0.5 * ((place->wc[2][k] - D->pm[place->pb_wheel[2]].pl_pos[k]) + (place->wc[3][k] - D->pm[place->pb_wheel[3]].pl_pos[k]));
        for (k = 0; k < 3; k++) axle_x[k] = D->pm[place->pb_axle].pl_pos[k] + place->dmean[k];
        for (j = 0; j < D->pm_count; j++) {
            const PmItem *q = &D->pm[j];
            if ((q->kind == PM_JOINT || q->kind == PM_JOINT_HINGE) &&
                ((pm_index(q->posbody) == place->pb_body && pm_index(q->negbody) == place->pb_axle) ||
                 (pm_index(q->posbody) == place->pb_axle && pm_index(q->negbody) == place->pb_body))) {
                jb = j;
                break;
            }
        }
        if (jb >= 0) {
            const PmItem *q = &D->pm[jb];
            int pi = q->posname[0] ? pm_index(q->posname) : -1;
            for (k = 0; k < 3; k++) ref[k] = (pi >= 0 ? D->pm[pi].pl_pos[k] : q->pl_pos[k]) + place->dmean[k];
        } else {
            ref[0] = axle_x[0];
            ref[1] = axle_x[1];
            ref[2] = axle_x[2] - 1.0;
        }
        for (k = 0; k < 3; k++) {
            u[k] = place->wc[2][k] - place->wc[3][k];
            f[k] = axle_x[k] - ref[k];
        }
        len = d3_len(u);
        for (k = 0; k < 3; k++) u[k] /= len;
        w[0] = f[1] * u[2] - f[2] * u[1];
        w[1] = f[2] * u[0] - f[0] * u[2];
        w[2] = f[0] * u[1] - f[1] * u[0];
        len = d3_len(w);
        for (k = 0; k < 3; k++) w[k] /= len;
        t[0] = u[1] * w[2] - u[2] * w[1];
        t[1] = u[2] * w[0] - u[0] * w[2];
        t[2] = u[0] * w[1] - u[1] * w[0];
        len = d3_len(t);
        for (k = 0; k < 3; k++) {
            t[k] /= len;
            place->axle_r[3 * k] = u[k];
            place->axle_r[3 * k + 1] = w[k];
            place->axle_r[3 * k + 2] = t[k];
        }
        memcpy(place->pose[place->pb_axle].x, axle_x, sizeof(axle_x));
        memcpy(place->pose[place->pb_axle].r, place->axle_r, sizeof(place->axle_r));
        place->pose[place->pb_axle].moved = 1;
    }
}

/* 10: wheels and spindles. Base roll from the ride heights for independent wheels; then the local rotation vector
   (0, +-toe/2, -+camber), + on the left; the spindle takes its wheel's orientation and follows it. */
static void mb_place_wheels(MbPlacement *place) {
    double rw[4][9];
    int i, k;
    place->roll0 = -0.5 * (sim_atan2(place->rh[0] - place->rh[1], place->wc[0][0] - place->wc[1][0]) + sim_atan2(place->rh[2] - place->rh[3], place->wc[2][0] - place->wc[3][0]));
    for (i = 0; i < 4; i++) {
        double side = (i & 1) ? -1.0 : 1.0, toe = 0.5 * set_val_pr("SUSPENSION", i < 2 ? "FrontToeIn" : "RearToeIn", 0) * 3.14159265358979 / 180.0;
        double cam = set_val_pr(k_corner_sec[i], "Camber", 0) * 3.14159265358979 / 180.0, q[9], base[9];
        if (place->live && i >= 2) memcpy(base, place->axle_r, sizeof(base));
        else m3_rotvec((double[3]){0, 0, place->roll0}, base);
        m3_rotvec((double[3]){0, side * toe, -side * cam}, q);
        m3_mul(base, q, rw[i]);
        {
            MbPose *pw = &place->pose[place->pb_wheel[i]];
            memcpy(pw->x, place->wc[i], sizeof(place->wc[i]));
            memcpy(pw->r, rw[i], sizeof(rw[i]));
            pw->moved = 1;
        }
        if (!(place->live && i >= 2)) {
            MbPose *ps = &place->pose[place->pb_carrier[i]];
            double off[3];
            for (k = 0; k < 3; k++) off[k] = D->pm[place->pb_carrier[i]].pl_pos[k] - D->pm[place->pb_wheel[i]].pl_pos[k];
            m3_vec(rw[i], off, ps->x);
            for (k = 0; k < 3; k++) ps->x[k] += place->wc[i][k];
            memcpy(ps->r, rw[i], sizeof(rw[i]));
            ps->moved = 1;
        }
    }
}

/* The system: bodies in file order (the head stays out, head_step), then the links: balls, hinges, bars. */
static int mb_add_bodies(MbPlacement *place) {
    MbCar *m = place->m;
    MbSys *s = &m->s;
    int i, k;
    mb_reset(s, MB_OMEGA0);
    m->body = m->tank = m->axle = -1;
    for (i = 0; i < 4; i++) m->wheel[i] = m->carrier[i] = m->jball[i] = m->jhinge[i] = -1;
    m->steer[0] = m->steer[1] = -1;
    for (i = 0; i < D->pm_count; i++) {
        const PmItem *b = &D->pm[i];
        place->map[i] = -1;
        if (b->kind != PM_BODY || strcasecmp(b->name, "driver_head") == 0) continue;
        {
            mbreal in[3];
            int bi;
            for (k = 0; k < 3; k++) in[k] = b->pl_inertia[k];
            bi = mb_add_body(s, i == place->pb_tank ? 0.5f : b->pl_mass, in);
            if (bi < 0) MB_FAIL("more than %d bodies", MB_BODIES);
            place->map[i] = bi;
            for (k = 0; k < 3; k++) s->b[bi].x[k] = (mbreal)place->pose[i].x[k];
            m3_rows(place->pose[i].r, s->b[bi].r);
        }
    }
    m->body = place->map[place->pb_body];
    m->axle = place->live ? place->map[place->pb_axle] : -1;
    for (i = 0; i < 4; i++) {
        m->wheel[i] = place->map[place->pb_wheel[i]];
        m->carrier[i] = place->map[place->pb_carrier[i]];
    }
    /* The tank at its anchor less the sag of its spring (spec 10), in the body CG frame. */
    {
        double at[3];
        at[0] = 0.5 * (place->wx[2] + place->wx[3]) + place->ftp[0] + place->d[0];
        at[1] = place->plane + place->ftp[1] + place->d[1];
        at[2] = 0.5 * (place->wz[2] + place->wz[3]) + place->ftp[2] + place->d[2];
        for (k = 0; k < 3; k++) m->tank_at[k] = (mbreal)at[k];
        m->tank_k = place->ftm;
        m->tank_z = hdv_pr("GENERAL", "FuelTankMotion", 1, PR(0.7));
        if (place->pb_tank >= 0 && place->map[place->pb_tank] >= 0) {
            MbBody *t = &s->b[place->map[place->pb_tank]];
            t->x[0] = (mbreal)at[0];
            t->x[1] = (mbreal)(at[1] - (place->ftm > 0 ? PL_GRAVITY / place->ftm : 0));
            t->x[2] = (mbreal)at[2];
            t->r[0] = t->r[4] = t->r[8] = 1;
            t->r[1] = t->r[2] = t->r[3] = t->r[5] = t->r[6] = t->r[7] = 0;
            m->tank = place->map[place->pb_tank];
        }
    }
    return 1;
}

/* The links' points and axes after the placement (mb_links), and the track bar's ends (spec 7 point 9). */
static int mb_link_points(MbPlacement *place, double (*pts)[2][3], double (*axes)[3]) {
    int j, k;
    double fix = hdv_pr("SUSPENSION", "FixInnerSuspHeight", 0, -1.0f), corr = hdv_pr("SUSPENSION", "CorrectedInnerSuspHeight", 0, -1.0f);
    int track_bar = -1, body_axle_bars = 0, last_body_axle = -1;
    for (j = 0; j < D->pm_count; j++) {
        const PmItem *q = &D->pm[j];
        int pi = pm_index(q->posbody), ni = pm_index(q->negbody), e;
        if (q->kind == PM_BODY) continue;
        if (pi < 0 || ni < 0 || place->map[pi] < 0 || place->map[ni] < 0) MB_FAIL("link to an unknown body (%s / %s)", q->posbody, q->negbody);
        for (e = 0; e < 2; e++) {
            int bi = e ? ni : pi, oi = e ? pi : ni;
            float p[3];
            if (q->kind == PM_BAR) memcpy(p, e ? q->neg : q->pos, sizeof(p));
            else if (q->posname[0] && pm_index(q->posname) >= 0) memcpy(p, D->pm[pm_index(q->posname)].pos, sizeof(p));
            else memcpy(p, q->pos, sizeof(p));
            if (bi == place->pb_body) {
                int corner = corner_of(D->pm[oi].name);
                for (k = 0; k < 3; k++) pts[j][e][k] = p[k];
                if (oi == place->pb_axle && place->live) {
                    for (k = 0; k < 3; k++) pts[j][e][k] += place->dmean[k];
                } else if (corner >= 0) {
                    for (k = 0; k < 3; k++) pts[j][e][k] += place->wc[corner][k] - D->pm[place->pb_wheel[corner]].pl_pos[k];
                    if (corr != -1.0) pts[j][e][1] = p[1] + (corr - place->cgh);
                    else if (fix != -1.0) pts[j][e][1] = p[1] + fix;
                }
            } else {
                mb_place_point(place->pose, bi, p, pts[j][e]);
            }
        }
        if (q->kind != PM_BAR) {
            /* One world point: the body's when it is an end, else the wheel's, else P's. */
            int use = pi == place->pb_body ? 0 : ni == place->pb_body ? 1 : corner_of(D->pm[pi].name) >= 0 && strstr(D->pm[pi].name, "wheel") ? 0
                      : corner_of(D->pm[ni].name) >= 0 && strstr(D->pm[ni].name, "wheel") ? 1 : 0;
            memcpy(pts[j][1 - use], pts[j][use], sizeof(pts[j][0]));
            {
                double ax[3] = {q->pl_axis[0], q->pl_axis[1], q->pl_axis[2]};
                int wi = strstr(D->pm[pi].name, "wheel") ? pi : strstr(D->pm[ni].name, "wheel") ? ni : pi;
                m3_vec(place->pose[wi].r, ax, axes[j]);
            }
        }
        if (q->kind == PM_BAR && place->live && ((pi == place->pb_body && ni == place->pb_axle) || (pi == place->pb_axle && ni == place->pb_body))) {
            body_axle_bars++;
            last_body_axle = j;
            if (strcasecmp(q->name, "track_bar") == 0) track_bar = j;
        }
    }
    if (track_bar < 0 && body_axle_bars == 1) track_bar = last_body_axle;
    /* The track bar (spec 7 point 9): the ground between the rear contacts, the body end at RightTrackBar above it,
       the axle end at LeftTrackBar. */
    if (track_bar >= 0) {
        const PmItem *q = &D->pm[track_bar];
        double gl = place->wc[2][1] - (place->R[2] - place->dp[2]), gr = place->wc[3][1] - (place->R[3] - place->dp[3]);
        int e;
        for (e = 0; e < 2; e++) {
            int bi = pm_index(e ? q->negbody : q->posbody);
            double *p = pts[track_bar][e], dx = place->wc[3][0] - place->wc[2][0];
            double g = dx != 0 ? gl + (p[0] - place->wc[2][0]) * (gr - gl) / dx : 0.5 * (gl + gr);
            if (kv_find(D->hdv, D->hdv_count, "SUSPENSION", bi == place->pb_body ? "RightTrackBarRange" : "LeftTrackBarRange"))
                p[1] = g + set_val_pr("SUSPENSION", bi == place->pb_body ? "RightTrackBar" : "LeftTrackBar", 0);
        }
    }
    return 1;
}

/* Caster (spec 7 point 12): among the spindle ends of the four non-steering body-spindle bars, the two closest
   pairs are the ball joints; the upper one moves back and the lower one forward by
   v = (tan(caster) (y_up - y_low) - (z_up - z_low)) / 2. */
static void mb_caster(const MbPlacement *place, double (*pts)[2][3]) {
    int i, j, k;
    for (i = 0; i < 2; i++) {
        int arm[8], na = 0, e_of[8], used[8] = {0}, grp[2][2], g, a2, b2;
        for (j = 0; j < D->pm_count && na < 8; j++) {
            const PmItem *q = &D->pm[j];
            int pi = pm_index(q->posbody), ni = pm_index(q->negbody);
            if (q->kind != PM_BAR || has_ci(q->name, "steering")) continue;
            if (pi == place->pb_body && ni == place->pb_carrier[i]) e_of[na] = 1;
            else if (ni == place->pb_body && pi == place->pb_carrier[i]) e_of[na] = 0;
            else continue;
            arm[na++] = j;
        }
        if (na != 4) {
            /* The game's message; its caster goes wrong (spec 3.3). */
            load_note("PM: only support independent 5-link front suspensions (upright %d: %d bars)", i, na);
            continue;
        }
        for (g = 0; g < 2; g++) {
            double best = 1e30;
            grp[g][0] = grp[g][1] = -1;
            for (a2 = 0; a2 < na; a2++) {
                for (b2 = a2 + 1; b2 < na; b2++) {
                    double dd[3];
                    if (used[a2] || used[b2]) continue;
                    for (k = 0; k < 3; k++) dd[k] = pts[arm[a2]][e_of[a2]][k] - pts[arm[b2]][e_of[b2]][k];
                    if (d3_len(dd) < best) {
                        best = d3_len(dd);
                        grp[g][0] = a2;
                        grp[g][1] = b2;
                    }
                }
            }
            if (grp[g][0] < 0) break;
            used[grp[g][0]] = used[grp[g][1]] = 1;
        }
        if (g < 2) continue;
        {
            double mid[2][3], v, cst = set_val_pr("SUSPENSION", i ? "RightCaster" : "LeftCaster", 0) * 3.14159265358979 / 180.0;
            int up, lo;
            for (g = 0; g < 2; g++) {
                for (k = 0; k < 3; k++) mid[g][k] = 0.5 * (pts[arm[grp[g][0]]][e_of[grp[g][0]]][k] + pts[arm[grp[g][1]]][e_of[grp[g][1]]][k]);
            }
            up = mid[0][1] > mid[1][1] ? 0 : 1;
            lo = 1 - up;
            v = 0.5 * (sim_tan(cst) * (mid[up][1] - mid[lo][1]) - (mid[up][2] - mid[lo][2]));
            for (k = 0; k < 2; k++) {
                pts[arm[grp[up][k]]][e_of[grp[up][k]]][2] += v;
                pts[arm[grp[lo][k]]][e_of[grp[lo][k]]][2] -= v;
            }
        }
    }
}

/* The links in the game's list order: balls, hinges, bars, each in file order. */
static int mb_add_links(MbPlacement *place, double (*pts)[2][3], double (*axes)[3]) {
    MbCar *m = place->m;
    MbSys *s = &m->s;
    int i, j, k;
    for (j = 0; j < D->pm_count; j++) {
        const PmItem *q = &D->pm[j];
        mbreal p[3];
        int ci;
        if (q->kind != PM_JOINT && q->kind != PM_JOINT_HINGE) continue;
        for (k = 0; k < 3; k++) p[k] = (mbreal)pts[j][0][k];
        ci = mb_add_ball(s, place->map[pm_index(q->posbody)], place->map[pm_index(q->negbody)], p);
        if (ci < 0) MB_FAIL(pm_index(q->posbody) == pm_index(q->negbody) ? "link of %s to itself" : "more than 48 links (%s)", q->posbody);
        for (i = 0; i < 4; i++) {
            if ((place->map[pm_index(q->posbody)] == m->wheel[i] && place->map[pm_index(q->negbody)] == m->carrier[i]) ||
                (place->map[pm_index(q->negbody)] == m->wheel[i] && place->map[pm_index(q->posbody)] == m->carrier[i])) m->jball[i] = ci;
        }
    }
    for (j = 0; j < D->pm_count; j++) {
        const PmItem *q = &D->pm[j];
        mbreal ax[3];
        int ci;
        if (q->kind != PM_HINGE && q->kind != PM_JOINT_HINGE) continue;
        for (k = 0; k < 3; k++) ax[k] = (mbreal)axes[j][k];
        ci = mb_add_hinge(s, place->map[pm_index(q->posbody)], place->map[pm_index(q->negbody)], ax);
        if (ci < 0) MB_FAIL(pm_index(q->posbody) == pm_index(q->negbody) ? "link of %s to itself" : "more than 48 links (%s)", q->posbody);
        for (i = 0; i < 4; i++) {
            if ((place->map[pm_index(q->posbody)] == m->wheel[i] && place->map[pm_index(q->negbody)] == m->carrier[i]) ||
                (place->map[pm_index(q->negbody)] == m->wheel[i] && place->map[pm_index(q->posbody)] == m->carrier[i])) m->jhinge[i] = ci;
        }
    }
    for (j = 0; j < D->pm_count; j++) place->bar_ci[j] = -1;
    for (j = 0; j < D->pm_count; j++) {
        const PmItem *q = &D->pm[j];
        mbreal a[3], b[3];
        int ci;
        if (q->kind != PM_BAR) continue;
        for (k = 0; k < 3; k++) {
            a[k] = (mbreal)pts[j][0][k];
            b[k] = (mbreal)pts[j][1][k];
        }
        ci = mb_add_bar(s, place->map[pm_index(q->posbody)], place->map[pm_index(q->negbody)], a, b);
        if (ci < 0) MB_FAIL(pm_index(q->posbody) == pm_index(q->negbody) ? "link of %s to itself" : "more than 48 links (%s)", q->posbody);
        place->bar_ci[j] = ci;
        for (i = 0; i < 2; i++) {
            static const char *const sn[2] = {"fl_steering", "fr_steering"};
            if (strcasecmp(q->name, sn[i]) == 0) {
                m->steer[i] = ci;
                m->steer_side[i] = pm_index(q->posbody) == place->pb_body ? 0 : 1;
            }
        }
    }
    return 1;
}

/* Link points after the placement. Body ends of bars to a corner's spindle move with the wheel centre, their
   height replaced by FixInnerSuspHeight, then CorrectedInnerSuspHeight - CGHeight (it wins); body ends of bars to
   the axle move with its mean move, height included; points on the moved bodies follow them. A ball joint takes the
   body's point when the body is one of its ends, else its wheel's; a hinge the wheel's axis. */
static int mb_links(MbPlacement *place) {
    static double pts[PM_MAX][2][3];
    static double axes[PM_MAX][3];
    if (!mb_link_points(place, pts, axes)) return 0;
    mb_caster(place, pts);
    if (!mb_add_links(place, pts, axes)) return 0;
    return 1;
}

/* Each wheel's axes in its carrier's (the angles of an axle wheel stay in it), and its hinge's carrier side axis. */
static void mb_wheel_axes(Car *c) {
    MbCar *m = mb_of(c);
    MbSys *s = &m->s;
    int i, k;
    for (i = 0; i < 4; i++) {
        const MbBody *wb = &s->b[m->wheel[i]], *cb = &s->b[m->carrier[i]];
        const MbCon *h = &s->c[m->jhinge[i]];
        for (k = 0; k < 3; k++) mb_to_local(cb->r, wb->r + 3 * k, m->rel0[i] + 3 * k);
        if (m->carrier[i] != m->axle) {
            /* A spindle and its wheel stand as one: their relative axes the identity, their hinge axes the wheel's x to the
               last bit on both sides, so the wheel put back on its spindle meets its hinge exactly, as in the game. */
            MbCon *hc = &s->c[m->jhinge[i]];
            memset(m->rel0[i], 0, sizeof(m->rel0[i]));
            m->rel0[i][0] = m->rel0[i][4] = m->rel0[i][8] = 1;
            if (fabsf((float)hc->hp[0]) > 0.999f && fabsf((float)hc->hn[0]) > 0.999f) {
                mbreal sp = hc->hp[0] > 0 ? 1 : -1, sn = hc->hn[0] > 0 ? 1 : -1;
                hc->hp[0] = sp;
                hc->hp[1] = hc->hp[2] = 0;
                hc->hn[0] = sn;
                hc->hn[1] = hc->hn[2] = 0;
                hc->up[0] = hc->up[1] = 0;
                hc->up[2] = sp;
            }
        }
        memcpy(m->rel[i], m->rel0[i], sizeof(m->rel[i]));
        memcpy(m->hn0[i], h->p == m->carrier[i] ? h->hp : h->hn, sizeof(m->hn0[i]));
        m->bend_at[i][0] = m->bend_at[i][1] = 0;
        {
            const MbCon *bj = &s->c[m->jball[i]];
            memcpy(m->ball0[i], bj->p == m->carrier[i] ? bj->lp : bj->ln, sizeof(m->ball0[i]));
            memset(m->hub_at[i], 0, sizeof(m->hub_at[i]));
        }
        s->b[m->wheel[i]].noturn = 1;
        c->w[i].spin_angle = 0;
    }
}

/* 11: inertias. The wheels spin about x with SpinInertia; the body keeps the HDV's inertia less, for every other body
   but the tank and the head, its own plus m d about each axis (d, not d^2: spec 2.3). */
static void mb_inertias(Car *c, const MbPlacement *place) {
    MbCar *m = mb_of(c);
    MbSys *s = &m->s;
    int i, k;
    {
        double I[3];
        for (k = 0; k < 3; k++) I[k] = hdv_pr("GENERAL", "Inertia", k, k == 0 ? 1500.0f : k == 1 ? 1700.0f : 400.0f);
        for (i = 0; i < D->pm_count; i++) {
            const PmItem *b = &D->pm[i];
            const double *p = place->pose[i].x;
            double dd[3];
            if (b->kind != PM_BODY || i == place->pb_body || i == place->pb_tank || strcasecmp(b->name, "driver_head") == 0) continue;
            dd[0] = sqrt(p[1] * p[1] + p[2] * p[2]);
            dd[1] = sqrt(p[0] * p[0] + p[2] * p[2]);
            dd[2] = sqrt(p[0] * p[0] + p[1] * p[1]);
            for (k = 0; k < 3; k++) I[k] -= b->pl_inertia[k] + b->pl_mass * dd[k];
        }
        m->neg_inertia = !(I[0] > 0 && I[1] > 0 && I[2] > 0);
        if (m->neg_inertia) load_note("Vehicle has zero or negative inertia in at least one direction (%.1f %.1f %.1f)", I[0], I[1], I[2]);
        for (k = 0; k < 3; k++) m->inertia[k] = (preal)I[k];
        {
            mbreal in[3] = {(mbreal)I[0], (mbreal)I[1], (mbreal)I[2]};
            mb_body_mass(&s->b[m->body], (mbreal)place->mbody, in);
        }
        for (i = 0; i < 4; i++) {
            MbBody *wb = &s->b[m->wheel[i]];
            mbreal in[3] = {(mbreal)c->w[i].pl_spin_base, wb->in[1], wb->in[2]};
            mb_body_mass(wb, wb->m, in);
            /* Its spin angle turns it about its axle: nothing changes when its two other inertias are equal. */
            m->spin_axi[i] = fabsf((float)(in[1] - in[2])) <= 1.0e-6f * fabsf((float)in[1]);
        }
    }
}

/* 13: the rack's gains (spec 9.1), after the caster: u along the kingpin (upper - lower spindle ends of
   f?_fore_upper and f?_fore_lower), P the spindle end of f?_steering; G = |sin L_max| (u x (P - upper))_x. */
static void mb_rack_gains(Car *c, const MbPlacement *place) {
    MbCar *m = mb_of(c);
    MbSys *s = &m->s;
    int i, j, k;
    for (i = 0; i < 2; i++) {
        static const char *const up_n[2] = {"fl_fore_upper", "fr_fore_upper"}, *const lo_n[2] = {"fl_fore_lower", "fr_fore_lower"};
        const MbCon *st = m->steer[i] >= 0 ? &s->c[m->steer[i]] : 0;
        int cu = -1, cl = -1;
        m->rack_g[i] = m->rack_x0[i] = 0;
        m->kp[i][0] = m->kp[i][1] = -1;
        if (!st) {
            load_note("PM: no bar %s", i ? "fr_steering" : "fl_steering");
            continue;
        }
        for (j = 0; j < D->pm_count; j++) {
            const PmItem *q = &D->pm[j];
            if (q->kind != PM_BAR) continue;
            if (strcasecmp(q->name, up_n[i]) == 0) cu = place->bar_ci[j];
            if (strcasecmp(q->name, lo_n[i]) == 0) cl = place->bar_ci[j];
        }
        if (cu < 0 || cl < 0) continue;
        m->kp[i][0] = cu;
        m->kp[i][1] = cl;
        {
            /* Spindle ends in the body CG frame (the static pose: the body at the origin, unturned). */
            const MbCon *a = &s->c[cu], *b = &s->c[cl];
            mbreal hu[3], hl[3], pp[3], u[3], len, rr[3], lmax = c->steer_max;
            int sp = m->carrier[i];
            #define MB_END(con, out) do { const MbCon *cc_ = (con); const MbBody *bb_ = &s->b[sp]; mbreal w_[3]; \
                mb_to_world(bb_->r, cc_->p == sp ? cc_->lp : cc_->ln, w_); \
                for (k = 0; k < 3; k++) (out)[k] = w_[k] + bb_->x[k]; } while (0)
            MB_END(a, hu);
            MB_END(b, hl);
            MB_END(st, pp);
            #undef MB_END
            for (k = 0; k < 3; k++) {
                u[k] = hu[k] - hl[k];
                rr[k] = pp[k] - hu[k];
            }
            len = PR_SQRT((preal)(u[0] * u[0] + u[1] * u[1] + u[2] * u[2]));
            if (!(len > 0)) continue;
            for (k = 0; k < 3; k++) u[k] /= len;
            m->rack_g[i] = PR_FABS(PR_SIN(lmax)) * (preal)(u[1] * rr[2] - u[2] * rr[1]);
            m->rack_x0[i] = (preal)(m->steer_side[i] ? st->ln[0] : st->lp[0]);
        }
    }
}

/* 15: the legs (spec 8.1, spec_suspension_coins 5): PushrodSpindle on the carrier, PushrodBody on the body, both from
   the wheel centre in the car's axes; c, s, k_c, delta and the free length L0 = L + W / (k_c s |c|); the wedge
   lengthens the rear left one by value x (-c WedgePushrod) after the pose. The law's coefficients are the Leg's
   (phys_apply_settings), its thresholds taken again with these corner loads. */
static void mb_place_legs(Car *c, const MbPlacement *place) {
    MbCar *m = mb_of(c);
    MbSys *s = &m->s;
    int i, k;
    {
        preal third_raw[2] = {set_val_pr("SUSPENSION", "Front3rdSpring", 0), set_val_pr("SUSPENSION", "Rear3rdSpring", 0)};
        preal delta_w[4];
        for (i = 0; i < 4; i++) {
            const char *sec = k_corner_sec[i];
            static const preal sp_def[3] = {0, PR(-0.1), 0}, bd_def[3] = {0, PR(0.2), 0};
            Leg *g = &c->w[i].leg;
            MbLeg *lg = &m->leg[i];
            const MbBody *cb = &s->b[m->carrier[i]];
            double a[3], b[3], dl[3], len, cc, sf, kc, delta;
            mbreal pa[3], rel[3];
            for (k = 0; k < 3; k++) {
                a[k] = place->wc[i][k] + hdv_pr(sec, "PushrodSpindle", k, sp_def[k]);
                b[k] = place->wc[i][k] + hdv_pr(sec, "PushrodBody", k, bd_def[k]);
                dl[k] = b[k] - a[k];
                pa[k] = (mbreal)a[k] - cb->x[k];
                lg->pb[k] = (mbreal)b[k];
            }
            mb_to_local(cb->r, pa, rel);
            memcpy(lg->ps, rel, sizeof(rel));
            len = d3_len(dl);
            cc = len > 1e-4 ? fabs(dl[1]) / len : 1.0;
            if (cc < 0.05) cc = 0.05;
            sf = (int)hdv_pr("SUSPENSION", "AdjustSuspRates", 0, 1.0f) ? 1.0 / (cc * cc) : 1.0;
            kc = set_val_pr(sec, "Spring", 50000.0f) * hdv_pr(sec, "SpringMult", 0, 1.0f) + 0.5 * third_raw[i < 2 ? 0 : 1];
            delta = kc > 1.0 ? place->Wc[i] / kc : 0;
            delta_w[i] = (preal)delta;
            lg->lst = (preal)len;
            lg->l0 = (preal)(len + (kc > 1.0 ? place->Wc[i] / (kc * sf * cc) : 0));
            g->xb = (preal)((hdv_pr(sec, "BumpTravel", 0, 0) + place->rh[i] + delta - set_val_pr(sec, "Packer", 0)) / sqrt(sf));
            g->xr = (preal)((hdv_pr(sec, "ReboundTravel", 0, 0) + place->rh[i] + delta) / sqrt(sf));
            if (i == 2) lg->l0 += set_val_pr("GENERAL", "Wedge", 0) * -(preal)cc * hdv_pr("GENERAL", "WedgePushrod", 0, 0);
            m->leg_on[i] = 1;
            m->wload[i] = (preal)place->Wc[i];
            m->dp[i] = (preal)place->dp[i];
            m->wr[i] = (preal)place->R[i];
        }
        for (i = 0; i < 2; i++) {
            Leg *t = &c->third[i];
            preal rhm = PR(0.5) * (preal)(place->rh[2 * i] + place->rh[2 * i + 1]), dl = PR(0.5) * (delta_w[2 * i] + delta_w[2 * i + 1]), a = t->k > 0 && third_raw[i] > 0 ? t->k / third_raw[i] : PR(1.0);
            char key[48];
            const char *pre = i ? "Rear" : "Front";
            snprintf(key, sizeof(key), "%s3rdBumpTravel", pre);
            {
                preal bt = hdv_pr("SUSPENSION", key, 0, 0), pk, rt;
                snprintf(key, sizeof(key), "%s3rdPacker", pre);
                pk = set_val_pr("SUSPENSION", key, 0);
                snprintf(key, sizeof(key), "%s3rdReboundTravel", pre);
                rt = hdv_pr("SUSPENSION", key, 0, 0);
                {
                    /* a of the axle (spec_suspension_coins 1): (1/c_L^2 + 1/c_R^2) / 2 with AdjustSuspRates. */
                    const Wheel *wl = &c->w[2 * i], *wr2 = &c->w[2 * i + 1];
                    a = (int)hdv_pr("SUSPENSION", "AdjustSuspRates", 0, 1.0f) ? PR(0.5) * (PR(1.0) / (wl->leg.c * wl->leg.c) + PR(1.0) / (wr2->leg.c * wr2->leg.c)) : PR(1.0);
                }
                t->xb = (bt + rhm + dl - pk) / PR_SQRT(a);
                t->xr = (rt + rhm + dl) / PR_SQRT(a);
            }
        }
    }
}

/* The static pose of every body relative to the body's CG, and the wheel centres in car space. */
static void mb_keep_static_pose(Car *c, const MbPlacement *place) {
    MbCar *m = mb_of(c);
    MbSys *s = &m->s;
    int i, k;
    for (i = 0; i < s->nb; i++) {
        memcpy(m->px[i], s->b[i].x, sizeof(m->px[i]));
        memcpy(m->pr[i], s->b[i].r, sizeof(m->pr[i]));
    }
    for (k = 0; k < 3; k++) m->bm[k] = (preal)-place->d[k];
    for (k = 0; k < 3; k++) m->o[k] = (preal)(place->T[k] - place->B[k]);
    for (i = 0; i < 4; i++) {
        for (k = 0; k < 3; k++) m->wc[i][k] = (preal)(place->wc[i][k] - place->d[k]);
    }
    m->plane = (preal)place->plane;
    m->cgh = (preal)place->cgh;
    m->mb_body = (preal)place->mbody;
    m->base_roll = (preal)place->roll0;
    /* The ground lattice's step of each wheel (spec 8.3): max(sqrt(2) h_w, 0.22 m), h_w = 0.45 Width; sqrt(2) the
       game's double, as the patch's 1 + sqrt(2). */
    for (i = 0; i < 4; i++) {
        preal hw = PR(0.45) * c->tyre[i].pl_width;
        m->grid_p[i] = PR_FMAX(PR(1.4142135623730951) * hw, PR(0.22));
        memset(m->grid[i], 0, sizeof(m->grid[i]));
        memset(m->corner[i], 0, sizeof(m->corner[i]));
        memset(m->tri[i], 0, sizeof(m->tri[i]));
        m->wheel_tri[i] = 0;
        m->wheel_ter[i] = 0;
    }
    m->rack_force = 0;
    m->lat_n = 0;
    memset(m->lat_hist, 0, sizeof(m->lat_hist));
    memset(m->ffb_lat, 0, sizeof(m->ffb_lat));
    memset(m->ffb_ut, 0, sizeof(m->ffb_ut));
    memset(m->ffb_ul, 0, sizeof(m->ffb_ul));
}

/* The player's multibody model from the PM, the HDV and the setup (spec 3, 7): the static pose without fuel, in the
   body's CG frame, the links, their order and the solver's programs, the legs, the rack, the tank. Returns 0 when the
   PM does not give a car the model can run (the old single body is then kept). */
int mb_setup(Car *c) {
    MbCar *m;
    MbSys *s;
    static MbPose pose[PM_MAX];
    MbPlacement place;
    int i, k;
    /* The player's car from its definition; an AI car on the player's model (ai_full) from its own, into its own model. */
    if ((D != &g_def0 && !c->ai_full) || c->ai_body) MB_FAIL("AI car");
    if (!c->ai_full) c->mb_id = 1;
    m = mb_of(c);
    if (!m) MB_FAIL("no model of this car");
    s = &m->s;
    place.m = m;
    place.pose = pose;
    place.dmean[0] = place.dmean[1] = place.dmean[2] = 0;
    g_mb_why[0] = 0;
    m->on = 0;
    c->mb = 0;
    if (D->pm_count <= 0) MB_FAIL("PM empty");
    place.pb_body = pm_index("body");
    place.pb_tank = pm_index("fuel_tank");
    place.pb_axle = pm_index("rear_axle");
    {
        static const char *const wn[4] = {"fl_wheel", "fr_wheel", "rl_wheel", "rr_wheel"};
        static const char *const sn[4] = {"fl_spindle", "fr_spindle", "rl_spindle", "rr_spindle"};
        for (i = 0; i < 4; i++) {
            place.pb_wheel[i] = pm_index(wn[i]);
            place.pb_carrier[i] = pm_index(sn[i]);
            if (place.pb_carrier[i] < 0 && i >= 2) place.pb_carrier[i] = place.pb_axle;
            if (place.pb_wheel[i] < 0 || place.pb_carrier[i] < 0) MB_FAIL("body %s missing", place.pb_wheel[i] < 0 ? wn[i] : sn[i]);
        }
    }
    if (place.pb_body < 0) MB_FAIL("body body missing");
    place.live = place.pb_axle >= 0 && place.pb_carrier[2] == place.pb_axle;

    if (!mb_aim_cg(c, &place)) return 0;
    mb_corner_loads(&place);
    mb_place_axle(&place);
    mb_place_wheels(&place);

    if (!mb_add_bodies(&place)) return 0;
    if (!mb_links(&place)) return 0;
    for (i = 0; i < 4; i++) {
        if (m->jball[i] < 0 || m->jhinge[i] < 0) MB_FAIL("wheel %d without a ball joint and a hinge to its carrier", i);
    }
    if (!mb_build(s)) MB_FAIL("system of %d rows out of bounds", s->n);

    mb_wheel_axes(c);
    mb_inertias(c, &place);
    mb_rack_gains(c, &place);
    mb_place_legs(c, &place);
    mb_keep_static_pose(c, &place);
    /* The aero's reference plane and body points from the placement's plane and wheels (spec_aero_joueur 12.2: the
       middles of the axles on the plane), then the game's feelers relative to B: value - B (the HDV value is a point of
       the model's frame, spec_collisions_joueur 4.1), the corner and side ones at B's height with FeelersAtCGHeight
       (default 1). */
    for (i = 0; i < 2; i++) {
        g_ref_mid[i][0] = 0.5f * (m->wc[2 * i][0] + m->wc[2 * i + 1][0]);
        g_ref_mid[i][1] = m->plane;
        g_ref_mid[i][2] = 0.5f * (m->wc[2 * i][2] + m->wc[2 * i + 1][2]);
        /* The player's, in double as the placement's. */
        PR_PL(g_ref_mid_pl[i][0], PR(0.5) * ((preal)m->wc[2 * i][0] + (preal)m->wc[2 * i + 1][0]));
        PR_PL(g_ref_mid_pl[i][1], (preal)m->plane);
        PR_PL(g_ref_mid_pl[i][2], PR(0.5) * ((preal)m->wc[2 * i][2] + (preal)m->wc[2 * i + 1][2]));
    }
    g_ref_mid_on = 1;
    player_aero_setup(c);
    g_ref_mid_on = 0;
    {
        /* make_feelers about B: an HDV value and a point of the model plus d = -B (the model's origin seen from the
           body's CG, spec 7 point 6). */
        float dm[3];
        FeelInfo fi;
        for (k = 0; k < 3; k++) dm[k] = -m->bm[k];
        make_feelers(&D->shape, dm, m->pf, &fi);
        m->pf_on = fi.on;
        m->pf_rmax = fi.rmax;
        m->pf_wing = fi.wing;
        memcpy(m->pf_d, dm, sizeof(m->pf_d));
    }
    m->built_gen = g_generation;
    m->on = 1;
    c->mb = 1;
    /* The forms' trial (physics_prof.c) is the player's: another model follows the form it keeps. */
    if (c->mb_id == 1) ab_start(s);
    return 1;
}

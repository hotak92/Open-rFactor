/* SPDX-License-Identifier: MPL-2.0 */
/* Copyright (c) 2026 retromodding90 and the Open-rFactor contributors */
/* The AI's capacities: rFactor's performance tables computed directly (grip, power, brakes, gears), the wheels'
   contact and the recoveries. */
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

/* ---- AI capacities: rFactor's performance tables, computed directly ----
   A wheel's force at load F is F x mu(F) x G: mu the AI load cubic held at its saturation load, G the AI
   grip (AIGripMult x mean dry grip x skill). Capacities are taken at a total vertical load L shared out by
   the static weight split. */
static float ai_phi(int i, float load) {
    const Car *c = &g_car;
    const Wheel *w = &c->w[i];
    const Tyre *ty = &c->tyre[i];
    /* The tables carry each wheel's grip G, its once-a-second factor (warm-up, wear) included: an AI car rebuilds
       its own tables every 5.5 + 2r s (ai.c). */
    float grip = (ty->ai_grip > 0 ? ty->ai_grip : 1.0f) * 0.5f * (ty->grip_lat + ty->grip_long) * ai_skill_of(c) *
                 (c->ai_body && w->ai_gf > 0 ? w->ai_gf : 1.0f);
    float fsat = 0.5f * (ty->lat_sens[2] + ty->long_sens[2]), f = load > 0 ? load : 0;
    if (fsat > 1.0f && f > fsat) f = fsat;
    return load * ai_load_curve(ty->lat_sens, ty->long_sens, f) * grip;
}

/* ~AI Player Physics (docs/AI_PLAYER_PHYSICS.md): the controller of a car on the player's model plans on the player's
   tyre, not the AI's. Set by the AI while it loads a vehicle of such a session (the vehicle's tables and profile, from
   its template), and true for a car on the player's model (its own tables). Off, never set: the AI tyre as before. */
static int g_plan_pl;

void phys_ai_plan_player(int on) {
    g_plan_pl = on != 0;
}

int phys_ai_plans_player(void) {
    return g_plan_pl || g_car.ai_full;
}

/* A wheel's force at load F on the player's tyre (tyre_eval's Fmax without the ground, the speed and the burst): F x
   p_ax(F) x (Dry_ax - w (Dry_ax - Wet_ax)) x Phi x S, ax the axis (0 lateral: LoadSensLat, DryLatLong[0],
   WetLatLong[0]; 1 longitudinal: the [1]s), p_ax the wheel's load cubic (tyre_consts, held at its own load), w the
   wetness the controller plans with (phys_ai_second, the AI's rule; 0 for a template), Phi the wheel's grip of its
   last step (temperature, pressure, wear: tyre_after; 1 before its first, and for a template, a new tyre at its
   optimum, as the AI's factor starts at 1), S the AI strength as the AI tables take it. No AIGripMult: an AI key. */
static float pl_phi(int i, float load, int ax) {
    const Car *c = &g_car;
    const Wheel *w = &c->w[i];
    const Tyre *ty = &c->tyre[i];
    float wet = c->ai_full ? w->ai_wet : 0, phi = c->ai_full && w->phi > 0 ? (float)w->phi : 1.0f;
    float dry = (float)(ax ? ty->pl_grip_long : ty->pl_grip_lat), wg = (float)(ax ? ty->pl_wet_long : ty->pl_wet_lat);
    float mu = (float)load_cubic(w->ls[ax], (preal)(load > 0 ? load : 0));
    return load * mu * (dry - wet * (dry - wg)) * phi * ai_skill_of(c);
}

/* The tables' force of wheel i at load F along axis ax (0 lateral, 1 longitudinal): the player's tyre when the car
   plans on it, else the AI tyre's, the same on both axes. */
static float cap_phi(int pl, int i, float load, int ax) {
    return pl ? pl_phi(i, load, ax) : ai_phi(i, load);
}

static float ai_wheelbase(void) {
    const Car *c = &g_car;
    float wb = fabsf(0.5f * (c->w[2].hub[2] + c->w[3].hub[2]) - 0.5f * (c->w[0].hub[2] + c->w[1].hub[2]));
    return wb > 0.5f ? wb : 2.5f;
}

/* Front share of the roll stiffness, as the game's tables take it (the composition spec_hdvkeys left open): per axle,
   its track x (its AI bar + the AI rates of its two wheels) x its share of the dry weight (CGRear). The rates are those
   of the pass (spring pulled to the mean, in series with the tyre, x AISpringRate), the bars the setup's x AISpringRate
   x 0.5 pulled to their mean. */
static float ai_roll_front(void) {
    const Car *c = &g_car;
    float k[2] = {0, 0}, bars[2], wsum = c->w[0].ai_w0 + c->w[1].ai_w0 + c->w[2].ai_w0 + c->w[3].ai_w0;
    int ax;
    ai_bars(c, bars);
    for (ax = 0; ax < 2; ax++) {
        float tw = fabsf(c->w[ax * 2].hub[0] - c->w[ax * 2 + 1].hub[0]);
        float share = wsum > 1.0f ? (c->w[ax * 2].ai_w0 + c->w[ax * 2 + 1].ai_w0) / wsum : 0.5f;
        k[ax] = tw * (bars[ax] + ai_wheel_rate(c, ax * 2) + ai_wheel_rate(c, ax * 2 + 1)) * share;
    }
    return k[0] + k[1] > 1.0f ? k[0] / (k[0] + k[1]) : 0.5f;
}

/* Mean AI rolling radius of the driven wheels at rest. */
static float ai_drive_radius(void) {
    const Car *c = &g_car;
    float r = 0;
    int i, n = 0;
    for (i = 0; i < 4; i++) {
        if (!c->w[i].driven) continue;
        r += ai_radius_static(c, i);
        n++;
    }
    return n ? r / (float)n : ai_radius_static(c, 2);
}

/* At total load L: braking force A (all four, load moved forward), lateral force (0.2 of the sum plus 0.8 of the weaker
   axle scaled to the whole car, with the roll transfer of two passes) and drive force D (driven wheels, load moved
   back). The shares are the wheels' dry ones (ai_share). The transfer estimate takes each wheel between half and one
   and a half times its share. Every transfer uses the tables' CG height (ai_hcg, the object's +0x3CC0) and the roll
   split of the springs and bars; the roll transfer is over the mean of the two tracks, for each axle. The load above
   the weight moves between the axles by k_aero = -0.25 (c_z Z + c_d h_D) / wheelbase, held to +-0.1: c_z = 2.5 C_L held
   to 0..0.9, c_d = C_D / C_L x c_z, Z the centre of downforce and h_D the drag height. Two lateral tables, by the side
   the roll loads: B with the left wheels unloaded (the game's table read for a demand below 0), C with them loaded (the
   game's two loops; equal on a car whose left and right wheels are alike). */
void phys_ai_caps_bc(float load, float *brake_f, float *lat_b, float *lat_c, float *drive_f) {
    const Car *c = &g_car;
    float s[4], base[4], psi = 0, psy = 0, h = c->ai_hcg, wb = ai_wheelbase(), rho = ai_roll_front(), t, sum;
    float tr_mean = 0.5f * (fabsf(c->track[0]) + fabsf(c->track[1]));
    int i, it, side, pl = phys_ai_plans_player();
    if (load < 0) load = 0;
    for (i = 0; i < 4; i++) s[i] = c->w[i].ai_share;
    {
        float cl = phys_ai_lift(), cd = phys_ai_drag(), cz = 2.5f * cl, cdz, ka, extra;
        if (cz < 0) cz = 0;
        if (cz > 0.9f) cz = 0.9f;
        cdz = cl > 1.0e-6f ? cd / cl * cz : 0;
        ka = -0.25f * (cz * c->ai_zarm + cdz * c->ai_hdrag) / wb;
        if (ka < -0.1f) ka = -0.1f;
        if (ka > 0.1f) ka = 0.1f;
        extra = load - GRAVITY * c->mass;
        if (extra < 0) extra = 0;
        for (i = 0; i < 4; i++) base[i] = s[i] * load + (i < 2 ? extra * ka : -extra * ka);
    }
    /* On the player's tyre the estimate is taken on each axis: the longitudinal one for the pitch transfer and the
       braking and drive forces, the lateral one to start the roll transfer (the AI tyre's is one curve for both). */
    for (i = 0; i < 4; i++) {
        psi += 0.5f * (cap_phi(pl, i, 0.5f * s[i] * load, 1) + cap_phi(pl, i, 1.5f * s[i] * load, 1));
    }
    if (pl) {
        for (i = 0; i < 4; i++) psy += 0.5f * (pl_phi(i, 0.5f * s[i] * load, 0) + pl_phi(i, 1.5f * s[i] * load, 0));
    } else {
        psy = psi;
    }
    t = 0.5f * h * psi / wb;
    if (brake_f) {
        sum = 0;
        for (i = 0; i < 4; i++) sum += cap_phi(pl, i, base[i] + (i < 2 ? t : -t), 1);
        *brake_f = sum;
    }
    if (drive_f) {
        sum = 0;
        for (i = 0; i < 4; i++) {
            if (c->w[i].driven) sum += cap_phi(pl, i, base[i] + (i < 2 ? -t : t), 1);
        }
        *drive_f = sum;
    }
    for (side = 0; side < 2; side++) {
        /* side 0: C (the left wheels take the roll load), side 1: B. Each starts from the transfer of the estimate. */
        float y = psy, sg = side ? -1.0f : 1.0f, *out = side ? lat_b : lat_c;
        if (!out) continue;
        for (it = 0; it < 2; it++) {
            float tr[2], phi[4], f, r, m;
            tr[0] = tr_mean > 0.5f ? rho * y * h / tr_mean : 0;
            tr[1] = tr_mean > 0.5f ? (1.0f - rho) * y * h / tr_mean : 0;
            for (i = 0; i < 4; i++) phi[i] = cap_phi(pl, i, base[i] + sg * ((i & 1) ? -tr[i >> 1] : tr[i >> 1]), 0);
            sum = phi[0] + phi[1] + phi[2] + phi[3];
            f = s[0] + s[1] > 0.01f ? (phi[0] + phi[1]) / (s[0] + s[1]) : sum;
            r = s[2] + s[3] > 0.01f ? (phi[2] + phi[3]) / (s[2] + s[3]) : sum;
            m = f < r ? f : r;
            y = sum + (m - sum) * 0.8f;
        }
        *out = y;
    }
}

void phys_ai_caps(float load, float *brake_f, float *lat_f, float *drive_f) {
    phys_ai_caps_bc(load, brake_f, 0, lat_f, drive_f);
}

/* Wheels still on the car, and how many of them touch nothing: no surface under them, or the tyre more than 0.25 m
   clear of it. A reading of the harness (sim.c aispin) only: CrashRecovery counts the wheels without a ground triangle
   (phys_wheel_surface), not the wheels off the ground. */
void phys_wheel_contact(int *attached, int *loose) {
    int i, r = 0, s = 0;
    for (i = 0; i < 4; i++) {
        if (g_car.dmg.wheel_off[i]) continue;
        r++;
        if (!g_car.w[i].ground || g_car.w[i].x < -0.25f) s++;
    }
    if (attached) *attached = r;
    if (loose) *loose = s;
}

/* The player's tyre i has a ground triangle under it (CrashRecovery, spec_replacements 2.2): the first probe of its
   lattice, at the corner of the 3p mesh that holds the lens's low point (the cell mb_contact starts from: n0 p),
   searched down from 0.1 m above the wheel's centre with no lower limit. Its own query of the track (8 times a second,
   wheels off the ground only): nothing of the lattice's cache or counters. The game tries the tyre's last triangle
   first (spec_ia_pneus 3.8): that changes which triangle is found, never whether one is. */
static int mb_surface_under(Car *c, int i) {
    MbCar *m = mb_of(c);
    const MbBody *wb = &m->s.b[m->wheel[i]];
    float cw[3], axis[3], a[3], e[3], low[3], r, p = m->grid_p[i], gy, l;
    int k;
    if (!wb->on) return 0;
    mbr3(wb->x, cw);
    mbr3(wb->r, axis);
    r = c->w[i].roll_radius + tyre_growth(&c->tyre[i], c->w[i].omega);
    for (k = 0; k < 3; k++) a[k] = axis[1] >= 0 ? axis[k] : -axis[k];
    e[0] = -a[0] * a[1];
    e[1] = 1.0f - a[1] * a[1];
    e[2] = -a[2] * a[1];
    l = sqrtf(sim_dot3(e, e));
    if (l > 1e-6f) {
        for (k = 0; k < 3; k++) e[k] /= l;
    } else {
        e[0] = e[2] = 0;
        e[1] = 1.0f;
    }
    for (k = 0; k < 3; k++) low[k] = cw[k] - e[k] * r;
    if (!(p > 0)) return track_height(low[0], low[2], cw[1] + 0.1f, &gy, 0);
    return track_height((float)((long)floorf(low[0] / (3.0f * p)) * 3) * p, (float)((long)floorf(low[2] / (3.0f * p)) * 3) * p,
                        cw[1] + 0.1f, &gy, 0);
}

/* CrashRecovery's count (spec_replacements 2.2): the wheels on the car, and how many of them have no ground triangle
   under them. The player's tyre: in contact at its last evaluation, or mb_surface_under. An AI wheel: the triangle of
   its last ground probe (a triangle under its hub, at most 1.2 m above it, with no lower limit: spec_ia_pneus 3.8),
   kept in the wheel by the game and read here as it is. A wheel lifted off the ground, however high, keeps the triangle
   under it: only a car beyond the map's edge or under the map counts. */
void phys_wheel_surface(int *attached, int *none) {
    Car *c = &g_car;
    int i, r = 0, s = 0;
    for (i = 0; i < 4; i++) {
        const Wheel *w = &c->w[i];
        if (c->dmg.wheel_off[i]) continue;
        r++;
        if (mb_on(c)) {
            if (!w->ground && !mb_surface_under(c, i)) s++;
        } else if (c->ai_body) {
            if (!w->ground_tri) s++;
        } else {
            /* A car on the player's solver without the multibody (not an AI body): its own probe from the hub. */
            float hub[3], gy;
            int k, tri = 0;
            sim_to_world(c->rot, w->hub, hub);
            for (k = 0; k < 3; k++) hub[k] += c->pos[k];
            if (!track_ground(hub[0], hub[1], hub[2], GROUND_UP, &tri, &gy, 0, 0)) s++;
        }
    }
    if (attached) *attached = r;
    if (none) *none = s;
}

/* The game's angles of a pose: pitch -asin of the nose axis' height, yaw from its ground components, roll from the
   heights of the left and up axes; and back. rot is column-major (phys_pose). */
static void rot_angles(const float rot[9], float ang[3]) {
    float s = rot[7];
    ang[0] = -sim_asinf(s > 1.0f ? 1.0f : s < -1.0f ? -1.0f : s);
    if (fabsf(rot[7]) == 1.0f) {
        ang[1] = sim_atan2f(-rot[2], rot[0]);
        ang[2] = 0;
    } else {
        ang[1] = sim_atan2f(rot[6], rot[8]);
        ang[2] = sim_atan2f(rot[1], rot[4]);
    }
}

static void angles_rot(const float ang[3], float rot[9]) {
    float sp = sim_sinf(ang[0]), cp = sim_cosf(ang[0]), sy = sim_sinf(ang[1]), cy = sim_cosf(ang[1]), sr = sim_sinf(ang[2]),
          cr = sim_cosf(ang[2]);
    rot[0] = sy * sp * sr + cr * cy;
    rot[3] = sy * sp * cr - sr * cy;
    rot[6] = sy * cp;
    rot[1] = sr * cp;
    rot[4] = cr * cp;
    rot[7] = -sp;
    rot[2] = cy * sp * sr - cr * sy;
    rot[5] = sp * cy * cr + sy * sr;
    rot[8] = cy * cp;
}

void phys_pose_angles(float ang[3]) {
    rot_angles(g_car.rot, ang);
}

/* CrashRecovery's placement (with no setting on the ground; spec_replacements 2.3): the car stopped (the player's whole
   model at rest, its wheels and shafts; the AI's body and wheels), the gearbox asked for neutral, then moved as one
   rigid body to the origin pos with the game's angles ang (pitch, yaw, roll), exactly there: nothing sets it on the
   ground. The tyres' hold points and the collision segments start afresh. Engine, tyres, brakes, fuel, damage and
   failure timers as they are. */
void phys_recover(const float pos[3], const float ang[3]) {
    Car *c = &g_car;
    int i;
    if (mb_on(c)) mb_halt(c);
    memset(c->vel, 0, sizeof(c->vel));
    memset(c->avel, 0, sizeof(c->avel));
    angles_rot(ang, c->rot);
    memcpy(c->pos, pos, sizeof(c->pos));
    for (i = 0; i < 4; i++) {
        Wheel *w = &c->w[i];
        w->omega = 0;
        w->x = w->x_prev = 0;
        w->ai_xk = w->ai_xinv = 0;
        w->pa_on = 0;
        w->anchored = 0;
    }
    c->t.ws = 0;
    request_gear(c, 0, 0, 0, 0);
    aero_place(c);
    coll_place(c);
}

/* The loaded car set moving at v along its nose (the rolling start's skip, spec_formation 3.8): its velocity v on its
   -z axis, no spin, each wheel rolling with it. */
void phys_set_forward_speed(float v) {
    Car *c = &g_car;
    int i, k;
    for (k = 0; k < 3; k++) c->vel[k] = -v * c->rot[6 + k];
    memset(c->avel, 0, sizeof(c->avel));
    for (i = 0; i < 4; i++) {
        Wheel *w = &c->w[i];
        if (w->radius > 0.01f) w->omega = v / w->radius;
    }
}

/* The point the game places a car by (spec_placement 3.3): R, on the CG's lateral axis at the body's front (front_z,
   the model's), at the front tyres' contact level; q in the model frame. */
void ref_q(const Car *c, float front_z, float q[3]) {
    float q2[2];
    phys_aiw_q(front_z, q2);
    q[0] = q2[0];
    q[1] = 0.5f * ((c->w[0].hub[1] - c->w[0].radius) + (c->w[1].hub[1] - c->w[1].radius));
    q[2] = q2[1];
}

void phys_ref_point(float front_z, float out[3]) {
    float q[3];
    int k;
    ref_q(&g_car, front_z, q);
    sim_to_world(g_car.rot, q, out);
    for (k = 0; k < 3; k++) out[k] += g_car.pos[k];
}

/* The pose that puts R on the world point p with the game's angles ang: its origin (without the setting on the ground,
   spec_placement 3.6). */
void phys_origin_for(float front_z, const float p[3], const float ang[3], float origin[3]) {
    float q[3], rot[9], d[3];
    int k;
    ref_q(&g_car, front_z, q);
    angles_rot(ang, rot);
    sim_to_world(rot, q, d);
    for (k = 0; k < 3; k++) origin[k] = p[k] - d[k];
}

/* CrashRecovery's upright placement (bit 2): the heading kept, pitch and roll 0, turned about R, R staying where it is. */
void phys_recover_upright(float front_z) {
    const Car *c = &g_car;
    float q[3], ang[3], now[3], rot2[9], pos[3];
    int k;
    ref_q(c, front_z, q);
    rot_angles(c->rot, ang);
    ang[0] = ang[2] = 0;
    sim_to_world(c->rot, q, now);
    angles_rot(ang, rot2);
    sim_to_world(rot2, q, pos);
    for (k = 0; k < 3; k++) pos[k] = c->pos[k] + now[k] - pos[k];
    phys_recover(pos, ang);
}

/* A remote car's motion (the multiplayer's, net.c through ai.c): the loaded car placed where its own machine shows it
   (the origin, the axes, the CG velocity and the world angular velocity), as the game's remote vehicle takes its shown
   state (spec_multijoueur 11.3); nothing is stepped. */
void phys_set_motion(const float pos[3], const float rot[9], const float vel[3], const float avel[3]) {
    memcpy(g_car.pos, pos, sizeof(g_car.pos));
    memcpy(g_car.rot, rot, sizeof(g_car.rot));
    memcpy(g_car.vel, vel, sizeof(g_car.vel));
    memcpy(g_car.avel, avel, sizeof(g_car.avel));
}

/* The car's CG in the world (the player's: its body's), where the game's 40 Hz state puts the car. */
/* What the drawing carries the live car's pose by between its states (PORTING "Cost of the simulation"): the velocity
   the origin is moved with and the spin (world). The game's player car: its body's velocity (the origin given the
   body's own, as the game does); an AI car: the velocity of its origin, its passes' (v + w x r). */
void phys_shown_motion(float v[3], float w[3]) {
    int k;
    memcpy(w, g_car.avel, sizeof(g_car.avel));
    memcpy(v, g_car.vel, sizeof(g_car.vel));
    if (g_car.ai_body) {
        float cgw[3], off[3], d[3];
        phys_cg_world(cgw);
        for (k = 0; k < 3; k++) off[k] = g_car.pos[k] - cgw[k];
        sim_cross3(g_car.avel, off, d);
        for (k = 0; k < 3; k++) v[k] += d[k];
    }
}

void phys_cg_world(float out[3]) {
    float cg[3];
    int k;
    memcpy(cg, g_car.cg, sizeof(cg));
    if (mb_on(&g_car)) mb_body_cg_of(&g_car, cg);
    sim_to_world(g_car.rot, cg, out);
    for (k = 0; k < 3; k++) out[k] += g_car.pos[k];
}

/* Vehicle Removal's mark on the car (spec_replacements 3): the mechanical state 2 (out) and the engine's failure
   effects put out. */
void phys_vehicle_removed(void) {
    g_car.ai_mech = 2;
    mech_why(&g_car, PHYS_MECH_REMOVED, 0, 0, -1);
    memset(g_car.life_fx, 0, sizeof(g_car.life_fx));
}

/* 0 rear, 1 all, 2 front wheel drive. */
int phys_ai_drive(void) {
    int f = g_car.w[0].driven || g_car.w[1].driven, r = g_car.w[2].driven || g_car.w[3].driven;
    return f && r ? 1 : (f ? 2 : 0);
}

float phys_ai_mass(void) {
    return g_car.mass > 1.0f ? g_car.mass : 1.0f;
}

/* The car's maximum power over its mass, the vehicle's value +14332 the championship and the career compare between
   cars (spec_carriere 10): at the end of each build of the car's tables, the largest of 0 and, at the 128 engine speeds
   w = k x w_lim / 128 (k = 0..127, w_lim the rev limit in rad/s), w x the full-throttle torque (the AI object's engine
   table, ClutchFriction and the power skill in it, the boost step and the ram air at 62.5428 m/s: ai_torque, on the
   object's +0x3190) over the mass the car's simple model has (the 40 Hz state's: Mass + 0.5 kg + the aids' penalty +
   the fuel). */
float phys_power_weight(void) {
    const Car *c = &g_car;
    float w_lim = c->rev_limit / RAD_TO_RPM, m = coll_mass(c), best = 0;
    int k;
    if (c->torque_count < 1 || !(m > 0)) return 0;
    for (k = 0; k < 128; k++) {
        float w = (float)k * w_lim * 0.0078125f, p = ai_torque(c, w, 1.0f, 62.5428009f) * w / m;
        if (p > best) best = p;
    }
    return best;
}

/* Downforce and drag per (m/s)^2 of the whole car, the AI's preparation's (the tables', +0x3324, +0x331C); C_L' of the
   last pass (the corner speed's, +0x37FC). */
float phys_ai_lift(void) {
    return g_car.ai_df;
}

float phys_ai_drag(void) {
    return g_car.ai_cd;
}

/* The drag coefficient of the AI's tables (the object's +0x37F4): the AI's longitudinal drag (+0x331C) plus the four
   tyres' rolling resistance at the load of 64 m/s, folded into a term in v^2: each tyre's RollingResistance over its
   vertical rate (+0x140 of the wheel's block, set at the mounting) over its effective radius (+0xA0), 0.225 of the load
   on each front tyre and 0.275 on each rear, the load being the downforce (+0x3324) x 64^2 + the mass x 9.81, the sum
   over 64^2. Read by the braking walk's deceleration, the coast band of the pedals, the drafting term and the holding
   throttle; the acceleration estimate takes the drag +0x331C alone. Stored on the car as the game keeps it on its
   object. */
float phys_ai_table_drag(void) {
    Car *c = &g_car;
    float load = c->ai_df * 4096.0f + phys_ai_mass() * 9.81f, f = 0;
    int i;
    for (i = 0; i < 4; i++) {
        float r = c->w[i].ai_radius;
        if (r > 0) f += (i < 2 ? 0.225f : 0.275f) * (c->tyre[i].rolling / ai_tyre_rate(c, i)) / r;
    }
    c->ai_kt = c->ai_cd + f * load * (1.0f / 4096.0f);
    return c->ai_kt;
}

/* The rolling of the AI's acceleration estimate (at its end), read at the build of the tables: rc the sum of the four
   tyres' RollingResistance over their vertical rate (+0x140 of each wheel's block), fr the four wheels' drag torques
   (twice each axle's, +0x326C and +0x3280), rbar the mean effective radius of the driven wheels (+0x37F0, set by the
   build): the estimate takes (rc x a quarter of the load at the speed + fr) / rbar off the force. */
void phys_ai_roll_parts(float *rc, float *fr, float *rbar) {
    const Car *c = &g_car;
    float r = 0;
    int i, n = 0;
    *rc = *fr = 0;
    for (i = 0; i < 4; i++) {
        *rc += c->tyre[i].rolling / ai_tyre_rate(c, i);
        *fr += c->w[i].friction;
        if (!c->w[i].driven) continue;
        r += c->w[i].ai_radius > 0.05f ? c->w[i].ai_radius : ai_radius_mount(c, i);
        n++;
    }
    *rbar = n ? r / (float)n : ai_radius_static(c, 2);
}

float phys_ai_lift_now(void) {
    return g_car.ai_cl_now;
}

/* Mean SpeedEffects[0] of the four tyres, 1e9 when one of them has none. */
float phys_ai_se(void) {
    return ai_se_mean(&g_car);
}

/* rpm limit for the AI upshift: UpshiftAlgorithm (fraction of the limiter, or an rpm), default 0.975. */
float ai_upshift_rpm(void) {
    float frac = hdv_f("CONTROLS", "UpshiftAlgorithm", 0, 0.975f), rpm = hdv_f("CONTROLS", "UpshiftAlgorithm", 1, 0);
    if (rpm > 1.0f) return rpm < g_car.rev_limit ? rpm : g_car.rev_limit;
    if (!(frac > 0.1f)) frac = 0.975f;
    return frac * g_car.rev_limit;
}

static int g_ai_oval;

/* The AI's downshift points depend on the course type (road or oval). */
void phys_ai_oval(int oval) {
    g_ai_oval = oval != 0;
}

/* AI downshift rpm of gear g (> 1), as the game sets them up when the car loads: D_g = up x (r_g / r_g-1) x f, f = low
   + (high - low) x phi, phi = (r_g-1 - r_1) / (r_n-1 - r_1) taken from the gear below and counted from second gear (0)
   to top (1), 1 when that span is nil; DownshiftAlgorithm (high, low, oval) = (0.91, 0.80, 0.6) by default, and on an
   oval f is averaged with the third value. Never under 1.03 x idle. Before, phi was read on the gear's own ratio from
   first to top: second gear came down from about 6300 rpm instead of 5900 on an AE86, and at the safety car's 80 km/h
   the AI dropped into first at 8800 rpm. */
static float ai_downshift_rpm(int g) {
    const Car *c = &g_car;
    float hi = hdv_f("CONTROLS", "DownshiftAlgorithm", 0, 0.91f), lo = hdv_f("CONTROLS", "DownshiftAlgorithm", 1, 0.80f);
    float ov = hdv_f("CONTROLS", "DownshiftAlgorithm", 2, 0.6f), r1, rn1, rg, rp, phi = 1.0f, f, d;
    if (g <= 1 || g > c->gear_count) return 0;
    r1 = c->gear_ratio[1];
    rn1 = c->gear_ratio[c->gear_count > 1 ? c->gear_count - 1 : 1];
    rg = c->gear_ratio[g];
    rp = c->gear_ratio[g - 1];
    if (rn1 != r1) phi = (rp - r1) / (rn1 - r1);
    f = lo + (hi - lo) * phi;
    if (g_ai_oval) f = (f + ov) * 0.5f;
    d = rp > 1.0e-4f ? ai_upshift_rpm() * (rg / rp) * f : 0;
    return d > 1.03f * c->idle_rpm ? d : 1.03f * c->idle_rpm;
}

/* Deceleration the AI brakes and the closed throttle can give at v (no tyre limit), m/s^2: the entry of the table of
   decelerations by speed (32 points every 3 m/s; spec_speed 3.1). The driven wheels turn at v x the mean of their 1 /
   effective radius; the gear is the top one, stepped down while the engine would turn under its downshift speed (never
   under first); the engine's speed, held to [0, the rev limit], gives its closed-throttle torque T0. Force: each
   wheel's AI brake torque over its effective radius, less T0 x the total ratio x (0.91 - 0.26 (1 - g / n)^2) x the
   driven wheels' mean 1 / radius. Mass: the car's, plus each wheel's spin inertia (with its share of ratio^2 x the
   engine and clutch inertia when driven: a half each of two, a quarter each of four) over the tyre's Radius, not over
   its square (the game's sum). */
float phys_ai_brake_power(float v) {
    const Car *c = &g_car;
    float f = 0, inv_r = 0, m = phys_ai_mass(), ie = c->engine_inertia + c->clutch_inertia, ratio, we, t0, gn, share;
    int i, g, nd = 0, n = c->gear_count;
    if (v > 93.0f) v = 93.0f;
    if (v < 0) v = 0;
    for (i = 0; i < 4; i++) {
        float r = c->w[i].ai_radius > 0.05f ? c->w[i].ai_radius : ai_radius_static(c, i);
        f += c->w[i].ai_brake / r;
        if (c->w[i].driven) {
            inv_r += 1.0f / r;
            nd++;
        }
    }
    if (nd) inv_r /= (float)nd;
    if (n < 1) n = 1;
    for (g = n; g > 1; g--) {
        if (c->gear_ratio[g] * c->final_drive * v * inv_r * 9.5492966f >= ai_downshift_rpm(g)) break;
    }
    ratio = c->gear_ratio[g] * c->final_drive;
    we = ratio * v * inv_r;
    if (we > c->rev_limit / 9.5492966f) we = c->rev_limit / 9.5492966f;
    /* The object's table at pedal 0: the closed-throttle torque less ClutchFriction. */
    t0 = ai_torque(c, we, 0, c->ram_speed);
    gn = 1.0f - (float)g / (float)n;
    f -= inv_r * t0 * ratio * (0.91f - 0.26f * gn * gn);
    share = nd ? 1.0f / (float)nd : 0;
    for (i = 0; i < 4; i++) {
        const Wheel *w = &c->w[i];
        float in = w->ai_inertia + (w->driven ? share * ratio * ratio * ie : 0);
        m += in / (w->roll_radius > 0.05f ? w->roll_radius : 0.05f);
    }
    return f / m;
}

/* The motive part of the AI's acceleration estimate at v (spec_ai_physics 28.4): the first gear g whose speed R_g x
   1.015 v / r passes under the upshift speed (the top one else), r the mean effective radius of the driven wheels (the
   object's +0x37F0, set as the tables are built); the object's torque there at full throttle with the ram air at
   62.5428 m/s, or at closed throttle at the rev limit when that speed passes it (ai_torque: the power skill and
   ClutchFriction already in it); a = T R_g / (I R_g^2 + J + r m), I the engine and clutch inertia, J half the four
   wheels' AI spin inertias, m the mass: the inertias over the radius, not its square, with no floor on the speed. */
float phys_ai_engine_accel(float v) {
    const Car *c = &g_car;
    float r = 0, up = ai_upshift_rpm() / 9.5492966f, lim = c->rev_limit / 9.5492966f, ratio = 0, w = 0, j = 0, t;
    int g, i, nd = 0;
    for (i = 0; i < 4; i++) {
        j += c->w[i].ai_inertia;
        if (!c->w[i].driven) continue;
        /* The effective radius (the wheel block's +0xA0), its mounting value before the car's first pass. */
        r += c->w[i].ai_radius > 0.05f ? c->w[i].ai_radius : ai_radius_mount(c, i);
        nd++;
    }
    if (!nd || c->gear_count < 1) return 0;
    r /= (float)nd;
    for (g = 1; g <= c->gear_count && g <= PHYS_GEARS_MAX; g++) {
        ratio = c->gear_ratio[g] * c->final_drive;
        w = ratio * 1.015f * v / r;
        if (w < up || g == c->gear_count) break;
    }
    t = w < lim ? ai_torque(c, w, 1.0f, 62.5428009f) : ai_torque(c, lim, 0, 62.5428009f);
    return t * ratio / ((c->engine_inertia + c->clutch_inertia) * ratio * ratio + 0.5f * j + r * phys_ai_mass());
}

/* Rolling resistance and brake drag of the four wheels, N. */
float phys_ai_rolling(void) {
    const Car *c = &g_car;
    float f = 0;
    int i;
    for (i = 0; i < 4; i++) {
        const Wheel *w = &c->w[i];
        const Tyre *ty = &c->tyre[i];
        float r = ai_radius_static(c, i);
        f += ty->rolling * (w->static_load / ai_tyre_rate(c, i)) / r + w->friction / r;
    }
    return f;
}

/* Brake pedal past which the brakes only saturate the tyres: the largest over the wheels of
   (radius x the tyre's force ceiling + the wheel's share of the engine braking) over its brake torque. */
float phys_ai_brake_max(void) {
    const Car *c = &g_car;
    float best = 0, eb = 0, ratio = 0;
    int i, nd = 0;
    for (i = 0; i < 4; i++) nd += c->w[i].driven ? 1 : 0;
    if (c->gear > 0 && c->gear <= PHYS_GEARS_MAX) {
        ratio = c->gear_ratio[c->gear] * c->final_drive;
        /* The closed part of the last pass's torque (the game reads the object's +0x3198). */
        eb = c->ai_tq0 * ratio * (nd > 2 ? 0.25f : 0.5f);
    }
    for (i = 0; i < 4; i++) {
        const Wheel *w = &c->w[i];
        float r = w->ai_radius > 0.05f ? w->ai_radius : ai_radius_static(c, i), need;
        if (!(w->ai_brake > 1.0f)) continue;
        /* An AI car on the player's model: its player tyre's force ceiling at its last evaluation. */
        need = (r * (c->ai_full ? (float)w->fmax : w->ai_fmax) + (w->driven ? eb : 0)) / w->ai_brake;
        if (need > best) best = need;
    }
    if (best > 1.0f) best = 1.0f;
    if (best < 0) best = 0;
    return best;
}

/* Throttle that holds the speed: the drag torque at the wheels through the current gear, less the closed
   throttle torque, over the throttle's torque span at the current rpm. */
float phys_ai_hold(float v) {
    const Car *c = &g_car;
    float r = ai_drive_radius(), ratio, t0, t1, h;
    if (c->gear <= 0 || c->gear > PHYS_GEARS_MAX) return 0;
    ratio = c->gear_ratio[c->gear] * c->final_drive;
    if (!(ratio > 1.0e-4f)) return 0;
    /* The last pass's closed part and span (the game reads the object's +0x3198, +0x319C). */
    t0 = c->ai_tq0;
    t1 = c->ai_tqd;
    if (t1 == 0) return 0;
    /* The tables' drag (+0x37F4), the drag alone before the first build. */
    h = ((c->ai_kt > 0 ? c->ai_kt : c->ai_cd) * v * v * r / ratio - t0) / t1;
    return h < 0 ? 0 : (h > 1.0f ? 1.0f : h);
}

/* AI gearbox, once per tick when no shift is in progress. Up past the UpshiftAlgorithm rpm (0.975 of the
   limiter by default) once both rear tyres hold (grip over 0.8); down when the rpm falls under
   D_g = up x (r_g / r_g-1) x (low + (high - low) x phi), DownshiftAlgorithm (high, low) = (0.91, 0.80) by
   default and phi from 0 in first to 1 in top, by ratio. Neutral or reverse step up one gear. */
int phys_ai_gear(void) {
    Car *c = &g_car;
    int i, saw_r = 0, ok_r = 1;
    float up;
    if (!g_loaded) return PHYS_NO_GEAR;
    if (c->shift_timer > 0) return PHYS_NO_GEAR;
    /* An AI car on the player's model (docs/AI_PLAYER_PHYSICS.md): the player's automatic box shifts its forward gears;
       the controller asks only out of neutral or reverse, by the gear asked for (its gear reads 0 through every
       change of the player's box, where the object's would read the gear it leaves). */
    if (c->ai_full) return c->shift_target <= 0 ? c->shift_target + 1 : PHYS_NO_GEAR;
    if (c->gear <= 0) return c->gear + 1;
    /* No new shift while a clutch closes after the last one (the player's driveline, or the AI launch). */
    if (c->ease_timer > 0 || c->clutch < 0.99f) return PHYS_NO_GEAR;
    up = ai_upshift_rpm();
    if (c->rpm > up) {
        for (i = 2; i < 4; i++) {
            Wheel *w = &c->w[i];
            if (!w->contact) continue;
            saw_r = 1;
            if (!(w->grip_used > 0.8f)) ok_r = 0;
        }
        if (c->gear < c->gear_count && saw_r && ok_r) return c->gear + 1;
        return PHYS_NO_GEAR;
    }
    if (c->gear > 1 && c->rpm < ai_downshift_rpm(c->gear)) return c->gear - 1;
    return PHYS_NO_GEAR;
}

void phys_estimate(float *top_speed, float *cornering, float *accel) {
    const Car *c = &g_car;
    float weight = c->mass * GRAVITY;
    float drag = c->aero[0].drag + c->aero[1].drag + c->aero[2].drag;
    float lift = c->aero[0].lift + c->aero[1].lift + c->aero[2].lift;
    float grip = (c->tyre[0].grip_lat + c->tyre[2].grip_lat) * 0.5f * load_sensitivity(c->tyre[2].load_sens, weight * 0.25f);
    float rolling = 0;
    float driven_share = 0;
    float v, t;
    int g, i;
    for (i = 0; i < 4; i++) {
        const Wheel *w = &c->w[i];
        rolling += c->tyre[i].rolling * (w->static_load / w->tyre_rate) / w->roll_radius + w->friction / w->roll_radius;
    }
    *top_speed = 0;
    for (v = 1.0f; v < 150.0f; v += 0.25f) {
        int ok = 0;
        for (g = 1; g <= c->gear_count && !ok; g++) {
            ok = drive_force(g, v, 0) >= drag * v * v + rolling;
        }
        if (!ok) break;
        *top_speed = v;
    }
    v = 44.7f;
    *cornering = grip * 0.95f * (weight - (lift < 0 ? lift : 0) * v * v) / weight;
    for (i = 0; i < 4; i++) {
        if (c->w[i].driven) driven_share += c->w[i].static_load;
    }
    v = 0;
    t = 0;
    while (v < 44.7f && t < 60.0f) {
        float best = 0;
        for (g = 1; g <= c->gear_count; g++) {
            float f = drive_force(g, v, 0);
            if (f > best) best = f;
        }
        if (best > grip * driven_share) best = grip * driven_share;
        best -= drag * v * v + rolling;
        if (best <= 0) {
            t = 60.0f;
            break;
        }
        v += best / c->mass * 0.01f;
        t += 0.01f;
    }
    *accel = t;
}

/* Steering as a fraction of full lock (-1 left .. 1 right), after input smoothing and speed sensitivity. */
float phys_steer_fraction(void) {
    return g_car.steer_lock > 0 ? g_car.steer / g_car.steer_lock : 0.0f;
}

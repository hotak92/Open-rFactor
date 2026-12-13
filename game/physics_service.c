/* SPDX-License-Identifier: MPL-2.0 */
/* Copyright (c) 2026 retromodding90 and the Open-rFactor contributors */
/* What the rest of the game asks of the car and sets on it: the engine's start, the ignition and the limiter, the
   pit's values, the compounds, the repairs and the tests' damage. */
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

int phys_engine_dead(void) {
    return g_car.dmg.engine_dead;
}

float phys_fuel(void) {
    return g_car.fuel;
}

/* The Starter key (spec_freins_moteur 2.6): the starter with its delay, when the engine is alive, has fuel and
   ignition, and the car has an OnboardStarter or stands in the pit lane. */
void phys_starter(void) {
    Car *c = &g_car;
    pl_take(c);
    if (starter_allowed(c)) starter_launch(c, 0);
    pl_publish(c);
}

void phys_engine_start(int immediate) {
    pl_take(&g_car);
    starter_launch(&g_car, immediate);
    pl_publish(&g_car);
}

/* The starter of a car the AI drives (the game's starter call with 0 on a vehicle of the AI's type, at the getting in):
   the object's own timer, StarterTiming[0] + StarterTiming[1] nu + StarterTiming[2], nu the shared table's next; it
   runs down in the AI's passes (ai_driveline). The loaded car must be an AI body. */
void phys_ai_starter_arm(void) {
    Car *c = &g_car;
    if (!c->ai_body) return;
    c->starter_t = sim_fmaxf(1.0e-6f, c->starter_timing[0] + c->starter_timing[1] * tab_nu() + c->starter_timing[2]);
}

/* The starter of a car the AI drives started at once (the game's starter call with 1 on a vehicle of the AI's type: a
   race's placing at the formation's and the lights' phases): its engine's speed (+0x3178) under its idle (+0x3188) is
   the idle; nothing else (the starter's timer, the fuel and the engine's state are not looked at). */
void phys_ai_engine_now(void) {
    Car *c = &g_car;
    if (!c->ai_body) return;
    if (c->ai_idle_w > c->eng_omega) {
        c->eng_omega = c->ai_idle_w;
        c->rpm = c->eng_omega * RAD_TO_RPM;
    }
}

/* Neutral at once for a car the AI drives (the controller of a car waiting in a race's lights' phase at every tick):
   the clutch fraction 1 and no launch; unless its gearbox failed, no change running, neutral engaged and aimed, no
   upshift. */
void phys_ai_neutral(void) {
    Car *c = &g_car;
    if (!c->ai_body) return;
    c->launch_c = 1.0f;
    c->launch_on = 0;
    if (c->ai_box_stuck) return;
    c->shift_timer = 0;
    c->gear = 0;
    c->shift_target = 0;
    c->shift_up = 0;
}

/* The loaded AI car's launch speed (+0x3174), stored rev limit (+0x317C, the limit before the limiter's half band,
   ai_mark) and engine speed (+0x3178), rad/s. */
void phys_ai_rev_speeds(float *launch, float *limit, float *engine) {
    const Car *c = &g_car;
    *launch = c->launch_w;
    *limit = c->ai_lim_w;
    *engine = c->eng_omega;
}

void phys_set_starter_bound(int bound) {
    g_starter_bound = bound != 0;
}

/* The ignition switch (spec_freins_moteur 2.6, spec_lcd_tableau 3.1): off at load, on once the starter is launched,
   turned over by the Ignition command; it stays on when the engine stalls. */
int phys_ignition(void) {
    return g_car.ignition != 0;
}

void phys_ignition_toggle(void) {
    g_car.ignition = !g_car.ignition;
}

void phys_speed_limiter(int on, float limit_mps) {
    g_limiter_on = on != 0;
    g_pit_speed = limit_mps;
}

int phys_has_speed_limiter(void) {
    return g_car.speed_limiter;
}

/* Bias Forward / Rearward: with the HDV's OnboardBrakeBias, the session's permission and at least two steps, the rear
   share's step one way (dir -1 forward, +1 rearward, held to the first and last), or the garage's (0); the share r =
   first + step x width goes to the brakes at once (pressure x share on each axle). */
int phys_brake_bias(int dir, int allowed, float *rear) {
    Car *c = &g_car;
    float r;
    int i;
    if (!c->bias_onboard || !allowed || c->bias_n < 2) return 0;
    if (dir < 0) c->bias_cur = c->bias_cur - 1 < 0 ? 0 : c->bias_cur - 1;
    else if (dir > 0) c->bias_cur = c->bias_cur + 1 >= c->bias_n ? c->bias_n - 1 : c->bias_cur + 1;
    else c->bias_cur = c->bias_garage;
    r = c->bias_base + c->bias_width * (float)c->bias_cur;
    for (i = 0; i < 4; i++) {
        Wheel *w = &c->w[i];
        w->brake_u = c->brake_pressure * (i < 2 ? 1.0f - r : r);
        w->brake = w->brake_max * w->brake_u;
        /* The player's in double, the share from the range as the game keeps it. */
        PR_PL(w->pl_brake_u, c->pl_brake_pressure * (i < 2 ? PR(1.0) - (c->pl_bias_base + c->pl_bias_width * (preal)c->bias_cur)
                                                            : c->pl_bias_base + c->pl_bias_width * (preal)c->bias_cur));
    }
    *rear = r;
    return 1;
}

/* Increment / Decrement Boost: with at least two steps and the session's permission, the step chosen one way, held to
   [0, n - 1]; k (1..n) and n for the message. Temporary Boost: held, the last step applied, else the one chosen;
   nothing held without the permission. */
int phys_boost_step(int dir, int allowed, int *k, int *n) {
    Car *c = &g_car;
    if (c->boost_n < 2 || !allowed) return 0;
    if (dir > 0) c->boost_chosen = c->boost_chosen + 1 >= c->boost_n ? c->boost_n - 1 : c->boost_chosen + 1;
    else c->boost_chosen = c->boost_chosen - 1 < 0 ? 0 : c->boost_chosen - 1;
    *k = c->boost_chosen + 1;
    *n = c->boost_n;
    return 1;
}

void phys_boost_temporary(int held, int allowed) {
    Car *c = &g_car;
    int b;
    if (held) {
        if (!allowed) return;
        b = c->boost_n - 1;
    } else {
        b = c->boost_chosen;
    }
    if ((float)b != c->boost_step) c->boost_step = (float)b;
}

int phys_aid_level(int aid) {
    return aid >= 0 && aid < AID_COUNT ? g_aid[aid] : 0;
}

void phys_set_line(const PhysLine *line) {
    if (line) g_line = *line;
    else memset(&g_line, 0, sizeof(g_line));
    g_car.aid.near_wp[0] = g_car.aid.near_wp[1] = g_car.aid.near_wp[2] = g_car.aid.wet_wp = -1;
    g_stall_b_ok = 0;
}

void phys_set_aid_ctx(const PhysAidCtx *ctx) {
    if (ctx) g_ctx = *ctx;
    else memset(&g_ctx, 0, sizeof(g_ctx));
}

int phys_take_stall_missed(void) {
    int m = g_stall_missed;
    g_stall_missed = 0;
    return m;
}

const char *phys_take_message(void) {
    static char out[sizeof(g_phys_msg)];
    if (!g_phys_msg[0]) return 0;
    str_copy(out, sizeof(out), g_phys_msg);
    g_phys_msg[0] = 0;
    return out;
}

/* Tank size: the top of the HDV FuelRange=(min, step, count). */
float phys_fuel_capacity(void) {
    return hdv_f("GENERAL", "FuelRange", 0, 1.0f) + hdv_f("GENERAL", "FuelRange", 1, 1.0f) * (hdv_f("GENERAL", "FuelRange", 2, 100.0f) - 1.0f);
}

void phys_set_fuel(float litres) {
    Car *c = &g_car;
    c->fuel = sim_fmaxf(0.0f, sim_fminf(litres, phys_fuel_capacity()));
    c->mass = c->body_mass + c->ballast + c->fuel * FUEL_DENSITY;
    /* The player's tank at the next step: this fuel and the penalties (spec_freins_moteur 5). */
    if (!c->ai_body) c->tank_m = c->pen_mass + PL_FUEL_DENSITY * c->fuel;
}

void phys_new_tyres(int mask) {
    Car *c = &g_car;
    int i;
    for (i = 0; i < 4; i++) {
        Wheel *w = &c->w[i];
        if (!(mask & (1 << i))) continue;
        tyre_mount(c, 1 << i);
        w->grip_used = 1;
        w->tyre_use = 0;
        if (c->ai_body) w->ai_radius = ai_radius_mount(c, i);
    }
}

void phys_pit_value(const PhysSetting *s, int option) {
    int i;
    if (!s) return;
    for (i = 0; i < g_pitv_n; i++) {
        if (g_pitv[i].s == s) break;
    }
    if (i == g_pitv_n) {
        if (g_pitv_n >= PIT_VALUES) return;
        g_pitv_n++;
    }
    g_pitv[i].s = s;
    g_pitv[i].option = option;
}

int phys_pit_option(const PhysSetting *s) {
    return s ? pit_option(s) : 0;
}

void phys_pit_apply(void) {
    float fuel = phys_fuel();
    phys_apply_settings();
    phys_set_fuel(fuel);
}

void phys_pit_tyre(int wheel, int compound) {
    if (wheel < 0 || wheel > 3) return;
    g_pit_cmp[wheel] = compound;
}

void phys_pit_clear(void) {
    int i;
    g_pitv_n = 0;
    for (i = 0; i < 4; i++) g_pit_cmp[i] = -1;
}

int phys_wheel_compound(int wheel) {
    const Car *c = &g_car;
    if (wheel < 0 || wheel > 3) return 0;
    if (g_pit_cmp[wheel] >= 0 && g_pit_cmp[wheel] < D->compound_count) return g_pit_cmp[wheel];
    return wheel < 2 ? c->compound : c->compound_rear;
}

int phys_tyre_damaged(int wheel) {
    const Car *c = &g_car;
    if (wheel < 0 || wheel > 3) return 0;
    /* The wear's grip under 0.05, or the player's wheel gone. */
    return c->w[wheel].wear_grip < 0.05f || c->dmg.wheel_off[wheel];
}

/* A compound's category by its exact name, without case (spec_stands 3.3): Dry 2, Intermediate Compound 5, Wet
   Compound 6, Monsoon Compound 7, any other 1. */
int compound_category(const char *name) {
    if (strcasecmp(name, "Dry") == 0) return 2;
    if (strcasecmp(name, "Intermediate Compound") == 0) return 5;
    if (strcasecmp(name, "Wet Compound") == 0) return 6;
    if (strcasecmp(name, "Monsoon Compound") == 0) return 7;
    return 1;
}

int phys_ai_compound_for(float wet_on) {
    int want = wet_on >= 0.25f ? 6 : 2, pick = 0, i;
    for (i = 0; i < D->compound_count; i++) {
        if (compound_category(D->compounds[i].name) == want) pick = i;
    }
    return pick;
}

int phys_compound_rain(int index) {
    return index >= 0 && index < D->compound_count && compound_category(D->compounds[index].name) >= 5;
}

void phys_compound_ai_grip(int index, float *dry, float *wet, float *cold) {
    float d = 0, h = 0, c = 0;
    /* ~AI Player Physics: the player's tyre, without AIGripMult (phys_ai_plans_player) */
    int i, pl = phys_ai_plans_player();
    if (index >= 0 && index < D->compound_count) {
        for (i = 0; i < 4; i++) {
            const Tyre *t = &D->compounds[index].tyre[i];
            float m = !pl && t->ai_grip > 0 ? t->ai_grip : 1.0f;
            float g = t->opt_temp > -273.0f ? t->grip_tp[0] * (t->opt_temp - t->start_temp) / (t->opt_temp + 273.16f) : 0;
            d += 0.125f * m * (t->grip_lat + t->grip_long);
            h += 0.125f * m * (t->wet_lat + t->wet_long);
            c += 0.25f * (1.0f - 0.5f * g * g);
        }
    }
    if (dry) *dry = d;
    if (wet) *wet = h;
    if (cold) *cold = c;
}

int phys_compound_slick_grip(int index, float g[4][4], int s[4]) {
    int i, any = 0, pl = phys_ai_plans_player();
    for (i = 0; i < 4; i++) {
        const Tyre *t = index >= 0 && index < D->compound_count ? &D->compounds[index].tyre[i] : 0;
        float m = !pl && t && t->ai_grip > 0 ? t->ai_grip : 1.0f;
        g[i][0] = t ? m * t->grip_lat : 0;
        g[i][1] = t ? m * t->grip_long : 0;
        g[i][2] = t ? m * t->wet_lat : 0;
        g[i][3] = t ? m * t->wet_long : 0;
        s[i] = t ? t->slick : 0;
        any |= s[i];
    }
    return g_slick && any;
}

void phys_ai_fit_compound(int index) {
    Car *c = &g_car;
    int i;
    if (index < 0 || index >= D->compound_count) return;
    c->compound = c->compound_rear = index;
    for (i = 0; i < 4; i++) {
        c->tyre[i] = D->compounds[index].tyre[i];
        tyre_consts(c, i);
    }
}

int phys_ai_session_tyres(float wet_on) {
    int pick = phys_ai_compound_for(wet_on);
    phys_ai_fit_compound(pick);
    phys_new_tyres(15);
    return pick;
}

/* Pit menu "Repair Body": aerodynamic damage and lost bodywork; "Repair All" adds suspension and wheels. */
/* A repair in the pits (spec_aero_joueur 9.2, spec_annexes_physique 7.7): the two wings back on the car (their records)
   and to their own values, the body's lift and drag damage brought within 0.15 and 0.12 of them, the diffuser's within
   0.25; with the suspension, the wheels back on and straight (a bent wheel's reason 4 goes with it). The DEBRIS pieces
   that came off stay off, as in the game; a radiator cover lost stays lost. */
void phys_repair_body(int suspension) {
    Car *c = &g_car;
    Damage *d = &c->dmg;
    int i;
    /* The repair's message (class 5, 0 or 1) trims the body's deformation (the operation of type 1 in each deformable
       instance, every vertex brought within 7.5 cm of its rest place), whatever the repair's level; the full repair is
       the reset's, back in the garage (phys_body_reset). */
    dent_car(c, DEFORM_TRIM, 0, 0);
    /* ~Hub Damage (port choice): the hubs mended with the body, whatever the repair's level. */
    hub_mend(c);
    for (i = 1; i < 3; i++) d->lift_add[i] = d->drag_add[i] = 0;
    d->lift_add[0] = sim_fminf(d->lift_add[0], 0.15f);
    d->drag_add[0] = sim_fminf(d->drag_add[0], 0.12f);
    d->diffuser_add = sim_fminf(d->diffuser_add, 0.25f);
    d->part_off[0] = d->part_off[1] = 0;
    memset(d->wing_off, 0, sizeof(d->wing_off));
    if (suspension) {
        memset(d->wheel_off, 0, sizeof(d->wheel_off));
        memset(d->bend, 0, sizeof(d->bend));
        memset(d->bend_camber, 0, sizeof(d->bend_camber));
        memset(d->bend_sum, 0, sizeof(d->bend_sum));
        if (c->dnf_reason == 4) c->dnf_reason = 0;
    }
}

/* AI repair at its stall (spec_degats_ia 2): a car that had to pit (state 1) is sound again and its drag excess halves
   (the game repairs half of it at each stop); the bodywork is mended, the wings back on, with the suspension and the
   wheels when level is 2 (the HDV's [PITMENU] Damage); the downforce is the prepared one, the damaged one while the
   rear wing is still off; the tables built again. */
void phys_ai_repair(int level) {
    Car *c = &g_car;
    if (level <= 0) return;
    if (c->ai_mech == 1) {
        c->ai_mech = 0;
        mech_why(c, PHYS_MECH_REPAIR, 0, 0, -1);
    }
    if (c->ai_cd != c->ai_cd0) c->ai_cd = 0.5f * (c->ai_cd + c->ai_cd0);
    phys_repair_body(level >= 2);
    c->ai_df = (c->dmg.present & (1u << 5)) && c->dmg.wing_off[1] ? c->ai_dfd : c->ai_df0;
    c->ai_redo = 1;
    if (level >= 2 && c->ai_mech == 2) {
        int i, off = 0;
        for (i = 0; i < 4; i++) off |= c->dmg.wheel_off[i];
        if (!off) {
            c->ai_mech = 0;
            mech_why(c, PHYS_MECH_REPAIR, 0, 0, -1);
        }
    }
}

int phys_ai_mech(float *drag_excess) {
    if (drag_excess) *drag_excess = g_car.ai_cd - g_car.ai_cd0;
    return g_car.ai_mech;
}

/* The loaded car's tables are to be built again (an aero hit, a wing lost, a repair: ai_redo), taken once. */
int phys_ai_take_redo(void) {
    int r = g_car.ai_redo;
    g_car.ai_redo = 0;
    return r;
}

void phys_ai_mech_why(PhysMechWhy *out) {
    *out = g_car.ai_why;
}

/* Emulator test only: an AI car takes the drag share of an aerodynamic hit of size a (0..1), as an impact would. */
void phys_test_ai_hit(float a) {
    Car *c = &g_car;
    if (!c->ai_body) return;
    ai_aero_hit(c, a, 0, 0, -1);
}

/* Emulator test only ("aipart"): the damage of a hit of j N s on the loaded car at a car-space point, the body pushed
   along dir, as a record's (impact_damage, its pieces knocked off become objects), without its push. */
void phys_test_damage(float j, const float local[3], const float dir[3]) {
    g_dmg_grid = g_car.grid_key;
    impact_damage(&g_car, j, local, dir, TERRAIN_SOUND_CAR, 0);
}

void phys_test_bends(float toe[4], float camber[4]) {
    int i;
    for (i = 0; i < 4; i++) {
        toe[i] = (float)g_car.dmg.bend[i];
        camber[i] = (float)g_car.dmg.bend_camber[i];
    }
}

/* Test words and harness only: the loaded car's hubs (~Hub Damage) as a PhysHub (grid key, time 0), and each wheel's
   rub against its spin (N m; HUB_LOCK_TORQUE locked). */
int phys_test_piece(int i, float hurt[3], int *semi, int *cut, int *off, float air[4]) {
    const Damage *d = &g_car.dmg;
    float mid[3], len, area, m, q, f, wh;
    if (i < 0 || i >= PHYS_PARTS || !(d->present & (1u << (4 + i)))) return 0;
    memcpy(hurt, d->part_hurt[i], 3 * sizeof(float));
    /* (air: a half's area, the crease's and the other half's mounts' strength left, a hanging half's pull at the car's
       speed now: semi_air's.) */
    piece_half(d, i, 0, mid, &len, &area);
    m = d->part_coll[i][0] > 0 ? d->part_coll[i][0] : 10.0f;
    q = 0.5f * PIECE_AIR_RHO * sim_dot3(g_car.vel, g_car.vel);
    f = q * area;
    wh = 0.5f * m * GRAVITY;
    air[0] = area;
    air[1] = g_hub.hinge_g * m * GRAVITY * (1.0f - d->part_hurt[i][2]);
    air[2] = g_hub.hinge_g * m * GRAVITY * (1.0f - d->part_hurt[i][d->part_semi[i] == 2 ? 0 : 1]);
    air[3] = sqrtf(f * f + wh * wh);
    *semi = d->part_semi[i];
    *cut = d->part_cut[i];
    *off = d->part_off[i];
    return 1;
}

void phys_test_hubs(PhysHub *out, float drag[4]) {
    int i, k;
    memset(out, 0, sizeof(*out));
    out->grid = g_car.grid_key;
    for (i = 0; i < 4; i++) {
        for (k = 0; k < 3; k++) out->shift[i][k] = (float)g_car.dmg.hub_shift[i][k];
        out->turn[i][0] = (float)g_car.dmg.hub_turn[i][0];
        out->turn[i][1] = (float)g_car.dmg.hub_turn[i][1];
        out->set[i] = g_car.dmg.hub_set[i];
        if (drag) drag[i] = hub_drag(&g_car, i);
    }
}

/* Pit stop time inputs: wing missing, and the "Repair All" severity (1 with a wheel off, else bend/10 deg).
   Returns the number of wheels off. */
int phys_wheel_off(int wheel) {
    return wheel >= 0 && wheel < 4 && g_car.dmg.wheel_off[wheel];
}

int phys_damage_state(int *wing_missing, float *suspension) {
    const Damage *d = &g_car.dmg;
    float bend = 0;
    int i, off = 0;
    *wing_missing = d->wing_off[0] || d->wing_off[1];
    for (i = 0; i < 4; i++) {
        if (d->wheel_off[i]) off++;
        bend = sim_fmaxf(bend, sim_fmaxf(fabsf((float)d->bend[i]), fabsf((float)d->bend_camber[i])));
    }
    *suspension = off ? 1.0f : sim_fminf(1.0f, bend * 180.0f / 3.14159265f / 10.0f);
    return off;
}

/* Emulator test only ("pittest"): drag added to the body as an aerodynamic damage would. */
void phys_test_body_damage(float drag) {
    g_car.dmg.drag_add[0] += drag;
}

int phys_body_damaged(void) {
    const Damage *d = &g_car.dmg;
    int i;
    for (i = 0; i < 3; i++) {
        if (d->lift_add[i] > 0 || d->drag_add[i] > 0) return 1;
    }
    /* ~Hub Damage (port choice): a moved hub is mended with the body (phys_repair_body), a hanging piece too. */
    for (i = 0; i < 4; i++) {
        if (d->hub_set[i] > 0) return 1;
    }
    for (i = 0; i < PHYS_PARTS; i++) {
        if (d->part_semi[i] && !d->part_off[i]) return 1;
        /* ~Part Torn Off By The Air: a wing's half gone comes back with the body (a DEBRIS's stays off, as a DEBRIS). */
        if (i < 2 && d->part_cut[i] && !d->part_off[i]) return 1;
    }
    return d->diffuser_add > 0 || d->wing_off[0] || d->wing_off[1];
}

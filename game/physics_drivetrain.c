/* SPDX-License-Identifier: MPL-2.0 */
/* Copyright (c) 2026 retromodding90 and the Open-rFactor contributors */
/* The player's engine, brakes and tank (spec_freins_moteur), its transmission (spec_transmission_joueur: the
   clutch, the gearbox, the differentials) and its driving aids (spec_aides). */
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

float gear_ratio_c(const Car *c, int gear) {
    return gear > 0 ? c->gear_ratio[gear] * c->final_drive : gear < 0 ? -c->reverse_ratio * c->final_drive : 0;
}

/* ---------- player's engine, brakes and tank (spec_freins_moteur) ---------- */

/* The player's engine speeds of its file's rpm values (spec_freins_moteur 2.1: the game's reader converts each x pi / 30
   in double): the idle's bottom and top, and the limit with the boost's step (the limit and BoostEffects[0] each
   converted, then the step's sum), RevLimitLogic. In float the port's own forms, as before. */
preal pl_idle0(const Car *c) {
    return PR_RPM_W(c->pl_idle_lo);
}

preal pl_idle1(const Car *c) {
    return PR_RPM_W(c->pl_idle_hi);
}

preal pl_limit_w(const Car *c) {
    return PL_FD((c->rev_limit + c->boost_step * c->boost_effects[0]) / RAD_TO_RPM,
                 PR_RPM_W(c->pl_rev_limit) + c->boost_step * PR_RPM_W(c->pl_boost_effects[0]));
}

/* The car's preparation (starter delay, disc failure thickness), its failures and the misfires take the game's shared
   draws (tab_u, tab_nu, tab_normal, tab_u_at). */
int g_starter_bound;      /* a key is bound to the Starter command: a stalled engine waits for it */
int g_limiter_on;         /* the driver's pit speed limiter */
float g_pit_speed;        /* pit lane speed limit, m/s */
float g_brake_wear_k = 1; /* Failure Rate 0: no brake wear; 2 and 3: the time scale s */
char g_phys_msg[64];
/* The failures' time scale s (spec_annexes_physique 2.3), given by the session (phys_set_failure_scale): 1 outside a
   race. */
float g_fail_scale = 1.0f;
static int g_launch_btn; /* the Launch Control command held (phys_launch_control) */
/* The player's commands of the step being run (PhysInput, given by integrate to every step of the player's car; 0 for a
   direct caller and the harness): the paddles', Neutral's and the direct gears' bytes, the clutch pedal, TC Override
   and Launch Control (spec_commandes 4). */
const PhysInput *g_pass_cmd;
/* The launch control was armed at the start of the step: its sequential requests are dropped (spec_annexes_physique 3.2). */
static int g_lc_drop;

/* ---------- player's transmission (spec_transmission_joueur) ---------- */

/* ---------- driving aids of the player (spec_aides, spec_freins_moteur 4) ---------- */

/* The car's effective aid levels of the call (spec_aides 1.2), read from the player file at each call (the toggles
   come between calls), and the levels of the pass: in the pit lane Autopit forces some for that pass only, without
   writing the car's (spec_aides 7.2). The transmission reads the pass's: the automatic box (Shift Mode), the auto
   clutch, the lift / blip bits (1 lift, 2 blip). The other keys of [ DRIVING AIDS ] the physics reads: Manual and
   Auto Shift Override Time (s), Repeat Shifts (0..4), Hold Clutch On Start, Pitcrew Push; Auto Reverse of the
   controller file. */
int g_aid[AID_COUNT];
int g_run[AID_COUNT];
int g_call_auto_clutch = 1, g_call_liftblip, g_call_shift_mode;
static float g_call_override = 0.6f, g_auto_override = 0.55f;
int g_repeat_shifts, g_hold_key = 1, g_push_key = 1, g_auto_reverse;
/* The line of the aids, the session's context and Autopit's missed stall (phys_set_line, phys_set_aid_ctx). */
PhysLine g_line;
PhysAidCtx g_ctx;
int g_stall_missed;
#ifdef PHYS_HARNESS
PhysAidProbe g_aprobe;
#endif

/* The transmission's aids of an AI car on the player's model (physics_ai_full.c) in the levels lv, as the call's
   (aids_read) and each step's (aids_pass) are held: its controller asks no gear, so the player's automatic box with the
   auto clutch, Auto Lift and Auto Blip, whatever the human's keys; its vehicle's own gearbox (its HDV's SemiAutomatic,
   shift times, lift and blip) does the rest. Less what its external driver takes over (the step hook's latch, its last
   answer, PHYS_TAKE_* in physics.h): the automatic box, Auto Lift and Auto Blip step aside for a driver that asks the
   gears, the auto clutch stays unless the driver works the clutch too; without the latch the car keeps the automatic
   aids. */
static void aids_full_box(int *lv, int takes) {
    lv[PHYS_AID_SHIFT] = 3;
    lv[PHYS_AID_CLUTCH] = 1;
    lv[PHYS_AID_LIFT] = lv[PHYS_AID_BLIP] = 1;
    if (takes & PHYS_TAKE_GEAR) {
        lv[PHYS_AID_SHIFT] = 0;
        lv[PHYS_AID_LIFT] = lv[PHYS_AID_BLIP] = 0;
        if (takes & PHYS_TAKE_CLUTCH) lv[PHYS_AID_CLUTCH] = 0;
    }
}

/* What the external driver takes over for the loaded car (the step hook's latch, PHYS_TAKE_*): 0 without a hook. */
static int step_takes(void) {
    return g_step_hook.aids ? g_step_hook.aids(g_step_hook.ctx, g_car.mb_id) : 0;
}

/* The car's aid levels for this call (spec_aides 1.1, 1.2): each PLR key (the game's default when it is missing) held
   to its range, which in single player is also the session's cap (Multiplayer.ini "Allowed ..." tops: 3 2 2 3 1 1 1
   3 2 1 1 1 1); Stability Control or Brake Help force ABS to 2, the automatic box the auto clutch, and with the auto
   clutch automatic upshifts set Auto Lift and automatic downshifts Auto Blip (else the PLR's), both 0 without it. A
   direct caller (not the player) has no driving aid: only the transmission's, from the same keys as before. */
void aids_read(int direct) {
    static const char *const keys[AID_COUNT] = {"Throttle Control", "Antilock Brakes", "Stability Control", "Shift Mode",
                                                "Auto Clutch", "Invulnerability", "Opposite Lock", "Steering Help", "Brake Help",
                                                "Spin Recovery", "Autopit", "Auto Lift", "Auto Blip"};
    static const preal defs[AID_COUNT] = {1, 1, 1, 3, 1, 1, 1, 1, 1, 1, 1, 0, 1};
    static const int top[AID_COUNT] = {3, 2, 2, 3, 1, 1, 1, 3, 2, 1, 1, 1, 1};
    int *lv = g_aid, a;
    for (a = 0; a < AID_COUNT; a++) {
        int v = (int)settings_value(keys[a], defs[a]);
        lv[a] = v < 0 ? 0 : v > top[a] ? top[a] : v;
    }
    if (direct) {
        for (a = 0; a < AID_COUNT; a++) {
            if (a != PHYS_AID_SHIFT && a != PHYS_AID_CLUTCH && a != PHYS_AID_LIFT && a != PHYS_AID_BLIP) lv[a] = 0;
        }
    }
    if (direct == 2) aids_full_box(lv, step_takes());
    if (lv[PHYS_AID_STABILITY] || lv[PHYS_AID_BRAKING]) lv[PHYS_AID_ABS] = 2;
    if (lv[PHYS_AID_SHIFT]) lv[PHYS_AID_CLUTCH] = 1;
    if (lv[PHYS_AID_CLUTCH]) {
        if (lv[PHYS_AID_SHIFT] & 1) lv[PHYS_AID_LIFT] = 1;
        if (lv[PHYS_AID_SHIFT] & 2) lv[PHYS_AID_BLIP] = 1;
    } else {
        lv[PHYS_AID_LIFT] = lv[PHYS_AID_BLIP] = 0;
    }
    g_call_override = settings_value("Manual Shift Override Time", PR(0.6));
    g_auto_override = settings_value("Auto Shift Override Time", PR(0.55));
    a = (int)settings_value("Repeat Shifts", 0);
    g_repeat_shifts = direct ? 0 : a < 0 ? 0 : a > 4 ? 4 : a;
    g_hold_key = !direct && (int)settings_value("Hold Clutch On Start", 1) != 0;
    g_push_key = !direct && (int)settings_value("Pitcrew Push", 1) != 0;
    g_auto_reverse = !direct && (int)settings_value("Auto Reverse", 0) != 0;
    PMEMCPY(g_run, g_aid, sizeof(g_run));
}

/* The levels of one pass: the car's, or in the pit lane with Autopit those it forces (spec_aides 7.2): traction
   control 2, ABS 2, Stability Control 2, the automatic box 3 with the auto clutch, Steering Help 3, Brake Help 2, Spin
   Recovery 2, lift and blip. Then the transmission's. */
void aids_pass(int autopit) {
    PMEMCPY(g_run, g_aid, sizeof(g_run));
    if (autopit) {
        g_run[PHYS_AID_TC] = 2;
        g_run[PHYS_AID_ABS] = 2;
        g_run[PHYS_AID_STABILITY] = 2;
        g_run[PHYS_AID_SHIFT] = 3;
        g_run[PHYS_AID_CLUTCH] = 1;
        g_run[PHYS_AID_STEERING] = 3;
        g_run[PHYS_AID_BRAKING] = 2;
        g_run[PHYS_AID_SPIN] = 2;
        g_run[PHYS_AID_LIFT] = g_run[PHYS_AID_BLIP] = 1;
    }
    /* An AI car on the player's model: the transmission's aids of the step follow its external driver's latch of the step,
       read again here, not only the levels of the call's start: a driver that takes the gears or gives them back within a
       call, or fails in it, has the box step aside or return at that step. The levels of the call (g_aid: the weight the
       aids put in the tank) stay those of its start. */
    if (g_car.ai_full) aids_full_box(g_run, step_takes());
    g_call_shift_mode = g_run[PHYS_AID_SHIFT];
    g_call_auto_clutch = g_run[PHYS_AID_CLUTCH] != 0;
    g_call_liftblip = g_call_auto_clutch ? g_run[PHYS_AID_LIFT] | (g_run[PHYS_AID_BLIP] << 1) : 0;
}

/* Sum of the driven wheels' values v (speeds, accelerations) in the game's order: the two driven wheels (their order
   does not change a sum of two), with four-wheel drive front left, rear right, rear left, front right for the speeds
   and rear right, front left, front right, rear left for the accelerations. */
static preal driven_sum_v(const Car *c, const preal v[4], int accel) {
    preal s = 0;
    int i;
    if (c->four_wheel) return accel ? v[3] + v[0] + v[1] + v[2] : v[0] + v[3] + v[2] + v[1];
    for (i = 0; i < 4; i++) {
        if (c->w[i].driven) s += v[i];
    }
    return s;
}

/* Sum of the driven wheels' speeds. */
preal driven_sum(const Car *c) {
    preal v[4];
    int i;
    for (i = 0; i < 4; i++) v[i] = c->w[i].pl_omega;
    return driven_sum_v(c, v, 0);
}

/* Sum of the driven wheels' accelerations (the meshing's event). */
static preal driven_sum_of(const Car *c, const preal al[4]) {
    return driven_sum_v(c, al, 1);
}

/* The overall ratio of the gear engaged or asked for (trans_ratios). */
preal trans_ratio(const Car *c, int g) {
    return g >= -1 && g <= PHYS_GEARS_MAX ? c->t.ratio[g + 1] : 0;
}

/* q = rho / n of the gear engaged (n driven wheels): each driven wheel takes q T_g; 0 in neutral. */
preal trans_q(const Car *c) {
    return c->gear != 0 && c->driven_count > 0 ? trans_ratio(c, c->gear) / (preal)c->driven_count : PR(0.0);
}

/* The gear engaged is meshed (spec 5.5): the input shaft turns at rho x the driven wheels' mean speed within 1e-9 rad/s,
   tested on the state at the start of each stage as the game does. The locks assign w_s = q x the driven speeds summed,
   in the same order as here, so the test holds exactly in floats once the gear has meshed; the request of another gear
   (neutral at once) unmeshes it. The product is its own statement: a compiler that fuses a multiply and a subtract
   (the PC harness on an FMA CPU) would otherwise leave the product's rounding error in the difference. */
int trans_meshed(const Car *c) {
    preal q = trans_q(c), qs;
    if (q == 0) return 0;
    qs = q * driven_sum(c);
    return PR_FABS(c->t.ws - qs) < PR(1.0e-9);
}

/* The gear's overall ratio as the game computes it (spec 2.2): bevel_driven x gear_driven x final_driven over
   bevel_driving x final_driving x gear_driving, the teeth multiplied as integers, then divided in double; the final
   drive's alone the same way without the gearbox. In float, the Car's ratios (the AI's: gearbox ratio x final drive,
   each a quotient of floats) to the bit; in double, the game's from the same teeth, when the setup's gear and final
   drive are those of the lists (else the Car's: a ratio of the port's fallback). */
static void trans_ratios(Car *c) {
    Trans *t = &c->t;
    int g;
    for (g = -1; g <= PHYS_GEARS_MAX; g++) t->ratio[g + 1] = gear_ratio_c(c, g);
    t->final = c->final_drive;
#if !PR_FLOAT
    {
        int fi = (int)set_val("DRIVELINE", "FinalDrive", 0), bi = D->bevel_in, bo = D->bevel_out;
        if (fi < 0 || fi >= D->final_list_count || D->final_list[fi] != c->final_drive || D->final_in[fi] <= 0 || bi <= 0) return;
        t->final = (double)((long long)bo * D->final_out[fi]) / (double)((long long)bi * D->final_in[fi]);
        for (g = -1; g <= PHYS_GEARS_MAX; g++) {
            char key[24];
            int gi;
            float fr;
            if (g == 0 || g > c->gear_count) continue;
            if (g < 0) {
                gi = (int)set_val("DRIVELINE", "Reverse", 0);
                fr = c->reverse_ratio;
            } else {
                snprintf(key, sizeof(key), "Gear%d", g);
                gi = (int)set_val("DRIVELINE", key, (float)g);
                fr = c->gear_ratio[g];
            }
            if (gi < 0 || gi >= D->gear_list_count || D->gear_list[gi] != fr || D->gear_in[gi] <= 0) continue;
            t->ratio[g + 1] = (double)((long long)bo * D->gear_out[gi] * D->final_out[fi]) /
                              (double)((long long)bi * D->final_in[fi] * D->gear_in[gi]);
            if (g < 0) t->ratio[g + 1] = -t->ratio[g + 1];
        }
    }
#endif
}

/* Preparation with the setup (spec 2.1, 2.3), with the game's constructor defaults. ClutchTorque, ClutchInertia,
   ClutchFriction, BaulkTorque, WheelDrive, ForwardGears and EngineInertia have none in the game (every installed
   file writes them): the port keeps a fallback of its own and sets bit k of miss, in that order, for the status line.
   U = UpshiftAlgorithm[0] x the limiter's value; with UpshiftAlgorithm[1] > 0 (rpm), that speed plus the limiter's
   steps above its first. D_g = max(idle1, U (rho_g / rho_g-1) f_g) for g = 2..n, f_g between DownshiftAlgorithm's
   second (phi 0) and first (phi 1) value by the place phi of the gear below between first and the gear under top,
   averaged with the third value on an oval (GDB TrackType). */
void trans_setup(Car *c) {
    static const char *const keys[6] = {"ClutchTorque", "ClutchInertia", "ClutchFriction", "BaulkTorque", "WheelDrive", "ForwardGears"};
    Trans *t = &c->t;
    preal idle1 = PR_RPM_W(c->pl_idle_hi), up1, d0, d1, d2, r1, rn;
    int k, g, n = c->gear_count;
    t->miss = 0;
    for (k = 0; k < 6; k++) {
        if (!kv_find(D->hdv, D->hdv_count, "DRIVELINE", keys[k])) t->miss |= 1 << k;
    }
    if (!D->engine_kv || !kv_find(D->engine_kv, D->engine_count, 0, "EngineInertia")) t->miss |= 1 << 6;
    trans_ratios(c);
    t->clutch_max = hdv_pr("DRIVELINE", "ClutchTorque", 0, PR(400.0));
    if ((float)t->clutch_max != c->clutch_torque) t->clutch_max = c->clutch_torque;
    t->i_s = hdv_pr("DRIVELINE", "ClutchInertia", 0, PR(0.02));
    if (!(t->i_s > PR(1.0e-4))) t->i_s = PR(1.0e-4);
    t->friction = hdv_pr("DRIVELINE", "ClutchFriction", 0, 0);
    t->baulk = hdv_pr("DRIVELINE", "BaulkTorque", 0, t->clutch_max);
    t->engage = hdv_pr("DRIVELINE", "ClutchEngageRate", 0, PR(0.5));
    t->ie = c->engine_inertia;
#if !PR_FLOAT
    if (D->engine_kv) {
        preal ie = kv_pr(D->engine_kv, D->engine_count, 0, "EngineInertia", 0, PR(0.2));
        if ((float)ie == c->engine_inertia) t->ie = ie;
    }
#endif
    t->semi = hdv_f("DRIVELINE", "SemiAutomatic", 0, PR(1.0)) != 0;
    t->manual_ok = hdv_f("DRIVELINE", "AllowManualOverride", 0, PR(1.0)) != 0;
    t->delay[0] = hdv_d("DRIVELINE", "UpshiftDelay", 0.1);
    t->delay[1] = hdv_d("DRIVELINE", "DownshiftDelay", 0.1);
    t->ctime[0] = hdv_pr("DRIVELINE", "UpshiftClutchTime", 0, PR(0.2));
    t->ctime[1] = hdv_pr("DRIVELINE", "DownshiftClutchTime", 0, PR(0.2));
    t->lift = PR_FMIN(PR(1.0), PR_FMAX(PR(0.0), hdv_pr("DRIVELINE", "UpshiftLiftThrottle", 0, 0)));
    t->blip = PR_FMIN(PR(1.0), PR_FMAX(PR(0.0), hdv_pr("DRIVELINE", "DownshiftBlipThrottle", 0, PR(1.0))));
    t->up_grip = hdv_pr("CONTROLS", "AutoUpshiftGripThresh", 0, PR(0.63));
    t->down_grip = hdv_pr("CONTROLS", "AutoDownshiftGripThresh", 0, PR(0.63));
    t->pump = hdv_pr("DRIVELINE", "DiffPumpTorque", 0, PR(200.0)) * set_val_pr("DRIVELINE", "DiffPump", 0);
    t->power = set_val_pr("DRIVELINE", "DiffPower", 0);
    t->coast = set_val_pr("DRIVELINE", "DiffCoast", 0);
    t->preload = set_val_pr("DRIVELINE", "DiffPreload", 0);
    {
        /* Four-wheel drive (spec_annexes_physique 5.1): RearSplit as any setting (0 without its range); the effects
           Pump4WDEffect (1, 1, 1 by default), Power4WDEffect, Coast4WDEffect, Preload4WDEffect (0, 0, 0) of the centre,
           front and rear differentials; [CONTROLS] Handbrake4WDRelease (2, at least 0.001). */
        static const char *const fx[4] = {"Pump4WDEffect", "Power4WDEffect", "Coast4WDEffect", "Preload4WDEffect"};
        int e;
        t->split = set_val_pr("DRIVELINE", "RearSplit", 0);
        for (e = 0; e < 4; e++) {
            for (k = 0; k < 3; k++) t->e4[e][k] = hdv_pr("DRIVELINE", fx[e], k, e == 0 ? PR(1.0) : PR(0.0));
        }
        t->hb_release = PR_FMAX(PR(0.001), hdv_pr("CONTROLS", "Handbrake4WDRelease", 0, PR(2.0)));
    }
    t->up_w = PL_FD(hdv_pr("CONTROLS", "UpshiftAlgorithm", 0, PR(0.975)) * c->rev_limit / RAD_TO_RPM,
                    hdv_pr("CONTROLS", "UpshiftAlgorithm", 0, PR(0.975)) * PR_RPM_W(c->pl_rev_limit));
    up1 = hdv_pr("CONTROLS", "UpshiftAlgorithm", 1, 0);
    if (up1 > 0) {
        const PhysSetting *s = phys_setting_find("ENGINE.RevLimit");
        t->up_w = PL_FD((up1 + (s ? s->step * (preal)s->setting : 0)) / RAD_TO_RPM,
                        PR_RPM_W(up1 + (s ? setting_step_pr(s) * (preal)s->setting : 0)));
    }
    d0 = hdv_pr("CONTROLS", "DownshiftAlgorithm", 0, PR(0.91));
    d1 = hdv_pr("CONTROLS", "DownshiftAlgorithm", 1, PR(0.8));
    d2 = hdv_pr("CONTROLS", "DownshiftAlgorithm", 2, PR(0.6));
    for (g = 0; g <= PHYS_GEARS_MAX; g++) t->down_w[g] = idle1;
    r1 = trans_ratio(c, 1);
    rn = trans_ratio(c, n > 1 ? n - 1 : 1);
    for (g = 2; g <= n && g <= PHYS_GEARS_MAX; g++) {
        preal rp = trans_ratio(c, g - 1), phi = rn != r1 ? (rp - r1) / (rn - r1) : PR(1.0), f = d1 + phi * (d0 - d1);
        if (g_track_oval) f = PR(0.5) * (f + d2);
        if (rp != 0) t->down_w[g] = PR_FMAX(idle1, t->up_w * (trans_ratio(c, g) / rp) * f);
    }
}

/* The state as the car is placed (spec 2.4): neutral, shaft stopped, no shift; the last request a manual upshift to
   no gear at time 0. */
void trans_reset(Car *c) {
    Trans *t = &c->t;
    t->ws = 0;
    t->c = PR(1.0);
    t->cs = 0;
    t->dir = t->dir_copy = 0;
    t->timer = 0;
    t->axle = t->tg = t->shaft = 0;
    t->last_type = 3;
    t->last_target = -2;
    t->last_date = 0;
    t->seq_dir = 0;
    t->neutral_held = 0;
}

/* The gear asked for goes in; the next stage finds it meshed only when the shaft already turns with the wheels
   (trans_meshed), else the synchroniser brings it there (spec 4.5, 5.5). */
static void trans_engage(Car *c) {
    c->gear = c->shift_target;
}

/* A request of the player (spec 4.1), origin 0 sequential, 1 direct (or the neutral button), 4 automatic: nothing
   for the gear already asked for; else neutral at once and the shift's delay, reverse counting as an upshift and a
   direct pick from neutral as a downshift when the wheels would spin the engine faster. */
void trans_request(Car *c, int r, int origin) {
    Trans *t = &c->t;
    int dir;
    if (r == c->shift_target || r < -1 || r > c->gear_count) return;
    if (r == -1) dir = 1;
    else if (r == 0) dir = 0;
    else dir = r > c->gear ? 1 : -1;
    if (origin == 1 && c->gear == 0 && r > 0 && c->driven_count > 0 && driven_sum(c) / (preal)c->driven_count * trans_ratio(c, r) > c->pl_eng_omega) dir = -1;
    t->dir = t->dir_copy = dir;
    c->shift_target = r;
    c->gear = 0;
    t->timer = dir > 0 ? t->delay[0] : t->delay[1];
    /* The request's type: 2 / 3 a sequential one down / up (neutral counting down), 5 / 6 the automatic box's, 1 a
       direct pick or the Neutral command, whatever the way. */
    t->last_type = origin == 0 ? (dir > 0 ? 3 : 2) : origin == 4 ? (dir > 0 ? 6 : 5) : origin;
    t->last_target = r;
    t->last_date = c->pl_sim_time;
}

/* The launch control's state, once per step after the engine braking map (spec_annexes_physique 3.2): off, the
   command held arms it in neutral (the gear engaged) under 2 m/s, the brake held (mode 1); a car without
   LaunchEfficiency says so. Armed, the sequential requests are dropped; letting the command go launches. Launched,
   the throttle pedal under 0.8 ends it. While armed or launched (spec 3.3 point 1) the step's aids: traction control
   LaunchVariables & 3; in neutral or with LaunchVariables & 4 the automatic box shifts up (0 to 1, 2 to 3) and Auto
   Lift is on. */
void launch_step(Car *c, preal pedal, const PhysInput **req, PhysInput *rq) {
    int held = g_pass_cmd ? g_pass_cmd->launch != 0 : g_launch_btn;
    (void)req;
    (void)rq;
    /* Armed at the step's start: this step's sequential request is dropped (in trans_controls). */
    g_lc_drop = c->lc_state == 1;
    if (c->lc_state == 0) {
        if (!held) return;
        if (c->lc_eff == 0) {
            str_copy(g_phys_msg, sizeof(g_phys_msg), "Launch control is not available on this vehicle");
            return;
        }
        if (c->gear != 0 || PDOT3(c->pl_vel, c->pl_vel) >= PR(4.0)) return;
        c->lc_state = 1;
        c->brake_hold = 1;
        /* VS_LAUNCH_CONTROL_TOGGLE at the arming, played by the session (phys_take_launch_sounds). */
        c->lc_sounds++;
    } else if (c->lc_state == 1) {
        if (!held) {
            c->lc_state = 2;
            c->lc_sounds++;
        }
    } else if (pedal < PR(0.8)) {
        c->lc_state = 0;
        return;
    }
    g_run[PHYS_AID_TC] = c->lc_vars & 3;
    if (c->gear == 0 || (c->lc_vars & 4)) {
        if (g_call_shift_mode == 0) g_call_shift_mode = 1;
        else if (g_call_shift_mode == 2) g_call_shift_mode = 3;
        g_call_liftblip |= 1;
    }
}

void phys_launch_control(int held) {
    g_launch_btn = held != 0;
}

int phys_take_launch_sounds(void) {
    int n = g_car.lc_sounds;
    g_car.lc_sounds = 0;
    return n;
}

float phys_tc_cut(void) {
    return g_car.tc_cut;
}

/* Every driven wheel's g (spec_pneu_joueur 3.9; 0 in the air) is over the threshold. */
static int driven_grip_over(const Car *c, preal thresh) {
    int i;
    for (i = 0; i < 4; i++) {
        if (c->w[i].driven && !(c->w[i].grip_used > thresh)) return 0;
    }
    return 1;
}

/* Auto Reverse this pass (spec_aides 8): the controller file's key with the automatic box at 3 (both ways), not while
   Autopit drives the car in the lane. */
int g_pass_rev;

/* The player's commands of one step of 1/360 s, before its stages (spec 3, 4.3-4.5): the automatic box, the requests
   of the call (req, given on its first step only), the clutch command, then the shift in progress: the gear goes in at
   the end of the delay, the semi-automatic box (or the auto clutch with Auto Lift / Auto Blip) lifts or blips the
   throttle g towards the speed r* the new gear will give, and the clutch comes back over the clutch time. The shift
   ends when r* equals the engine's speed (gear meshed, clutch stuck; or wheels and engine at rest), the semi-automatic
   one once its clutch time is over and r* equals the shaft's: r* is computed as the locks assign the shaft, so these
   equalities hold exactly. driver is the throttle as the driver gives it (after Auto Reverse's or Autopit's swap),
   pedal_t and pedal_b the pedals before that swap. Returns g. */
/* Filters of a sequential direction (spec_aides 9.1, 9.2, spec 4.2), before the automatic box: Repeat Shifts n drops a
   fresh press (the step before saw no direction) that follows a manual shift the same way within (n + 1) 0.05 s, and
   moves that shift's date to now (a burst stays dropped); Auto Shift Override Time drops one that follows an automatic
   shift the same way within that time; with AllowManualOverride 0 an upshift is refused when upshifts are automatic
   (from neutral up), a downshift when downshifts are (from first up). A dropped direction counts as none for the memory
   of the step: held on, it asks again at the next step. On the PC the game's form: the window's end, (n + 1) x the
   float 0.05 (or the override's time) + the date, against the clock (spec_multicorps 29). */
static int seq_filters(Car *c, int seq, int mode, int fresh) {
    Trans *t = &c->t;
    if (seq != 1 && seq != -1) return seq;
    if (fresh && g_repeat_shifts > 0 && t->last_type == (seq > 0 ? 3 : 2) &&
        PL_FD(c->pl_sim_time - t->last_date < (preal)(g_repeat_shifts + 1) * PR(0.05),
              (preal)(g_repeat_shifts + 1) * PR_F32(0.05) + t->last_date > c->pl_sim_time)) {
        t->last_date = c->pl_sim_time;
        return 0;
    }
    if (t->last_type == (seq > 0 ? 6 : 5) &&
        PL_FD(c->pl_sim_time - t->last_date < g_auto_override, g_auto_override + t->last_date > c->pl_sim_time))
        return 0;
    if (seq > 0 && !(t->manual_ok || !(mode & 1) || c->gear < 0)) return 0;
    if (seq < 0 && !(t->manual_ok || !(mode & 2) || c->gear < 1)) return 0;
    return seq;
}

/* The automatic box's requests (trans_controls), Auto Reverse's in reverse and in neutral. */
static void automatic_box(Car *c, int mode, int gear, preal we, preal idle1, preal driver, preal pedal_t, preal pedal_b,
                          preal h) {
    Trans *t = &c->t;
    if (gear == -1) {
        if (g_pass_rev) {
            if (pedal_t > 0) {
                c->aid.rev_t += pedal_t * h;
                if (c->aid.rev_t > PR(1.0)) {
                    c->aid.rev_t = 0;
                    trans_request(c, 0, 4);
                }
            } else {
                c->aid.rev_t = 0;
            }
        }
    } else if (t->dir == 0) {
        if (gear >= 1) {
            if (we > t->up_w) {
                if (gear < c->gear_count && PR_FABS(we - t->ws) < PR(1.0) && mode != 2 && c->lc_state != 1 && driven_grip_over(c, t->up_grip))
                    trans_request(c, gear + 1, 4);
            } else if (mode != 1) {
                if (gear == 1) {
                    if (driver < PR(0.2) && we < idle1) trans_request(c, 0, 4);
                } else if (we < t->down_w[gear <= PHYS_GEARS_MAX ? gear : PHYS_GEARS_MAX] && driven_grip_over(c, t->down_grip)) {
                    trans_request(c, gear - 1, 4);
                }
            }
        } else if (gear == 0) {
            if (g_pass_rev) {
                if (pedal_b > PR(0.1) && PDOT3(c->pl_vel, c->pl_vel) < PR(1.0)) {
                    c->aid.rev_t += pedal_b * h;
                    if (c->aid.rev_t > PR(1.0)) {
                        c->aid.rev_t = 0;
                        trans_request(c, -1, 4);
                    }
                } else {
                    c->aid.rev_t = 0;
                }
            }
            if (c->shift_target == 0 && driver >= PR(0.2) && we > idle1 && mode != 2 && c->lc_state != 1) trans_request(c, 1, 4);
        }
    }
}

/* The manual requests (trans_controls): a direct gear, a sequential one, then Neutral's. */
static void manual_requests(Car *c, const PhysInput *pc, const PhysInput *req, int seq, int neutral) {
    Trans *t = &c->t;
    int done = 0, bound = pc && pc->neutral_bound;
    if (pc && pc->direct_on) {
        int r = pc->direct;
        if (r >= -1 && r != t->last_target && (r != 0 || t->last_type == 1)) {
            if (r > c->gear_count) r = 0;
            trans_request(c, r, 1);
            done = 1;
        }
    }
    if (!done && req && req->select_gear != PHYS_NO_GEAR) {
        trans_request(c, req->select_gear, 1);
        done = 1;
    }
    if (!done && seq > 0) {
        if ((!bound || c->shift_target > -1) && c->shift_target < c->gear_count) trans_request(c, c->shift_target + 1, 0);
    } else if (!done && seq < 0) {
        if (c->shift_target > -1 && !(bound && c->shift_target == 1)) trans_request(c, c->shift_target - 1, 0);
    }
    if (neutral) trans_request(c, 0, 1);
}

/* The launch control's clutch and throttle (trans_controls). */
static void launch_control_clutch(Car *c, preal we, preal idle0, preal *g) {
    Trans *t = &c->t;
    if (c->lc_state) {
        preal lo = c->lc_lo, hi = c->lc_hi;
        if (c->lc_state == 1) {
            t->c = PR(1.0);
        } else {
            t->c = 0;
            if (c->gear == 1 && t->ws < we) {
                preal sum = 0, r1 = trans_ratio(c, 1);
                int i;
                for (i = 0; i < 4; i++) {
                    const Wheel *w = &c->w[i];
                    if (w->driven) sum += (w->pl_roll_radius - w->t_d) * w->fmax;
                }
                t->c = r1 * t->clutch_max > 0 ? PR_FMIN(PR(1.0), PR_FMAX(PR(0.0), PR(1.0) - sum * c->lc_eff / (r1 * t->clutch_max))) : 0;
                if (we < idle0) t->c = PR(1.0);
            }
        }
        if (c->lc_state == 1 || (c->gear == 1 && t->ws < we)) {
            if (we >= hi) (*g) = 0;
            else if (we > lo && hi > lo) (*g) = PR_FMIN((*g), (hi - we) / (hi - lo));
        }
    }
}

/* The shift in progress (trans_controls; spec 4.5): its delay, the semi-automatic's lift and blip,
   the auto clutch's. */
static void shift_in_progress(Car *c, preal we, preal h, preal *g) {
    Trans *t = &c->t;
    if (t->dir != 0) {
        int up = t->dir > 0, k = up ? 0 : 1;
        preal rs = c->driven_count > 0 ? trans_ratio(c, c->shift_target) / (preal)c->driven_count * driven_sum(c) : 0;
        /* The game counts the delay down in double, by the step in double (under the 53-bit precision the general pass
           sets): a delay of 0.25 s is over at the 91st step, 0.1 s at the 36th. */
        t->timer -= h == (preal)(1.0 / 360.0) ? 1.0 / 360.0 : (double)h;
        if (t->timer <= 0 && c->gear != c->shift_target) trans_engage(c);
        if (rs == we) {
            if (c->gear != c->shift_target) trans_engage(c);
            t->dir = 0;
        } else if (t->semi) {
            if (up && rs < we) (*g) = PR_FMIN((*g), t->lift);
            if (!up && rs > we) (*g) = PR_FMAX((*g), t->blip);
            if (t->timer < 0) {
                if (-t->timer < t->ctime[k]) t->cs = (preal)(1.0 + t->timer / t->ctime[k]);
                else if (rs == t->ws) t->dir = 0;
            }
        } else if (g_call_auto_clutch) {
            if (up && (g_call_liftblip & 1) && rs < we) (*g) = PR_FMIN((*g), t->lift);
            if (!up && (g_call_liftblip & 2) && rs > we) (*g) = PR_FMAX((*g), t->blip);
            if (t->timer < 0) {
                if (-t->timer < t->ctime[k]) t->c = PR_FMAX(t->c, (preal)(1.0 + t->timer / t->ctime[k]));
                else t->dir = 0;
            }
        }
    }
}

preal trans_controls(Car *c, const PhysInput *req, preal driver, preal g, preal h, preal pedal_t, preal pedal_b) {
    Trans *t = &c->t;
    const PhysInput *pc = g_pass_cmd;
    int mode = g_call_shift_mode, gear = c->gear, seq = 0, neutral = 0;
    preal we = c->pl_eng_omega, idle0 = pl_idle0(c), idle1 = pl_idle1(c), pedal_c = pc ? pc->clutch : 0;
    if (driver < 0) driver = 0;
    if (driver > PR(1.0)) driver = PR(1.0);
    if (pedal_c < 0) pedal_c = 0;
    if (pedal_c > PR(1.0)) pedal_c = PR(1.0);
    /* The player's sequential direction from the paddles' bytes (spec_commandes 4.2): Shift Up alone +1, Shift Down alone
       -1, both nothing, or with Alternate Neutral Activation a neutral request and the direction 2; filtered; then a
       request only when it differs from the direction the step before saw (held: nothing more; from 2 to one paddle:
       nothing). Neutral asks at the step where its byte (or that pair) comes. */
    if (pc) {
        int up = pc->shift_up != 0, down = pc->shift_down != 0, dir;
        dir = up && down ? (pc->alt_neutral ? 2 : 0) : up ? 1 : down ? -1 : 0;
        neutral = pc->neutral != 0 || dir == 2;
        dir = seq_filters(c, dir, mode, t->seq_dir == 0);
        if (t->seq_dir == 2) t->seq_dir = dir;
        seq = dir == t->seq_dir || dir == 2 ? 0 : dir;
        t->seq_dir = dir;
        if (neutral == t->neutral_held) neutral = 0;
        else t->neutral_held = neutral;
    }
    /* A test word's request (the port's), filtered the same way. */
    if (!seq && req && req->shift) seq = seq_filters(c, req->shift > 0 ? 1 : -1, mode, 1);
    /* The launch control armed at the step's start drops it (spec_annexes_physique 3.2). */
    if (g_lc_drop && !c->ai_full) seq = 0;
    /* Automatic box: not on a pass with a sequential request, nor within Manual Shift Override Time of a manual one. In
       reverse only Auto Reverse runs: the throttle pedal (which brakes there) held over 1 s x pedal goes back to
       neutral. In neutral, Auto Reverse first: the brake pedal over 0.1 under 1 m/s, held over 1 s x pedal, puts
       reverse in; each integral is reset as soon as its condition fails (spec_aides 8). */
    if (mode && !seq && (t->last_type > 3 || t->last_date + g_call_override < c->pl_sim_time)) {
        automatic_box(c, mode, gear, we, idle1, driver, pedal_t, pedal_b, h);
    }
    /* Manual requests (after the automatic box): a direct gear asked for (spec_commandes 4.3) goes when it differs from
       the last gear asked for and, for neutral, only after a direct pick (type 1: letting the H-gate go after a paddle
       shift does not put neutral in); one beyond the last forward gear is neutral. Else (the port's test words' direct
       pick first) a sequential request from the gear asked for: up refused beyond the last gear and, with a control
       assigned to Neutral, from reverse; down refused from reverse and, with Neutral assigned, from first (R <- N -> 1:
       neutral is then reached from first or reverse by Neutral only). Then Neutral's request. */
    manual_requests(c, pc, req, seq, neutral);
    /* Clutch command (1 out), from the Clutch In pedal c_p (spec 4.4, spec_commandes 3.2): without the auto clutch it is
       the pedal. The auto clutch is out in neutral and under idle0, follows the largest of the pedal, the speed ramp and
       1 - throttle between idle0 and idle1, the pedal above; it closes progressively only when first went in from
       neutral (or reverse), faster as the engine turns faster, until the shaft has caught the engine. */
    if (!g_call_auto_clutch) {
        t->c = pedal_c;
    } else if (c->gear == 0) {
        t->c = PR(1.0);
    } else {
        preal target, prev = t->c;
        if (we < idle0) target = PR(1.0);
        else if (we < idle1) target = PR_FMAX(pedal_c, PR_FMAX(idle1 > idle0 ? (idle1 - we) / (idle1 - idle0) : 0, PR(1.0) - driver));
        else target = pedal_c;
        if (prev > target && t->ws < we && ((c->gear == 1 && t->dir_copy == 1) || c->gear == -1)) {
            preal top = PL_FD((c->rev_limit + PR(0.5) * c->rev_logic) / RAD_TO_RPM, PR_RPM_W(c->pl_rev_limit) + PR(0.5) * PR_RPM_W(c->pl_rev_logic)) - idle0;
            t->c = PR_FMAX(target, prev - t->engage * h * (we - idle0) / (top > PR(1.0) ? top : PR(1.0)));
        } else {
            t->c = target;
        }
    }
    /* The launch control's clutch and throttle (spec_annexes_physique 3.3 point 4), in place of the auto clutch: armed,
       the clutch out; launched, in, except in first with the shaft slower than the engine, where it passes
       LaunchEfficiency x the driven tyres' grip torque S = sum (r - d) Fmax: c = 1 - S LaunchEfficiency / (rho_1
       ClutchTorque), held to [0, 1], out under idle0; there and while armed, no throttle from the top of
       LaunchRPMLogic, a ramp down to it from the bottom. */
    launch_control_clutch(c, we, idle0, &g);
    /* Hold Clutch On Start (spec_aides 9.4): with the auto clutch and the automatic box, the key at 1, the clutch held
       out through a race's start lights and the 0.33 s after a standing start's green (the session says when). */
    if (g_call_auto_clutch && mode && g_hold_key && g_ctx.start_hold) t->c = PR(1.0);
    /* ArcadeSupport's hold (spec_petits_systemes 1): the clutch held out, whatever the aids (the human's car only). */
    if (g_ctx.arcade_hold && !c->ai_full) t->c = PR(1.0);
    /* The shift in progress (spec 4.5). r* = rho / n x the driven speeds summed, the product the locks give the shaft. */
    t->cs = 0;
    shift_in_progress(c, we, h, &g);
    return g;
}

/* Friction of the input shaft (spec 5.1): ClutchFriction (x 0.35 in neutral, the delay of a shift included) against
   its turning, linear under 2 rad/s. */
preal trans_friction(const Car *c) {
    preal f0 = c->t.friction * (c->gear == 0 ? PR(0.35) : PR(1.0)), w = c->t.ws;
    return w > PR(2.0) ? -f0 : w < -PR(2.0) ? f0 : -f0 * w * PR(0.5);
}

/* The two-wheel differential over a stage of length a (spec 5.3): L = P delta + sign(delta)(c_A |A| + preload), delta
   the left - right speed difference the tyre torques tau alone would give at mid-stage (inertias i), c_A
   DiffPower when the last segment's A drove the wheels, DiffCoast else, nothing when delta is exactly 0; cut so the
   predicted difference does not reverse. Returns L / 2, taken from the left wheel and given to the right. */
preal diff_half(const Trans *t, preal a, preal wl, preal wr, preal tl, preal tr, preal il, preal ir) {
    preal d = (wl + PR(0.5) * a * tl / il) - (wr + PR(0.5) * a * tr / ir), half, d2;
    if (d == 0) return 0;
    half = PR(0.5) * (t->pump * d + (d > 0 ? PR(1.0) : -PR(1.0)) * ((t->axle > 0 ? t->power : t->coast) * PR_FABS(t->axle) + t->preload));
    d2 = d - PR(0.5) * a * half * (PR(1.0) / il + PR(1.0) / ir);
    if ((d > 0 && d2 < 0) || (d < 0 && d2 > 0)) half *= d / (d - d2);
    return half;
}

/* The four-wheel drive's differentials over a stage of length a (spec_annexes_physique 5.2), before its segments, on
   the tyre torques tau (> 0 drives a wheel forward) and inertias ia, A the last segment's ratio x T_g of the previous
   stage, hb the driver's handbrake (before HandbrakePress): first the split, each front wheel giving (s_R - 1/2) A / 2
   to each rear one; then the centre, front and rear locks in turn, each on the torques the last one left. A lock: the
   speed difference delta its wheels would reach at mid-stage, L = E_P P delta + sign(delta)(c |A_k| + E_pre preload),
   c = E_pow DiffPower while A_k drives (> 0), E_coast DiffCoast else, A_k = A, (1 - s_R) A, s_R A; nothing when delta
   is exactly 0; cut so the predicted difference does not reverse. The centre is released by the handbrake under
   R = Handbrake4WDRelease (x (R - hb) / (R / 2), held to [0, 1]) and moves L / 4 from each front wheel to each rear
   one; front and rear move L / 2 from the left wheel to the right. Out: L of the three (harness). */
void diff_4wd(const Trans *t, preal a, const preal w[4], preal tau[4], const preal ia[4], preal hb, preal out[3]) {
    preal A = t->axle, corr = (t->split - PR(0.5)) * A * PR(0.5), ax[3];
    int k, i;
    ax[0] = A;
    ax[1] = (PR(1.0) - t->split) * A;
    ax[2] = t->split * A;
    for (i = 0; i < 4; i++) tau[i] += i < 2 ? -corr : corr;
    for (k = 0; k < 3; k++) {
        preal wt[4], d, d2, L, c;
        for (i = 0; i < 4; i++) wt[i] = w[i] + PR(0.5) * a * tau[i] / ia[i];
        d = k == 0 ? PR(0.5) * (wt[0] + wt[1]) - PR(0.5) * (wt[2] + wt[3]) : k == 1 ? wt[0] - wt[1] : wt[2] - wt[3];
        out[k] = 0;
        if (d == 0) continue;
        c = ax[k] > 0 ? t->e4[1][k] * t->power : t->e4[2][k] * t->coast;
        L = t->e4[0][k] * t->pump * d + (d > 0 ? PR(1.0) : -PR(1.0)) * (c * PR_FABS(ax[k]) + t->e4[3][k] * t->preload);
        if (k == 0) {
            if (hb != 0 && t->hb_release < PR(2.0)) L *= PR_FMIN(PR(1.0), PR_FMAX(PR(0.0), (t->hb_release - hb) / (PR(0.5) * t->hb_release)));
            d2 = d - PR(0.5) * a * (L * PR(0.125)) * (PR(1.0) / ia[0] + PR(1.0) / ia[1] + PR(1.0) / ia[2] + PR(1.0) / ia[3]);
            if ((d > 0 && d2 < 0) || (d < 0 && d2 > 0)) L *= d / (d - d2);
            for (i = 0; i < 4; i++) tau[i] += i < 2 ? -PR(0.25) * L : PR(0.25) * L;
        } else {
            int l = k == 1 ? 0 : 2;
            d2 = d - PR(0.5) * a * (PR(0.5) * L) * (PR(1.0) / ia[l] + PR(1.0) / ia[l + 1]);
            if ((d > 0 && d2 < 0) || (d < 0 && d2 > 0)) L *= d / (d - d2);
            tau[l] -= PR(0.5) * L;
            tau[l + 1] += PR(0.5) * L;
        }
        out[k] = L;
    }
}

/* The game cuts a stage at every event until it is done; the port stops cutting after this many segments (a guard
   against a run of events too short for floats; the last segment then goes without events). */
#define TRANS_SEGMENTS 16
/* An event that does not come (the game's DBL_MAX; FLT_MAX in float). */
#define TRANS_NEVER (PR_FLOAT ? (preal)FLT_MAX : (preal)DBL_MAX)
#ifdef PHYS_HARNESS
/* Harness: releases of a stopped wheel and of a stuck clutch, segments cut short, stages; a trace of every stage. */
long g_trans_count[4];
int g_trans_trace;
#endif

/* The stage's start (trans_pass): the wheels' torques, which are driven and which are stopped, the
   outputs cleared, then the differential's split. */
static void trans_stage_start(Car *c, preal a, preal q, const TransIn *in, TransOut *out, preal tau[4], int dn[4],
                              int stuck[4]) {
    Trans *t = &c->t;
    int i;
    for (i = 0; i < 4; i++) {
        tau[i] = in->tau[i];
        dn[i] = c->w[i].driven && q != 0;
        stuck[i] = c->w[i].pl_omega == 0;
        out->turn[i] = out->brake[i] = out->spin[i] = out->react_b[i] = out->react_q[i] = 0;
    }
    out->lock_t[0] = out->lock_t[1] = -PR(1.0);
    /* The differential, once per stage, on the speeds the tyre torques alone give at mid-stage: two driven wheels, or
       the four-wheel drive's split and three differentials (spec_annexes_physique 5.2). */
    if (!c->four_wheel && c->driven_count == 2) {
        int l = c->w[0].driven ? 0 : 2, r = l + 1;
        preal half = diff_half(t, a, c->w[l].pl_omega, c->w[r].pl_omega, tau[l], tau[r], in->ia[l], in->ia[r]);
        tau[l] -= half;
        tau[r] += half;
    } else if (c->four_wheel && q != 0) {
        preal w[4], L[3];
        for (i = 0; i < 4; i++) w[i] = c->w[i].pl_omega;
        diff_4wd(t, a, w, tau, in->ia, c->handbrake, L);
    }
}

/* One stage of the player's transmission over a (spec 5.5-5.8, spec_integrateur 3.5): h/2 from the step's start with
   the start's tyre torques, then h from the restored start with the middle's. The locks' state comes from the speeds
   at the stage's start, as the game tests them: a wheel stuck at exactly 0, the gear meshed (trans_meshed), the clutch
   stuck when engine and shaft turn at exactly the same speed. Unknowns: B_i of a wheel at rest, T_g when the gear is
   meshed (the gearbox takes it from the input shaft; each driven wheel gets q T_g), T_c when the clutch sticks (the
   engine gets it, the shaft -T_c):
     engine  I_e a_e = T_e + T_c,   shaft  I_s a_s = F - T_c - T_g,   wheel  I_i a_i = tau_i + B_i + q T_g (driven).
   A wheel at rest stays there while |B_i| <= its capacity, else turns with the capacity against it; the meshed gear
   has no limit, a gear in but not meshed passes +-BaulkTorque towards the wheels' speed, neutral nothing; the clutch
   sticks while |T_c| <= C = ClutchTorque (1 - c)(1 - c_s), else slips with +-C. Every lock that breaks is released
   and the system solved again (the reduced form of the game's six unknowns, spec 5.6); a lock never closes while
   solving. The stage is cut where a wheel stops, the gear meshes or the clutch catches (every event of that time at
   once), and the speeds that meet are made equal, so the locks hold exactly at the next stage's start, in float as in
   double as long as the engine's, the shaft's and the wheels' speeds have one type (spec_multicorps 21);
   at most TRANS_SEGMENTS segments (the port's guard), the last one without events. */
void trans_pass(Car *c, preal a, const TransIn *in, TransOut *out) {
    Trans *t = &c->t;
    preal q = trans_q(c), ie = t->ie > PR(1.0e-4) ? t->ie : PR(1.0e-4), is = t->i_s;
    preal cap = (PR(1.0) - t->c) * (PR(1.0) - t->cs) * t->clutch_max, tau[4], bsign[4] = {0, 0, 0, 0}, csign = 0;
    preal left = a, tg = 0, tg_sum = 0;
    int box = trans_meshed(c), clu = c->pl_eng_omega == t->ws, stuck[4], dn[4], seg, i;
    if (cap < 0) cap = 0;
    trans_stage_start(c, a, q, in, out, tau, dn, stuck);
    for (seg = 0; seg < TRANS_SEGMENTS && left > 0; seg++) {
        preal b[4] = {0, 0, 0, 0}, al[4], tc = 0, as, ae, sum_al, qsum = q * driven_sum(c), s = left;
        preal tw[4] = {TRANS_NEVER, TRANS_NEVER, TRANS_NEVER, TRANS_NEVER}, ts = TRANS_NEVER, te = TRANS_NEVER;
        int it, fired = 0;
        for (it = 0; it < 8; it++) {
            preal sinv = 0, p = 0;
            int changed = 0;
            for (i = 0; i < 4; i++) {
                preal w = c->w[i].pl_omega;
                if (stuck[i]) continue;
                b[i] = w > 0 ? -in->tb[i] : w < 0 ? in->tb[i] : bsign[i] * in->tb[i];
                if (dn[i]) {
                    sinv += PR(1.0) / in->ia[i];
                    p += (tau[i] + b[i]) / in->ia[i];
                }
            }
            if (!clu) tc = t->ws > c->pl_eng_omega ? cap : t->ws < c->pl_eng_omega ? -cap : csign * cap;
            if (!box) tg = q == 0 ? 0 : t->ws > qsum ? t->baulk : t->ws < qsum ? -t->baulk : 0;
            if (box && clu) {
                preal a11 = PR(1.0) / is + q * q * sinv, a12 = PR(1.0) / is, b1 = in->fr / is - q * p;
                preal a22 = PR(1.0) / ie + PR(1.0) / is, b2 = in->fr / is - in->te / ie, det = a11 * a22 - a12 * a12;
                tg = (b1 * a22 - a12 * b2) / det;
                tc = (a11 * b2 - a12 * b1) / det;
            } else if (box) {
                tg = (in->fr / is - q * p - tc / is) / (PR(1.0) / is + q * q * sinv);
            } else if (clu) {
                tc = (in->fr / is - in->te / ie - tg / is) / (PR(1.0) / ie + PR(1.0) / is);
            }
            if (clu && PR_FABS(tc) > cap) {
                clu = 0;
                csign = tc > 0 ? PR(1.0) : -PR(1.0);
                changed = 1;
#ifdef PHYS_HARNESS
                g_trans_count[1]++;
#endif
            }
            for (i = 0; i < 4; i++) {
                if (!stuck[i]) continue;
                b[i] = -tau[i] - (dn[i] ? q * tg : 0);
                if (PR_FABS(b[i]) > in->tb[i]) {
                    stuck[i] = 0;
                    bsign[i] = b[i] > 0 ? PR(1.0) : -PR(1.0);
                    changed = 1;
#ifdef PHYS_HARNESS
                    g_trans_count[0]++;
#endif
                }
            }
            if (!changed) break;
        }
        ae = (in->te + tc) / ie;
        for (i = 0; i < 4; i++) al[i] = stuck[i] ? 0 : (tau[i] + b[i] + (dn[i] ? q * tg : 0)) / in->ia[i];
        sum_al = q != 0 ? driven_sum_of(c, al) : 0;
        as = (in->fr - tc - tg) / is;
        /* Events (spec 5.7): the time to the stop of each wheel (-1 / alpha_i) w_i, to the meshing (rho mean - w_s) /
           (alpha_s - q sum alpha) in gear with a BaulkTorque, to the catch of the clutch (w_e - w_s) / (alpha_s -
           alpha_e) with a capacity, each only when its denominator is not 0 and it is positive, whatever the lock's
           state (a stuck one gives 0: no event). The segment is the shortest of them and of the time left; every one
           equal to it happens at its end (two wheels stopping together, a stop at the stage's end). */
        if (seg < TRANS_SEGMENTS - 1) {
            for (i = 0; i < 4; i++) {
                if (al[i] != 0) {
                    preal x = -PR(1.0) / al[i] * c->w[i].pl_omega;
                    if (x > 0) tw[i] = x;
                }
                if (tw[i] < s) s = tw[i];
            }
            if (as - q * sum_al != 0 && q != 0 && t->baulk != 0) {
                preal x = (qsum - t->ws) / (as - q * sum_al);
                if (x > 0) ts = x;
                if (ts < s) s = ts;
            }
            if (as - ae != 0 && cap != 0) {
                preal x = (c->pl_eng_omega - t->ws) / (as - ae);
                if (x > 0) te = x;
                if (te < s) s = te;
            }
        }
        {
            for (i = 0; i < 4; i++) {
                Wheel *w = &c->w[i];
                out->spin[i] += in->ia[i] * al[i] * (s / left);
                out->react_b[i] += b[i] * (s / left);
                if (dn[i]) out->react_q[i] += q * tg * (s / left);
                out->turn[i] += w->pl_omega * s;
                if (stuck[i] || tw[i] == s) {
                    if (!stuck[i]) fired = 1;
                    w->pl_omega = 0;
                    stuck[i] = 1;
                } else {
                    w->pl_omega += al[i] * s;
                }
                out->brake[i] = PR_FABS(b[i]);
            }
            if (box || ts == s) {
                if (!box) {
                    out->lock_t[1] = a - left + s;
                    fired = 1;
                }
                t->ws = q * driven_sum(c);
                box = 1;
            } else {
                t->ws += as * s;
            }
            if (clu || te == s) {
                if (!clu) {
                    out->lock_t[0] = a - left + s;
                    fired = 1;
                }
                c->pl_eng_omega = t->ws;
                clu = 1;
            } else {
                c->pl_eng_omega += ae * s;
            }
        }
        tg_sum += tg * s;
        left = s == left ? 0 : left - s;
#ifdef PHYS_HARNESS
        if (fired) g_trans_count[2]++;
#else
        (void)fired;
#endif
    }
#ifdef PHYS_HARNESS
    g_trans_count[3]++;
    if (g_trans_trace) {
        printf("    stage %.5f: w %+.4f %+.4f %+.4f %+.4f  tau %+8.1f %+8.1f %+8.1f %+8.1f  ia %.2f %.2f %.2f %.2f  tb %.1f %.1f %.1f %.1f  T_g %.1f\n",
               a, c->w[0].pl_omega, c->w[1].pl_omega, c->w[2].pl_omega, c->w[3].pl_omega, in->tau[0], in->tau[1], in->tau[2], in->tau[3], in->ia[0],
               in->ia[1], in->ia[2], in->ia[3], in->tb[0], in->tb[1], in->tb[2], in->tb[3], tg);
    }
#endif
    t->axle = trans_ratio(c, c->gear) * tg;
    t->tg = tg_sum / a;
    t->shaft = t->final > 0 ? trans_ratio(c, c->gear) / t->final * t->tg : 0;
}

/* The end-of-tank misfires' noise: table u read at x = 4 t (t the car's clock), between its entry i and the next, i
   being x - 0.5 rounded to the nearest (the x87's rounding, a half to the even). */
preal tank_noise(double t) {
    double x = t * 4.0, y = x - 0.5, r = floor(y + 0.5);
    long i;
    if (r - y == 0.5 && fmod(r, 2.0) != 0) r -= 1.0;
    i = (long)r;
    return (preal)(tab_u_at(i) + (tab_u_at(i + 1) - tab_u_at(i)) * (x - (double)i));
}

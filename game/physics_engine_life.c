/* SPDX-License-Identifier: MPL-2.0 */
/* Copyright (c) 2026 retromodding90 and the Open-rFactor contributors */
/* The engine's life and the failures (spec_annexes_physique 2): wear, damage, the starter, the throttle's chain and
   the effects of a failing engine. */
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

/* ---------- engine life and failures (spec_annexes_physique 2) ---------- */

/* A hit that breaks the engine leaves its life at the smallest positive value, so the next step's failure knows where it
   came from (spec 2.8). The game takes the smallest positive double; the smallest normal one keeps clear of denormals,
   and the law cannot reach either by itself. */
#define LIFE_HIT DBL_MIN


/* The session's Failure Rate: 0 none, 1 normal, 2 time-scaled (default), 3 season. */
int failure_rate(void) {
    return (int)settings_value("Failure Rate", settings_value("QUICK Failure Rate", 2));
}

/* The misfires of a partial failure: table u read at |x| (x = t / w_lim x w x 11.5, kept under 2^31 - 1), between its
   entry, the whole part, and the next. */
preal misfire_table(double x) {
    double y = fabs(fmod(x, 2147483647.0));
    long i = (long)y;
    return (preal)(tab_u_at(i) + (tab_u_at(i + 1) - tab_u_at(i)) * (y - (double)i));
}

/* The car's life and failure timers as it is prepared (spec 2.2, 2.12): L = LifetimeAvg + LifetimeVar n (LifetimeAvg
   when that is not positive); Failure Rate 0 makes it endless (and wears no brakes, integrate), 2 and 3 divide it by s,
   which is 1 outside a race. An AI car's timers: k LifetimeAvg + n k LifetimeVar, k = 1, 1.5, 1.65, 1.8 for the engine,
   brakes, gearbox and suspension, with Failure Rate 1 or 2 only, divided by s with 2; endless otherwise. */
void failure_prep(Car *c) {
    static const float k[4] = {1.0f, 1.5f, 1.65f, 1.8f};
    int fr = failure_rate(), i;
    double life = c->pl_life_avg + c->pl_life_var * tab_normal();
    if (!(life > 0)) life = c->pl_life_avg;
    if (fr == 0) life = DBL_MAX;
    else if (fr >= 2) life /= g_fail_scale;
    c->life = life;
    c->life_sev = 0;
    memset(c->life_fx, 0, sizeof(c->life_fx));
    c->eng_full_off = 0;
    c->dnf_reason = 0;
    c->ai_eng_cut = 0;
    c->ai_box_stuck = 0;
    c->ai_fail_hit = 0;
    for (i = 0; i < 4; i++) {
        float t = FLT_MAX;
        if (c->ai_body && (fr == 1 || fr == 2)) {
            t = k[i] * c->pl_life_avg + tab_normal() * k[i] * c->pl_life_var;
            if (fr == 2) t /= g_fail_scale;
        }
        c->ai_fail[i] = t;
    }
}

/* The smoke of a clean break (spec 2.5 step 5): the effect picked (or left by a partial failure) as intensities. No
   physical effect; kept with the car for whoever draws it. */
void life_effects(float p[3]) {
    float u;
    if (p[0] != 0) {
        p[0] = 1.0f - 0.3f * tab_u();
        u = tab_u();
        if (u < 0.2f) p[1] = u + 0.1f;
    } else if (p[1] != 0) {
        p[1] = 1.0f - 0.3f * tab_u();
        u = tab_u();
        if (u < 0.2f) p[0] = u + 0.1f;
        else if (u < 0.8f) p[2] = 1.0f - 0.3f * tab_u();
    } else if (p[2] != 0) {
        p[2] = 1.0f - 0.3f * tab_u();
        p[1] = 1.0f - 0.3f * tab_u();
    }
}

/* The life ran out in this step (spec 2.5), before = the life at the step's start, fr and fh its two terms. Reason 1. A
   partial failure is possible unless the life came from a hit (then one time in three, n > 0.3). With no effect yet
   and u < 0.5 it is one: an effect 0.4 n - 0.1, a new life from 1 to 26 s by u (moved 0.04 toward the oil when the oil
   term leads), severity 0.1 n + 0.15; the engine runs on. Else a clean break: the effects as intensities, no severity,
   and the full-throttle part of the torque table gone, so the engine only brakes. The port retires on it (engine_dead,
   the port's choice of spec_tick). */
static void engine_fail(Car *c, double before, preal fr, preal fh) {
    int empty = c->life_fx[0] == 0 && c->life_fx[1] == 0 && c->life_fx[2] == 0, partial = 1;
    preal u;
    if (!c->dnf_reason) c->dnf_reason = 1;
    if (before == LIFE_HIT) partial = tab_nu() > PR(0.3);
    u = tab_u();
    if (empty && partial && u < PR(0.5)) {
        preal v = fr <= fh ? u - PR(0.04) : u + PR(0.04), p = PR(0.4) * tab_nu() - PR(0.1);
        int e = v < PR(0.3) ? 0 : v < PR(0.4) ? 1 : 2;
        c->life = v < 0 ? 1.0 : v < PR(0.3) ? 1.0 + 1100.0 * v : v < PR(0.4) ? 1.0 + 550.0 * (v - PR(0.3)) : v <= PR(0.5) ? 1.0 + 250.0 * (v - PR(0.4)) : 26.0;
        c->life_fx[e] = p;
        c->life_sev = PR(0.1) * tab_nu() + PR(0.15);
        return;
    }
    if (empty && partial) {
        preal u2 = tab_u();
        if (u2 < PR(0.4)) c->life_fx[0] = PR(1.0);
        else if (u2 < PR(0.65)) c->life_fx[1] = PR(1.0);
        else if (u2 < PR(0.9)) c->life_fx[2] = PR(1.0);
    }
    life_effects(c->life_fx);
    c->life_sev = 0;
    c->eng_full_off = 1;
    c->dmg.engine_dead = 1;
}

/* The player's engine life after each step, the oil at its new temperature (spec 2.4, 2.7): it wears by
   h (1 + b BoostEffects[2])(1 + v_r RamEffects[3]) ((2^((|w| - R0) / R1) + 2^((T_oil - H0) / H1)) / 2 + s_p), each R1
   of speed or H1 of oil past its base doubling the wear; at 0 the engine fails in that step. A failed engine's life
   runs down while the body goes under 5 m/s: past -26.4 s the first two effects halve and the third goes, past -36.4 s
   all of them. */
void engine_life_after(Car *c, preal w, preal h) {
    if (c->life > 0) {
        preal fr = PR_EXP2((w - c->pl_life_rpm[0]) * c->pl_life_rpm[1]);
        preal fh = PR_EXP2(((preal)c->oil_temp - c->pl_life_oil[0]) * c->pl_life_oil[1]);
        double before = c->life;
        double rate = (1.0 + c->boost_step * c->pl_boost_effects[2]) * (1.0 + c->ram_speed * c->pl_ram_effects[3]) * (0.5 * ((double)fr + fh) + c->life_sev);
        c->life -= h * rate;
        if (!(c->life > 0)) {
            c->life = 0;
            engine_fail(c, before, fr, fh);
        }
    } else if (PDOT3(c->pl_vel, c->pl_vel) < PR(25.0)) {
        double before = c->life;
        c->life -= h;
        if (c->life < -36.4) {
            memset(c->life_fx, 0, sizeof(c->life_fx));
        } else if (before >= -26.4 && c->life < -26.4) {
            c->life_fx[0] *= PR(0.5);
            c->life_fx[1] *= PR(0.5);
            c->life_fx[2] = 0;
        }
    }
}

/* A hit hard enough, or a driven wheel torn off, with Failure Rate not 0 (spec 2.8): the player's life to the smallest
   positive value (it fails at the next step); an AI car's engine timer to the smallest positive float, if it runs. */
void engine_hit(Car *c) {
    if (c->ai_body) {
        if (c->ai_fail[0] > 0) {
            c->ai_fail[0] = FLT_MIN;
            c->ai_fail_hit = 1;
        }
    } else if (c->life > LIFE_HIT) {
        c->life = LIFE_HIT;
    }
}

void phys_set_failure_scale(float s) {
    g_fail_scale = s > 0 ? s : 1.0f;
}

int phys_dnf_reason(void) {
    return g_car.dnf_reason;
}

/* Condition for the Starter key and the automatic restart (spec 2.6, spec_annexes_physique 2.7): engine life left, fuel,
   ignition, and an OnboardStarter, or a car stopped in the pit lane. */
int starter_allowed(const Car *c) {
    return c->life > 0 && c->pl_fuel > 0 && c->ignition &&
           (c->onboard_starter || (c->dmg.pit_lane && PDOT3(c->pl_vel, c->pl_vel) < PR(1.0)));
}

/* Launching the starter (spec 2.6): ignition on; an engine under the bottom of IdleRPMLogic is at it at once
   (immediate), or cranked after StarterTiming[0] + StarterTiming[1] n + StarterTiming[2] s. */
void starter_launch(Car *c, int immediate) {
    preal idle0 = pl_idle0(c);
    c->ignition = 1;
    if (c->pl_eng_omega >= idle0) return;
    if (immediate) {
        c->pl_eng_omega = idle0;
        c->rpm = (float)c->pl_idle_lo;
        c->pl_starter_t = 0;
    } else {
        c->pl_starter_t = PR_FMAX(PR(1.0e-6), c->pl_starter_timing[0] + c->pl_starter_timing[1] * tab_nu() + c->pl_starter_timing[2]);
    }
}

/* Starter and stall, once per step before the engine turns (spec 2.6). Cranking: when the delay runs out in neutral
   or with the clutch out (command 1, spec_transmission_joueur 4.5), the engine is spun up by 9 x idle0 per second up
   to idle0 (at most 1/9 s, its own torque helping); in gear with the clutch in nothing happens. A stalled engine
   (under idle0 / 128, no cranking) restarts by itself when no key is bound to Starter: the automatic box asks for
   neutral, in gear with the clutch in it waits (a message after 3 s), else the starter goes with its delay. */
static void starter_step(Car *c, preal h) {
    preal idle0 = pl_idle0(c);
    int free_engine = c->gear == 0 || c->t.c >= PR(1.0);
    if (c->pl_starter_t > 0) {
        c->pl_starter_t -= h;
        if (c->pl_starter_t <= 0 && free_engine) {
            if (!c->ai_full) g_phys_msg[0] = 0;
            if (c->pl_eng_omega < idle0) c->pl_eng_omega = PR_FMIN(idle0, c->pl_eng_omega + PR(9.0) * idle0 * h);
            c->pl_starter_t = c->pl_eng_omega < idle0 ? PR(1.0e-6) : 0;
            c->rpm = c->pl_eng_omega * PR_RAD_RPM;
        }
        return;
    }
    /* The Starter key and the message are the human's: an AI car on the player's model starts as without the key. */
    if (c->pl_eng_omega > idle0 / PR(128.0) || (g_starter_bound && !c->ai_full) || !starter_allowed(c)) return;
    if ((g_call_shift_mode == 2 || g_call_shift_mode == 3) && c->gear != 0) trans_request(c, 0, 4);
    if (c->gear != 0 && c->t.c < PR(1.0)) {
        preal before = c->pl_starter_t;
        c->pl_starter_t -= h;
        if (before > -PR(3.0) && c->pl_starter_t <= -PR(3.0) && !c->ai_full) str_copy(g_phys_msg, sizeof(g_phys_msg), "Select neutral or disengage clutch to start engine");
    } else {
        starter_launch(c, 0);
    }
}

/* The throttle the engine takes, after the pedal's map and the aids (spec 2.5, steps 8 to 13), from the engine
   speed and fuel at the step's start: the rev limiter caps it within RevLimitLogic around the limit (plus the
   boost's rpm); the pit speed limiter caps it on the speed the engine gives in the gear engaged, 0.5 m/s wide, on a
   car that has one (SpeedLimiter), or forced by Autopit in the lane (1 m/s wide on a car without one, spec_aides
   7.2); idle raises it to IdleThrottle under the bottom of IdleRPMLogic, fading to 0 at its top, without hysteresis;
   then the starter; a partial engine failure's misfires; last, ignition and fuel: nothing without them, misfires under
   0.9 L. A broken engine keeps its throttle: its torque table has no full-throttle part left (engine_parts). */
int g_pass_autopit; /* Autopit drives the player's car in the pit lane this pass */

preal throttle_chain(Car *c, preal g, preal h) {
    preal w = c->pl_eng_omega;
    preal idle0 = pl_idle0(c), idle1 = pl_idle1(c);
    {
        preal lim = pl_limit_w(c), logic = PR_RPM_W(c->pl_rev_logic);
        if (w > lim - PR(0.5) * logic) g = PR_FMIN(g, logic > PR(1.0e-6) ? PR_FMAX(PR(0.0), (lim + PR(0.5) * logic - w) / logic) : PR(0.0));
    }
    /* The pit limiter's button is the human's (an AI car on the player's model keeps its lane speed by its controller). */
    if (((g_limiter_on && c->speed_limiter && !c->ai_full) || g_pass_autopit) && c->gear != 0) {
        /* The driven tyres' base radius (without RadiusRPM). */
        /* The gear's overall ratio as the player's drivetrain has it (trans_ratios: in float the Car's to the bit). */
        preal rho = PR_FABS(trans_ratio(c, c->gear)), r = 0;
        int i, n = 0;
        for (i = 0; i < 4; i++) {
            if (c->w[i].driven) {
                r += c->w[i].pl_roll_radius;
                n++;
            }
        }
        if (rho > PR(1.0e-6) && n) g = PR_FMIN(g, PR_FMAX(PR(0.0), (g_pit_speed - PR_FABS(r / (preal)n * w / rho)) / (c->speed_limiter ? PR(0.5) : PR(1.0))));
    }
    if (w < idle1) {
        preal floor_g = w <= idle0 ? c->pl_idle_throttle : c->pl_idle_throttle * (idle1 - w) / (idle1 - idle0);
        if (floor_g > g) g = floor_g;
    }
    starter_step(c, h);
    if (c->life_sev > 0) {
        /* A partial failure's misfires (spec_annexes_physique 2.6): the table read at 11.5 t w / w_lim, t the session
           time, cuts the throttle by s_p m^2 (up to about a quarter). */
        preal lim = pl_limit_w(c), m;
        if (lim > PR(1.0)) {
            m = misfire_table((double)c->pl_sim_time / (double)lim * (double)w * 11.5);
            g *= PR(1.0) - c->life_sev * m * m;
        }
    }
    {
        preal f = c->pl_fuel, phi;
        if (!c->ignition || f <= 0) phi = 0;
        else if (f >= PR(0.9)) phi = PR(1.0);
        else phi = PR_FMIN(PR(1.0), f + PR(0.1) + PR(1.5) * tank_noise(c->pl_sim_time));
        g *= phi;
    }
    return PR_FMIN(PR(1.0), PR_FMAX(PR(0.0), g));
}

/* Closed-throttle torque and full minus closed at omega >= 0, linear between table entries (no full-throttle part after
   a clean break of the engine, spec_annexes_physique 2.5); then the boost and ram terms (spec 2.3). */
void engine_parts(const Car *c, preal w, preal *t0, preal *d) {
    const VehDef *v = D;
    preal x = w * PR(0.125), t;
    int i;
    if (v->eng_n < 2) {
        *t0 = *d = 0;
        return;
    }
    i = (int)x;
    if (i > v->eng_n - 2) i = v->eng_n - 2;
    t = x - (preal)i;
    *t0 = v->eng_t0[i] + (v->eng_t0[i + 1] - v->eng_t0[i]) * t;
    *d = c->eng_full_off ? PR(0.0) : v->eng_d[i] + (v->eng_d[i + 1] - v->eng_d[i]) * t;
    if ((c->boost_step != 0 || c->ram_speed != 0) && *t0 + *d > 0) {
        preal full = (*t0 + *d) * (PR(1.0) + c->boost_step * c->pl_boost_torque) * (PR(1.0) + c->ram_speed * c->pl_ram_effects[0]);
        *d = full - *t0 + w * c->boost_step * c->pl_boost_power + w * PR(0.125) * c->ram_speed * c->pl_ram_effects[1];
    }
}

/* The player's engine torque at the engine speed of the step's start (spec 2.4), held under twice the last
   RPMTorque point: above 2 rad/s closed plus throttle x (full - closed); below, the closed-throttle part fades out
   linearly to 0 at standstill; turning backwards it only resists. */
preal engine_torque(const Car *c, preal w, preal g) {
    preal wc = PR_FMIN(w, D->eng_cap), t0, d;
    if (wc > PR(2.0)) {
        engine_parts(c, wc, &t0, &d);
        return t0 + g * d;
    }
    if (wc >= 0) {
        engine_parts(c, wc, &t0, &d);
        return g * d + t0 * wc * PR(0.5);
    }
    engine_parts(c, -wc, &t0, &d);
    return wc >= -PR(2.0) ? t0 * wc * PR(0.5) : -t0;
}

/* Share of BrakeTorque a disc gives at t (K, against bounds in K), spec 3.5: all of it from tmin to tmax, then a half cosine down to
   half at cold and hot, half beyond. */
preal brake_fade(const Wheel *w, preal t) {
    if (t >= w->brake_tmin && t <= w->brake_tmax) return PR(1.0);
    if (t > w->brake_tmax && t <= w->brake_hot) return PR(0.75) + PR(0.25) * PR_COS(w->brake_cc * (t - w->brake_tmax));
    if (t < w->brake_tmin && t >= w->brake_cold) return PR(0.75) + PR(0.25) * PR_COS(w->brake_cf * (t - w->brake_tmin));
    return PR(0.5);
}

/* A disc after the step (spec 3.5): flux = heating x power + (ambient - T)(cooling + the speed's cooling x the
   carrier's forward speed), over the thickness; the disc wears by power x T^3 x the wear rate; the temperature before
   the step sets the torque usable at the next. Worn to its failure thickness it has no brake, and then heats over that
   thickness. The wheel's inertia follows the disc. Returns 1 in the step the disc breaks. As the game's: T and the
   ambient in kelvins, the disc worn by (P (T T T w)) h with w the wear rate times the Failure Rate's factor (the
   preparation multiplies it), T + h (flux / e). */
int brake_disc(Wheel *w, preal power, preal vf, preal amb, preal h) {
    preal t = w->brake_temp, flux = w->brake_h * power + (amb - t) * (w->brake_a0 + w->brake_a1 * vf);
    int broke = 0;
    if (w->disc <= w->disc_fail) {
        if (w->disc_fail > 0) w->brake_temp = h * (flux / w->disc_fail) + t;
    } else {
        w->disc -= power * (t * t * t * (w->brake_wear * g_brake_wear_k)) * h;
        if (w->disc > w->disc_fail) {
            w->brake_temp = h * (flux / w->disc) + t;
            w->brake_cu = brake_fade(w, t) * w->pl_brake_max;
        } else {
            w->disc = 0;
            w->brake_cu = 0;
            broke = 1;
        }
    }
    w->spin_inertia = w->pl_spin_base + w->pl_disc_k * w->disc;
    return broke;
}

/* The tank as a point mass at its anchor (spec 5, 7.2): Mass + fuel and penalties, the CG between the CG without
   fuel and the anchor, and the inertia of the two point masses about it, mu d^2 per axis. */
void tank_apply(Car *c) {
    preal m = c->tank_m, big = c->pl_body_mass, tot = big + m, mu = tot > PR(1.0) ? big * m / tot : 0, d[3];
    int k;
    if (!(tot > PR(1.0))) return;
    c->mass = tot;
    for (k = 0; k < 3; k++) {
        c->pl_cg[k] = (big * c->pl_cg_dry[k] + m * c->pl_tank_at[k]) / tot;
        c->cg[k] = (float)c->pl_cg[k];
        d[k] = c->pl_tank_at[k] - c->pl_cg_dry[k];
    }
    /* The player's multibody car: during its call the Car's CG is its body's (spec_multicorps 7 point 6). */
    if (mb_on(c) && mb_of(c)->in_call) mb_body_cg(c);
    c->inertia[0] = c->inertia0[0] + mu * (d[1] * d[1] + d[2] * d[2]);
    c->inertia[1] = c->inertia0[1] + mu * (d[0] * d[0] + d[2] * d[2]);
    c->inertia[2] = c->inertia0[2] + mu * (d[0] * d[0] + d[1] * d[1]);
}

/* The weight the car's effective aid levels of the call put in the tank (spec_aides 2.3): the 13 levels (aids_read),
   not those Autopit forces in the lane. */
preal aid_penalty(const Car *c) {
    /* The game's tank step starts from the vehicle's penalty mass (/setmass), then the aids'. */
    preal m = (preal)c->ballast;
    int a;
    for (a = 0; a < AID_COUNT; a++) m += c->pen[a][g_aid[a]];
    return m;
}

/* Oil and water after the step (spec 2.7), K, explicit from the values at its start: combustion (the burn without
   the session's multipliers) and engine speed heat the oil, which cools to the air and passes heat to the water
   (more past 10 K under the optimum); the radiator cools the water with forward speed (reversing counts a fifth).
   Oil pressure lags towards engine speed, sagging once the new oil temperature is past the optimum. */
void engine_heat_after(Car *c, preal q, preal w, preal h) {
    double air = g_ambient_air + KELVIN, to = c->oil_temp, tw = c->water_temp;
    preal vz = PDOT3(c->pl_rot + 6, c->pl_vel), ve = vz < 0 ? -vz : PR(0.2) * vz;
    double k = c->pl_oil_water[0] + (to > c->pl_oil_optimum - PR(10.0) ? c->pl_oil_water[1] * w : PR(0.0));
    double flow = k * (to - tw), krad = c->pl_radiator_cooling[0] + c->pl_radiator_cooling[1] * c->pl_radiator;
    /* The pressure's 0.5358549222797928 and the heating's pi are the game's doubles; in float the port's 0.5358549 (one
       float below the double's), to the bit. */
    preal target = PL_FD(PR(0.5358549), PR(0.5358549222797928)) * w;
    c->oil_temp = to + h * (c->pl_combustion_heat * q + c->pl_speed_heat * w + c->pl_oil_cooling * (air - to) - flow);
    c->water_temp = tw + h * (flow + (c->pl_water_cooling + krad * ve) * (air - tw));
    if (c->oil_temp > c->pl_oil_optimum) target *= PR_FMAX(PR(0.0), PR_SIN(PL_PI * c->pl_oil_optimum / (PR(2.0) * (preal)c->oil_temp)));
    c->oil_kpa += (target - c->oil_kpa) * PR(4.0) * h;
    c->pl_sim_time += h;
}

/* The player's slow quantities after each step of h = 1/360 s, once its integration is done (spec 1, 7.1 M7;
   spec_integrateur 5): fuel burnt at the final throttle and the tank's mass (when there was fuel at the step's start),
   oil and water, the engine's life, then each wheel's disc with the brake torque of the step's last stage, with the speed of the wheel's
   point of the body along it; then each tyre (spec_pneu_joueur 1.3, 4) from the step's last evaluation (its middle)
   with the spin and the hub's 3D speed at the step's end. */
void after_pass(Car *c, preal h, preal fuel0) {
    /* The discs' ambient in kelvins as the game's: ((track + 273.16) + (273.16 + air)) / 2 of the weather's floats. */
    preal w = PR_FABS(c->pl_eng_omega), q = 0, amb = ((preal)g_wx.track + PL_KELVIN + (PL_KELVIN + (preal)g_wx.air)) * PR(0.5);
    int i, k;
    if (fuel0 > 0) {
        q = c->pl_fuel_use * c->gamma * w * (PR(1.0) + c->boost_step * c->pl_boost_effects[1]) * (PR(1.0) + c->ram_speed * c->pl_ram_effects[2]);
        c->pl_fuel -= c->fuel_mult * h * q;
        if (c->pl_fuel < 0) c->pl_fuel = 0;
        c->tank_m = c->pen_mass + PL_FUEL_DENSITY * c->pl_fuel;
        tank_apply(c);
    }
    engine_heat_after(c, q, w, h);
    engine_life_after(c, w, h);
    for (i = 0; i < 4; i++) {
        Wheel *wh = &c->w[i];
        preal rel[3], arm[3], v[3], vf, v3;
        if (mb_on(c)) {
            mb_wheel_speeds(c, i, &vf, &v3);
        } else {
            for (k = 0; k < 3; k++) rel[k] = wh->hub[k] - c->pl_cg[k];
            PTO_WORLD(c->pl_rot, rel, arm);
            PCROSS3(c->pl_avel, arm, v);
            for (k = 0; k < 3; k++) v[k] += c->pl_vel[k];
            vf = -PDOT3(c->pl_rot + 6, v);
            v3 = PR_SQRT(PDOT3(v, v));
        }
        /* A disc worn through: retirement reason 5 (spec_annexes_physique 2.9). */
        if (brake_disc(wh, PR_FABS(wh->pl_omega) * wh->brake_applied, vf > 0 ? vf : 0, amb, h) && !c->dnf_reason) c->dnf_reason = 5;
        tyre_after(c, i, h, v3);
    }
}

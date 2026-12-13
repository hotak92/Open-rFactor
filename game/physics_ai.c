/* SPDX-License-Identifier: MPL-2.0 */
/* Copyright (c) 2026 retromodding90 and the Open-rFactor contributors */
/* The AI cars' physics (spec_ai_physics): their own simpler model read from the same files, its tyres, its
   driveline and its step, and the passes the worker threads run (phys_ai_ahead). */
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

/* ---------- AI physics ----------
   rFactor drives its AI cars on a model of their own, simpler than the player's and read from the same
   HDV, TBC and setup; the AI performance tables are built on it. Here: the wheel angle is the lock times
   the command at once, one contact point under each hub carries an AI spring and damper, the AI tyre gives
   one force ceiling in every direction, the engine turns with the driven wheels in gear, and every force
   reaches the body at the contact. No suspension geometry, camber, tyre temperature, pressure or aids.
   Collisions, damage, fuel and the engine's own state use the player's routines. */

/* The car's AI rates (its vehicle's, set by phys_ai_rates); a car never set has 1 and no blending. */
static float ai_spring_of(const Car *c) {
    return c->ai_spring > 0.05f ? c->ai_spring : 1.0f;
}

static float ai_even_of(const Car *c) {
    return c->ai_even < 0 ? 0 : (c->ai_even > 1.0f ? 1.0f : c->ai_even);
}

static float ai_damp_of(const Car *c) {
    return c->ai_damp > 0.05f ? c->ai_damp : 1.0f;
}

/* AISpringRate compensation (spec_ia_pneus 3.5), set up with the rates: with q = 1 - AISpringRate and each wheel's
   lateral x and longitudinal z from the CG (nose toward -z), the wheel takes a = -q/2 x |z of the other axle| /
   wheelbase of the vertical body force, +q/4 / z of the pitch moment and -q/4 / x of the roll moment. */
static void ai_comp_setup(Car *c) {
    float q = 1.0f - ai_spring_of(c), zf, zr;
    int i;
    c->ai_comp = c->ai_spring > 0.05f && c->ai_spring != 1.0f;
    zf = c->w[0].hub[2] - c->ai_cg[2];
    zr = c->w[2].hub[2] - c->ai_cg[2];
    for (i = 0; i < 4; i++) {
        Wheel *w = &c->w[i];
        float x = w->hub[0] - c->ai_cg[0], z = w->hub[2] - c->ai_cg[2], span = zf - zr;
        w->ai_fc = 0;
        if (!c->ai_comp || fabsf(span) < 0.1f) {
            w->ai_ca = w->ai_cb = w->ai_cc = 0;
            continue;
        }
        w->ai_ca = -0.5f * q * fabsf((w->front ? zr : zf) / span);
        w->ai_cb = fabsf(z) > 1.0e-3f ? 0.25f * q / z : 0;
        w->ai_cc = fabsf(x) > 1.0e-3f ? -0.25f * q / x : 0;
    }
}

/* Constructor defaults when the HDV leaves a key out (spec_ia_pneus 2): AIEvenSuspension 0.5, AISpringRate 0.4,
   AIDamperSlow 1.2 + AIDamperFast 0.5; ai.c reads the HDV and passes the values. Set on the loaded car. */
void phys_ai_rates(float even, float spring, float damper) {
    Car *c = &g_car;
    if (even < 0) even = 0;
    if (even > 1.0f) even = 1.0f;
    if (!(spring > 0.05f)) spring = 1.0f;
    if (!(damper > 0.05f)) damper = 1.0f;
    c->ai_even = even;
    c->ai_spring = spring;
    c->ai_damp = damper;
    ai_comp_setup(c);
    ai_aero_setup(c);
}

/* AI anti-roll bars: each bar of the setup pulled toward their mean by AIEvenSuspension, then times
   AISpringRate x 0.5. */
void ai_bars(const Car *c, float out[2]) {
    float avg = 0.5f * (c->arb[0] + c->arb[1]);
    int ax;
    for (ax = 0; ax < 2; ax++) out[ax] = (c->arb[ax] + (avg - c->arb[ax]) * ai_even_of(c)) * ai_spring_of(c) * 0.5f;
}

/* The AI corner's spring (ai_ks: the setup's spring and rubber x SpringMult, plus half the third spring) pulled toward
   the mean of the four by AIEvenSuspension. */
static float ai_spring_even(const Car *c, int i) {
    float avg = 0.25f * (c->w[0].ai_ks + c->w[1].ai_ks + c->w[2].ai_ks + c->w[3].ai_ks);
    float ks = c->w[i].ai_ks + (avg - c->w[i].ai_ks) * ai_even_of(c);
    return ks > 1.0f ? ks : 1.0f;
}

/* AI vertical rate of a wheel: that spring in series with the tyre's vertical rate, times AISpringRate. */
float ai_wheel_rate(const Car *c, int i) {
    float ks = ai_spring_even(c, i), kt = ai_tyre_rate(c, i);
    return ai_spring_of(c) * ks * kt / (ks + kt);
}

/* Mean SpeedEffects[0] of the four tyres, 1e9 when one of them has none. */
float ai_se_mean(const Car *c) {
    float sum = 0;
    int i;
    for (i = 0; i < 4; i++) {
        float se = c->tyre[i].speed_half;
        if (!(se > 1.0f)) return 1.0e9f;
        sum += se;
    }
    return 0.25f * sum;
}

/* AI tyre. Force ceiling Fmax = mu(load) x load x AIGripMult x mean dry grip x skill x ground x SE/(v + SE), mu the AI
   load cubic, SE the mean SpeedEffects[0]. One peak slip for both directions, between AIPeakSlip and the mean player
   peak by AITireModel. Slip velocities over max(contact speed, 13 m/s) x peak give the demand u: the force rises as 1 -
   (1 - u)^3 and stays at Fmax past the peak, along the slip. fx is along the wheel, fy across it (toward l), dfx their
   slope against the wheel spin. cpl: the coupling's factor (spec_ai_physics 12): the body, not the wheel, takes cpl x
   fy toward the wheel's back, cpl = (slip across / max(contact speed, 13)) x (1 - the player's peak at the same load /
   the AI peak); 0 with AITireModel 1. water: the standing water at the contact (mm, ~Aquaplaning: 0 without). Returns
   u. */
static float ai_tyre(Car *c, int i, float load, float vl, float vt, float body_v, float se, float radius, float water, float surf,
                     float *fx, float *fy, float *dfx, float *cpl) {
    Wheel *w = &c->w[i];
    const Tyre *ty = &c->tyre[i];
    float speed = sqrtf(vl * vl + vt * vt);
    float vn = speed > 13.0f ? speed : 13.0f;
    float grip = (ty->ai_grip > 0 ? ty->ai_grip : 1.0f) * 0.5f * (ty->grip_lat + ty->grip_long) * ai_skill_of(c);
    float fsat = 0.5f * (ty->lat_sens[2] + ty->long_sens[2]);
    float fmax = ai_load_curve(ty->lat_sens, ty->long_sens, fsat > 1.0f && load > fsat ? fsat : load) * load * grip;
    float aip = ty->ai_peak > 1.0e-4f ? ty->ai_peak : 0.0625f;
    float model = ty->ai_model >= 0 ? ty->ai_model : g_ai_tire_model;
    float p0, p1, p2, pk, gx, gy, u, shape, wq;
    if (model < 0) model = 0;
    if (model > 1.0f) model = 1.0f;
    p0 = aip + model * (0.5f * (ty->lat_peak[0] + ty->long_peak[0]) - aip);
    p1 = aip + model * (0.5f * (ty->lat_peak[1] + ty->long_peak[1]) - aip);
    p2 = 0.5f * (ty->lat_peak[2] + ty->long_peak[2]);
    fmax *= se / (body_v + se);
    /* The once-a-second grip factor (warm-up, wear, the track's AI grip), and the ground's AI grip: 0.65 DRY + 0.35
       of the TDF material (spec_ia_pneus 3.6), 1 without one. */
    if (w->ai_gf > 0) fmax *= w->ai_gf;
    if (w->terrain) fmax *= 0.65f * w->terrain->dry + 0.35f;
    if (c->dmg.flat[i]) fmax *= FLAT_GRIP;
    w->aq_y = water;
    w->aq_c = 1.0f;
    w->aq_vp = 0.0f;
    w->aq_drag = 0.0f;
    wq = w->ai_wet;
    if (surf >= 0.0f) {
        /* ~Dry Line: this wheel's wetness is its cells' (raised by the texture's water with ~Aquaplaning), its grip at
           that wetness over the one its grip factor was set with */
        float wet = surf;
        if (water > 0.0f) {
            Aqua aq;
            aqua_eval(c, i, water, speed, &aq);
            fmax *= aq.c;
            w->aq_c = aq.c;
            w->aq_vp = aq.vp;
            w->aq_drag = aq.drag * speed * speed;
            if (aq.wet > wet) wet = aq.wet;
        }
        fmax *= ai_wet_ratio(ty, w->ai_wet, wet);
        wq = wet;
    } else if (water > 0.0f) {
        /* ~Aquaplaning: the water filling the texture wets this wheel (its grip at that wetness over the w_on its grip
           factor holds), the share of the load the water leaves on the ground; its drag in the pass */
        Aqua aq;
        aqua_eval(c, i, water, speed, &aq);
        fmax *= aq.c * aqua_ai_wet(ty, aq.wet);
        w->aq_c = aq.c;
        w->aq_vp = aq.vp;
        w->aq_drag = aq.drag * speed * speed;
        if (aq.wet > wq) wq = aq.wet;
    }
    /* ~Slicks In The Wet: a slick's wet grip at its speed in place of its WetLatLong, at the wetness its grip holds */
    if (g_slick && wq > 0 && ty->slick && slick_ground(w->terrain)) fmax *= slick_ai_ratio(ty, wq, speed);
    {
        /* The player's peak at the same load: the mean of LatPeak and LongPeak, without the AI blend. */
        float frac = p2 > 1.0f ? sim_fminf((load + speed * ty->speed_equiv) / p2, 1.0f) : 1.0f;
        float q0 = 0.5f * (ty->lat_peak[0] + ty->long_peak[0]), q1 = 0.5f * (ty->lat_peak[1] + ty->long_peak[1]);
        pk = p0 + (p1 - p0) * frac;
        if (pk < 1.0e-3f) pk = 1.0e-3f;
        *cpl = vt / vn * (1.0f - (q0 + (q1 - q0) * frac) / pk);
    }
    gx = (w->omega * radius - vl) / (vn * pk);
    gy = vt / (vn * pk);
    u = sqrtf(gx * gx + gy * gy);
    {
        /* Up to the peak (u <= 1) the force over the demand is (S - 2) u^2 + (3 - 2 S) u + S, S the tyre's initial
           slope (ai_shape_set), worked out as the game's: u x ((S - 2) u + (3 - 2 S)) + S; past it the force stays Fmax
           along the slip. */
        shape = u <= 1.0f ? u * (ty->ai_shape[0] * u + ty->ai_shape[1]) + ty->ai_shape[2] : 1.0f / u;
    }
    w->ai_fmax = fmax;
    {
        /* The tyre sounds' sliding speed (spec_son 3.1): the contact's velocity along and across the wheel. */
        float sl = w->omega * radius - vl;
        w->vc = sqrtf(sl * sl + vt * vt);
    }
    *fx = fmax * gx * shape;
    *fy = -fmax * gy * shape;
    w->dry_f = fmax * u * shape;
    /* Secant slope: keeps the wheel update implicit in the tyre without moving its balance point. */
    *dfx = fmax * shape * radius / (vn * pk);
    w->grip_used = u > 1.0f ? 1.0f / u : 1.0f;
    w->tyre_use = u;
    return u;
}

/* The driven wheels' mean spin as the game forms it (the object's +0x30EC): the two driven wheels' sum, or with
   four-wheel drive wheels 3, 2, 1 and 0 in that order, times a half or a quarter. */
static float ai_driven_mean(const Car *c) {
    if (c->w[0].driven && c->w[2].driven) return (c->w[3].omega + c->w[2].omega + c->w[1].omega + c->w[0].omega) * 0.25f;
    if (c->w[0].driven) return (c->w[1].omega + c->w[0].omega) * 0.5f;
    if (c->w[2].driven) return (c->w[3].omega + c->w[2].omega) * 0.5f;
    return 0;
}

/* The engine follows the wheels it is geared to (spec_ai_physics 28.6, 33): at the end of a pass, running with fuel, in
   gear and out of a launch, its speed (+0x3178, rad/s) becomes the coupled speed (+0x30F0: the gear's ratio times the
   driven wheels' mean spin after the pass, one product stored as a float), held at the idle (+0x3188) under it and
   above it at the top of the limiter's range plus the boost's step (+0x3184 + step x +0x31BC): what the tick's readers
   see (the once-a-second fuel, the gearbox, the recorder) and the next pass's torque reads. Every value in rad/s: in
   gear and between the holds the engine's speed is the coupled speed itself, to the bit, whatever the precision of the
   evaluation. */
static void ai_engine_follow(Car *c, float h, float throttle) {
    float ratio = c->shift_timer > 0 ? 0 : gear_ratio_c(c, c->gear), top;
    /* The coupled speed, kept whatever follows (worked out before the engine's own branches, with the pass's ratio, 0 in
       neutral). */
    c->ai_x = ratio * ai_driven_mean(c);
    if (!(c->eng_omega > 0) || !(c->fuel > 0) || ratio == 0) return;
    if (!c->w[0].driven && !c->w[2].driven) return;
    if (c->launch_on) {
        /* The launch in 1st (spec_garage 3.7): the clutch fraction (+0x323C) climbs by the launch rate (+0x3240) times
           the pass, to 1; the aimed speed is the idle + (the launch speed +0x3174 - the idle) x the pass's pedal. An
           engine above it comes down on its closed-throttle torque at its speed (the intake's speed +0x31D0) times the
           larger of 1 - the pedal and the fraction, over the engine and clutch inertia, no lower than the aimed speed;
           an engine at or under it keeps its speed: the launch never raises the engine. The speed is held to the
           upshift speed (+0x3244); at or under the coupled speed the launch ends (the fraction 1, the engine at the
           coupled speed). PORTING "AI: the launch holds the engine's speed (the game's rule)". */
        float aim = (c->launch_w - c->ai_idle_w) * throttle + c->ai_idle_w, w = c->eng_omega;
        c->launch_c += c->launch_rate * h;
        if (c->launch_c > 1.0f) c->launch_c = 1.0f;
        if (aim < w) {
            /* The run-down as the game's: the closed-throttle torque x the factor, times the object's inverse inertia
               (+0x3170) x the pass. */
            float k = sim_fmaxf(1.0f - throttle, c->launch_c);
            w = c->eng_omega + ai_torque(c, c->eng_omega, 0, c->ram_speed) * k * (c->ai_inv_i * h);
            if (w < aim) w = aim;
        }
        if (w > c->ai_up_w) w = c->ai_up_w;
        if (w <= c->ai_x) {
            c->launch_on = 0;
            c->launch_c = 1.0f;
            c->clutch = 1.0f;
            w = c->ai_x;
        }
        c->eng_omega = w;
    } else {
        c->eng_omega = c->ai_x;
    }
    top = c->boost_step * c->ai_boost_w + c->ai_top_w;
    if (c->ai_idle_w > c->eng_omega) c->eng_omega = c->ai_idle_w;
    else if (top < c->eng_omega) c->eng_omega = top;
    c->rpm = c->eng_omega * 9.5492966f;
}

/* The second half of an upshift (the flag +0x3236 set by the request): to a gear above 1st, its timer under
   half the upshift time (UpshiftDelay + UpshiftClutchTime / 2), the engine faster than the new gear would
   turn it: the engine passes the wheels up to 1.8 x its full-throttle torque at this speed, held to what
   the driven wheels' tyres have left beside their side force (n x the least sqrt(Fmax^2 - Fy^2) r over the
   gear's ratio, n = 2, or 4 with four-wheel drive), shared equally (a half, or a quarter each); the engine
   takes that load instead of its own torque. */
static void ai_upshift_second_half(Car *c, float wd, float *te, float wt[4]) {
    int i;
    float rt = gear_ratio_c(c, c->shift_target), up = c->upshift_delay + 0.5f * c->upshift_clutch;
    if (c->ai_body && c->shift_up && c->shift_target > 1 && c->shift_timer > 0 && c->shift_timer < 0.5f * up && rt > 0 &&
        c->eng_omega > rt * wd) {
        float room = 3.4e38f, tq;
        int nd2 = 0;
        for (i = 0; i < 4; i++) {
            float a;
            if (!c->w[i].driven) continue;
            a = c->w[i].contact ? sqrtf(sim_fmaxf(c->w[i].ai_fmax * c->w[i].ai_fmax - c->w[i].ai_fy * c->w[i].ai_fy, 0)) * c->w[i].ai_radius : 0;
            if (a < room) room = a;
            nd2++;
        }
        tq = sim_fminf((float)nd2 * room / rt, 1.8f * ai_torque(c, c->eng_omega, 1.0f, c->ram_speed));
        if (nd2 && tq > 0) {
            *te = -tq;
            for (i = 0; i < 4; i++) {
                if (c->w[i].driven) wt[i] = tq * rt / (float)nd2;
            }
        }
    }
}

/* AI driveline for one pass: the drive torque each wheel receives and the spin inertia it carries.
   In gear the engine is locked to the driven wheels (rpm = ratio x their mean spin, held between idle and
   the limiter for the torque) and its inertia, ratio^2 x (engine + clutch), is shared by the driven wheels.
   Only the launch in first slips (clutch fraction rising at the launch rate). In neutral, or while a gear
   change runs, the engine turns free with no drive; during the change the pedal becomes a regulator toward
   the rpm the new gear will need (or the launch rpm). A two-wheel drive gives each wheel half, plus or
   minus one wheel's effective inertia over the pass times their speed difference, held to the gear's lock
   limit; four-wheel drive splits by RearSplit. */
static void ai_driveline(Car *c, float h, float throttle, float wt[4], float wi[4]) {
    float ratio = c->shift_timer > 0 ? 0 : gear_ratio_c(c, c->gear);
    float ieng = c->engine_inertia + c->clutch_inertia;
    float wd = ai_driven_mean(c), te, tin;
    int i, nd = 0;
    for (i = 0; i < 4; i++) {
        wt[i] = 0;
        wi[i] = c->w[i].ai_inertia;
        if (c->w[i].driven) nd++;
    }
    c->shaft_torque = 0;
    /* The AI's starter (at each of its passes): its engine stopped and the car under 5 m/s, the timer armed by
       phys_ai_starter_arm runs down; past StarterTiming[2] the engine catches (the sound 53, phys_sound's cranking
       ending), at 0 it takes its idle. Only a car whose starter was armed: the field's engines start at once. */
    if (c->eng_omega <= 0 && c->starter_t > 0 && sim_dot3(c->vel, c->vel) < 25.0f) {
        c->starter_t -= h;
        if (c->starter_t <= 0 && c->idle_rpm > 0) {
            c->starter_t = 0;
            c->eng_omega = c->ai_idle_w;
            c->rpm = c->eng_omega * RAD_TO_RPM;
        }
    }
    /* A stopped engine stays stopped (the engine's speed is only worked out while it turns and has fuel); with no fuel
       it runs down on its closed-throttle torque over the engine and clutch inertia, and stops. Nothing reaches the
       wheels. */
    if (c->eng_omega <= 0 || c->fuel <= 0) {
        if (c->eng_omega > 0) {
            c->eng_omega += h * ai_torque(c, c->eng_omega, 0, c->ram_speed) / ieng;
        }
        if (!(c->eng_omega > 0)) c->eng_omega = 0;
        c->rpm = c->eng_omega * 9.5492966f;
        c->clutch = 0;
        if (ratio != 0) {
            for (i = 0; i < 4; i++) {
                if (c->w[i].driven) wi[i] += ratio * ratio * ieng / (float)nd;
            }
        }
        return;
    }
    if (ratio == 0) {
        float thr = throttle;
        if (c->shift_timer > 0) {
            /* The change's regulator (at the start of each pass): the pedal becomes (target - engine speed + 50) x
               0.01, speeds in rad/s, held to [0, 1]; the target is the driven wheels' mean spin times the new gear's
               ratio (the launch speed for a launch into first), unbounded. It is the pass's pedal (+0x2934): the
               engine's torque reads it, and the tank's once-a-second burn and the recorder the last pass's
               (ai_thr_fuel). */
            float target = c->launch_on ? c->launch_w : gear_ratio_c(c, c->shift_target) * wd;
            float g = (target - c->eng_omega + 50.0f) * 0.01f;
            thr = g < 0 ? 0 : (g > 1.0f ? 1.0f : g);
            if (c->ai_body) c->ai_thr_fuel = c->fuel > 0 ? thr : 0;
        }
        /* The engine's torque of the pass times the clutch fraction (+0x323C, the torque the pass keeps, +0x318C, which
           the free engine turns on): 1 except in a launch, where the request into first set it to 0 and only the launch
           in gear raises it. Out of a garage the engine thus stays at its idle through the change into first, the pedal
           at 1 (the real game's recording 037: the Hammer at 1,100 rpm for the 0.4 s of UpshiftDelay +
           UpshiftClutchTime / 2). */
        te = engine_output(c, thr, fabsf(c->eng_omega), h) * (c->launch_on ? c->launch_c : 1.0f);
        ai_upshift_second_half(c, wd, &te, wt);
        /* Free of the wheels, the engine turns its own and the clutch's inertia (the object's +0x3170, 1 /
           (EngineInertia + ClutchInertia), as for the stopped engine). */
        c->eng_omega += h * te / ieng;
        {
            /* A running engine with fuel is held at its idle (+0x3188) and at the top of the limiter's range plus the
               boost's step in neutral as in gear (spec_ai_physics 37.2): with no idle logic it settles at the idle
               (4,038 rpm for the BMW F1 2007, 1,100 for the Hammer). */
            float top = c->boost_step * c->ai_boost_w + c->ai_top_w;
            if (c->ai_idle_w > c->eng_omega) c->eng_omega = c->ai_idle_w;
            else if (top < c->eng_omega) c->eng_omega = top;
        }
        c->rpm = c->eng_omega * 9.5492966f;
        c->clutch = 0;
        return;
    }
    if (c->launch_on) {
        /* The launch in 1st: the pass passes the engine's torque at its own speed and the pass's pedal times the clutch
           fraction the last pass ended with; the engine's speed and that fraction move at the end of the pass
           (ai_engine_follow), not here. */
        c->clutch = c->launch_c;
        te = engine_output(c, throttle, fabsf(c->eng_omega), h);
        tin = te * c->launch_c * ratio;
        /* The driven wheels carry the engine's inertia in any gear engaged, the launch's too (at each change of the
           gear engaged, each driven wheel's inertia + ratio^2 x (EngineInertia + ClutchInertia) x its share). */
        for (i = 0; i < 4; i++) {
            if (c->w[i].driven) wi[i] += ratio * ratio * ieng / (float)nd;
        }
    } else {
        /* Engine speed is the gear ratio times the wheel spin, held to idle .. the limiter. What reaches the wheels:
           the engine's torque when it turns with them; held at idle above them (wheels slower than idle in this gear,
           or turning against it), only a driving torque, its drag none; held at the limiter below them, only its
           drag. */
        /* The engine's speed the game's pass reads (+0x3178, set by the last pass's integration: ai_engine_follow, the
           coupled speed held at idle under it and at the top of the limiter's range plus the boost's step above it;
           after a pass in neutral, the speed the engine ran up to), checked against the coupled speed of that pass
           (+0x30F0, 0 after a pass in neutral): above it no drag passes, under it no drive. The two are floats in rad/s
           compared exactly, with no tolerance: between the holds they are one value. The first pass in gear after a
           change therefore passes no engine braking. */
        te = engine_output(c, throttle, c->eng_omega, h);
        if (c->eng_omega > c->ai_x && te < 0) te = 0;
        else if (c->eng_omega < c->ai_x && te > 0) te = 0;
        c->clutch = 1.0f;
        tin = te * ratio;
        for (i = 0; i < 4; i++) {
            if (c->w[i].driven) wi[i] += ratio * ratio * ieng / (float)nd;
        }
    }
    if (c->final_drive > 0) c->shaft_torque = tin / c->final_drive;
    if (c->four_wheel) {
        /* Each front wheel (1 - RearSplit) / 2 of it, each rear wheel RearSplit / 2 (spec_ai_physics 11; the setting's
           value, 0 without its range). */
        float rear = (float)c->t.split;
        for (i = 0; i < 4; i++) wt[i] = tin * 0.5f * (i < 2 ? 1.0f - rear : rear);
    } else {
        int a = c->w[0].driven ? 0 : 2, b = a + 1;
        float cap = diff_lock_cap(c, ratio);
        /* The lock's rate (its +0x3138 for each gear; spec_ai_physics 25): half the driven pair's inertia, the engine's
           part ratio^2 x (engine + clutch) included, over the pass, times their speed difference: one wheel's effective
           inertia over h, twice the torque that would bring them together, held to the gear's limit. */
        float lock = h > 1.0e-8f ? 0.5f * (wi[a] + wi[b]) / h * (c->w[a].omega - c->w[b].omega) : 0;
        if (lock > cap) lock = cap;
        if (lock < -cap) lock = -cap;
        wt[a] = tin * 0.5f - lock;
        wt[b] = tin * 0.5f + lock;
    }
}

/* The AI suspension's constants of a call, as the game prepares them with the car
   (spec_ai_physics 2.3, spec_ia_pneus 3.5):
   - k: AISpringRate x the spring (pulled toward the mean) in series with the tyre; share: the spring's part of that
     series' travel, k_t / (k_t + k_s'), which the bars read;
   - y: the wheel point's height in the model frame. The game hangs it under the CG at CG height + RideHeight - the
     tyre's Radius + the static sink, the sink being the wheel's share of the dry weight over the full series rate
     (without AISpringRate): at rest the body stands at its ride heights, the spring carrying AISpringRate of the
     weight and the compensation the rest. A suspension failure raises the point by 5 cm (the corner drops);
   - ref: per axle, the mean static sink + the mean ride height (the travel left at rest). */
typedef struct AiRates {
    float k[4], share[4], y[4];
    float bar[2], ref[2];
} AiRates;

static void ai_rates_now(const Car *c, AiRates *ar) {
    float sink[4];
    int i;
    for (i = 0; i < 4; i++) {
        const Wheel *w = &c->w[i];
        float ks = ai_spring_even(c, i), kt = ai_tyre_rate(c, i), series = ks * kt / (ks + kt), k;
        sink[i] = w->ai_w0 / series;
        /* A cut tyre (the player's old path only: an AI tyre is never cut): its own rate falls. */
        if (c->dmg.flat[i]) kt *= FLAT_RATE;
        k = ai_spring_of(c) * ks * kt / (ks + kt);
        ar->k[i] = k > 1.0f ? k : 1.0f;
        ar->share[i] = kt / (kt + ks);
        ar->y[i] = c->ai_plane - w->ride_height + w->roll_radius - sink[i] + c->dmg.ai_rh[i];
    }
    for (i = 0; i < 2; i++) {
        ar->ref[i] = 0.5f * (sink[2 * i] + sink[2 * i + 1]) + 0.5f * (c->w[2 * i].ride_height + c->w[2 * i + 1].ride_height);
    }
    ai_bars(c, ar->bar);
}

/* An AI wheel's spin over a pass, after the body's integration: explicit, on the pass's torque tq (the drive less the
   radius times the tyre's force along the wheel) and the brake and rolling torques bt, which oppose the spin (when it
   stands still, they oppose the drive). Nothing turns it across zero in one pass: a spin that would cross stops there,
   and in the pass's time left only a drive greater than bt turns it again (the brake never turns it backwards). The
   drawn angle turns with the spin it had (draw: the effective over the drawn radius). */
static void ai_wheel_spin(Wheel *w, float h, float tq, float bt, float inertia, float draw) {
    float net = tq - (w->omega >= 0 ? bt : -bt), dw = h * net / inertia;
    if (dw != 0 && ((w->omega <= 0 && w->omega + dw > 0) || (w->omega >= 0 && w->omega + dw < 0))) {
        float tau = -w->omega * inertia / net;
        w->roll += w->omega * tau * draw;
        w->omega = 0;
        if (fabsf(tq) > bt) w->omega = (h - tau) / inertia * (tq - (tq >= 0 ? bt : -bt));
    } else {
        w->roll += w->omega * h * draw;
        w->omega += dw;
    }
}

/* What the steps of step_ai share: the pass's force and torque on the body, the body's axes, the wheels' drive
   torques and inertias, loads, ground points and normals. */
typedef struct {
    float force[3], torque[3];
    float cgw[3], up[3], fwd[3], right[3];
    float wt[4], wi[4], load[4], xraw[4], bar_in[4], cpt[4][3], hpt[4][3], nrm[4][3];
    float sp_tq[4], sp_bt[4]; /* each wheel's torque of the pass and its brake and rolling torques (ai_wheel_spin) */
    float body_v, se;
} AiPass;

/* The pass's aero (step_ai), in the body's axes with the air's speed less the wake's. */
static void ai_pass_aero(Car *c, AiPass *pass, const float wake[3]) {
    int k;
    float vl[3], u[3], ul[3], fl[3], tx = 0, dfc;
    for (k = 0; k < 3; k++) {
        vl[k] = sim_dot3(c->rot + 3 * k, c->vel);
        u[k] = c->vel[k] - wake[k];
    }
    for (k = 0; k < 3; k++) ul[k] = sim_dot3(c->rot + 3 * k, u);
    /* The intake's speed of an AI car: the wake's along the body x RamDraftMult, less the body's own (forward is
       -z); the engine timer's wear reads it (RamEffects[3]). */
    c->ram_speed = sim_dot3(c->rot + 6, wake) * c->pa.ram_draft - vl[2];
    fl[0] = (vl[0] >= 0 ? -1.0f : 1.0f) * c->ai_side_drag * ul[0] * ul[0];
    fl[1] = (vl[1] >= 0 ? -1.0f : 1.0f) * c->ai_up_drag * ul[1] * ul[1];
    dfc = c->ai_df;
    if (vl[2] >= 0) {
        fl[2] = -c->ai_cd * ul[2] * ul[2];
        c->ai_cl_now = dfc;
    } else {
        float q = ul[2] * ul[2], r = q / (vl[2] * vl[2]);
        float dr = (c->ai_cbase + 0.5f * (c->ai_hf + c->ai_hr) * c->drag_height_avg + fabsf(c->ai_hf - c->ai_hr) * c->drag_height_diff) * q;
        float dn = dfc * q;
        fl[2] = dr;
        fl[1] -= dn;
        tx = dr * c->ai_hdrag + dn * c->ai_zarm;
        c->ai_cl_now = (r > 1.0f ? 1.0f : r) * dfc;
    }
    for (k = 0; k < 3; k++) {
        pass->force[k] += c->rot[k] * fl[0] + c->rot[3 + k] * fl[1] + c->rot[6 + k] * fl[2];
        pass->torque[k] += c->rot[k] * tx;
    }
}

/* Suspension, as the game's pass runs it (spec_ai_physics 2.3, spec_ia_pneus 3.5 and 3.8). For each wheel, from its
   point of the body (ai_rates_now): the ground is the game's probe (the triangle nearest the point, none more than
   1.2 m above it, the wheel's triangle of the last pass first; the material's relief on it); d the distance to that
   plane along its normal, less the pit jack's lift times n_y; x = effective radius - d. With x >= 0 the load is k x
   less a two-slope damper on the mean of the point's speed along the normal and the change of x over the pass (from
   the compression kept, which is 0 after a pass off the ground), with no floor; off the ground the load is 0 and
   the compression kept goes back to 0. */
static void ai_pass_suspension(Car *c, AiPass *pass, const AiRates *ar, PhysWheelGround wheel_ground) {
    float arm_c[3];
    int i, k;
    for (i = 0; i < 4; i++) {
        Wheel *w = &c->w[i];
        float pl[3], hub[3], gy = 0, n[3] = {0, 1.0f, 0}, d = 0, xr = -1.0f;
        w->contact = 0;
        w->ground = 0;
        pass->load[i] = 0;
        pass->bar_in[i] = 0;
        pl[0] = w->hub[0];
        pl[1] = ar->y[i];
        pl[2] = w->hub[2];
        if (c->dmg.hub_set[i] != 0) {
            /* ~Hub Damage (port choice): the wheel's point where the moved hub holds it (wheelbase, track). */
            pl[0] += (float)c->dmg.hub_shift[i][0];
            pl[2] += (float)c->dmg.hub_shift[i][2];
        }
        sim_to_world(c->rot, pl, hub);
        for (k = 0; k < 3; k++) hub[k] += c->pos[k];
        if (c->dmg.wheel_off[i]) {
            xr = -1.0f;
        } else if (wheel_ground ? wheel_ground(hub[0], hub[1], hub[2], GROUND_UP, &w->ground_tri, &gy, n, &w->terrain)
                                : track_ground(hub[0], hub[1], hub[2], GROUND_UP, &w->ground_tri, &gy, n, &w->terrain)) {
            if (n[1] < 0) {
                n[0] = -n[0];
                n[1] = -n[1];
                n[2] = -n[2];
            }
            gy += ground_relief(w->terrain, hub[0], hub[2]);
            d = (hub[1] - gy - w->ai_lift) * n[1];
            xr = w->ai_radius - d;
            w->ground = 1;
        }
        pass->xraw[i] = xr;
        w->ai_xr = xr;
        memcpy(pass->nrm[i], n, sizeof(n));
        memcpy(pass->hpt[i], hub, sizeof(hub));
        /* What the drawing reads (phys_wheels): the wheel's centre against the model's, the drawn wheel standing on the
           ground; hanging 10 cm when there is none. */
        w->x = w->ground ? ar->y[i] - d + w->radius - w->hub[1] : -0.1f;
        if (!w->ground || !(xr >= 0)) {
            w->ai_xk = 0;
            continue;
        }
        w->contact = 1;
        {
            float arm[3], vc[3], sv, f;
            const float *sl = w->ai_slope;
            for (k = 0; k < 3; k++) {
                arm[k] = hub[k] - pass->cgw[k];
                /* The contact: the foot of the normal from the wheel point, kept in the body frame. */
                arm_c[k] = hub[k] - n[k] * d - c->pos[k];
            }
            for (k = 0; k < 3; k++) w->ai_cp[k] = sim_dot3(c->rot + k * 3, arm_c);
            sim_cross3(c->avel, arm, vc);
            for (k = 0; k < 3; k++) vc[k] += c->vel[k];
            /* Positive while the wheel extends. */
            sv = 0.5f * (sim_dot3(vc, n) + (w->ai_xk - xr) * w->ai_xinv);
            if (sv <= 0) f = sv >= w->ai_stage[0] ? sv * sl[0] : sv * sl[1] + w->ai_stage[0] * (sl[0] - sl[1]);
            else f = sv <= w->ai_stage[1] ? sv * sl[2] : sv * sl[3] + w->ai_stage[1] * (sl[2] - sl[3]);
            pass->load[i] = ar->k[i] * xr - f * ai_damp_of(c);
            w->ai_xk = xr;
            /* The bars read the spring's part of the compression, along the body's vertical. */
            pass->bar_in[i] = ar->share[i] * sim_dot3(n, pass->up) * xr;
        }
    }
}

/* The pass's anti-roll bars, the axles' travel left and their bump stops, the AISpringRate
   compensation, and the wheels' contacts (step_ai). */
static void ai_pass_bars_and_stops(Car *c, AiPass *pass, const AiRates *ar) {
    /* Anti-roll bars: (left - right) x rate moved across the axle, held to the smaller of its two loads (0 when one is
       below 0). */
    int i, k, ax;
    for (ax = 0; ax < 2; ax++) {
        int l = ax * 2, r = l + 1;
        float t = ar->bar[ax] * (pass->bar_in[l] - pass->bar_in[r]), cap = sim_fminf(pass->load[l], pass->load[r]);
        if (cap < 0) cap = 0;
        if (fabsf(t) > cap) t = t > 0 ? cap : -cap;
        pass->load[l] += t;
        pass->load[r] -= t;
    }
    /* The travel left per axle, the mean of its last four passes: the mean static sink + the mean ride height, less the
       mean compression kept. Under the bump stop's threshold by e, both wheels of the axle take e (k + k2 min(e, 1 cm)). */
    c->ai_ring_i = (c->ai_ring_i + 1) & 3;
    {
        float left[2];
        for (ax = 0; ax < 2; ax++) {
            c->ai_ring[ax][c->ai_ring_i] = ar->ref[ax] - 0.5f * (c->w[2 * ax].ai_xk + c->w[2 * ax + 1].ai_xk);
            left[ax] = 0.25f * (c->ai_ring[ax][0] + c->ai_ring[ax][1] + c->ai_ring[ax][2] + c->ai_ring[ax][3]);
            if (c->ai_stop_at[ax] > left[ax]) {
                float e = c->ai_stop_at[ax] - left[ax], f = e * (sim_fminf(e, 0.01f) * c->ai_stop_k2[ax] + c->ai_stop_k[ax]);
                pass->load[2 * ax] += f;
                pass->load[2 * ax + 1] += f;
            }
        }
        /* The heights at the undertray's front and rear points (spec_ia_suspension 3 point 5): the axles' travel left,
           interpolated between the axles, floor 0; the AI's drag reads them. */
        c->ai_hf = left[1] + c->ai_uf * (left[0] - left[1]);
        c->ai_hr = left[1] + c->ai_ur * (left[0] - left[1]);
        if (c->ai_hf < 0) c->ai_hf = 0;
        if (c->ai_hr < 0) c->ai_hr = 0;
        /* Effects only: the bottom's sparks (spec_effets_restants 1.2). */
        fx_ai_bottom(c, left[0], left[1]);
    }
    /* AISpringRate compensation (spec_ia_pneus 3.5): each wheel takes its share of the body loads of the last pass,
       times the vertical of the ground normal in the body frame, fading over the first 5 cm of droop (a wheel up to
       5 cm off the ground still carries it). No floor: a negative load leaves the tyre unloaded but still acts. */
    if (c->ai_comp) {
        for (i = 0; i < 4; i++) {
            Wheel *w = &c->w[i];
            float e = pass->xraw[i] >= 0 ? 1.0f : (pass->xraw[i] > -0.05f ? (pass->xraw[i] + 0.05f) * 20.0f : 0);
            if (c->dmg.wheel_off[i] || !(e > 0)) continue;
            pass->load[i] += e * w->ai_fc * sim_dot3(pass->nrm[i], pass->up);
        }
    }
    /* A wheel with a load (its own, a bump stop's or the compensation's) meets the ground at its contact of the last
       pass that touched. */
    for (i = 0; i < 4; i++) {
        Wheel *w = &c->w[i];
        if (pass->load[i] != 0 && !c->dmg.wheel_off[i]) w->contact = 1;
        sim_to_world(c->rot, w->ai_cp, pass->cpt[i]);
        for (k = 0; k < 3; k++) pass->cpt[i][k] += c->pos[k];
    }
}

/* Tyres (spec_ai_physics 2.4), each wheel once a pass on the state at the start of the pass. The contact's velocity
   is the wheel point's (the point at the hub's height the suspension reads), along and across the wheel; the
   wheel's axes are the car's floor turned by the wheel's angle when the ground's normal is within 0.995 of the
   car's vertical, else they are laid on the ground. The force reaches the body at the contact. The wheel keeps for
   its spin, which follows the body's integration (ai_wheel_spin): its drive torque less the radius times the tyre's
   force along it, and its brake and rolling torques (the rolling resistance times the load, whatever its sign;
   eased to 0.25 + 0.75 g on a saturated tyre). */
static void ai_pass_tyres(Car *c, AiPass *pass, float h, float brake) {
    int i, k;
    for (i = 0; i < 4; i++) {
        Wheel *w = &c->w[i];
        const Tyre *ty = &c->tyre[i];
        float left_side = (i & 1) ? -1.0f : 1.0f;
        /* The front wheels take lock x command; each wheel adds half the setup's toe-in and any bend. */
        float steer = (w->front ? c->steer : 0) + left_side * (w->toe + (float)c->dmg.bend[i]); /* w->toe is half the axle's */
        float r = w->ai_radius;
        float brake_t = w->ai_brake * brake;
        float resist = w->friction + (ty->rolling * (c->dmg.flat[i] ? FLAT_ROLLING : 1.0f) + (w->terrain ? w->terrain->resistance : 0)) *
                                         pass->load[i] / ai_tyre_rate(c, i);
        float f[3], l[3], lf[3], arm[3], vel[3], fw[3], tq[3], vl, vt, fx = 0, fy = 0, dfx = 0, cpl = 0, u;
        const float *n = pass->nrm[i];
        int held = 0;
        w->load = pass->load[i];
        pass->sp_tq[i] = pass->wt[i];
        pass->sp_bt[i] = brake_t + resist;
        if (c->dmg.hub_set[i] != 0) {
            /* ~Hub Damage (port choice): the moved hub's toe (its own sign: + the front to the right, as the steering),
               and its rub or lock against the spin. */
            float hd = hub_drag(c, i);
            steer += (float)c->dmg.hub_turn[i][0];
            if (hd > 0) pass->sp_bt[i] += hd;
        }
        if (!w->contact || !(pass->load[i] > 0)) {
            /* Unloaded: the tyre gives nothing and reads as no grip (spec_ia_pneus 3.5); its anchor stays. The game's
               tyre clears its force ceiling and its sliding speed too, so every reader of the wheel's Fmax sees 0 at
               this pass: the effects take the wheel as off the ground (spec_effets 3.2: no smoke, no skid), the
               upshift's room and the brake estimate find no grip there. */
            w->grip_used = 0;
            w->ai_fmax = 0;
            w->vc = 0;
            w->tyre_use = 0;
            w->lat_force = 0;
            w->ai_fy = 0;
            continue;
        }
        {
            float ca = sim_cosf(steer), sa = sim_sinf(steer);
            for (k = 0; k < 3; k++) f[k] = pass->fwd[k] * ca + pass->right[k] * sa;
            if (sim_dot3(n, pass->up) > 0.995f) {
                sim_cross3(pass->up, f, l);
                /* On the floor's axes the game takes the contact's velocity across the wheel along l (cos a, -sin a in
                   the body's x and z) but sends the side force back along (cos a, +sin a) (the force along the wheel
                   along f): the side force of a wheel turned by a has the opposite share along the car to the one l
                   would give, 2 sin a cos a of it. */
                for (k = 0; k < 3; k++) lf[k] = pass->right[k] * ca + pass->fwd[k] * sa;
            } else {
                float d = sim_dot3(f, n);
                for (k = 0; k < 3; k++) f[k] -= n[k] * d;
                sim_norm3(f);
                sim_cross3(n, f, l);
                memcpy(lf, l, sizeof(lf));
            }
        }
        for (k = 0; k < 3; k++) arm[k] = pass->hpt[i][k] - pass->cgw[k];
        sim_cross3(c->avel, arm, vel);
        for (k = 0; k < 3; k++) vel[k] += c->vel[k];
        vl = sim_dot3(vel, f);
        vt = sim_dot3(vel, l);
        u = ai_tyre(c, i, pass->load[i], vl, vt, pass->body_v, pass->se, r, g_aqua ? water_depth(pass->cpt[i][0], pass->cpt[i][2]) : 0.0f,
                    g_dry ? water_surface_wet(pass->cpt[i][0], pass->cpt[i][2]) : -1.0f, &fx, &fy, &dfx, &cpl);
        /* A stopped wheel holds on a spring and damper (40000 N/m, 3000 N s/m) toward its anchor, the wheel point (x and
           z of the world) of the last pass the tyre slid, while the point stays within 7.5 cm of it and the force under
           Fmax: no slip then (u 0, g 1), no coupling. Any other pass slides and moves the anchor to the point. */
        if (w->omega == 0.0f && w->anchored) {
            float d[3];
            d[0] = pass->hpt[i][0] - w->anchor[0];
            d[1] = 0;
            d[2] = pass->hpt[i][2] - w->anchor[2];
            if (d[0] * d[0] + d[2] * d[2] < 0.005625f) {
                float dx = sim_dot3(d, f), dy = sim_dot3(d, l);
                float ax_ = -40000.0f * dx - 3000.0f * vl, ay_ = -40000.0f * dy - 3000.0f * vt;
                if (ax_ * ax_ + ay_ * ay_ < w->ai_fmax * w->ai_fmax) {
                    fx = ax_;
                    fy = ay_;
                    held = 1;
                    w->grip_used = 1;
                    w->tyre_use = 0;
                }
            }
        }
        if (!held) {
            w->anchor[0] = pass->hpt[i][0];
            w->anchor[1] = pass->hpt[i][1];
            w->anchor[2] = pass->hpt[i][2];
            w->anchored = 1;
            if (u > 1.0f) pass->sp_bt[i] *= 0.25f + 0.75f / u;
            {
                /* The cut: with the pass's net torque (drive less r fx, the brake and rolling torques against the
                   spin), the spin's change over the pass moves the slip speed s = omega r - v by dr; when twice that
                   would carry s across zero, the force along the wheel shrinks toward zero (never past it) by what
                   makes s + 2 dr land on zero: the slip at most halves in the pass. */
                float tn = pass->wt[i] - r * fx - (w->omega >= 0 ? pass->sp_bt[i] : -pass->sp_bt[i]);
                float dr = h * tn * r / pass->wi[i], sl = w->omega * r - vl;
                if (sl * (sl + 2.0f * dr) < 0) {
                    float cut = fabsf((sl + 2.0f * dr) / (2.0f * dr * r) * tn);
                    if (fx > 0) fx = fx >= cut ? fx - cut : 0;
                    else fx = -fx >= cut ? fx + cut : 0;
                }
            }
        }
        if (w->aq_drag > 0.0f) {
            /* ~Aquaplaning: the water's drag at the contact, against the wheel point's motion (along and across the wheel) */
            float sp = sqrtf(vl * vl + vt * vt);
            if (sp > 1e-3f) {
                fx -= w->aq_drag * vl / sp;
                fy -= w->aq_drag * vt / sp;
            }
        }
        pass->sp_tq[i] = pass->wt[i] - r * fx;
        w->ai_fy = fy;
        /* The coupling: along the wheel, on the body only, not while the wheel is held. The game adds it to the force
           along the wheel's axis that points to the car's back (+z: the force a braking tyre gives is positive there, a
           driving one negative), here the force along the wheel's forward axis: so it comes off it. With the player's
           peak above the AI's (an AI blend AITireModel under 1 and AIPeakSlip under the player's peaks, as on the
           installed cars) it is a drag, a share of the side force, while the tyre slides sideways. */
        if (!held) fx -= cpl * fy;
        for (k = 0; k < 3; k++) {
            fw[k] = f[k] * fx + lf[k] * fy;
            pass->force[k] += fw[k];
            arm[k] = pass->cpt[i][k] - pass->cgw[k];
        }
        sim_cross3(arm, fw, tq);
        for (k = 0; k < 3; k++) pass->torque[k] += tq[k];
        {
            float spd = sqrtf(sim_dot3(vel, vel));
            w->lat_force = sim_dot3(fw, c->rot);
            w->slip_sin = spd > 0.1f ? sim_dot3(vel, c->rot) / spd : 0;
        }
        (void)dfx;
    }
}

/* The AISpringRate compensation for the next pass, then the loads along the ground's normal at the
   wheel points (step_ai). */
static void ai_pass_ground_loads(Car *c, AiPass *pass) {
    /* The compensation for the next pass, from the body loads so far (gravity, aero, tyres), in the body frame:
       vertical force, pitch moment (about the body x axis) and roll moment (about z). */
    int i, k;
    if (c->ai_comp) {
        float fy_b = sim_dot3(pass->force, pass->up), mx = sim_dot3(pass->torque, c->rot), mz = sim_dot3(pass->torque, c->rot + 6);
        for (i = 0; i < 4; i++) {
            Wheel *w = &c->w[i];
            w->ai_fc = w->ai_ca * fy_b + w->ai_cb * mx + w->ai_cc * mz;
        }
    }
    /* The loads along the ground's normal, at the wheel points: spring, damper, bars, bump stops and the compensation.
       Nothing else holds the body up: the game's AI car has no undertray contact (its body meets the track only in the
       collision pass). */
    for (i = 0; i < 4; i++) {
        float fw[3], arm[3], tq[3];
        if (!c->w[i].contact) continue;
        for (k = 0; k < 3; k++) {
            fw[k] = pass->nrm[i][k] * pass->load[i];
            arm[k] = pass->hpt[i][k] - pass->cgw[k];
            pass->force[k] += fw[k];
        }
        sim_cross3(arm, fw, tq);
        for (k = 0; k < 3; k++) pass->torque[k] += tq[k];
    }
}

/* Rigid body, as the game integrates it (spec_ai_physics 2.8): explicit Euler. The pass's acceleration (forces /
   mass) and angular acceleration (each body-axis torque over its inertia, times AITorqueStab, in the axes the
   forces were taken in); the CG moves on the velocity it had at the start of the pass and the body turns on the
   spin it had (kept in the body's axes, so it turns with the body), then both take the pass's accelerations; then
   each wheel's spin (ai_wheel_spin). */
static void ai_pass_integrate(Car *c, const AiPass *pass, float h) {
    int i, k;
    {
        float tl[3], al[3], wl[3], cg_new[3], rr[9], ang[3], th;
        for (k = 0; k < 3; k++) {
            c->ai_acc_l[k] = pass->force[k] / c->mass;
            tl[k] = sim_dot3(c->rot + k * 3, pass->torque);
            wl[k] = sim_dot3(c->rot + k * 3, c->avel);
        }
        for (k = 0; k < 3; k++) al[k] = c->ai_stab[k] * tl[k] / c->inertia[k];
        memcpy(c->ai_alpha, al, sizeof(al));
        for (k = 0; k < 3; k++) cg_new[k] = pass->cgw[k] + c->vel[k] * h;
        /* The turn of the pass: the angle h x spin about the spin's axis. */
        for (k = 0; k < 3; k++) ang[k] = c->avel[k] * h;
        th = sqrtf(sim_dot3(ang, ang));
        memcpy(rr, c->rot, sizeof(rr));
        if (th > 0) {
            float ax[3], ct = sim_cosf(th), st = sim_sinf(th);
            for (k = 0; k < 3; k++) ax[k] = ang[k] / th;
            for (i = 0; i < 3; i++) {
                const float *v = c->rot + i * 3;
                float kv[3], kd = sim_dot3(ax, v);
                sim_cross3(ax, v, kv);
                for (k = 0; k < 3; k++) rr[i * 3 + k] = v[k] * ct + kv[k] * st + ax[k] * kd * (1.0f - ct);
            }
            orthonormalize(rr);
        }
        memcpy(c->rot, rr, sizeof(rr));
        {
            float cgr[3];
            sim_to_world(c->rot, c->cg, cgr);
            for (k = 0; k < 3; k++) c->pos[k] = cg_new[k] - cgr[k];
        }
        for (k = 0; k < 3; k++) {
            wl[k] += al[k] * h;
            c->vel[k] += c->ai_acc_l[k] * h;
        }
        sim_to_world(c->rot, wl, c->avel);
    }
}

static void step_ai(Car *c, float h, float throttle, float brake, const AiRates *ar, const float wake[3], PhysGround ground,
                    PhysWheelGround wheel_ground) {
    AiPass pass;
    int i, k;
    pass.force[0] = 0;
    pass.force[1] = -c->mass * GRAVITY;
    pass.force[2] = 0;
    pass.torque[0] = pass.torque[1] = pass.torque[2] = 0;
    pass.body_v = sqrtf(sim_dot3(c->vel, c->vel));
    pass.se = ai_se_mean(c);
    sim_to_world(c->rot, c->cg, pass.cgw);
    for (k = 0; k < 3; k++) pass.cgw[k] += c->pos[k];
    memcpy(pass.up, c->rot + 3, sizeof(pass.up));
    for (k = 0; k < 3; k++) {
        pass.fwd[k] = -c->rot[6 + k];
        pass.right[k] = -c->rot[k];
    }
    /* Aero first, as the game's pass runs it: the undertray's heights are those of the last pass. Aero (spec_ai_physics
       16), in the body's axes with the air's speed u (the velocity less the wake's, spec_annexes_physique 4.4): across
       and up, the lateral and vertical drags x u^2, against the body's own velocity on that axis (not the air's);
       along, moving back (or stopped): the drag of the preparation x u_z^2 against the motion, no downforce; moving
       forward: drag (its base + the body's height terms at the heights of this pass) x u_z^2 rearward and downforce x
       u_z^2, their pitch about the CG from the drag's height and the centre of downforce, and C_L' = downforce x min(1,
       u_z^2 / v_z^2). The aero damage is the object's own (spec_degats_ia 1): the downforce ai_df and the drag backward
       ai_cd; the drag going forward (its base and the heights' terms) never takes it. Before the tyres: the
       compensation reads gravity, aero and the tyre forces, not the suspension. */
    ai_pass_aero(c, &pass, wake);

    ai_driveline(c, h, throttle, pass.wt, pass.wi);

    ai_pass_suspension(c, &pass, ar, wheel_ground);
    ai_pass_bars_and_stops(c, &pass, ar);

    ai_pass_tyres(c, &pass, h, brake);

    ai_pass_ground_loads(c, &pass);
    (void)ground;

    ai_pass_integrate(c, &pass, h);
    for (i = 0; i < 4; i++) ai_wheel_spin(&c->w[i], h, pass.sp_tq[i], pass.sp_bt[i], pass.wi[i], c->w[i].ai_radius / c->w[i].radius);
    ai_engine_follow(c, h, throttle);
}

/* The passes of one AI call (spec_ai_physics), everything of the call before its collision pass, on the car c alone:
   it changes c, writes the call's events to fx and the body's velocity before the passes to v0, and touches nothing
   else of this module (the ground through the queries given, else track_surface, track_ground and their counters). dt
   and passes come clamped. Stage E (PORTING "Simulation spread over several threads"): the steps' thread runs it for
   the loaded car (integrate_ai), a worker for a car's saved state (phys_ai_ahead); the same operations in the same
   order. */
static void ai_call_passes(Car *c, const PhysInput *in, float dt, int passes, const float wake[3], PhysGround ground,
                           PhysWheelGround wheel_ground, PhysFxEvents *fx, float v0[3]) {
    float throttle = in->throttle, brake = in->brake, cmd, ease;
    AiRates ar;
    int i, p;
    if (throttle < 0) throttle = 0;
    if (throttle > 1.0f) throttle = 1.0f;
    if (brake < 0) brake = 0;
    if (brake > 1.0f) brake = 1.0f;
    c->ai_pedal_brake = brake;
    /* The AI picks its gears itself: no automatic box and no clutch easing. */
    c->ease_timer = 0;
    gear_input(c, in, 0, brake, fx);
    cmd = in->steer < -1.0f ? -1.0f : (in->steer > 1.0f ? 1.0f : in->steer);
    c->steer = cmd * c->steer_lock;
    c->handbrake = 0;
    c->dmg.scrape_force = c->dmg.scrape_speed = 0;
    /* The engine cut by the controller: its speed 0, where the AI engine stays until a placement. */
    if (in->ai_engine_cut) {
        c->eng_omega = 0;
        c->rpm = 0;
    }
    memcpy(v0, c->vel, sizeof(c->vel));
    /* Sleep (spec_ai_physics 12): the call does nothing while the engine is stopped, the brake pedal at 1, no placement
       or collision correction since the last call, and the body's speed, spin, acceleration and angular acceleration
       (AITorqueStab included) all but nil (squares under 2.5e-7, 4e-8, 2.5e-5, 4e-6). */
    if (c->eng_omega == 0 && brake == 1.0f && !c->ai_wake && sim_dot3(c->vel, c->vel) < 2.5e-7f &&
        sim_dot3(c->avel, c->avel) < 4.0e-8f &&
        sim_dot3(c->ai_acc_l, c->ai_acc_l) < 2.5e-5f && sim_dot3(c->ai_alpha, c->ai_alpha) < 4.0e-6f)
        return;
    c->ai_wake = 0;
    ai_rates_now(c, &ar);
    /* Effective radius: a quarter of the way per 1/40 s tick toward the TBC radius, grown with spin by
       RadiusRPM, less half the tyre's deflection under its load. */
    ease = 1.0f - sim_powf(0.75f, dt * 40.0f);
    for (i = 0; i < 4; i++) {
        Wheel *w = &c->w[i];
        float target = w->roll_radius + c->tyre[i].radius_rpm * fabsf(w->omega) * 9.5492966f -
                       0.5f * w->load / ai_tyre_rate(c, i);
        w->ai_radius += ease * (target - w->ai_radius);
        if (w->ai_radius < 0.05f) w->ai_radius = 0.05f;
    }
    for (p = 0; p < passes; p++) {
        float h = dt / (float)passes;
        if (c->shift_timer > 0) {
            c->shift_timer -= h;
            if (c->shift_timer <= 0) c->gear = c->shift_target;
        }
        {
            /* The pass's pedal (+0x2934): at each pass the call's, held above the bottom of the limiter's band
               (+0x3180, the limit less the larger of half RevLimitLogic and 0.01) to the share of the band left above
               the engine's speed, (+0x3184 - speed) / (+0x3184 - +0x3180), speeds in rad/s, not under 0; the engine's
               torque reads it (0 with an empty tank), and so do the tank, the launch and the recorder (the last
               pass's). */
            float t = throttle;
            if (c->eng_omega > c->ai_lo_w) {
                float cut = (c->ai_top_w - c->eng_omega) / (c->ai_top_w - c->ai_lo_w);
                if (cut < 0) cut = 0;
                if (t > cut) t = cut;
            }
            c->ai_thr_fuel = c->fuel > 0 ? t : 0;
            step_ai(c, h, t, brake, &ar, wake, ground, wheel_ground);
        }
    }
    /* After the call's passes: 1 / their duration, for the next call's dampers. */
    for (i = 0; i < 4; i++) c->w[i].ai_xinv = (float)passes / dt;
}

/* The end of an AI call on the loaded car, after its passes (v0: the body's velocity before them). */
static void ai_call_end(Car *c, float dt, const float v0[3]) {
    int i;
    /* The tick of 1/40 s is 9 steps of the game's clock: the car's collision pass follows it (spec_annexes_physique 9.1). */
    c->coll_steps += COLL_STEPS;
    coll_pass(c);
    g_fx_ev.pass = 1;
    /* The bottom's requests of the call's passes join the events, their sides drawn now (spec_effets_restants 1.1, 1.2). */
    fx_ai_sides(c);
    for (i = 0; i < 2; i++) {
        g_fx_ev.aib_n[i] = c->fx_aib_n[i];
        g_fx_ev.aib_side[i] = c->fx_aib_side[i];
        memcpy(g_fx_ev.aib_v[i], c->fx_aib_v[i], sizeof(g_fx_ev.aib_v[i]));
        c->fx_aib_n[i] = 0;
    }
    car_accel_end(c, dt, v0);
    end_of_call(c, dt);
}

/* The call's commands as the module keeps them while it runs (g_brake_in, g_throttle_in: read by the collision pass's
   effects and the probes), clamped. */
static void ai_call_inputs(const PhysInput *in) {
    float throttle = in->throttle, brake = in->brake;
    if (throttle < 0) throttle = 0;
    if (throttle > 1.0f) throttle = 1.0f;
    if (brake < 0) brake = 0;
    if (brake > 1.0f) brake = 1.0f;
    g_brake_in = brake;
    g_throttle_in = throttle;
}

/* One AI call: dt is the AI tick (1/40 s) and passes its N passes. */
static void integrate_ai(const PhysInput *in, float dt, int passes) {
    Car *c = &g_car;
    float v0[3];
    fx_events_clear();
    if (!g_loaded) return;
    if (dt > 0.05f) dt = 0.05f;
    if (passes < 1) passes = 1;
    ai_call_inputs(in);
    ai_call_passes(c, in, dt, passes, g_ai_wake, 0, 0, &g_fx_ev, v0);
    ai_call_end(c, dt, v0);
}

void phys_step_ai(const PhysInput *in, float dt, int passes) {
    float brake = g_brake_in, throttle = g_throttle_in;
    if (passes > SUBSTEPS) passes = SUBSTEPS;
    if (g_car.ai_body) integrate_ai(in, dt, passes);
    else if (g_car.ai_full) {
        /* A car on the player's model (physics_ai_full.c): the player's steps, then its collision pass and the call's
           end. */
        float v0[3];
        ai_call_inputs(in);
        full_move(&g_car, in, dt, v0);
        full_call_end(&g_car, dt, v0);
    } else integrate(in, dt, passes, 1);
    /* The wake, the rivals and the waypoint given for this call are used up (phys_set_ai_wake, phys_set_rivals,
       phys_set_ai_track): a call without them (a car revving on its grid slot, a car being placed) meets no other car,
       and never the list given for another car, where it would meet itself. */
    memset(g_ai_wake, 0, sizeof(g_ai_wake));
    g_rival_n = 0;
    g_ai_trk.on = 0;
    g_brake_in = brake;
    g_throttle_in = throttle;
}

int phys_ai_ahead(void *buf, const PhysInput *in, float dt, int passes, const float wake[3], PhysGround ground,
                  PhysWheelGround wheel_ground, PhysAiAhead *out) {
    Car *c = buf;
    PhysFxEvents fx;
    memset(out, 0, sizeof(*out));
    /* Never a car on the player's model: its call does not go to a worker thread. */
    if (!c || !g_loaded || !c->ai_body || c->ai_full || !ground || !wheel_ground) return 0;
    if (passes > SUBSTEPS) passes = SUBSTEPS;
    if (dt > 0.05f) dt = 0.05f;
    if (passes < 1) passes = 1;
    fx.backfire = 0;
    ai_call_passes(c, in, dt, passes, wake, ground, wheel_ground, &fx, out->v0);
    out->backfire = fx.backfire;
    out->ok = 1;
    return 1;
}

/* The game's general pass (spec_contact 16.1): the loaded AI car's call without its collision pass, then the pass alone
   (the car as phys_step_ai_move or phys_ai_ahead left it, loaded by the caller). */
int phys_step_ai_move(const PhysInput *in, float dt, int passes, PhysAiAhead *out) {
    Car *c = &g_car;
    float brake = g_brake_in, throttle = g_throttle_in;
    PhysFxEvents fx;
    memset(out, 0, sizeof(*out));
    if (!g_loaded || (!c->ai_body && !c->ai_full)) return 0;
    if (passes > SUBSTEPS) passes = SUBSTEPS;
    if (dt > 0.05f) dt = 0.05f;
    if (passes < 1) passes = 1;
    fx.backfire = 0;
    ai_call_inputs(in);
    /* A car on the player's model (physics_ai_full.c): its steps at 360 Hz; its collision pass waits for phys_ai_pass. */
    if (c->ai_full) full_move(c, in, dt, out->v0);
    else ai_call_passes(c, in, dt, passes, g_ai_wake, 0, 0, &fx, out->v0);
    out->backfire = fx.backfire;
    out->ok = 1;
    memset(g_ai_wake, 0, sizeof(g_ai_wake));
    g_brake_in = brake;
    g_throttle_in = throttle;
    return 1;
}

void phys_ai_bottom_sides(void *buf) {
    fx_ai_sides(buf ? (Car *)buf : &g_car);
}

void phys_ai_pass(const PhysInput *in, float dt, const PhysAiAhead *ahead) {
    float brake = g_brake_in, throttle = g_throttle_in;
    fx_events_clear();
    if (dt > 0.05f) dt = 0.05f;
    ai_call_inputs(in);
    g_fx_ev.backfire = ahead->backfire;
    if (g_car.ai_full) full_call_end(&g_car, dt, ahead->v0);
    else ai_call_end(&g_car, dt, ahead->v0);
    memset(g_ai_wake, 0, sizeof(g_ai_wake));
    g_rival_n = 0;
    g_ai_trk.on = 0;
    g_brake_in = brake;
    g_throttle_in = throttle;
}

void phys_step_ai_after(const void *buf, const PhysInput *in, float dt, const PhysAiAhead *ahead) {
    float brake = g_brake_in, throttle = g_throttle_in;
    /* integrate_ai from its collision pass on: the car after its passes becomes the loaded one, the call's events are
       those its passes raised, then as phys_step_ai. */
    phys_state_load(buf);
    fx_events_clear();
    if (dt > 0.05f) dt = 0.05f;
    ai_call_inputs(in);
    g_fx_ev.backfire = ahead->backfire;
    ai_call_end(&g_car, dt, ahead->v0);
    memset(g_ai_wake, 0, sizeof(g_ai_wake));
    g_rival_n = 0;
    g_ai_trk.on = 0;
    g_brake_in = brake;
    g_throttle_in = throttle;
}

/* SPDX-License-Identifier: MPL-2.0 */
/* Copyright (c) 2026 retromodding90 and the Open-rFactor contributors */
/* The player's tyre (spec_pneu_joueur): its constants, its forces at each evaluation, its heat and pressure, and
   the tyres' wear (spec_reglages D). */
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

/* ---------- player's tyre (spec_pneu_joueur) ---------- */

const Curve *curve_of(int index) {
    return &D->curves[index >= 0 && index < D->curve_count ? index : 0];
}

/* Load sensitivity of one axis (spec_pneu_joueur 3.8), set at the mount: with (a, b, c) of LoadSensLat or LoadSensLong,
   a taken negative and b held to 0..1, the cubic p(F) = 1 + a F + c2 F^2 + c3 F^3 with p(c) = b and p'(c) = 0, read at
   min(F, c); 1 when c is 0. out: a, c2, c3, c. */
static void load_cubic_set(const preal ls[3], preal out[4]) {
    double a = -fabs((double)ls[0]), b = ls[1] < 0 ? 0 : ls[1] > PR(1.0) ? 1.0 : ls[1], c = ls[2];
    memset(out, 0, sizeof(preal) * 4);
    if (!(fabs(c) > 1e-9)) return;
    out[0] = (preal)a;
    out[1] = (preal)((3.0 * (b - 1.0) - 2.0 * a * c) / (c * c));
    out[2] = (preal)((a * c - 2.0 * (b - 1.0)) / (c * c * c));
    out[3] = (preal)c;
}

preal load_cubic(const preal co[4], preal fz) {
    preal x = fz < co[3] ? fz : co[3];
    return PR(1.0) + ((co[2] * x + co[1]) * x + co[0]) * x;
}

/* Peak slip of one axis (spec_pneu_joueur 3.5): with (a, b, c) of LatPeak or LongPeak, a half cosine from a at no load
   to b at the load c (both ends flat), b beyond; the load is Fz + SpeedEffects[1] V. out: (a + b) / 2, (a - b) / 2, c,
   and as the game keeps it 1 / c, the cosine's argument then (1 / c) F pi with the double pi; in float the port's pi /
   c and (pi / c) F, to the bit. A load c of 0 or less (the game's "Tire load factor should be positive") gives 0 there,
   as before. */
static void peak_set(const preal p[3], preal out[4]) {
    out[0] = PR(0.5) * ((preal)p[0] + p[1]);
    out[1] = PR(0.5) * ((preal)p[0] - p[1]);
    out[2] = p[2];
    out[3] = p[2] > 0 ? PL_FD(PR(3.14159265) / p[2], PR(1.0) / p[2]) : 0;
}

preal peak_at(const preal pk[4], preal f) {
    return f <= pk[2] ? pk[0] + pk[1] * PR_COS(PL_FD(pk[3] * f, pk[3] * f * PL_PI)) : pk[0] - pk[1];
}

/* Camber thrust shape (spec_pneu_joueur 3.10): odd in the camber g (rad, > 0 when the wheel's top leans right), sin((pi
   / 2) g / peak) up to the peak camber, then a half cosine from 1 at the peak to 0 at 90 degrees, 0 beyond; 90 degrees
   the game's double pi / 2. */
static preal camber_shape(const preal cam[5], preal g) {
    preal ag = PR_FABS(g), s;
    if (ag < cam[1]) return PR_SIN(cam[3] * g);
    if (ag >= PL_HALF_PI) return 0;
    s = PR(0.5) * (PR(1.0) + PR_COS((ag - cam[1]) * cam[4]));
    return g > 0 ? s : -s;
}

/* The wheel's tyre constants from its TBC block (spec_pneu_joueur 2), each time the setup copies the blocks: load
   cubics, peaks, camber thrust, K, heating and the rim's radius. K = 1 / ((C + C + C + C) 2500), C the lateral curve
   at the slip 1e-4 for a peak of 1: the inverse of the curve's initial slope; it scales g, u, the sliding heat and the
   wear. Heating: H0 m and H1 m K, m the track's FrontTireHeatMult / RearTireHeatMult / TireHeatMult. Rim: Rim[0], else
   Radius / 2. */
void tyre_consts(Car *c, int i) {
    Wheel *w = &c->w[i];
    const Tyre *ty = &c->tyre[i];
    /* The peak camber in radians as the TBC's reader turns it (x 0.017453292519943295); the camber's constants with the
       game's double pi / 2, 2 / pi and pi, pi / (pi / 2 - peak) worked out whatever the peak (the port held it to 0
       within 1e-6 of 90 degrees: in float, as before; beyond the peak the shape uses it only under 90 degrees). */
    preal gp = ty->pl_camber[0] * PL_DEG, m = g_heat_mult[i < 2 ? 0 : 1], cc;
    load_cubic_set(ty->pl_lat_sens, w->ls[0]);
    load_cubic_set(ty->pl_long_sens, w->ls[1]);
    peak_set(ty->pl_lat_peak, w->pk[0]);
    peak_set(ty->pl_long_peak, w->pk[1]);
    /* The game writes "Tire optimum camber angle should be less than 90 degrees" to its trace and goes on. */
    if (gp >= PL_HALF_PI) load_note("Tire optimum camber angle should be less than 90 degrees");
    w->cam[0] = ty->pl_camber[1];
    w->cam[1] = gp;
    w->cam[2] = ty->pl_camber[2] * PL_TWO_OVER_PI;
    w->cam[3] = gp > 0 ? PL_HALF_PI / gp : 0;
    w->cam[4] = PL_FD(PR(1.5707963) - gp > PR(1e-6) ? PR(3.14159265) / (PR(1.5707963) - gp) : 0, PL_PI / (PL_HALF_PI - gp));
    cc = slip_curve_pl(curve_of(ty->lat_curve), PR(1e-4), PR(1.0));
    w->wear_k = cc > 0 ? PR(1.0) / ((cc + cc + cc + cc) * PR(2500.0)) : 0;
    w->heat[0] = ty->pl_heating[0] * m;
    w->heat[1] = ty->pl_heating[1] * m * w->wear_k;
    w->rim_r = ty->pl_rim[0] > 0 ? ty->pl_rim[0] : PR(0.5) * ty->pl_radius;
}

/* Pressure over carcass temperature (kPa per K): P0 / T_start, set at the mount; a burst tyre's is
   min(P0 / 4, 10 kPa) / T_start (spec_pneu_joueur 4.6). */
double tyre_ratio(const Car *c, int i) {
    const Wheel *w = &c->w[i];
    double p = c->dmg.flat[i] ? sim_fmin(0.25 * w->p0, 10.0) : w->p0;
    return w->t_dep > 0 ? p / w->t_dep : 0;
}

/* Vertical rate from the pressure: SpringBase (x 0.18 once burst) + SpringkPa P (spec_pneu_joueur 4.5). */
preal tyre_rate_at(const Car *c, int i, preal p) {
    const Tyre *ty = &c->tyre[i];
    return ty->pl_spring_base * (c->dmg.flat[i] ? PR(0.18) : PR(1.0)) + ty->pl_spring_kpa * p;
}

/* Brake Help's wet / dry ratio of the car (spec_annexes_physique 6.6), set at each mount; the game's formula is not
   understood (spec_aides uncertainty 2: "the maximum over the compound's table, against the mounted compound's wet and
   dry grips"). The port's reading: the largest over the four wheel records of the mounted compounds of
   WetLatLong / DryLatLong, lateral and longitudinal averaged. */
void wet_ratio_set(Car *c) {
    preal r = 0;
    int k;
    for (k = 0; k < 4; k++) {
        const Tyre *t = &c->tyre[k];
        preal q = PR(0.5) * ((t->pl_grip_lat > 0 ? t->pl_wet_lat / t->pl_grip_lat : PR(1.0)) +
                             (t->pl_grip_long > 0 ? t->pl_wet_long / t->pl_grip_long : PR(1.0)));
        if (q > r) r = q;
    }
    c->wet_ratio = r;
}

/* A fresh tyre (the mount, or the car placed): tread zones and carcass at the start temperature, the garage pressure
   P0 read now, P = P0 and its rate (spec_pneu_joueur 2), and the car's wet / dry ratio. An AI car keeps the rate the
   setup gave it. */
void tyre_fresh(Car *c, int i) {
    Wheel *w = &c->w[i];
    const Tyre *ty = &c->tyre[i];
    double t0 = (double)ty->pl_start_temp + PL_KELVIN;
    w->tz[0] = w->tz[1] = w->tz[2] = w->tc = t0;
    w->p0 = w->pl_cold_press;
    w->t_dep = (preal)t0;
    w->tread_temp = w->air_temp = ty->pl_start_temp;
    w->pressure = c->dmg.flat[i] ? (preal)(tyre_ratio(c, i) * t0) : w->pl_cold_press;
    if (!c->ai_body) tyre_rate_set(w, tyre_rate_at(c, i, w->pressure));
    wet_ratio_set(c);
}

/* The tyre's growth with its spin: RadiusRPM (m per rpm) x |omega|. */
preal tyre_growth(const Tyre *ty, preal omega) {
    return ty->pl_radius_rpm * PR_RAD_RPM * PR_FABS(omega);
}

/* sx: slip along the tyre's forward axis (> 0 when the contact slides forward, braking), sy along its right axis, both
   already over max(V, MinSpeed); fz the load, v the hub's plane speed, uf its forward speed (it picks the braking or the
   traction curve), gamma the camber (rad, > 0 when the top leans right), mus the ground's grip, phi the wheel's grip.
   - lam = |sx| / (|sx| + |sy|) blends lateral and longitudinal: peak slip, curve and grip;
   - the longitudinal curve is the braking one when uf and sx have the same sign, the traction one otherwise; under
     1 m/s of hub speed both, blended continuously (half each at rest);
   - Fmax = mu mus phi Fz, mu the load cubic times the dry grip (x 0.7 once burst), x S0 / (S0 + V) when S0 > 0;
   - g = min(1, K F^ sp / |s|), u = K F^ (sp (1 - h1) + h0 h1) / |s| (HeatBasePeak h0, h1); both 0 at |s| = 0;
   - camber: a thrust CamberLatLong[1] Fmax g shape(gamma) toward the side the top leans, and the longitudinal force
     x (1 - |gamma| C2 2 / pi); no grip gain. */
void tyre_eval(const Car *c, int i, preal sx, preal sy, preal fz, preal v, preal uf, preal gamma, preal mus, preal phi,
               TyreOut *o) {
    const Wheel *w = &c->w[i];
    const Tyre *ty = &c->tyre[i];
    const Curve *cl = curve_of(ty->lat_curve), *cb = curve_of(ty->brake_curve), *ct = curve_of(ty->long_curve);
    preal s = PR_SQRT(sx * sx + sy * sy), ax = PR_FABS(sx), ay = PR_FABS(sy), lam = s > 0 ? ax / (ax + ay) : 0;
    preal fp = fz + ty->pl_speed_equiv * v, spt = peak_at(w->pk[0], fp), spl = peak_at(w->pk[1], fp);
    preal sp = spt + lam * (spl - spt), au = PR_FABS(uf), sec = c->dmg.flat[i] ? PR(0.7) : PR(1.0);
    preal ft = slip_curve_pl(cl, s, sp), fl, fh, mut, mul, loss, k = w->wear_k;
    int braking = uf * sx > 0;
    if (au >= PR(1.0)) {
        fl = slip_curve_pl(braking ? cb : ct, s, sp);
    } else {
        preal fb = slip_curve_pl(cb, s, sp), ftr = slip_curve_pl(ct, s, sp);
        fl = fb + (ftr - fb) * (braking ? PR(0.5) * (PR(1.0) - au) : PR(0.5) * (PR(1.0) + au));
    }
    fh = ft + lam * (fl - ft);
    if (g_slick && w->wet > 0 && ty->slick && slick_ground(w->terrain)) {
        /* ~Slicks In The Wet: the slick's wet grip at its speed (slick_wet), blended in by the wetness as the game's */
        float wl, wg;
        slick_wet(ty, (float)v, &wl, &wg);
        mut = load_cubic(w->ls[0], fz) * (ty->pl_grip_lat * sec - w->wet * (ty->pl_grip_lat - (preal)wl));
        mul = load_cubic(w->ls[1], fz) * (ty->pl_grip_long * sec - w->wet * (ty->pl_grip_long - (preal)wg));
    } else {
        mut = load_cubic(w->ls[0], fz) * (ty->pl_grip_lat * sec - w->wet * (ty->pl_grip_lat - ty->pl_wet_lat));
        mul = load_cubic(w->ls[1], fz) * (ty->pl_grip_long * sec - w->wet * (ty->pl_grip_long - ty->pl_wet_long));
    }
    o->mu = mut + lam * (mul - mut);
    o->fmax = o->mu * mus * phi * fz;
    if (ty->pl_speed_half > 0) o->fmax *= ty->pl_speed_half / (ty->pl_speed_half + v);
    o->s = s;
    o->sp = sp;
    o->lam = lam;
    o->ft = ft;
    o->fl = fl;
    o->fh = fh;
    loss = PR(1.0) - PR_FABS(gamma) * w->cam[2];
    if (s > 0) {
        preal q = fh * o->fmax / s;
        o->g = PR_FMIN(PR(1.0), k * fh * sp / s);
        o->u = k * fh * (sp * (PR(1.0) - ty->pl_heat_base_peak[1]) + ty->pl_heat_base_peak[0] * ty->pl_heat_base_peak[1]) / s;
        o->fx = -sx * q;
        o->fy = -sy * q;
    } else {
        o->g = o->u = o->fx = o->fy = 0;
    }
    o->fy += w->cam[0] * o->fmax * o->g * camber_shape(w->cam, gamma);
    o->fx *= loss;
}

/* A tyre without load: no force, g = u = 0, deflection 0, ground grip 1, the anchor forgotten (spec_pneu_joueur 3.1). */
void tyre_idle(Wheel *w) {
    w->grip_used = 0;
    w->tyre_use = 0;
    w->fmax = 0;
    w->vc = 0;
    w->lat_force = 0;
    w->t_fz = w->t_d = w->t_u = 0;
    w->t_mus = PR(1.0);
    w->pa_on = 0;
}

/* ---------- tyre wear (spec_reglages D) ---------- */

/* Grip of the wear curve at tread W (1 new, 0 worn): linear between the 17 points, point n at W = 1 - n/16. */
float wear_grip_at(const Tyre *ty, float wear) {
    float x = 16.0f * (1.0f - (wear < 0 ? 0 : wear > 1.0f ? 1.0f : wear));
    int n = (int)x;
    if (n >= 16) return ty->wear_curve[16];
    return ty->wear_curve[n] + (x - (float)n) * (ty->wear_curve[n + 1] - ty->wear_curve[n]);
}

/* The same for the player's tyre, on its curve read in double (pl_wear_curve): in float wear_grip_at to the bit. */
static preal wear_grip_pl(const Tyre *ty, preal wear) {
    preal x = PR(16.0) * (PR(1.0) - (wear < 0 ? 0 : wear > PR(1.0) ? PR(1.0) : wear));
    int n = (int)x;
    if (n >= 16) return ty->pl_wear_curve[16];
    return ty->pl_wear_curve[n] + (x - (preal)n) * (ty->pl_wear_curve[n + 1] - ty->pl_wear_curve[n]);
}

/* Mounting tyres (the wheels of mask; spec_pneu_joueur 2, spec_reglages D.2): tread new, curve grip 1, no burst, the
   tyre fresh (start temperature, the garage pressure read now). R = M_t x PlayerTireWear x 3.2 WearRate x K (K from
   tyre_consts), where M_t is the Tire Wear Multiplier read now (0 = off, n = n times): a change of the option counts
   from the next tyres. The wheel's grip Phi is not reset (it follows from the next step). */
void tyre_mount(Car *c, int mask) {
    float mt = settings_value("Tire Wear Multiplier", 1.0f);
    int i;
    if (mt < 0) mt = 0;
    for (i = 0; i < 4; i++) {
        Wheel *w = &c->w[i];
        const Tyre *ty = &c->tyre[i];
        if (!(mask & (1 << i))) continue;
        w->wear = 1.0f;
        w->wear_acc = 1.0;
        w->wear_grip = 1.0f;
        w->wear_r = mt * g_track_tire_wear * ty->pl_wear_rate * w->wear_k;
        c->dmg.flat[i] = 0;
        tyre_fresh(c, i);
        /* The AI tyre (spec_ia_pneus 3.1, 3.3): AIWear x AITireWear, cold (warm-up 0) and its cold grip
           1 - 0.5 [GripTempPress[0] (Topt - Tstart) / (Topt + 273.16)]^2; the grip factor stays 1 until the next
           once-a-second update. */
        w->ai_wear_r = ty->ai_wear * g_ai_tire_wear;
        w->ai_theta = 0;
        {
            float g = ty->opt_temp > -273.0f ? ty->grip_tp[0] * (ty->opt_temp - ty->start_temp) / (ty->opt_temp + 273.16f) : 0;
            w->ai_theta0 = 1.0f - 0.5f * g * g;
        }
        w->ai_gf = 1.0f;
        w->ai_wet = 0;
    }
}

/* Once a second for an AI car (spec_ia_pneus 3.1 to 3.4), from the last pass of its last tick (samples, no
   integration): above 1 m/s, each loaded tyre loses dt f Fz AIWear AITireWear M_t Wear (f = 1 - 0.2325 x the sum of
   the four grip fractions, a wheel in the air counting 0; M_t the Tire Wear Multiplier read now; Wear the TDF
   material's); the tread never bursts. The warm-up climbs toward 1.01 by 6.6e-6 Fz u dt (u the tyre's demand),
   held at 1, never cooling. The grip factor is then warm-up x wear curve x the track's AI grip, AIDryGrip to AIWetGrip
   by the wetness on the path w_on (spec_annexes_physique 6.6: the AI does not see the lateral table). */
void phys_ai_line_wet(float w) {
    g_ai_wline = w;
}

void phys_ai_second(float dt) {
    Car *c = &g_car;
    float v2 = sim_dot3(c->vel, c->vel), f,
          mt = (float)(int)settings_value("Tire Wear Multiplier", 1.0f), wet = g_wx.wet_on;
    /* ~Dry Line: the wetness its wheels met over its last lap's length (ai.c), in place of the whole path's */
    if (g_ai_wline >= 0.0f) wet = g_ai_wline;
    int i;
    /* ~AI Player Physics: a car on the player's model keeps only the wetness its controller plans with (pl_phi, by the
       AI's rule above); its fuel, wear and grip are the player's (after_pass) */
    if (c->ai_full) {
        for (i = 0; i < 4; i++) c->w[i].ai_wet = wet;
    }
    if (!c->ai_body) return;
    /* The fuel first: the tank loses dt x the engine's speed (rad/s) x FuelConsumption x the Fuel Consumption
       Multiplier x the pedal of the last pass (ai_thr_fuel) x (1 + the boost's step x BoostEffects[1]) x (1 + the
       intake's speed x RamEffects[2]); ai.c scales the loss by AI Fuel Mult, the track's AIFuelMult and the
       calibration. Nothing at idle with the pedal up, one sample a second (the real game's tank drops in steps of a
       second, each the throttle and rpm of its tick times 3.1e-5 for the BMW F1 2007). Then the mass. */
    if (c->fuel > 0) {
        c->fuel -= dt * (1.0f + c->boost_step * c->boost_effects[1]) * (1.0f + c->ram_speed * c->ram_effects[2]) * fabsf(c->eng_omega) *
                   c->fuel_use * c->fuel_mult * c->ai_thr_fuel;
        if (c->fuel < 0) c->fuel = 0;
        c->mass = c->body_mass + c->ballast + c->fuel * FUEL_DENSITY;
    }
    if (mt < 0) mt = 0;
    if (v2 > 1.0f) {
        f = 1.0f;
        for (i = 0; i < 4; i++) f -= 0.2325f * c->w[i].grip_used;
        for (i = 0; i < 4; i++) {
            Wheel *w = &c->w[i];
            float dw;
            if (!(w->load > 0)) continue;
            dw = dt * f * w->load * w->ai_wear_r * mt * (w->terrain ? w->terrain->wear : 1.0f);
            w->wear -= dw;
            if (w->wear < 0) w->wear = 0;
            w->wear_grip = wear_grip_at(&c->tyre[i], w->wear);
        }
    }
    for (i = 0; i < 4; i++) {
        Wheel *w = &c->w[i];
        const Tyre *ty = &c->tyre[i];
        float warm = 1.0f, dsum = ty->grip_lat + ty->grip_long, mix = 1.0f;
        if (w->ai_theta < 1.0f) {
            w->ai_theta += (1.01f - w->ai_theta) * 6.6e-6f * (w->load > 0 ? w->load : 0) * w->tyre_use * dt;
            if (w->ai_theta > 1.0f) w->ai_theta = 1.0f;
            warm = w->ai_theta0 + (1.0f - w->ai_theta0) * w->ai_theta;
        }
        /* The tyre's dry to wet grip D + (H - D) w (spec_ia_pneus 3.4, H and D the means of WetLatLong and DryLatLong
           times AIGripMult): the AI tyre takes D (ai_tyre, ai_phi), so the factor carries (D + (H - D) w) / D. */
        if (wet > 0 && dsum > 1e-6f) mix = (dsum + (ty->wet_lat + ty->wet_long - dsum) * wet) / dsum;
        w->ai_gf = warm * w->wear_grip * mix * (g_ai_dry_grip + (g_ai_wet_grip - g_ai_dry_grip) * wet);
        w->ai_wet = wet;
    }
}

/* The port's note of what changed an AI car's mechanical state (PhysMechWhy, test word mechlog): the rule that set it,
   and for an impact the record's impulse, its surface (its sound's terrain, TERRAIN_SOUND_CAR for another car; -1 for
   no impact) and its point in the car's axes. Written on the car itself, read by the journal only. */
void mech_why(Car *c, int why, float j, const float at[3], int surf) {
    memset(&c->ai_why, 0, sizeof(c->ai_why));
    c->ai_why.why = why;
    c->ai_why.state = c->ai_mech;
    c->ai_why.j = j;
    c->ai_why.surf = surf;
    if (at) memcpy(c->ai_why.at, at, sizeof(c->ai_why.at));
}

void phys_ai_failures(float dt, int run) {
    Car *c = &g_car;
    float v = sqrtf(sim_dot3(c->vel, c->vel)), brake = c->ai_pedal_brake;
    int k;
    if (!c->ai_body || !run) return;
    if (c->ai_fail[0] > 0) {
        /* The boost's and the ram's wear, whatever its sign. */
        c->ai_fail[0] -= dt * (c->boost_step * c->boost_effects[2] + c->ram_speed * c->ram_effects[3]);
        if (!(c->ai_fail[0] > 0)) c->ai_fail[0] = 1.0e-7f;
    }
    for (k = 0; k < 4; k++) {
        static const int why[4] = {1, 5, 2, 4};
        float was = c->ai_fail[k];
        int later;
        if (was < 0 || was >= FLT_MAX) continue;
        c->ai_fail[k] = was - dt;
        if (c->ai_fail[k] >= 0) continue;
        if (!c->dnf_reason) c->dnf_reason = why[k];
        later = k == 1 ? (v < 10.0f || !(brake > 0)) : k == 3 ? v < 10.0f : 0.5f * c->rev_limit > c->rpm;
        if (later) {
            c->ai_fail[k] = k == 0 && was == FLT_MIN ? FLT_MIN : 0;
            continue;
        }
        if (k == 0) {
            int empty = c->life_fx[0] == 0 && c->life_fx[1] == 0 && c->life_fx[2] == 0;
            float u = tab_u();
            if (empty && u < 0.5f) {
                float t = u < 0.3f ? 1000.0f * u : u < 0.4f ? 450.0f * (u - 0.3f) : 50.0f * (u - 0.4f);
                c->ai_eng_cut = 0.1f;
                c->life_fx[u < 0.3f ? 0 : u < 0.4f ? 1 : 2] = 0.4f * tab_nu() - 0.1f;
                if (failure_rate() == 3) t = sim_fminf(t, 60.0f);
                c->ai_fail[0] = t;
            } else {
                if (empty) {
                    float u2 = tab_u();
                    if (u2 < 0.4f) c->life_fx[0] = 1.0f;
                    else if (u2 < 0.65f) c->life_fx[1] = 1.0f;
                    else if (u2 < 0.9f) c->life_fx[2] = 1.0f;
                }
                life_effects(c->life_fx);
                c->ai_eng_cut = 1.0f;
                c->dmg.engine_dead = 1;
                c->ai_mech = 2;
                mech_why(c, PHYS_MECH_ENGINE, 0, 0, -1);
            }
        } else if (k == 1) {
            int a = tab_nu() <= 0.6f ? 0 : 2;
            c->w[a].ai_brake /= 32.0f;
            c->w[a + 1].ai_brake /= 32.0f;
            c->ai_mech = 2;
            mech_why(c, PHYS_MECH_BRAKES, 0, 0, -1);
        } else if (k == 2) {
            c->ai_box_stuck = 1;
            if (c->ai_mech == 0) {
                c->ai_mech = 1;
                mech_why(c, PHYS_MECH_GEARBOX, 0, 0, -1);
            }
        } else {
            c->dmg.ai_rh[(int)(tab_u() * 4.0f) & 3] += 0.05f;
            c->ai_mech = 2;
            mech_why(c, PHYS_MECH_SUSPENSION, 0, 0, -1);
        }
    }
}

/* AI tyre state of the loaded car: tread, wear grip, warm-up and AIPitThreshold of each wheel (LF RF LR RR). */
void phys_ai_tyres(float wear[4], float grip[4], float warm[4], float pit[4]) {
    int i;
    for (i = 0; i < 4; i++) {
        const Wheel *w = &g_car.w[i];
        if (wear) wear[i] = w->wear;
        if (grip) grip[i] = w->wear_grip;
        if (warm) warm[i] = w->ai_theta;
        if (pit) pit[i] = g_car.tyre[i].ai_pit;
    }
}

/* The player's tyre after each step of h = 1/360 s (spec_pneu_joueur 4, spec_reglages D.3), from the step's evaluation
   (load Fz, deflection d, demand u, camber, ground grip mus) and the wheel's spin and 3D hub speed v3 at the step's end:
   - heat: rolling |omega| H0 m d (d > 0), sliding sigma Fz mus^2 H1 m K (Fz > 0), sigma = 1 - sqrt(min(u, 1));
   - zone weights (1.5 + p / 2 - c) / 3, (1.5 - p) / 3, (1.5 + p / 2 + c) / 3: c = camber / HeatDistrib[0] and
     p = (Popt(Fz) - P) / HeatDistrib[1], each held to +-1 (0 when the key is 0);
   - zones 1, 2, 3 in turn, from their value before: heat x weight; conduction to the track (in contact) x weight;
     convection to the air (|v3| Transfer[2] + Transfer[1]); then the exchange with the carcass (its value at the start),
     the carcass held to 273.16 .. 546.32 K; air and track from the session's weather; conduction and convection x
     (1 + h + w), h the rain and w the wheel's wetness (spec_annexes_physique 6.6);
   - pressure P = (P0 / T_start) T_carcass and the vertical rate SpringBase + SpringkPa P, for the next step;
   - wear dW = h R (Tm / Topt)^2 (4 + |c| + |p|) / 6 sigma Fz mus^2 M (Tm the zones' mean, M the material's Wear): at 0
     the tyre bursts; so does one past Topt (1 + 1 / GripTempPress[1]); then the wear curve's grip WG;
   - Phi = (1 - g^2 / 2) WG, g = min(1, GripTempPress[0 or 1] |Tm - Topt| / Topt + GripTempPress[2] |P - Popt| / Popt),
     the wheel's grip in Fmax from the next step. A burst tyre (wear, overheating or an impact) has the game's burst
     effects from then on (tyre_ratio, tyre_rate_at, tyre_eval). */
void tyre_after(Car *c, int i, preal h, preal v3) {
    Wheel *w = &c->w[i];
    const Tyre *ty = &c->tyre[i];
    const double tair = (double)g_ambient_air + KELVIN, ttrack = tair + g_track_temp_off;
    double fz = w->t_fz > 0 ? w->t_fz : 0, d = w->t_d, mus2 = (double)w->t_mus * w->t_mus;
    double sigma = 1.0 - sqrt(w->t_u > PR(1.0) ? 1.0 : w->t_u > 0 ? (double)w->t_u : 0);
    double topt = (double)ty->pl_opt_temp + PL_KELVIN, inv = ty->pl_opt_temp > 0 ? 1.0 / topt : 0;
    double popt = (double)ty->pl_opt_press[1] * fz + ty->pl_opt_press[0];
    double cc = ty->pl_heat_distrib[0] > 0 ? sim_fmax(-1.0, sim_fmin(1.0, w->gamma / ty->pl_heat_distrib[0])) : 0;
    double pp = ty->pl_heat_distrib[1] > 0 ? sim_fmax(-1.0, sim_fmin(1.0, (popt - w->pressure) / ty->pl_heat_distrib[1])) : 0;
    double wz[3], heat, phx = 1.0 + g_wx.rain + w->wet, kap, air, tc0 = w->tc, tm, gphi, p;
    preal wg;
    int k;
    heat = (d > 0 ? fabs((double)w->pl_omega) * w->heat[0] * d : 0) + sigma * fz * mus2 * w->heat[1];
    wz[0] = (1.5 + 0.5 * pp - cc) / 3.0;
    wz[1] = (1.5 - pp) / 3.0;
    wz[2] = (1.5 + 0.5 * pp + cc) / 3.0;
    kap = ((double)v3 * ty->pl_transfer[2] + ty->pl_transfer[1]) * phx * h;
    air = (double)ty->pl_air_tread * h;
    for (k = 0; k < 3; k++) {
        double t0 = w->tz[k], q = (tc0 - t0) * air;
        w->tz[k] += wz[k] * h * heat;
        if (d > 0) w->tz[k] += wz[k] * h * (ttrack - t0) * phx * ty->pl_transfer[0];
        w->tz[k] += (tair - t0) * kap + q;
        w->tc -= q;
    }
    w->tc = sim_fmin(sim_fmax(w->tc, KELVIN), 2.0 * KELVIN);
    p = tyre_ratio(c, i) * w->tc;
    w->pressure = (preal)p;
    tyre_rate_set(w, tyre_rate_at(c, i, w->pressure));
    tm = (w->tz[0] + w->tz[1] + w->tz[2]) / 3.0;
    /* The tread is kept in double; a value written from outside (pit wear, phys_set_tyre_wear) takes over. */
    if ((preal)w->wear_acc != w->wear) w->wear_acc = w->wear;
    if (w->wear_acc > 0) {
        w->wear_acc -= h * w->wear_r * (tm * inv) * (tm * inv) * (4.0 + fabs(cc) + fabs(pp)) / 6.0 * sigma * fz * mus2 *
                       (w->terrain ? w->terrain->wear : PR(1.0));
        if (w->wear_acc <= 0) {
            w->wear_acc = 0;
            c->dmg.flat[i] = 1;
        }
        w->wear = (preal)w->wear_acc;
    }
    /* The wear curve's grip at the tread, as the player's (in double the tread kept in double, wear_acc). */
#if PR_FLOAT
    wg = wear_grip_pl(ty, w->wear);
#else
    wg = wear_grip_pl(ty, w->wear_acc);
#endif
    w->wear_grip = (float)wg;
    if (ty->pl_grip_tp[1] > 0 && tm > topt * (1.0 + 1.0 / ty->pl_grip_tp[1])) c->dmg.flat[i] = 1;
    gphi = (tm >= topt ? (tm - topt) * ty->pl_grip_tp[1] : (topt - tm) * ty->pl_grip_tp[0]) * inv;
    if (popt != 0) gphi += ty->pl_grip_tp[2] * fabs(p - popt) / popt;
    if (gphi > 1.0) gphi = 1.0;
    w->phi = (preal)((1.0 - 0.5 * gphi * gphi) * wg);
    w->tread_temp = (preal)(tm - KELVIN);
    w->air_temp = (preal)(w->tc - KELVIN);
}

void phys_tyre_wear(float wear[4], float grip[4]) {
    int i;
    for (i = 0; i < 4; i++) {
        if (wear) wear[i] = g_car.w[i].wear;
        if (grip) grip[i] = g_car.w[i].wear_grip;
    }
}

float phys_tyre_ai_wear(int wheel) {
    return wheel >= 0 && wheel < 4 ? g_car.tyre[wheel].ai_wear : 0;
}

float phys_tyre_wear_grip(int wheel, float wear) {
    return wheel >= 0 && wheel < 4 ? wear_grip_at(&g_car.tyre[wheel], wear) : 1.0f;
}

void phys_set_tyre_wear(int wheel, float wear) {
    if (wheel < 0 || wheel >= 4) return;
    g_car.w[wheel].wear = wear < 0 ? 0 : wear > 1.0f ? 1.0f : wear;
    g_car.w[wheel].wear_grip = wear_grip_at(&g_car.tyre[wheel], g_car.w[wheel].wear);
}

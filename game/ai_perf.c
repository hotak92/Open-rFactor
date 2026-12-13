/* SPDX-License-Identifier: MPL-2.0 */
/* Copyright (c) 2026 retromodding90 and the Open-rFactor contributors */
/* The AI's vehicle values and performance tables (spec_ai_perf): the corner speeds, the decelerations and
   accelerations, the tables' build, the driver's strength and the parameters' load. */
#include "ai.h"

#include "apps.h"
#include "common.h"
#include "fsutil.h"
#include "gamerand.h"
#include "garage.h"
#include "loadbar.h"
#include "objects.h"
#include "particles.h"
#include "physics.h"
#include "plat.h"
#include "port.h"
#include "prof.h"
#include "results.h"
#include "rfm.h"
#include "scalar.h"
#include "settings.h"
#include "simthread.h"
#include "spin.h"
#include "track.h"
#include "vehrefs.h"
#include "vfx.h"
#include "water.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "simmath.h" /* last: the C library's transcendental functions are poisoned after it */

/* The simulation's evaluation at 53 bits on the PC, its exact and transcendental functions on the value as evaluated
   (simeval.h, PORT_AI_FLOAT_EVAL). */
#include "simeval.h"
#include "simvec.h"

#include "ai_internal.h"

void av_set(AiVeh *v) {
    AV = v;
    PT = &v->perf;
}

void veh_defaults(AiVeh *v) {
    memset(v, 0, sizeof(*v));
    v->corner_use = 1.0f;
    v->brake_use = 1.0f;
    v->fuel_rand = 2.0f;
    v->fuel_conc = 1.0f;
    v->tire4 = 5.5f;
    v->tire_rand = 2.0f;
    v->tire_conc = 1.0f;
    v->rp = 500.0f;
    v->rt = 60.0f;
    v->burn = 1.0f;
    v->len = 4.5f;
    v->wid = 1.8f;
    v->brake_power = 0.98f;
    v->brake_grip = 0.9725f;
    v->vmin = 10.0f;
}

AiVeh *veh_of(const Bot *b) {
    int v = b ? b->veh : 0;
    if (v < 0 || v >= AI_VEH_MAX || !g_veh[v] || !g_veh[v]->on) v = 0;
    return g_veh[v];
}

/* An AI car's place, world: the position of its 40 Hz object (+0x2898), its CG, from its pose. The readers of a car's
   place take it: the lap distances (the order, the files, the safety car, the flags), the blue flag's radius, the
   steward's and the incidents' latitude. */
void bot_point(const Bot *b, float out[3]) {
    const float *l = veh_of(b)->cg;
    int k;
    for (k = 0; k < 3; k++) out[k] = b->pos[k] + b->rot[k] * l[0] + b->rot[3 + k] * l[1] + b->rot[6 + k] * l[2];
}

/* The car's vehicle becomes the current one (for the helpers that read AV), with the car's tables, and is returned. */
AiVeh *veh_sel(const Bot *b) {
    AV = veh_of(b);
    PT = (b && b->perf.ok) ? (PerfT *)&b->perf : &AV->perf;
    return AV;
}
float g_pl_ep;         /* the player's expected speed */
float g_pl_vprev[3];   /* the player's velocity at the last tick */
float g_pl_gacc[3];    /* the player's acceleration of the last tick (velocity change / dt), world */
float g_pl_tok;        /* last clock the player was over 0.8 of their expected speed (or 40 m/s) */
/* The corner speed's geometry of each waypoint (spec_ai_physics 15), per line s (0 the dry line's point E, 1 the
   inside, 2 the outside): the lateral curvature (port sign: toward +latitude; the game counts it the other way), the
   vertical curvature (a crest > 0) and gravity in the point's frame (across, port sign; along the ground's normal;
   along the line, > 0 on a climb); the AI grip of the ground under the point (0.65 Dry + 0.35 of its material), one
   field for the three lines; the ground triangle the point's probes found last (the hint of its next probe). Kept while
   the AIW is loaded, like the game's waypoint fields: the line adjustment and the builds of the speed profiles rewrite
   them, the wet line does not. g_grip_pl: the player's tyre's ground under the point (ground_grip), its material's
   DRY and WET (1 and 1 without one), for the tables built on the player's tyre (PerfT.pl). */
float *g_kap[3], *g_kv[3], *g_glat[3], *g_gn[3], *g_glong[3], *g_grip, *g_grip_pl[2];
int *g_ctri;
unsigned g_curv_serial;
int g_curv_n;
/* The game's lap estimate exists (AIW +0x1B8 > 0, set by the first build after the AIW was read): a build then does the
   dry line's point only. */
int g_lap_known;
float *g_len3;
/* The racing line's turning radius at each point, the game's third pass (its +0x108; spec_ai_physics 13): made when the
   AIW is read and by the wet line's passes, not by the builds. */
float *g_rad;
/* Port: a stamp per waypoint, new each time its geometry changes (the corner speed cache's key); the clock never goes
   back, so a stamp is never seen twice. */
unsigned *g_geo_stamp, g_geo_clock, g_perf_ver;
int g_geo_n;

/* rFactor's table read (and the same code inline in the AI's table builder; spec_ai_physics 35): s = scale x, the
   segment k the game's conversion of s - 0.5 to an integer (the x87's integer store, to the nearest, ties to even),
   that is the segment that holds s; at most 13, the last one extrapolating without bound; below 0 the first value. */
static float tab_read(const float *t, float scale, float x) {
    float s = scale * x;
    int k = (int)lrintf(s - 0.5f);
    if (k < 0) return t[0];
    if (k >= 14) k = 13;
    return t[k] + (s - (float)k) * (t[k + 1] - t[k]);
}

static void env_now(WalkEnv *e);

static float e_dec_read(const WalkEnv *E, float v) {
    float s = v / 3.0f;
    int k;
    if (!(s > 0)) return E->pt->dec[0];
    k = (int)s;
    if (k >= 31) return E->pt->dec[31];
    return E->pt->dec[k] + (s - (float)k) * (E->pt->dec[k + 1] - E->pt->dec[k]);
}

static float geo_gn(int i, int s) { return i >= 0 && i < g_curv_n ? g_gn[s][i] : -9.81f; }
static float geo_kv(int i, int s) { return i >= 0 && i < g_curv_n ? g_kv[s][i] : 0; }
static float geo_glat(int i, int s) { return i >= 0 && i < g_curv_n ? g_glat[s][i] : 0; }
static float geo_glong(int i) { return i >= 0 && i < g_curv_n ? g_glong[0][i] : 0; }
/* The ground's grip at waypoint i for tables pt: the AI tyre's, or on the player's tyre its DRY - w (DRY - WET), w the
   wetness its tables were built with. */
static float geo_grip(const PerfT *pt, int i) {
    if (i < 0 || i >= g_curv_n) return 1.0f;
    if (!pt->pl) return g_grip[i];
    return g_grip_pl[0][i] - pt->sw_w * (g_grip_pl[0][i] - g_grip_pl[1][i]);
}

/* The downforce the corner speed, the braking and the drive read: the tables' (the preparation's), or during a car's
   braking walk its C_L' of the last pass, which a wake lowers (+0x37FC; spec_ai_physics 16). */
int g_cl_live_on;
float g_cl_live;

static float e_cl_now(const WalkEnv *E) {
    return E->cl_on ? E->cl : E->pt->cl;
}

/* Total vertical load at v on waypoint i, line s: downforce plus weight, a crest unloading, a dip loading. */
static float e_load_at(const WalkEnv *E, float v, int i, int s) {
    return e_cl_now(E) * v * v - E->pt->m * (geo_gn(i, s) + geo_kv(i, s) * v * v);
}

static float load_at(float v, int i, int s) {
    WalkEnv e;
    env_now(&e);
    return e_load_at(&e, v, i, s);
}

/* Lateral capacity minus the demand m (v^2 kappa - banking), the capacity with the speed factor and the ground's grip:
   table B (the left wheels unloaded) for a demand below 0 in the game's sign, C (the left wheels loaded) otherwise. The
   game's sign is the opposite of the port's (kappa and the banking are counted toward +latitude here, toward the right
   of the line in the game, spec_ai_physics 15.1): a right-hand corner, which loads the left wheels, is a demand of the
   game's sign >= 0 and reads C. */
static float e_vc_margin(const WalkEnv *E, float v, float kap, int i, int s) {
    float f = geo_grip(E->pt, i) * E->pt->se / (v + E->pt->se) * perf_slick(E->pt, v), y = E->pt->m * (v * v * kap - geo_glat(i, s));
    return tab_read(y > 0 ? E->pt->latb : E->pt->lat, E->pt->sl, e_load_at(E, v, i, s)) * f - fabsf(y);
}

/* Corner speed on line s: start from the curvature table (124 at most) in a +-4 m/s window, slide it by 16 m/s
   until the margin changes sign, then interpolate. 128 when nothing limits (a straight). */
static float e_corner_v(const WalkEnv *E, float kap, int i, int s) {
    float v0 = tab_read(E->pt->v, E->pt->sk, fabsf(kap)), lo, hi, flo, fhi;
    int guard;
    if (v0 > 124.0f) v0 = 124.0f;
    if (v0 < 4.0f) {
        lo = 0;
        hi = 8.0f;
    } else {
        lo = v0 - 4.0f;
        hi = v0 + 4.0f;
    }
    for (guard = 0; guard < 24; guard++) {
        flo = e_vc_margin(E, lo, kap, i, s);
        fhi = e_vc_margin(E, hi, kap, i, s);
        if (flo == 0 || fhi == 0 || (flo > 0) != (fhi > 0)) {
            if (flo == fhi) return 0.5f * (lo + hi);
            return lo + flo / (flo - fhi) * (hi - lo);
        }
        if (flo > 0) {
            if (fhi > flo || hi >= 128.0f) return 128.0f;
            lo = hi;
            hi = sim_fminf(hi + 16.0f, 128.0f);
        } else if (fhi > flo) {
            if (hi >= 128.0f) return 128.0f;
            hi = sim_fminf(hi + 16.0f, 128.0f);
        } else {
            if (lo <= 0) return 0;
            hi = lo;
            lo = sim_fmaxf(lo - 16.0f, 0);
        }
    }
    return 0.5f * (lo + hi);
}

float corner_v(float kap, int i, int s) {
    WalkEnv e;
    env_now(&e);
    return e_corner_v(&e, kap, i, s);
}

/* corner_v(kap, i, s) with the tables E->pt, through the car's cache (CvEntry). The first 4096 hits of a run are
   checked against corner_v itself (the "prof ai:" line: hits, misses, checked, differing); the counts go to E, added
   to the run's by the caller. */
unsigned g_cv_hits, g_cv_miss, g_cv_checked, g_cv_bad;

float e_cv_cached(WalkEnv *E, CvEntry *cache, float kap, int i, int s) {
    union {
        float f;
        unsigned u;
    } k, cl;
    CvEntry *e;
    if (i < 0 || i >= g_geo_n || !g_geo_stamp) return e_corner_v(E, kap, i, s);
    k.f = kap;
    cl.f = e_cl_now(E);
    e = &cache[i & (CV_CACHE - 1)];
    if (e->wp == i && e->side == s && e->kap == k.u && e->cl == cl.u && e->pt == E->pt && e->ver == E->ver && e->geo == g_geo_stamp[i]) {
        E->hits++;
        if (E->check_left > 0) {
            union {
                float f;
                unsigned u;
            } a, b;
            a.f = e_corner_v(E, kap, i, s);
            b.f = e->v;
            E->check_left--;
            E->checked++;
            if (a.u != b.u) E->bad++;
        }
        return e->v;
    }
    E->miss++;
    e->v = e_corner_v(E, kap, i, s);
    e->wp = i;
    e->side = s;
    e->cl = cl.u;
    e->kap = k.u;
    e->pt = E->pt;
    e->ver = E->ver;
    e->geo = g_geo_stamp[i];
    return e->v;
}

/* Deceleration available at v (the dry line's geometry): the tyres' braking left on the friction ellipse after the
   corner, or the brakes, whichever is less, plus drag and the climb (gravity along the line). */
float e_decel_at(const WalkEnv *E, float v, float kap, int i) {
    const PerfT *pt = E->pt;
    float L = e_load_at(E, v, i, 0), s = geo_grip(pt, i) * pt->se / (v + pt->se) * perf_slick(pt, v), c = tab_read(pt->lat, pt->sl, L) * s;
    float y = fabsf(pt->m * (v * v * kap - geo_glat(i, 0))), adh = 0, d;
    if (y < c && c > 0) adh = tab_read(pt->a, pt->sl, L) * s * sqrtf(1.0f - (y / c) * (y / c)) / pt->m;
    d = e_dec_read(E, v);
    return (adh < d ? adh : d) + pt->kt * v * v / pt->m + geo_glong(i);
}

float decel_at(float v, float kap, int i) {
    WalkEnv e;
    env_now(&e);
    return e_decel_at(&e, v, kap, i);
}

/* The environment of the globals: PT and g_cl_live as they stand. */
static void env_now(WalkEnv *e) {
    memset(e, 0, sizeof(*e));
    e->pt = PT;
    e->ver = PT->ver;
    e->cl_on = g_cl_live_on;
    e->cl = g_cl_live;
}

/* Acceleration available at v: drive grip left after the corner or the engine in the AI's gear (cut when the corner
   takes grip), less rolling, drag, 0.03 of the side force and the climb. */
float accel_at(float v, float kap, int i) {
    float L = load_at(v, i, 0), s = geo_grip(PT, i) * PT->se / (v + PT->se) * perf_slick(PT, v), c = tab_read(PT->lat, PT->sl, L) * s;
    float y = fabsf(PT->m * (v * v * kap - geo_glat(i, 0))), k = 0, adh, mot;
    if (y < c && c > 0) k = sqrtf(c * c - y * y) / c;
    adh = tab_read(PT->d, PT->sl, L) * k * s / PT->m;
    mot = phys_ai_engine_accel(v);
    if (k < 1.0f) mot *= 0.6f + 0.4f * sqrtf(k);
    return (adh < mot ? adh : mot) - (PT->rc * 0.25f * L + PT->fr) / (PT->rbar > 0.05f ? PT->rbar : 0.05f) / PT->m - PT->kd * v * v / PT->m -
           0.03f * y / PT->m - geo_glong(i);
}

/* Curvature table entry: from 0, steps of 128, 64 ... 0.5 m/s up while the capacity covers the demand, down otherwise,
   then a secant on capacity / demand toward 1 over the last two tries: the last one is the speed the step of 0.5
   reached (the search stops only once the step left is under 0.4). */
static float table_ratio(float v, float kap) {
    float L = PT->cl * v * v + 9.81f * PT->m, s = PT->se / (v + PT->se) * perf_slick(PT, v), dem = PT->m * v * v * kap;
    float b = tab_read(PT->latb, PT->sl, L) * s, c = tab_read(PT->lat, PT->sl, L) * s;
    /* The larger of the two sides' capacities. */
    if (!(dem > 0)) return 1024.0f;
    return (b > c ? b : c) / dem;
}

float table_speed(float kap) {
    float v = 0, step = 128.0f, v1 = 0, r1 = 0, v2 = 0, r2 = 0, c;
    int n = 0;
    for (;;) {
        float r = table_ratio(v, kap);
        v1 = v2;
        r1 = r2;
        v2 = v;
        r2 = r;
        n++;
        if (step < 0.4f) break;
        v += r >= 1.0f ? step : -step;
        step *= 0.5f;
    }
    c = (n >= 2 && r1 != r2) ? (1.0f - r2) / (r1 - r2) : 0;
    if (c < -1.0f) c = -1.0f;
    if (c > 2.0f) c = 2.0f;
    v = v2 + c * (v1 - v2);
    return v > 0 ? v : 0;
}

/* Builds tables t from the loaded car (the table reads go to t meanwhile), scaled as the game scales them before the
   curvature table (spec_hdvkeys, AI Max Load, step 3). Race mode: the vehicle AV's usage fractions, A x Brake_Grip, B
   and C x Corner_Grip, D x 0.97, decelerations x Brake_Power. Reference mode, the one of the waypoint profile the game
   builds for the player's vehicle (Brake Help): A x 0.95, B and C x 0.93, D x 0.96, decelerations x 0.94, the grips
   divided by the strength S they were scaled with (the caller sets the skill to 1). */
void perf_build_mode(PerfT *t, int reference) {
    float lmax = phys_hdv("GENERAL", "AITableParams", 0, -1.0f), rmin = phys_hdv("GENERAL", "AITableParams", 1, -1.0f);
    int k;
    PT = t;
    if (!(lmax > 0)) lmax = settings_value("AI Max Load", 40000.0f);
    if (!(rmin > 0)) rmin = settings_value("AI Min Radius", 20.0f);
    if (!(lmax > 0.1f)) lmax = 40000.0f;
    if (!(rmin > 0.1f)) rmin = 20.0f;
    t->sl = 14.0f / lmax;
    t->sk = 14.0f * rmin;
    t->m = phys_ai_mass();
    t->cl = phys_ai_lift();
    t->kd = phys_ai_drag();
    t->kt = phys_ai_table_drag();
    t->se = phys_ai_se();
    phys_ai_roll_parts(&t->rc, &t->fr, &t->rbar);
    t->drive = phys_ai_drive();
    t->sw_on = phys_ai_slick_tables(&t->sw_w, t->sw_g, t->sw_s);
    /* ~AI Player Physics: on the player's tyre (Brake Help's profile, the human's, stays on the AI's) */
    t->pl = !reference && phys_ai_plans_player();
    for (k = 0; k < 15; k++) {
        float A, B, C, D;
        phys_ai_caps_bc((float)k * lmax / 14.0f, &A, &B, &C, &D);
        if (reference) {
            t->a[k] = A * 0.95f;
            t->latb[k] = B * 0.93f;
            t->lat[k] = C * 0.93f;
            t->d[k] = D * 0.96f;
        } else {
            t->a[k] = A * AV->brake_grip;
            t->latb[k] = B * AV->corner_use;
            t->lat[k] = C * AV->corner_use;
            t->d[k] = D * 0.97f;
        }
    }
    for (k = 0; k < 32; k++) t->dec[k] = phys_ai_brake_power(3.0f * (float)k) * (reference ? 0.94f : AV->brake_power);
    for (k = 0; k < 15; k++) t->v[k] = table_speed((float)k / (14.0f * rmin));
    /* Last, as the game ends the build of the tables: the maximum power over the mass of the car as it is now. */
    t->pw = phys_power_weight();
    t->ok = 1;
    t->ver = ++g_perf_ver;
}

void perf_build(PerfT *t) {
    perf_build_mode(t, 0);
}

static float driver_strength(void) {
    float s = settings_value("AI Driver Strength", -1.0f);
    if (!(s >= 0)) s = settings_value("QUICK AI Driver Strength", -1.0f);
    if (!(s >= 0)) s = settings_value("MULTI AI Driver Strength", 90.0f);
    return s;
}

/* 70 is WorstAdjust, 100 is MidAdjust, and each point above 100 moves 5% toward BestAdjust. */
float skill_scale(void) {
    TrackAi ai;
    float s, t;
    track_ai(&ai);
    s = driver_strength();
    if (s > 100.0f) {
        t = (s - 100.0f) * 0.05f;
        return (1.0f - t) * ai.mid + t * ai.best;
    }
    t = (s - 70.0f) * 0.033333335f;
    return (1.0f - t) * ai.worst + t * ai.mid;
}

/* The AI's wheelbase (the HDV's, else its body's wheels), steering lock, passes per tick, rotation threshold and
   aim speeds (load_params). */
static void load_wheelbase_and_lock(void) {
    PhysSetting *lock;
    float lwb, rwb, deg;
    lwb = phys_hdv("SUSPENSION", "LeftWheelBase", 0, 0);
    rwb = phys_hdv("SUSPENSION", "RightWheelBase", 0, 0);
    AV->wb = 0;
    if (lwb > 0.5f) AV->wb = lwb;
    if (rwb > 0.5f) AV->wb = AV->wb > 0.5f ? 0.5f * (AV->wb + rwb) : rwb;
    if (!(AV->wb > 0.5f)) {
        float cf[3], cr[3], rf = 0, rr = 0;
        if (spin_body_wheel_geom(AV->body, 0, cf, &rf) && spin_body_wheel_geom(AV->body, 2, cr, &rr)) AV->wb = fabsf(cf[2] - cr[2]);
    }
    lock = phys_setting_find("CONTROLS.SteerLock");
    deg = lock ? phys_setting_value(lock) : 15.0f;
    {
        /* The AI steers with the top of SteerLockRange, whatever the setup's lock. */
        float lo = phys_hdv("CONTROLS", "SteerLockRange", 0, 0), st = phys_hdv("CONTROLS", "SteerLockRange", 1, 0);
        float cnt = phys_hdv("CONTROLS", "SteerLockRange", 2, 0);
        if (lo + st * (cnt - 1.0f) > 1.0f) deg = lo + st * (cnt - 1.0f);
    }
    AV->lock = deg * 3.14159265f / 180.0f;
    if (!(AV->lock > 0.05f)) AV->lock = 15.0f * 3.14159265f / 180.0f;
    /* HDV constructor defaults: 2 passes, 0.03 rad/s (spec_ia_pneus 2). */
    AV->passes = (int)phys_hdv("GENERAL", "AIMinPassesPerTick", 0, 2.0f);
    if (AV->passes < 1) AV->passes = 1;
    if (AV->passes > 64) AV->passes = 64;
    AV->spin = phys_hdv("GENERAL", "AIRotationThreshold", 0, 0.03f);
    {
        static const float fb[8] = {10.0f, 35.0f, 45.0f, 60.0f, 70.0f, 1000.0f, 1000.0f, 1000.0f};
        int a;
        for (a = 0; a < 8; a++) AV->aim[a] = phys_hdv("GENERAL", "AIAimSpeedsPerWP", a, fb[a]);
    }
}

/* ~AI Weather Tyre Stops: the compounds the game's preparation chooses (dry, wet) and every compound's AI grip,
   read once with the vehicle (weather_tyres reads them, never the physics). */
static void load_weather_compounds(void) {
    int c, n = phys_compound_count();
    free(AV->cmp);
    AV->cmp = 0;
    AV->ncmp = 0;
    AV->cmp_dry = phys_ai_compound_for(0);
    AV->cmp_wet = phys_ai_compound_for(1.0f);
    if (n > 0) {
        AV->cmp = xmalloc(sizeof(*AV->cmp) * (size_t)n);
        AV->ncmp = n;
        for (c = 0; c < n; c++) {
            phys_compound_ai_grip(c, &AV->cmp[c].d, &AV->cmp[c].h, &AV->cmp[c].cold);
            AV->cmp[c].rain = phys_compound_rain(c);
            AV->cmp[c].sw = phys_compound_slick_grip(c, AV->cmp[c].sw_g, AV->cmp[c].sw_s);
            snprintf(AV->cmp[c].name, sizeof(AV->cmp[c].name), "%s", phys_compound_name(c));
        }
    }
}

/* Litres per lap for the plan: FuelUse x consumption x FuelEstimate, at least 1 and 1.2 x the
   session multiplier. The consumption is the AI fuel multiplier (HDV if positive, else PLR),
   the GDB AIFuelMult, FuelConsumption, the session multiplier and, with bit 4 of AI Power
   Calibration, the strength scale to the 0.25. Laps per litre use the player estimate. */
static void load_fuel_per_lap(void) {
    TrackAi ta;
    float use, est, cons, kappa = 1.0f, c, den;
    int cal = g_calib;
    track_ai(&ta);
    use = ta.fuel_use;
    /* Both keys live in the engine file (the HDV's [ENGINE] only names it): reading the HDV alone gave
       FuelConsumption 0, so the plan fell to its 1.2 L/lap floor (about a third of an AE86 at Barcelona) and
       the laps-per-litre estimate to "unknown". */
    est = phys_hdv("ENGINE", "FuelEstimate", 0, -1.0f);
    if (!(est > 0)) est = phys_engine("FuelEstimate", 0, 1.0f);
    cons = phys_hdv("ENGINE", "FuelConsumption", 0, 0);
    if (!(cons > 0)) cons = phys_engine("FuelConsumption", 0, 0);
    g_mf = settings_value("Fuel Consumption Multiplier", 1.0f);
    if (cal & 4) kappa = sim_powf(skill_scale() > 0 ? skill_scale() : 1.0f, 0.25f);
    c = AV->fuel_mult * track_gdb_value("AIFuelMult", 1.0f) * cons * g_mf * kappa;
    AV->burn = AV->fuel_mult * track_gdb_value("AIFuelMult", 1.0f) * kappa;
    AV->burn1 = AV->fuel_mult * track_gdb_value("AIFuelMult", 1.0f);
    AV->q = use * c * est;
    if (AV->q < 1.0f) AV->q = 1.0f;
    if (AV->q < 1.2f * g_mf) AV->q = 1.2f * g_mf;
    den = track_gdb_value("PlayerFuelMult", 1.0f) * est * cons * use * g_mf;
    AV->k = den > 0 ? 1.0f / den : 0;
}

void load_params(void) {
    float mult;
    /* spec_stands 3.1: the HDV's AIFuelMult only when positive, else the PLR's AI Fuel Mult (0.99). */
    mult = phys_hdv("GENERAL", "AIFuelMult", 0, -1.0f);
    if (!(mult > 0)) mult = settings_value("AI Fuel Mult", 0.99f);
    AV->fuel_mult = mult;
    load_wheelbase_and_lock();
    AV->top = phys_top_speed();
    if (AV->top < 12.0f) AV->top = 12.0f;
    {
        /* AIPerfUsage -1 means the PLR fraction. A missing key must not zero the tyre. */
        float bp = phys_hdv("GENERAL", "AIPerfUsage", 0, -1.0f);
        float bg = phys_hdv("GENERAL", "AIPerfUsage", 1, -1.0f);
        float cg = phys_hdv("GENERAL", "AIPerfUsage", 2, -1.0f);
        /* Missing keys take the HDV constructor's values (spec_ia_pneus 2): AIEvenSuspension 0.5, AISpringRate 0.4,
           AIDamperSlow 1.2, AIDamperFast 0.5 (every installed HDV writes all four). */
        float even = phys_hdv("GENERAL", "AIEvenSuspension", 0, 0.5f);
        float spring = phys_hdv("GENERAL", "AISpringRate", 0, 0.4f);
        float slow = phys_hdv("GENERAL", "AIDamperSlow", 0, 1.2f);
        float fast = phys_hdv("GENERAL", "AIDamperFast", 0, 0.5f);
        float damp;
        if (!(bp > 0.05f)) bp = settings_value("AI Brake_Power Usage", 0.98f);
        if (!(bg > 0.05f)) bg = settings_value("AI Brake_Grip Usage", 0.9725f);
        if (!(cg > 0.05f)) cg = settings_value("AI Corner_Grip Usage", 0.97f);
        if (!(bp > 0.05f)) bp = 0.98f;
        if (!(bg > 0.05f)) bg = 0.9725f;
        if (!(cg > 0.05f)) cg = 0.97f;
        AV->brake_use = bp * bg;
        AV->brake_power = bp;
        AV->brake_grip = bg;
        AV->corner_use = cg;
        damp = slow + fast;
        AV->even = even;
        AV->spring = spring;
        AV->damp = damp;
        /* On the loaded car for the tables; every car of the vehicle takes them when planted. */
        phys_ai_rates(even, spring, damp);
    }
    AV->cap = phys_fuel_capacity();
    /* [PITMENU] FuelTime defaults (12, 2, 1, 0.5, 1), as the player's crew (spec_stands 2.1). */
    AV->fill = phys_hdv("PITMENU", "FuelTime", 0, 12.0f);
    AV->insert = phys_hdv("PITMENU", "FuelTime", 2, 1.0f);
    AV->remove = phys_hdv("PITMENU", "FuelTime", 3, 0.5f);
    if (!(AV->fill > 0.1f)) AV->fill = 12.0f;
    AV->fuel_rand = phys_hdv("PITMENU", "FuelTime", 1, 2.0f);
    AV->fuel_conc = phys_hdv("PITMENU", "FuelTime", 4, 1.0f);
    AV->tire4 = phys_hdv("PITMENU", "TireTime", 1, 5.5f);
    AV->tire2 = phys_hdv("PITMENU", "TireTime", 0, 5.5f);
    AV->tire_rand = phys_hdv("PITMENU", "TireTime", 2, 2.0f);
    AV->tire_conc = phys_hdv("PITMENU", "TireTime", 3, 1.0f);
    {
        /* The crew's tyre lines (spec_stands 3.8): every group of tyres the [PITMENU] offers is set to "change", so
           its wheels are changed at each stop; DamagedTiresOnly keeps only the damaged ones. Damage: the options. */
        static const char *const ind = "IndividualTires";
        int m = 0, c, menu = 0;
        if (phys_hdv("PITMENU", "AllTires", 0, 0) > 0) m |= 15, menu |= 1;
        if (phys_hdv("PITMENU", "FrontRearTires", 0, 1.0f) > 0) m |= 3, menu |= 2;
        if (phys_hdv("PITMENU", "FrontRearTires", 1, 1.0f) > 0) m |= 12, menu |= 4;
        if (phys_hdv("PITMENU", "LeftRightTires", 0, 0) > 0) m |= 5, menu |= 8;
        if (phys_hdv("PITMENU", "LeftRightTires", 1, 0) > 0) m |= 10, menu |= 16;
        for (c = 0; c < 4; c++) {
            if (phys_hdv("PITMENU", ind, c, 0) > 0) m |= 1 << c, menu |= 32 << c;
        }
        AV->tire_mask = m;
        AV->tire_menu = menu;
        AV->damaged_only = phys_hdv("PITMENU", "DamagedTiresOnly", 0, 0) > 0;
        AV->dmg_opts = (int)phys_hdv("PITMENU", "Damage", 0, 1.0f);
        AV->dmg_t[0] = phys_hdv("PITMENU", "DamageTime", 0, 8.5f);
        AV->dmg_t[1] = phys_hdv("PITMENU", "DamageTime", 1, 1.0f);
        AV->dmg_t[2] = phys_hdv("PITMENU", "DamageTime", 2, 90.0f);
        AV->dmg_t[3] = phys_hdv("PITMENU", "DamageTime", 3, 1.0f);
        AV->fwing_t = phys_hdv("PITMENU", "FrontWingTime", 1, 8.0f);
        AV->rwing_t = phys_hdv("PITMENU", "RearWingTime", 1, 33.0f);
    }
    load_weather_compounds();
    AV->rules = (int)phys_hdv("GENERAL", "Rules", 0, 0);
    g_ai_garage_depth = track_gdb_value("GarageDepth", 0);
    if (g_ai_garage_depth < 0) g_ai_garage_depth = 0;
    AV->rp = phys_hdv("GENERAL", "AISlipReaction", 0, 500.0f);
    AV->rt = phys_hdv("GENERAL", "AISlipReaction", 1, 60.0f);
    if (AV->rp < 1.0f) AV->rp = 1.0f;
    if (AV->rt < 1.0f) AV->rt = 1.0f;
    g_calib = (int)settings_value("AI Power Calibration", 7.0f);
    g_ai_crash = (int)settings_value("CrashRecovery", 3.0f);
    g_removal = settings_value("Vehicle Removal", 30.0f);
    {
        TrackAi tl;
        float len = 0, wid = 0;
        track_ai(&tl);
        g_lines = tl.lines > 0 ? tl.lines : 1;
        g_pit_path = tl.pit_path;
        phys_body_span(&len, &wid);
        AV->len = len > 1.0f ? len : 4.5f;
        AV->wid = wid > 0.5f ? wid : 1.8f;
        AV->box = phys_box(AV->box_lo, AV->box_hi, AV->cg);
        AV->idle = phys_idle_rpm();
        AV->rev = phys_rev_limit();
        /* The engine's SpeedLimiter key: the rain light shown in the pit lane (spec_phares 3.4). */
        AV->limiter = phys_has_speed_limiter();
        AV->down_delay = phys_hdv("DRIVELINE", "DownshiftDelay", 0, 0.2f);
        /* Its upshift point: the HUD's gear of a watched car turns red above it (spec_hud 5). */
        AV->up = phys_upshift_rpm();
        AV->rev_logic = phys_rev_logic();
    }
    load_fuel_per_lap();
        g_mistakes = settings_value("AI Mistakes", 0);
        if (g_mistakes < 0) g_mistakes = 0;
        if (g_mistakes > 10.0f) g_mistakes = 10.0f;
        phys_pace_skill(skill_scale());
        phys_ai_oval(track_is_oval());
        phys_gear_skill((g_calib & 2) ? skill_scale() : 1.0f);
        phys_power_skill((g_calib & 1) ? skill_scale() : 1.0f);
    bake_speeds();
    phys_gear_skill(1.0f);
    phys_power_skill(1.0f);
}

/* The braking speeds Brake Help reads (spec_aides 4.1): waypoint +0xD0, the backward pass of the speed profile
   (spec_speed 3.2, steps 1 and 2) on the dry line. The waypoints hold a single profile, the last one built: the game
   builds one per vehicle type in race mode when the session loads, then the player's vehicle's again, in reference
   mode, each time the player drives: that one is under the player's aid. Built from the live car, which must be the
   player's: the corner speed of each waypoint with the tables in reference mode, then the backward pass. The AI's own
   profiles (race mode, per vehicle) are left alone. */
float *g_bh_v;
int g_bh_n;
PerfT g_bh_perf;

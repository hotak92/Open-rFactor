/* SPDX-License-Identifier: MPL-2.0 */
/* Copyright (c) 2026 retromodding90 and the Open-rFactor contributors */
/* The cost of the player's step (port tool, not in the game): the "prof phys:" line, and the trials that choose the
   faster form of the multibody solver and the tyres' threads. */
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

static PpTime g_pp[PP_N], g_pp_last;
unsigned g_pp_laps, g_pp_steps, g_pp_trials, g_pp_cuts, g_pp_calls, g_pp_tris, g_pp_trimiss;
/* The body whose ratio shortened the trials (spec_integrateur 2.2): a wheel, a carrier (spindle or axle), the body, the
   rest (tank, head); the body of the last trial's smallest ratio. Counting only (the "prof phys:" line). */
unsigned g_pp_cut_by[4];
int g_pp_low;
TyreLaneCount g_tlc[2];
PhysTyreLanes g_tl_fn;
int g_tl_set, g_tl_mode, g_tl_open, g_tl_ab;
TyreThreadsTrial g_tab = {0, 0, -1, {0, 0}, {0, 0}};

#ifdef PHYS_HARNESS
static int g_pp_on; /* the harness times only when asked (phys_harness_pp) */
#else
static int g_pp_on = 1;
#endif

void pp_mark(void) {
    if (g_pp_on) g_pp_last = PP_NOW();
}

void pp_lap(int part) {
    if (g_pp_on) {
        PpTime t = PP_NOW();
        g_pp[part] += t - g_pp_last;
        g_pp_last = t;
        g_pp_laps++;
    }
}

static void pp_mb_lap(int part) {
    static const unsigned char map[4] = {PP_ROWS, PP_ASM, PP_FAC, PP_REACT};
    pp_lap(map[part & 3]);
}

/* The solver's three forms (mbody*.c): the unrolled code of the PM's pattern, the compact programs, the vector form
   (NEON). They do the same operations, each value by the same chain in the same order, so the choice changes no
   result; the console keeps the fastest. Their speeds on the console cannot be told on a PC (the unrolled solvers are
   37 KB each, more than the Cortex-A9's 32 KB instruction cache; the vector form is laid out for its in-order NEON):
   - first, the vector form is checked: the first VCHECK solves are made by both the vector form and the older one, and
     every result compared to the bit (the older one's are kept); one difference and the vector form is left out;
   - then each available form runs AB_ROUNDS blocks of AB_BLOCK trials in turn (whole steps timed, the rest of the step's
     code included, which a big solver may evict), and the fastest per trial stays.
   The harness runs the compact form (MBUNROLL=1 the unrolled, MBVEC=1 the vector one, MBAB=1 the trial, MBCHECK=1 the
   check at every solve, MBFTZ=1 the NEON's flush of denormals in the vector form's lanes). */
#define AB_BLOCK 512
#define AB_ROUNDS 4
#define VCHECK 2048
static const char *const k_ab_form[3] = {"unrolled", "compact", "vector"};
SolverFormTrial g_ab;

static void ab_set(MbSys *s) {
    s->compact = g_ab.mode == 1;
    s->vform = g_ab.mode == 2;
}

void ab_start(MbSys *s) {
    memset(&g_ab, 0, sizeof(g_ab));
    mb_lap = pp_mb_lap;
    if (s->unrolled_assemble) g_ab.modes[g_ab.nm++] = 0;
    g_ab.modes[g_ab.nm++] = 1;
    if (s->vec) g_ab.modes[g_ab.nm++] = 2;
#ifdef PHYS_HARNESS
    g_ab.mode = getenv("MBVEC") && s->vec ? 2 : getenv("MBUNROLL") && s->unrolled_assemble ? 0 : 1;
    g_ab.on = getenv("MBAB") && g_ab.nm > 1;
    g_ab.vleft = getenv("MBCHECK") && s->vec ? 0x7fffffff : 0;
    if (getenv("MBFTZ")) {
        extern int mb_ftz;
        mb_ftz = 1;
    }
#else
    g_ab.mode = s->unrolled_assemble ? 0 : 1;
    g_ab.on = g_ab.nm > 1;
    g_ab.vleft = s->vec ? VCHECK : 0;
#endif
    g_ab.nblocks = g_ab.on ? AB_ROUNDS * g_ab.nm : 0;
    if (g_ab.on) g_ab.mode = g_ab.modes[0];
    ab_set(s);
}

/* The check over: a difference leaves the vector form out of the trial (and of the choice). */
static void ab_checked(MbSys *s) {
    int i, k = 0;
    g_ab.vleft = 0;
    if (!g_ab.vbad) return;
    for (i = 0; i < g_ab.nm; i++) {
        if (g_ab.modes[i] != 2) g_ab.modes[k++] = g_ab.modes[i];
    }
    g_ab.nm = k;
    if (g_ab.mode == 2) g_ab.mode = g_ab.modes[0];
    if (g_ab.on) {
        g_ab.nblocks = AB_ROUNDS * g_ab.nm;
        g_ab.block = g_ab.in_block = 0;
        memset(g_ab.us, 0, sizeof(g_ab.us));
        memset(g_ab.trials, 0, sizeof(g_ab.trials));
        g_ab.mode = g_ab.modes[0];
        if (g_ab.nm < 2) g_ab.on = 0;
    }
    ab_set(s);
}

/* The player's solve: during the check both forms, compared (the older form's results kept); then the form chosen.
   The model of an AI car on the player's model takes the player's chosen form and keeps out of the trial (the same
   bits whichever form: the check above). */
void player_solve(MbSys *s) {
    if (s != &g_mb.s) {
        s->compact = g_mb.s.compact;
        s->vform = g_mb.s.vform;
        mb_solve(s);
        return;
    }
    if (g_ab.vleft > 0) {
        int bad = mb_solve_check(s);
        g_ab.vchk++;
        g_ab.vleft--;
        if (bad) {
            g_ab.vbad++;
#ifdef PHYS_HARNESS
            if (g_ab.vbad <= 5) printf("    vector form: solve %u, %d values differ\n", g_ab.vchk, bad);
#endif
        }
#ifdef PHYS_HARNESS
        if (g_ab.vleft == 0) ab_checked(s);
#else
        if (g_ab.vleft == 0 || bad) ab_checked(s);
#endif
        return;
    }
    mb_solve(s);
}

#ifdef PHYS_HARNESS
void phys_harness_vcheck(unsigned *checked, unsigned *bad) {
    *checked = g_ab.vchk;
    *bad = g_ab.vbad;
}
#endif

/* A step of the trial done: its time and trials to the form it ran; the next block takes the next form; after the
   last, the fastest per trial. Nothing during the check (both forms run then). */
void ab_account(MbSys *s, PpTime dt, int trials) {
    if (!g_ab.on || g_ab.vleft > 0) return;
    g_ab.us[g_ab.mode] += (double)dt;
    g_ab.trials[g_ab.mode] += (unsigned)trials;
    g_ab.in_block += trials;
    if (g_ab.in_block < AB_BLOCK) return;
    g_ab.in_block = 0;
    if (++g_ab.block < g_ab.nblocks) {
        g_ab.mode = g_ab.modes[g_ab.block % g_ab.nm];
    } else {
        double best = 1e30;
        int i;
        for (i = 0; i < g_ab.nm; i++) {
            const int m = g_ab.modes[i];
            const double u = g_ab.trials[m] ? g_ab.us[m] / g_ab.trials[m] : 1e30;
            if (u < best) {
                best = u;
                g_ab.mode = m;
            }
        }
        g_ab.on = 0;
    }
    ab_set(s);
}

#ifdef PHYS_HARNESS
void phys_harness_pp(int on) {
    g_pp_on = on;
}
#endif

/* The "prof phys:" line: the player's physics per frame (means over `frames`, then the totals reset): calls of
   1/60 s, steps of 1/360 s, trials (those done again shorter), contact triangles tried; the parts in ms; the solver's
   form; the clock's own cost (32 reads timed) times the laps. */
void phys_prof_line(char *out, size_t cap, int frames) {
    float f = frames > 0 ? 1.0f / (float)frames : 0.0f, solve, sum = 0;
    double timer_us = 0;
    char ab[320];
    int k;
#ifndef PHYS_HARNESS
    {
        uint64_t t0 = prof_now(), t1 = t0;
        for (k = 0; k < 32; k++) t1 = prof_now();
        timer_us = (double)(t1 - t0) / 32.0;
    }
#endif
#ifdef PHYS_HARNESS
#define PMS(p) ((float)(double)g_pp[p] * f) /* us in the harness */
#define PP_UNIT "us"
#else
#define PMS(p) ((float)((double)g_pp[p] / 1000.0) * f)
#define PP_UNIT "ms"
#endif
    for (k = 0; k < PP_N; k++) sum += PMS(k);
    solve = PMS(PP_ROWS) + PMS(PP_ASM) + PMS(PP_FAC) + PMS(PP_REACT);
    if (!g_mb.on) {
        snprintf(ab, sizeof(ab), "compact");
    } else if (g_ab.vleft > 0) {
        snprintf(ab, sizeof(ab), "checking the vector form %u/%d", g_ab.vchk, VCHECK);
    } else if (g_ab.on) {
        snprintf(ab, sizeof(ab), "A/B block %d/%d %s", g_ab.block + 1, g_ab.nblocks, k_ab_form[g_ab.mode]);
    } else {
        int i, n = snprintf(ab, sizeof(ab), "%s", k_ab_form[g_ab.mode]);
        for (i = 0; i < 3; i++) {
            if (g_ab.trials[i] && n < (int)sizeof(ab)) {
                n += snprintf(ab + n, sizeof(ab) - (size_t)n, "%s %s %.1f", n > (int)strlen(k_ab_form[g_ab.mode]) ? "" : ", A/B us/trial", k_ab_form[i],
                              g_ab.us[i] / g_ab.trials[i]);
            }
        }
    }
    if (g_mb.on && g_ab.vchk && g_ab.vleft <= 0) {
        size_t n = strlen(ab);
        snprintf(ab + n, sizeof(ab) - n, "; vector checked %u differing %u", g_ab.vchk, g_ab.vbad);
    }
    {
        /* The tyres on one thread or two (phys_set_tyre_lanes). */
        size_t n = strlen(ab);
        if (!g_tl_set || g_tl_mode == 0) snprintf(ab + n, sizeof(ab) - n, "; tyres on one thread");
        else if (g_tl_mode > 0) snprintf(ab + n, sizeof(ab) - n, "; tyres on two threads");
        else if (g_tab.kept < 0 && !g_tab.evals[0] && !g_tab.evals[1]) snprintf(ab + n, sizeof(ab) - n, "; tyres: A/B not started");
        else
            snprintf(ab + n, sizeof(ab) - n, "; tyres A/B us/call one %.1f two %.1f%s", g_tab.evals[0] ? (double)g_tab.us[0] / g_tab.evals[0] : 0.0,
                     g_tab.evals[1] ? (double)g_tab.us[1] / g_tab.evals[1] : 0.0,
                     g_tab.kept < 0 ? " (measuring)" : g_tab.kept ? ", two threads kept" : ", one thread kept");
    }
    snprintf(out, cap,
             "prof phys: %.2f " PP_UNIT " = call %.2f, ctl %.2f, tyres %.2f, ground %.2f, legs %.2f, aero %.2f, drive %.2f, solve %.2f "
             "(rows %.2f asm %.2f fac %.2f react %.2f; %s), stages %.2f, pass %.2f, coll %.2f; %.2f calls %.1f steps %.1f trials "
             "(%.2f cut: wheels %.2f, carriers %.2f, body %.2f, other %.2f) %.0f tris (%.0f computed); timer %.2f us x %.0f laps = %.2f ms/frame",
             sum, PMS(PP_CALL), PMS(PP_CTL), PMS(PP_TYRE), PMS(PP_GROUND), PMS(PP_LEGS), PMS(PP_AERO), PMS(PP_DRIVE), solve, PMS(PP_ROWS),
             PMS(PP_ASM), PMS(PP_FAC), PMS(PP_REACT), ab, PMS(PP_STAGE), PMS(PP_PASS), PMS(PP_COLL), (float)g_pp_calls * f,
             (float)g_pp_steps * f, (float)g_pp_trials * f, (float)g_pp_cuts * f, (float)g_pp_cut_by[0] * f, (float)g_pp_cut_by[1] * f,
             (float)g_pp_cut_by[2] * f, (float)g_pp_cut_by[3] * f, (float)g_pp_tris * f, (float)g_pp_trimiss * f, (float)timer_us,
             (float)g_pp_laps * f, (float)(timer_us * g_pp_laps / 1000.0) * f);
#undef PMS
    memset(g_pp, 0, sizeof(g_pp));
    g_pp_laps = g_pp_steps = g_pp_trials = g_pp_cuts = g_pp_calls = g_pp_tris = g_pp_trimiss = 0;
    memset(g_pp_cut_by, 0, sizeof(g_pp_cut_by));
}

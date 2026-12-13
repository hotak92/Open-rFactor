/* SPDX-License-Identifier: MPL-2.0 */
/* Copyright (c) 2026 retromodding90 and the Open-rFactor contributors */
/* The AI's tick (spec_tick): the wakes, the passes on the worker threads, the braking walks started ahead, the dry
   line, the remote cars and the tick itself, its cost line and the general pass. */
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

/* g7: the mean of a car's two wake samples (world, m/s; spec_aero_joueur 10.4), index -1 the player's; read by the
   cockpit's vibration (spec_retros_cockpit 6) while the steps do not run. */
void ai_wake_mean(int index, float out[3]) {
    /* The player's car driven by the AI: its bot's, the wake it meets now (the vehicle's own field). */
    if (index < 0 && g_pl_ai && g_bot[PL_ID].car) memcpy(out, g_bot[PL_ID].wake, sizeof(g_bot[PL_ID].wake));
    else if (index < 0) memcpy(out, g_player_wake, sizeof(g_player_wake));
    else if (index < g_count) memcpy(out, g_bot[index].wake, sizeof(g_bot[index].wake));
    else out[0] = out[1] = out[2] = 0.0f;
}

/* The "prof ai:" line (port tool): the tick's parts beyond those of the "prof:" line (us since the last line), the
   ticks and the cars stepped, the state copies (phys_state_load / save of every kind) and the AI collision passes. */
enum { AIP_PRE, AIP_SETUP, AIP_POST, AIP_END, AIP_N };
static uint64_t g_aip[AIP_N];
static unsigned g_aip_ticks, g_aip_cars;

/* ---- Stage E: the AI cars' passes ahead, on the steps' workers (port; PORTING "Simulation spread over several
   threads") ----
   A car's physics in the tick is its passes, then its collision pass, which meets the cars stepped before it, and what
   follows (reactions, effects, triggers, the line). Its passes read only its own state, its commands of the tick, its
   wake (drafting, before the controllers) and the track: nothing a car stepped before it changes, except an impulse
   that car's contact owes it (pend_on), applied before its passes. Its state and commands are final once its own
   controller is done (no other controller touches them), and no controller reads what the passes write (a copy of the
   state, the car's own AiAhead). So each car's passes start on a worker as soon as its controller is done
   (sim_work_push: the n-th car of the tick on worker n modulo the workers), while the next controllers run on the
   steps' thread; the physics loop waits for them (sim_work_drain), then the cars step in their order as before, each
   taking its passes done ahead (phys_step_ai_after) unless an impulse came in meanwhile: that car's call runs whole,
   as before. A car that is not an AI body is not run ahead. The result is the serial one to the bit, whatever the
   workers and their timing. */
typedef struct AiAhead {
    void *buf;          /* the car's state after its passes (phys_state_bytes) */
    PhysAiAhead r;
    int passes;
    int on;             /* run ahead in this tick */
} AiAhead;
/* One per bot (g_cap + 2, bots_room), the state copies made at their first use and kept. */
static AiAhead g_ahead0[2];
static AiAhead *g_ahead = g_ahead0;
static int g_ahead_n;
static float g_ahead_dt;
static unsigned g_ahead_runs, g_ahead_cars, g_ahead_redone;

/* The tables of a field of cap AI cars (ai_start; spec_nombre_adversaires, PORTING "Number of opponents"): the bots
   with their opponent tables (one entry per AI index and the player's, PL_ID) and the passes run ahead, made again only
   when the capacity changes (the console's ~Max Opponents keeps the 12 of before, in the same blocks). The cars of
   the last field are already freed (ai_reset); every bot is left empty. */
void bots_room(int cap) {
    int i, n;
    if (cap < 0) cap = 0;
    /* The <scene>.ini tables of the last field go with it (bot_make reads them again). */
    for (i = 0; i < g_cap + 2; i++) {
        free(g_bot[i].lt_lat);
        free(g_bot[i].lt_spd);
        g_bot[i].lt_lat = g_bot[i].lt_spd = 0;
    }
    if (cap != g_cap) {
        for (i = 0; i < g_cap + 2; i++) free(g_ahead[i].buf);
        if (g_bot != g_bot0) {
            free(g_bot);
            free(g_opp);
            free(g_ahead);
        }
        if (cap == 0) {
            g_bot = g_bot0;
            g_opp = g_opp0;
            g_ahead = g_ahead0;
        } else {
            g_bot = xmalloc(sizeof(Bot) * (size_t)(cap + 2));
            g_opp = xmalloc(sizeof(Opp) * (size_t)(cap + 2) * (size_t)(cap + 1));
            g_ahead = xmalloc(sizeof(AiAhead) * (size_t)(cap + 2));
        }
        memset(g_ahead, 0, sizeof(AiAhead) * (size_t)(cap + 2));
        g_cap = cap;
    }
    n = g_cap + 2;
    memset(g_bot, 0, sizeof(Bot) * (size_t)n);
    memset(g_opp, 0, sizeof(Opp) * (size_t)n * (size_t)(g_cap + 1));
    for (i = 0; i < n; i++) g_bot[i].opp = g_opp + (size_t)i * (size_t)(g_cap + 1);
    g_ro_head = -1;
    g_ro_n = 0;
    /* The player's expected speed starts at 0 with his car's AI (+0x5AAC), and the last instant he was over 0.8 of it
       (+0x57E4) at 0 too. */
    g_pl_ep = 0;
    g_pl_tok = 0;
}

/* The passes of a call of dt: N for the game's tick of 1/40 s (N = AIMinPassesPerTick passes of 1/(40 N) s, one more
   past AIRotationThreshold), at least N, in proportion for another dt. The tick's count dt x 40 is rounded to a float
   first: 0.025f x 40 is 1 + 1.5e-8, which is 1 in float but which the PC's evaluation in double (AI_EVAL_DOUBLE) kept,
   so that its AI took N + 1 passes at every tick (4 for 3 at Montreal's BMW), the Vita N. */
static int ai_call_passes_of(float dt, int n) {
    int passes = (int)ceilf((float)(dt * 40.0f) * (float)n);
    return passes > n ? passes : n;
}

/* The passes of a call (as the physics loop counts them, spin_passes): AIMinPassesPerTick, one more past
   AIRotationThreshold, from the car's state before its step. */
static int ahead_passes(const Bot *b, float dt) {
    const AiVeh *v = veh_of(b);
    float r[3], w;
    int n = v->passes > 0 ? v->passes : 1, passes;
    phys_state_local_spin(b->car, r);
    w = sqrtf(r[0] * r[0] + r[1] * r[1] + r[2] * r[2]);
    if (v->spin > 0 && w > v->spin) n += 1;
    passes = ai_call_passes_of(dt, n);
    return passes > n ? passes : n;
}

/* A car's passes on a worker (sim_work_push): reads its state, commands and wake, writes its own AiAhead only. */
static void ahead_item(void *arg, int k, int lane) {
    Bot *b = k == SC_I ? sc_bot() : &g_bot[k];
    AiAhead *a = &g_ahead[k];
    (void)arg;
    (void)lane;
    memcpy(a->buf, b->car, (size_t)g_bytes);
    a->on = phys_ai_ahead(a->buf, &b->cmd, g_ahead_dt, a->passes, b->wake, track_surface_mt, track_ground_mt, &a->r);
}

/* The start of a tick: nothing run ahead yet; the workers woken now, so that they are up by the first car's passes. */
static void ahead_begin(float dt) {
    int i;
    for (i = 0; i < g_cap + 2; i++) g_ahead[i].on = 0;
    g_ahead_n = 0;
    g_ahead_dt = dt;
    if (dt > 0 && (g_count > 0 || g_pl_ai || sc_wants_ticks()) && g_hold && sim_workers() > 0) sim_work_open();
}

/* A car's controller is done (cmd_on, its state saved): its passes start on a worker. Nothing when the steps have no
   worker: the tick runs as it always did. */
static void ahead_push(Bot *b, int is_sc) {
    int k = is_sc ? SC_I : (int)(b - g_bot);
    if (sim_workers() <= 0 || !(g_ahead_dt > 0) || !g_bytes || !b->car || b->pend_on) return;
    if (!g_ahead[k].buf) g_ahead[k].buf = xmalloc((size_t)g_bytes);
    g_ahead[k].passes = ahead_passes(b, g_ahead_dt);
    sim_work_push(g_ahead_n++, ahead_item, 0, k);
}

/* Before the physics loop: every car's passes done, the workers back to sleep. */
static void ahead_end(void) {
    sim_work_drain();
    if (g_ahead_n) g_ahead_runs++;
}

/* At the start of a tick (the workers' cycle open): every car that may walk has its walk given out. */
static void walk_ahead_begin(float dt) {
    int i;
    if (g_walk_room < g_cap + 2) {
        WalkJob **n = xmalloc(sizeof(WalkJob *) * (size_t)(g_cap + 2));
        memset(n, 0, sizeof(WalkJob *) * (size_t)(g_cap + 2));
        for (i = 0; i < g_walk_room; i++) n[i] = g_walk_job[i];
        free(g_walk_job);
        g_walk_job = n;
        g_walk_room = g_cap + 2;
    }
    for (i = 0; i < g_walk_room; i++) {
        if (g_walk_job[i]) g_walk_job[i]->on = 0;
    }
    /* None while the AI learns: its controllers write the table the walks read (lrn_step). */
    {
        int mode = (int)port_value(PORT_AI_WALK_AHEAD);
        g_wab_mode = mode > 0 || (mode < 0 && (g_wab.kept < 0 ? (g_wab.block & 1) : g_wab.kept));
        g_wab_t0 = mode < 0 && g_wab.kept < 0 && dt > 0 && sim_workers() > 0 && g_hold && !g_learning ? prof_now() : 0;
    }
    if (!(dt > 0) || sim_workers() <= 0 || !g_hold || g_learning || !g_wab_mode) return;
    for (i = -2; i < g_count; i++) {
        int is_sc = i == -2, is_pl = i == -1, k = is_sc ? SC_I : is_pl ? PL_ID : i;
        Bot *b = is_sc ? sc_bot() : is_pl ? &g_bot[PL_ID] : &g_bot[i];
        WalkJob *j;
        if (!b->car || b->state == ST_STOP || b->state == ST_GRID || b->state == ST_GARAGE || b->remote) continue;
        if (is_sc && !g_lead.shown) continue;
        if (is_pl && !g_pl_ai) continue;
        if (!g_walk_job[k]) g_walk_job[k] = xmalloc(sizeof(WalkJob));
        j = g_walk_job[k];
        {
            /* The inputs as the car will have them at its walk: its controller's aim_prepare comes before (the aimed
               waypoint and the line latitude there, lam_line_e, which the line offsets read; the obstacle mark ended at
               a new waypoint), so it is run here on a copy of the car (it writes only its car, and the current vehicle
               and tables, put back). The copy's own tables would be the pointer of the walk's: the car's are named. A
               controller step before aim_prepare that changes an input (a side timer, a line fade reset) still shows
               in the comparison at the walk, which then walks again: the result stays the serial one to the bit. */
            static Bot ahead_bot;
            AiVeh *av0 = AV;
            PerfT *pt0 = PT;
            ahead_bot = *b;
            aim_prepare(&ahead_bot);
            AV = av0;
            PT = pt0;
            walk_in(&ahead_bot, k, b->car, &j->in);
            j->in.pt = b->perf.ok ? &b->perf : &j->in.av->perf;
        }
        memset(&j->env, 0, sizeof(j->env));
        j->env.pt = j->in.pt;
        j->env.ver = j->in.pt_ver;
        j->env.cl_on = 1;
        j->env.cl = j->in.cl;
        j->done = 0;
        j->on = 1;
        g_walk_ahead++;
        sim_work_push(g_ahead_n++, walk_item, 0, k);
    }
}

/* "mechlog" (above): the cars whose mechanical state changed since their last line, the player's car under the AI
   included. */
static void mech_notes(void) {
    static const char *const why[] = {"none", "drag", "front-wing", "rear-wing", "wheel", "engine", "brakes", "gearbox",
                                      "suspension", "removed", "repair", "hub"};
    int i;
    if (!g_mech_log) return;
    for (i = -1; i < g_count; i++) {
        Bot *b = i < 0 ? &g_bot[PL_ID] : &g_bot[i];
        const PhysMechWhy *w = &b->mwhy;
        char line[320];
        size_t n;
        if ((i < 0 && !g_pl_ai) || b->mech == b->mech_seen) continue;
        n = (size_t)snprintf(line, sizeof(line),
                             "mech: t=%.2f %s%d %d->%d why=%s j=%.0f surf=%d at=(%.2f %.2f %.2f) dx=%.3f st=%d v=%.1f x=%.2f z=%.2f wp=%d lap=%d",
                             g_ai_clock, i < 0 ? "player" : "ai", i < 0 ? 0 : i, b->mech_seen, b->mech,
                             w->why >= 0 && w->why <= PHYS_MECH_HUB ? why[w->why] : "?", w->j, w->surf, w->at[0], w->at[1],
                             w->at[2], b->dmg_x, b->state, b->speed, b->pos[0], b->pos[2], b->wp, b->laps);
        b->mech_seen = b->mech;
        if (n >= sizeof(line)) n = sizeof(line) - 1;
        if (g_reloc_len + n + 2 > sizeof(g_reloc_buf)) return;
        memcpy(g_reloc_buf + g_reloc_len, line, n);
        g_reloc_len += n;
        g_reloc_buf[g_reloc_len++] = '\n';
        g_reloc_buf[g_reloc_len] = 0;
    }
}

/* Test word "lanefollow" (ai_test_lane_watch): the journal of the AI cars behind the human player in the lane. */
int g_lf_watch;

/* ~Dry Line (water.h): the loaded car's wheels of this tick dry the cells under them at the step's end (race_session.c
   step_field: no worker runs then, and no pass of this step read the change), in the order the cars come; and its
   line's wetness, what its wheels met (their cells') over the last lap's length: each tick moves it toward the
   wheels' mean by the distance they rolled over that length (an exponential mean over a lap), read by its next
   once-a-second update and its weather's tyres. */
/* Test word "drylog" (port tool, ~Dry Line): once a second for the first four AI cars and the player's under the AI,
   one line "dry:" in the relocations' journal: its line's wetness and each wheel's distance to the AIW's wet line (the
   lateral table's d), the surface's wetness under it and the lateral table's there (the game's). Steps' thread only;
   it reads, never writes, the simulation. */
static int g_dry_log;

void ai_test_drylog(int on) {
    g_dry_log = on;
}

static void dry_line_out(const char *line, size_t n) {
    if (n >= 400) n = 399;
    if (g_reloc_len + n + 2 > sizeof(g_reloc_buf)) return;
    memcpy(g_reloc_buf + g_reloc_len, line, n);
    g_reloc_len += n;
    g_reloc_buf[g_reloc_len++] = '\n';
    g_reloc_buf[g_reloc_len] = 0;
}

static void dry_note(Bot *b, int car, const WaterDryWheel dw[4], const float cellw[4], int m) {
    char line[400];
    size_t n;
    int k, hint = b->wp;
    if (car >= 0 && b->laps != b->dry_laps) {
        /* every car's laps (the field's lap times as the drying goes), its compound */
        const AiVeh *v = veh_of(b);
        b->dry_laps = b->laps;
        n = (size_t)snprintf(line, sizeof(line), "drylap: t=%.2f %s%d lap %d last %.3f wline %.3f w_on %.3f compound %s", g_ai_clock, car == 0 ? "player" : "ai",
                             car == 0 ? 0 : car - 1, b->laps, b->last_lap, b->wline, weather_wet_on(),
                             v && v->cmp && b->compound >= 0 && b->compound < v->ncmp ? v->cmp[b->compound].name : "?");
        dry_line_out(line, n);
    }
    if ((car > 4 && car != 0) || car < 0 || !dw) return;
    if (g_ai_clock >= b->dry_log_t && g_ai_clock < b->dry_log_t + 1.0f) return;
    b->dry_log_t = g_ai_clock;
    n = (size_t)snprintf(line, sizeof(line), "dry: t=%.2f %s%d lap %d v %.1f wline %.3f w_on %.3f w_off %.3f wheels (d, cell, table):", g_ai_clock,
                         car == 0 ? "player" : "ai", car == 0 ? 0 : car - 1, b->laps, b->speed, b->wline, weather_wet_on(), weather_wet_off());
    for (k = 0; k < 4 && n < sizeof(line); k++) {
        TrackPoint p;
        float pt[3] = {dw[k].x, 0, dw[k].z}, d = -1.0f, wx, wz;
        int i;
        if (!(m & (1 << k))) {
            n += (size_t)snprintf(line + n, sizeof(line) - n, " -");
            continue;
        }
        pt[1] = b->pos[1];
        i = track_nearest_wp(pt, hint, 0);
        if (i >= 0 && track_line(i, &p)) {
            /* the wet line's point: wp_pos (the dry line E less its latitude) plus the wet latitude */
            wx = p.x + p.px * (p.wet - p.dry);
            wz = p.z + p.pz * (p.wet - p.dry);
            d = fabsf((pt[0] - wx) * p.px + (pt[2] - wz) * p.pz);
            hint = i;
        }
        n += (size_t)snprintf(line + n, sizeof(line) - n, " %.2f %.3f %.3f", d, cellw[k], d >= 0.0f ? weather_wet_at(d) : -1.0f);
    }
    if (n >= sizeof(line)) n = sizeof(line) - 1;
    if (g_reloc_len + n + 2 > sizeof(g_reloc_buf)) return;
    memcpy(g_reloc_buf + g_reloc_len, line, n);
    g_reloc_len += n;
    g_reloc_buf[g_reloc_len++] = '\n';
    g_reloc_buf[g_reloc_len] = 0;
}

static void dry_wheels(Bot *b, int car, float dt) {
    WaterDryWheel dw[4];
    int m = phys_dry_wheels(dt, dw), k, n = 0;
    float sum = 0, ds = 0, L = track_lap_length(), cw[4] = {-1, -1, -1, -1};
    for (k = 0; k < 4; k++) {
        float s;
        if (!(m & (1 << k))) continue;
        s = water_surface_wet(dw[k].x, dw[k].z);
        cw[k] = s;
        if (s >= 0.0f) {
            sum += s;
            ds += dw[k].ds;
            n++;
        }
    }
    /* the game's drying of a car over its path's band, for the reference lap's time a metre (water.h) */
    if (water_dry_any()) water_dry_car(car, dw, m, weather_lat_band() * ai_ref_lap());
    if (n > 0) {
        float mean = sum / (float)n, f = L > 1.0f ? ds / (float)n / L : 1.0f;
        if (b->wline < 0.0f) b->wline = mean;
        else b->wline += (mean - b->wline) * (f < 1.0f ? f : 1.0f);
    }
    if (g_dry_log) dry_note(b, car, dw, cw, m);
}

/* ---- the multiplayer's remote cars (ai.h AiRemote; spec_multijoueur 11, 12) ---- */

void ai_set_remote_kick(AiRemoteKickFn kick) {
    g_remote_kick_fn = kick;
}

float ai_rival_fade_cut(int index) {
    float f;
    if (index < 0 || index >= g_count || !g_bot[index].remote) return 0;
    f = g_bot[index].rm_fade;
    return f >= 1.0f ? 0 : f <= 0 ? 1.0f : 1.0f - f;
}

void ai_set_remote_source(AiRemoteFn pose, AiRemoteCrossFn cross) {
    g_remote_fn = pose;
    g_remote_cross_fn = cross;
}

void ai_set_remote(int index, int on) {
    Bot *b;
    if (index < 0 || index >= g_count) return;
    b = &g_bot[index];
    b->remote = on != 0;
    b->rm_hidden = b->remote;
    b->rm_parts = 0x3FFFFu;
    b->rm_fade = 1.0f;
    b->rm_stop_on = b->rm_wheels_due = 0;
    if (b->slot >= 1 && b->slot - 1 < g_wk_room) g_wk_remote[b->slot - 1] = (unsigned char)b->remote;
}

int ai_remote(int index) {
    return index >= 0 && index < g_count && g_bot[index].remote;
}

/* A returning driver's laps given back to his remote car (spec_multijoueur 8.8: the server's record of a driver who left,
   the same name, Unique ID, VEH and upgrade code). */
void ai_remote_laps(int index, int laps) {
    if (index < 0 || index >= g_count || !g_bot[index].remote || laps < 0) return;
    g_bot[index].laps = laps;
}

void ai_net_temp_body(int index, int body) {
    if (index < 0 || index >= g_count) return;
    g_bot[index].tmp_body = body > 0 ? body : 0;
}

int ai_temp_bodies_off(void) {
    int i, n = 0;
    for (i = 0; i < g_count; i++) {
        if (!g_bot[i].tmp_body) continue;
        g_bot[i].tmp_body = 0;
        n++;
    }
    return n;
}

int ai_net_score_get(int index, AiNetScore *o) {
    const Bot *b;
    memset(o, 0, sizeof(*o));
    o->lap_start = -1.0f;
    if (index < 0 || index >= g_count) return 0;
    b = &g_bot[index];
    o->laps = b->laps;
    o->lap_open = b->lap_open;
    o->s1 = b->s1;
    if (b->lap_open) o->lap_start = g_stamp[index];
    o->split[0] = b->cur_split[0];
    o->split[1] = b->cur_split[1];
    o->best = b->best;
    o->best_split[0] = b->best_split[0];
    o->best_split[1] = b->best_split[1];
    o->last = b->last_lap;
    return 1;
}

void ai_net_score_set(int index, const AiNetScore *s) {
    Bot *b;
    if (index < 0 || index >= g_count) return;
    b = &g_bot[index];
    b->laps = s->laps;
    b->lap_open = s->lap_open;
    b->s1 = s->s1;
    if (s->lap_open) g_stamp[index] = s->lap_start;
    b->cur_split[0] = s->split[0];
    b->cur_split[1] = s->split[1];
    b->best = s->best;
    b->best_split[0] = s->best_split[0];
    b->best_split[1] = s->best_split[1];
    b->last_lap = s->last;
}

int ai_remote_hidden(int index) {
    return index >= 0 && index < g_count && g_bot[index].remote && g_bot[index].rm_hidden;
}

float ai_top_speed(int index) {
    const AiVeh *v;
    if (index < 0 || index >= g_count || !g_bot[index].car) return 0;
    v = veh_of(&g_bot[index]);
    return v && v != &g_veh0 ? v->top : 0;
}

int ai_fx_places(int index, float places[25][3], float rim_r[4], float engine_at[3]) {
    if (index < 0 || index >= g_count || !g_bot[index].car) return 0;
    return phys_fx_places(g_bot[index].car, places, rim_r, engine_at);
}

int ai_take_remote(int index, const PhysInner *in) {
    Bot *b;
    void *keep;
    int ok = 0;
    if (index < 0 || index >= g_count || !g_bot[index].remote) return 0;
    b = &g_bot[index];
    ai_set_remote(index, 0);
    b->rm_hidden = 0;
    b->rm_st_due = 0;
    if (b->car) {
        keep = xmalloc((size_t)g_bytes);
        phys_state_save(keep);
        phys_state_load(b->car);
        ok = phys_ai_resume_moving(b->gear, in);
        phys_state_save(b->car);
        phys_state_load(keep);
        free(keep);
    }
    return ok;
}

int ai_net_inner_get(int index, PhysInner *out) {
    Bot *b;
    void *keep;
    int ok;
    memset(out, 0, sizeof(*out));
    if (index < 0 || index >= g_count || !g_bot[index].car) return 0;
    b = &g_bot[index];
    keep = xmalloc((size_t)g_bytes);
    phys_state_save(keep);
    phys_state_load(b->car);
    ok = phys_ai_inner_get(out);
    phys_state_load(keep);
    free(keep);
    return ok;
}

int ai_net_gear(int index) {
    return index >= 0 && index < g_count ? g_bot[index].gear : 0;
}

void ai_remote_status(int index, int status, int why, float finish_t) {
    Bot *b;
    if (index < 0 || index >= g_count || !g_bot[index].remote) return;
    b = &g_bot[index];
    /* At its next tick, after the crossings received before it (the last lap's comes with the flag). */
    b->rm_st_due = status;
    b->rm_why_due = why;
    b->rm_t_due = finish_t;
}

static void remote_status_apply(Bot *b) {
    int status = b->rm_st_due, why = b->rm_why_due;
    float finish_t = b->rm_t_due;
    b->rm_st_due = 0;
    if (status == 1 && !b->finished) {
        /* Its flag (the first one: every car takes it at its next crossing, as a field car's). */
        b->finished = 1;
        b->finish_t = finish_t;
        b->finish_at = (float)(g_clock_s + 2.0);
        if (g_race.race) g_ai_flag = 1;
    } else if (status == 2 && b->retired != 2) {
        b->retired = 2;
        b->dnf_why = why;
    } else if (status == 3) {
        b->dq = 1;
    }
}

void ai_change_laps(int index, int delta) {
    if (index < 0 || index >= g_count || delta < -10 || delta > 10) return;
    g_bot[index].laps += delta;
    if (g_bot[index].laps < 0) g_bot[index].laps = 0;
}

int ai_grid_number(int index) {
    return index >= 0 && index < g_count ? g_bot[index].gnum : 0;
}

void ai_set_grid_number(int index, int gnum) {
    if (index >= 0 && index < g_count && gnum >= 0 && gnum <= GAME_SLOTS) g_bot[index].gnum = gnum;
}

/* A remote car's tick: its shown state from the remote source at the tick's clock, set on its car (its contacts read it
   there), its wheels and dashboard as its machine sent them, its waypoint found again from where it is shown, and the
   line crossings its own machine made (the game's: the machine that drives a car makes its crossings, spec_multijoueur
   12), scored as a field car's. Nothing is simulated: no controller, no pass, no wake. */
static void remote_tick(Bot *b, float dt, double clock, int release) {
    static const int bit[3] = {TRIGGER_FINISH, TRIGGER_SECTOR1, TRIGGER_SECTOR2};
    AiRemote r;
    int k, line, index = (int)(b - g_bot);
    double cross_t;
    float into;
    memset(&r, 0, sizeof(r));
    if (!g_remote_fn || !g_remote_fn(index, clock, &r) || !r.shown) {
        b->rm_hidden = 1;
        b->rm_collide = 0;
        b->speed = 0;
        memset(b->show_v, 0, sizeof(b->show_v));
        memset(b->show_w, 0, sizeof(b->show_w));
        return;
    }
    b->rm_hidden = 0;
    b->rm_collide = r.collide;
    b->rm_fade = r.fade;
    b->rm_parts = r.parts;
    memcpy(b->pos, r.pos, sizeof(b->pos));
    memcpy(b->rot, r.rot, sizeof(b->rot));
    memcpy(b->vel, r.vel, sizeof(b->vel));
    memcpy(b->show_v, r.cvel, sizeof(b->show_v));
    memcpy(b->show_w, r.cw, sizeof(b->show_w));
    memset(b->pl_shift, 0, sizeof(b->pl_shift));
    b->yaw = sim_atan2f(b->rot[6], b->rot[8]);
    b->speed = sqrtf(r.vel[0] * r.vel[0] + r.vel[1] * r.vel[1] + r.vel[2] * r.vel[2]);
    b->rpm = r.rpm;
    b->gear = r.gear;
    b->brake = r.brake;
    b->thr_out = r.throttle;
    b->cmd.steer = r.steer;
    b->cmd.throttle = r.throttle;
    b->cmd.brake = r.brake;
    /* The front wheels' angle: the steering times the lock the replay takes without one (race_replay.c rp_wheels). */
    for (k = 0; k < 4; k++) {
        b->wsteer[k] = k < 2 ? r.steer * 0.35f : 0;
        if (dt > 0) b->wroll[k] += r.wheel[k] * dt;
        b->wspin[k] = r.wheel[k];
        b->woff[k][0] = b->woff[k][2] = 0;
        b->woff[k][1] = r.susp[k];
    }
    b->steer = b->wsteer[0];
    b->roll = b->wroll[0];
    b->state = r.in_pits ? ST_PIT : ST_TRACK;
    b->branch = r.in_pits ? b->branch : 0;
    if (b->car) {
        PhysSound ps;
        phys_state_use(b->car);
        phys_set_motion(r.pos, r.rot, r.vel, r.w);
        phys_ref_point(b->front_z, b->ref);
        phys_cg_world(b->cgw);
        /* What its sounds read (ai_sound): its gearbox from the wheels' spins and the throttle its machine sent, as the
           game's remote car (control type 2) and replayed car share it (spec_son 3.5, 4.4). Sound only. */
        phys_sound_remote(r.wheel, r.throttle, &ps);
        b->snd_shaft = ps.shaft_rpm;
        b->snd_torque = ps.torque;
        b->snd_frac = ps.speed_frac;
        if (b->rm_wheels_due) {
            /* its stop's call: its wheel centres from R as the crew places its men (crew_track's, the car loaded) */
            PhysRival pr;
            float q[2];
            memset(&pr, 0, sizeof(pr));
            phys_state_rival(0, &pr);
            phys_aiw_q(b->front_z, q);
            for (k = 0; k < 4; k++) {
                b->crew_wheel[k][0] = pr.wc[k][0] - q[0];
                b->crew_wheel[k][1] = pr.wc[k][1];
                b->crew_wheel[k][2] = pr.wc[k][2] - q[1];
            }
            b->rm_wheels_due = 0;
        }
        phys_state_save(b->car);
    }
    reacquire(b);
    b->trig_met = 0;
    while (g_remote_cross_fn && g_remote_cross_fn(index, &line, &cross_t, &into)) {
        if (line < 0 || line > 2) continue;
        b->trig_met = bit[line];
        b->cross_t[line] = cross_t;
        /* The lap its machine timed at the line (its time into the lap there): opened from it when this machine has not
           seen the crossing that opened it (a race's first crossing from the grid, a machine's own lap out, is no timing
           point it sends), so that the lap counts here as there. */
        if (line == 0 && release && into > 5.0f && (!b->lap_open || !(b->s1 & 2))) {
            b->lap_open = 1;
            b->s1 = 3;
            g_stamp[index] = (float)(cross_t - into);
            b->lap_fuel = b->fuel;
        }
        if (bot_line(b)) line_event(index, clock);
        if (release) cross(b);
        b->trig_met = 0;
    }
    if (b->rm_st_due) remote_status_apply(b);
    if (bot_line(b)) line_event(index, clock);
    b->prev_valid = 1;
}

/* What the tick gives each of its steps. */
typedef struct TickArgs {
    float dt;
    int release;
    double clock_s;          /* the session's clock at the tick */
    float clock;             /* its float, the controller's copy */
    const float *player_pos; /* the human player's place for the rules on the track (0 in the pit lane, or none) */
    const float *drive_pos;  /* his place while he drives, the pit lane included */
    const float *reg_pos;    /* his place in the lane's register this tick */
    float player_speed;
    int sec_due, disc_due;   /* the once-a-second and the eight-times-a-second updates are due this tick */
} TickArgs;

/* One car's controller in the tick: the car, who it is for the rules, and what its steps hand on. */
typedef struct CarControl {
    Bot *b;
    int i;                   /* its index in the field; -1 the player's car, -2 the safety car */
    int is_sc, is_pl;
    int self;                /* its slot for the rules: SC_I, PL_ID or i */
    const float *pp, *pd, *pr; /* the human player for its rules on the track, its traffic, the lane's register */
    int parked;              /* at its stall, on its grid slot or in its garage */
    int ymode;               /* the caution's mode this tick */
    int slot_law;            /* the approach of its grid slot (slot_approach): 1 its speed law, 2 a ceiling, -1 stopped */
    float slot_want;
    PhysInput in;            /* its inputs, built step by step */
} CarControl;

/* One car's turn in the general pass. */
typedef struct CarPass {
    Bot *b;
    int i;                   /* its index in the field; -1 the player's car, -2 the safety car */
    int is_sc, is_pl;
    PhysInput in;            /* its controller's inputs */
    float before;            /* its fuel before its passes */
    uint64_t aip_c0, aip_c1; /* its cost's clocks: the pass's start and the end of its passes */
} CarPass;

/* Which of the game's periodic updates of the AI cars this tick meets. */
static void tick_due(TickArgs *tick) {
    /* The game's once-a-second update of the AI cars (fuel, tyres, tables), every 360th step: every 40th tick. A new
       session restarts the count. The next one is a second after the last one due, met to half a tick, not a second
       after the tick that met it, which the clock's rounding would make 41 ticks (1.025 s for each second of fuel, wear
       and warm-up). */
    if (g_sec_next > tick->clock + 2.0f) g_sec_next = tick->clock;
    if (tick->dt > 0 && tick->clock >= g_sec_next - 0.5f * tick->dt) {
        tick->sec_due = 1;
        g_sec_next += 1.0f;
        if (g_sec_next < tick->clock) g_sec_next = tick->clock + 1.0f;
    }
    /* Eight times a second, as the game's 45th step: the discs of the cars of the AI's physics (spec_objets_etat 7),
       every 5th tick, met the same way. */
    if (g_disc_next > tick->clock + 1.0f) g_disc_next = tick->clock;
    if (tick->dt > 0 && tick->clock >= g_disc_next - 0.5f * tick->dt) {
        tick->disc_due = 1;
        g_disc_next += 0.125f;
        if (g_disc_next < tick->clock) g_disc_next = tick->clock + 0.125f;
    }
}

/* The human player's car, the loaded one here: its place, the readers' point (g_pl_x), from the given pose, and its
   point R; the player's places of the tick become that point. */
static void tick_player_place(TickArgs *tick) {
    float l[3];
    int k;
    phys_body(g_player_rival.pos, g_player_rival.rot, g_player_rival.vel);
    phys_place_offset(l);
    for (k = 0; k < 3; k++) g_pl_x[k] = tick->drive_pos[k] + g_player_rival.rot[k] * l[0] + g_player_rival.rot[3 + k] * l[1] + g_player_rival.rot[6 + k] * l[2];
    if (!g_pl_ai) phys_ref_point(spin_front_z(0), g_pl_ref);
    tick->drive_pos = g_pl_x;
    if (tick->player_pos) tick->player_pos = g_pl_x;
}

/* What every controller of the tick reads: the player's car as a rival, the clocks, the pit lane's limit, the
   player's timing, the race's safety car parked, the pit exit's file. */
static void tick_shared_state(const TickArgs *tick, float pit_vp, int pit_open) {
    g_player_rival.id = -1;
    if (g_player_on && g_hold) g_player_rival.mass = phys_ai_mass();
    g_player_rival.box = g_veh0.box;
    memcpy(g_player_rival.lo, g_veh0.box_lo, sizeof(g_player_rival.lo));
    memcpy(g_player_rival.hi, g_veh0.box_hi, sizeof(g_player_rival.hi));
    memcpy(g_player_rival.cg, g_veh0.cg, sizeof(g_player_rival.cg));
    g_clock_s = tick->clock_s;
    g_ai_clock = tick->clock;
    g_pit_open = pit_open;
    /* The lane's limit Vp as the game keeps it (race_pit_vp): the line speed of state 9, the wp_wpse point's speed, the
       caps' floor 0.9 Vp of state 8. */
    g_pit_ms = pit_vp > 1.0f ? pit_vp : game_kph_ms(80.0f);
    /* The player's place along the lap and their crossings of the line (spec_safetycar 3.5), followed in the pit lane
       too: the order reads their timing sector (spec_classement 2). The queue still counts only their crossings on the
       track. */
    if (g_pl_timed && tick->dt > 0) {
        if (player_line() && g_player_on) line_event(FORM_PLAYER, tick->clock_s);
        if (g_fpl.tsec >= 1) g_fpl.ran = 1;
    } else if (!g_pl_timed) {
        g_fpl.seen = 0;
    }
    /* Every session but a test day has its safety car from the start, parked on [AUX] 1 (on a multiplayer client when
       the server says so, ai_net_sc). */
    if (sc_in_session() && !g_lead.loaded && !g_lead.tried && !g_sc_remote) {
        g_lead.tried = 1;
        sc_park_home();
    }
    /* The 0.8 s file starts when the pit exit opens, not during the red light. */
    if (tick->release && g_pit_open) g_ai_run += tick->dt;
}

/* The human player's car between two ticks: its acceleration and expected speed, and its marks of a slow car. */
static void player_motion(const TickArgs *tick) {
    /* The player's acceleration 0.2 (|V + G 1 s| - |V|), G from the velocity change of the tick (at every waypoint
       step, the pit lane included), and their expected speed e = min(0.7 corner speed, max(0.8 v, e + 0.7 available
       acceleration dt)) with their marks, on the track only. */
    float *vv = g_player_rival.vel, gx, gy, gz, s0, s1;
    gx = (vv[0] - g_pl_vprev[0]) / tick->dt;
    gy = (vv[1] - g_pl_vprev[1]) / tick->dt;
    gz = (vv[2] - g_pl_vprev[2]) / tick->dt;
    s0 = sqrtf(vv[0] * vv[0] + vv[1] * vv[1] + vv[2] * vv[2]);
    s1 = sqrtf((vv[0] + gx) * (vv[0] + gx) + (vv[1] + gy) * (vv[1] + gy) + (vv[2] + gz) * (vv[2] + gz));
    if (s0 > 0.01f) g_player_acc = 0.2f * (s1 - s0);
    g_pl_gacc[0] = gx;
    g_pl_gacc[1] = gy;
    g_pl_gacc[2] = gz;
    memcpy(g_pl_vprev, vv, sizeof(g_pl_vprev));
    /* A slow human car's marks: not while the AI drives the player's car (its own are an AI car's, spec 4.6). */
    if (g_player_on && PT->ok && !g_pl_ai) {
        int w = nearest_branch(g_pl_x[0], g_pl_x[2], 0);
        if (w >= 0 && w < g_geo_n) {
            float ap = accel_at(sim_fmaxf(g_pl_ep, s0), g_kap[0][w], w), lim = 0.7f * corner_v(g_kap[0][w], w, 0);
            g_pl_ep += 0.7f * sim_fmaxf(ap, 0) * tick->dt;
            if (g_pl_ep < 0.8f * s0) g_pl_ep = 0.8f * s0;
            if (g_pl_ep > lim) g_pl_ep = lim;
            {
                TrackPoint wp, nx;
                float vproj = 0, hd = 0;
                if (wp_line(w, &wp) && wp.next >= 0 && wp_line(wp.next, &nx)) {
                    float sx = nx.x - wp.x, sz = nx.z - wp.z, sl = sqrtf(sx * sx + sz * sz);
                    if (sl > 1.0e-3f) vproj = (vv[0] * sx + vv[2] * sz) / sl;
                    hd = fabsf(wrap_pi(sim_atan2f(g_player_rival.rot[6], g_player_rival.rot[8]) - sim_atan2f(-sx, -sz)));
                }
                if (s0 > 40.0f || (g_pl_ep > 0.1f && s0 / g_pl_ep > 0.8f)) g_pl_tok = tick->clock;
                /* Only on the track (0x5978: the widths + 1 m at its waypoint; the same test at the human car's
                   mark as for an AI car's). */
                float plat = point_lat(&wp, g_pl_x);
                int pon = !(wp.width_l > 0.5f && wp.width_r > 0.5f) || (plat > -(wp.width_l + 1.0f) && plat < wp.width_r + 1.0f);
                if (wp.branch == 0 && pon && (tick->clock - g_pl_tok > 3.0f || hd > 0.7f) && g_pl_ep > vproj && wp.prev >= 0) {
                    TrackPoint b1;
                    int k2 = wp_line(wp.prev, &b1) && b1.prev >= 0 ? b1.prev : wp.prev;
                    TrackPoint pk;
                    if (k2 >= 0 && k2 < g_mk_n && wp_line(k2, &pk) && !pk.wpse) {
                        float lc = point_lat(&pk, g_pl_x), wdt = car_span(), vm = vproj > 0 ? vproj : 0;
                        if (g_mk_until[k2] >= g_clock_s) {
                            if (vm <= g_mk_v[k2]) {
                                if (g_mk_lo[k2] <= g_mk_hi[k2] && lc - wdt < g_mk_lo[k2]) g_mk_lo[k2] = lc - wdt;
                                if (g_mk_lo[k2] <= g_mk_hi[k2] && lc + wdt > g_mk_hi[k2]) g_mk_hi[k2] = lc + wdt;
                                g_mk_v[k2] = vm;
                                g_mk_who[k2] = -2;
                            }
                        } else {
                            g_mk_lo[k2] = lc - wdt;
                            g_mk_hi[k2] = lc + wdt;
                            g_mk_v[k2] = vm;
                            g_mk_who[k2] = -2;
                        }
                        g_mk_until[k2] = g_clock_s + 0.25f;
                        g_mk_gen++;
                    }
                }
            }
        }
    }
}

/* The green after a formation: every car leaves its formation mode. */
static void formation_green(const TickArgs *tick) {
    int i;
    /* Green: the rolling field keeps its file to the line, no speed limit, line changes locked 4 to
       13.98 s; the formation is over. */
    int rolling = g_form == 2;
    for (i = 0; i < g_count; i++) {
        Bot *b = &g_bot[i];
        if (b->form == 17) {
            b->keep_file = 1;
            b->line_lock = tick->clock + 0.02f * (float)(200 + game_rand() % 500);
            b->off1 = 0;
            /* Status 9 until the line; the cars ahead of the player are watched for a pass before it. */
            b->ystat = 9;
            b->yahead = g_fpl.on && b->fx > g_fpl.x + 1.0f;
        }
        b->form = 0;
        b->form_done = 0;
        b->force_on = 0;
        b->slot_armed = 0;
    }
    if (g_pl_ai) {
        Bot *b = &g_bot[PL_ID];
        if (b->form == 17) {
            b->keep_file = 1;
            b->line_lock = tick->clock + 0.02f * (float)(200 + game_rand() % 500);
            b->off1 = 0;
            b->ystat = 9;
        }
        b->form = 0;
        b->form_done = 0;
        b->force_on = 0;
        b->slot_armed = 0;
    }
    if (rolling && g_fpl.on) {
        g_pl_ystat = 9;
        g_yel_track = 1;
        g_restart_head = -3;
    }
    g_fpl.on = 0;
    g_file_n[0] = g_file_n[1] = 0;
    g_form = 0;
    if (g_lead.on) g_sc_off = 4;
    g_lead.on = 0;
}

/* The field's rules of the tick before the controllers: the start's lanes, the tick's count, the AI to AI
   collisions' rate, the drafting, the marks, the order, then the walks and passes that run ahead on the workers. */
static void field_rules(const TickArgs *tick) {
    if (g_race.race && tick->release && !g_start_done) {
        g_start_done = 1;
        start_lanes(tick->player_pos, tick->clock);
    }
    if (tick->dt > 0) g_tick_n++;
    mech_notes();
    /* The rivals the player's step was given include every AI car: none of them may meet that list (it would meet
       itself); each AI step is given its own (set_traffic). */
    phys_set_rivals(0, 0);
    {
        int rate = (int)settings_value("AI to AI Collision Rate", 20.0f), every;
        if (rate < 1) rate = 1;
        if (rate > 40) rate = 40;
        every = (int)rintf(40.0f / (float)rate);
        if (every < 1) every = 1;
        if (every > 40) every = 40;
        g_aiai_due = g_tick_n % (unsigned)every == 0;
    }
    /* Drafting at 8 Hz, every 5th tick of 1/40 s (the game's step multiple of 45), from the cars as they are. */
    if (tick->dt > 0 && g_tick_n % 5 == 0) draft_update();
    step_marks(tick->clock, tick->dt);
    if (tick->dt > 0) order_step(tick->player_pos);
    if (g_hold) phys_state_save(g_hold);
    ahead_begin(tick->dt);
    walk_ahead_begin(tick->dt);
}

/* The car's place in the session: its plan, its slot after the formation, its place in the field, and the player's
   car when the session's phase changes or the formation starts. */
static void control_session(CarControl *ctl, const TickArgs *tick) {
    Bot *b = ctl->b;
    if (!b->plan_ready) plan_session(b);
    /* Stopped off its slot after the formation: put back every 6 s. */
    if (b->form_done && b->state == ST_GRID && g_form == 1 && tick->clock >= b->mis_t + 6.0f) {
        b->mis_t = tick->clock;
        if (!slot_aligned(b)) put_on_slot(b);
    }
    if (!ctl->is_sc && !ctl->is_pl && g_order_race && b->state != ST_GARAGE && b->state != ST_GRID && b->state != ST_STOP && g_place[ctl->i] > 0 &&
        g_ai_clock >= b->form_next) {
        b->form_next = g_ai_clock + 5.0f;
        form_check(b, g_place[ctl->i], g_field);
    }
    if (ctl->is_pl && b->state == ST_GRID && g_race.phase != g_pl_phase) {
        /* The player's car waiting (state 0): at the change of the session's phase to the green outside a race (the
           session's start: its pit exit turns green with it) the car's AI is reset (the player's car only: the
           field's cars wait in their garage, 13): racing now, it drives out of its garage. In a race the green
           below takes it from where it stands (6). */
        if (g_race.phase == 5 && !g_race.race) {
            pl_reset(b, 0, 0, 0, tick->clock_s);
            ai_reloc_note(-1, "green-reset", b->pos, b->pos, b->leaving ? "(out of its garage)" : "");
        }
        g_pl_phase = g_race.phase;
    }
    if (ctl->is_pl && b->state == ST_GRID && g_race.phase == 3 && g_form && !b->form_done) {
        /* The formation's phase: a car waiting, not stopped on its slot after the formation (state 1), takes the
           formation's mode from where it stands (20, then 17 or 24 by the start), as the field's cars at the
           formation's start (ai_form_begin). */
        if (pits_at(b->pos)) {
            b->state = ST_TRACK;
            b->branch = 1;
            b->wp = near_on(b->pos, 1);
            if (b->wp < 0) b->wp = nearest_branch(b->pos[0], b->pos[2], 1);
        } else {
            leave_slot(b);
        }
        b->force_on = 0;
        if (g_fpl.on && !b->left_form) b->form = g_form == 1 ? 24 : 17;
    }
}

/* The green and the finish: off the grid slot, the first lap opened, to the pits once finished, the start lane
   fading. */
static void control_green(CarControl *ctl, const TickArgs *tick) {
    Bot *b = ctl->b;
    if (b->state == ST_GRID && tick->release && (g_race.race || !ctl->is_pl)) {
        leave_slot(b);
        /* A race's first lap is timed from the green, as the player's: with the grid past the line, the first
           crossing completes lap 1 (it only opened the lap, one lap short in the order). */
        if (g_race.race && !b->lap_open && !ctl->is_pl) {
            b->lap_open = 1;
            g_stamp[ctl->i] = tick->clock;
            b->lap_fuel = b->fuel;
        }
        if (g_race.race) b->s1 = 0;
    }
    if (b->finished == 1 && tick->clock >= b->finish_at && b->state == ST_TRACK) b->want_pit = 1;
    if (b->state == ST_TRACK && b->start_off != 0) {
        /* The start lane holds for 100 m after the green, then fades 0.02 m per step. */
        if (b->start_run < 100.0f) {
        } else if (b->start_off > 0.02f) {
            b->start_off -= 0.02f;
        } else if (b->start_off < -0.02f) {
            b->start_off += 0.02f;
        } else {
            b->start_off = 0;
        }
    }
}

/* Out of the garage when the session lets the car go. */
static void control_garage_exit(CarControl *ctl, const TickArgs *tick) {
    Bot *b = ctl->b;
    /* Autocalibrate AI Mode: the start of the learning at the car's first tick of a test day (its phase 5 from the
       opening). */
    if (!ctl->is_sc && !ctl->is_pl && !b->lr_seen && g_race.kind == 0 && tick->release) lrn_begin(b);
    /* Outside a race a car waits in its garage (state 0) until its first tick in the session's green (phase 5):
       then its garage's way out (13) without a delay. Nothing after that reads the phase or the pit exit's light
       (spec_stands 12): the end of the session (phase 8) holds no car in its garage; what keeps a car there is its
       session over (done: its status not 0 at its last stop, its relays used). */
    if (!ctl->is_sc && !g_race.race && g_race.phase == 5) b->green_go = 1;
    if (!ctl->is_sc && b->state == ST_GARAGE && !b->finished && !b->retired && tick->release &&
        (g_race.race ? g_pit_open : b->green_go) && track_line_count() > 0 &&
        (g_race.race ? g_ai_run >= b->release : (b->lr_go || garage_exit(b, tick->clock, ctl->pr, tick->player_speed) || exit_push(b)))) {
        b->lr_go = 0;
        /* Out of the garage: straight along GarOri with the wheel centred until GarageDepth from the
           spot, without the lane limit; then the lane line. */
        int br, join;
        b->state = ST_PIT;
        b->lane_out = 0;
        b->lane_entry = 0;
        b->outbound = 1;
        b->pit_mark = 1;
        b->to_box = 0;
        b->leaving = 1;
        b->exit_phase = 0;
        b->force_on = 0;
        b->stall_brake = 0;
        b->lat_set = 0;
        br = b->branch;
        join = lane_join(b, &br);
        if (join >= 0) {
            b->branch = br;
            b->wp = join;
        } else {
            b->wp = ahead_of(b, b->branch);
            if (b->wp < 0) b->wp = nearest_branch(b->pos[0], b->pos[2], b->branch);
        }
    }
}

/* Out of the pit stall once served. */
static void control_stall_exit(CarControl *ctl, const TickArgs *tick) {
    Bot *b = ctl->b;
    /* The port's animated crew of the car (crew_track): its stop over once it is back on the track or in its garage. */
    if (b->crew_on && (b->state == ST_TRACK || b->state == ST_GARAGE || b->state == ST_GRID)) b->crew_on = 0;
    if (b->state == ST_STOP && !g_race.race) {
        /* Outside a race the car leaves its stall for its garage once served (serve_home). */
        b->speed = 0;
        if (tick->clock >= b->stop_until) serve_home(b);
    } else if (b->state == ST_STOP) {
        b->speed = 0;
        if (tick->clock >= b->stop_until && g_pit_open && !lane_busy_behind(b, ctl->pr, tick->player_speed)) {
            TrackPoint p;
            b->need_fuel = 1;
            /* Tyres and repair as the crew planned them, done with the fuel at the car's next step. */
            b->need_service = 1;
            b->last_burn = 0;
            b->state = ST_PIT;
            b->lane_out = 0;
            b->outbound = 1;
            b->to_box = 0;
            b->stall_brake = 0;
            /* Out of the stall: steer to full lock toward the lane (a target far past it, on the side away
               from the stall) until 0.37 rad off the stall heading, then back to the lane line. */
            {
                TrackPoint lane;
                float side = 1.0f;
                if (b->stop_wp >= 0 && wp_line(b->stop_wp, &lane)) side = point_lat(&lane, b->stall) > 0 ? 1.0f : -1.0f;
                b->exit_phase = 10;
                b->force_on = 1;
                b->force_lat = -30.0f * side;
            }
            {
                int br = b->branch, join = lane_join(b, &br);
                if (join >= 0) {
                    b->branch = br;
                    b->wp = join;
                    b->lat_set = 0;
                } else if (b->stop_wp >= 0 && wp_line(b->stop_wp, &p) && p.next >= 0 && p.next != b->stop_wp) {
                    b->wp = p.next;
                } else {
                    b->wp = ahead_of(b, b->branch);
                }
            }
        }
    }
}

/* The safety car's own rules, then the car's wish to stop: fuel, the pit decision at the line, the pits closed by a
   caution, the way to the lane. */
static void control_pit_wish(CarControl *ctl, const TickArgs *tick) {
    Bot *b = ctl->b;
    if (ctl->is_sc) sc_control(b, tick->clock);
    if (!ctl->is_sc && !(AV->k > 0) && b->fuel < 0.3f && b->state == ST_TRACK) b->want_pit = 1;
    if (b->line_check > 0 && tick->clock >= b->line_check) {
        b->line_check = 0;
        /* The learning car's lap first, then the pit decision. */
        lrn_lap(b);
        decide_pit(b);
    }
    if (!ctl->is_sc && (g_ai_yel.pits_closed || g_ai_yel.state == 2) && b->state == ST_TRACK && b->want_pit && !b->finished) {
        /* Pits closed by the caution (and in its state 2 the AI asks for no stop at all): a car not yet in the lane
           gives up its request; back in the queue. */
        b->want_pit = 0;
        if (b->yel == 14) b->yel = g_ai_yel.state > 1 && b->ystat == 10 ? 21 : 0;
    }
    if (!ctl->is_sc && b->state == ST_TRACK && b->want_pit && b->stop_wp < 0) {
        b->state = ST_PIT;
        b->lane_out = 0;
        b->outbound = 0;
        b->to_box = 1;
    }
}

/* The player's car waiting on its own physics; 1 when that is its whole controller this tick. */
static int control_player_waits(CarControl *ctl, const TickArgs *tick) {
    Bot *b = ctl->b;
    if (ctl->is_pl && b->state == ST_GRID && b->car && g_hold && tick->dt > 0) {
        /* The player's car waiting (state 0, brake 1, throttle 0, the wheel straight), on its own physics as every
           AI car of the game: one still moving when the AI took it stops so, and an engine stopped with the AI's
           starter armed (the getting in with AI Controls Driver) starts while it waits. (The port parks the field's
           waiting cars, at rest, without their physics.) */
        phys_state_use(b->car);
        pull_car(b);
        memset(&ctl->in, 0, sizeof(ctl->in));
        ctl->in.brake = 1.0f;
        wait_pedals(b, &ctl->in.throttle, &ctl->in.brake);
        b->brake = ctl->in.brake;
        b->thr_out = ctl->in.throttle;
        b->cmd = ctl->in;
        b->cmd_on = 1;
        phys_state_save(b->car);
        ahead_push(b, ctl->is_sc);
        return 1;
    }
    return 0;
}

/* The car served at its stall; 1 when that is its whole controller this tick. */
static int control_serviced(CarControl *ctl, const TickArgs *tick) {
    Bot *b = ctl->b;
    if (b->state == ST_STOP && b->svc_jacks && b->car && g_hold && tick->dt > 0) {
        /* Served at its stall: the game's AI car is no fixed thing there, its physics runs on, brake held, and the
           crew's jacks lift the ground under its wheels. */
        float lift[4];
        int w;
        /* The stop's time and the fuel's flow read the session's double (at 53 bits, the stop's time stored as a
           float). */
        jack_lifts(AV, svc_menu(b, AV), (float)(g_clock_s - b->svc_t0) - b->svc_jack_delay, b->svc_tyres, lift);
        /* ~Pit Crew Sets The Minimum Stop: a wheel the law has dropped held up until its crew's man is done */
        for (w = 0; w < 4; w++) {
            if (b->svc_hold[w] > 0 && b->svc_lifted[w] && tick->clock >= b->svc_down0[w] && tick->clock < b->svc_hold[w]) lift[w] = 0.096f;
        }
        /* an air-jack crew: the whole car as one */
        if (b->svc_one_lift) jacks_one_lift(lift);
        phys_state_use(b->car);
        phys_ai_jacks(lift);
        if (b->svc_flow && g_clock_s > b->svc_flow_t0) {
            /* The fuel's flow: FuelTime[0] L/s from its start, up to the target. */
            phys_set_fuel(sim_fminf(b->fuel_target > 0 ? b->fuel_target : AV->cap, b->svc_from + (g_clock_s - b->svc_flow_t0) * AV->fill));
            b->fuel = phys_fuel();
        }
        memset(&ctl->in, 0, sizeof(ctl->in));
        ctl->in.brake = 1.0f;
        ctl->in.select_gear = 0;
        b->brake = 1.0f;
        b->thr_out = 0;
        b->cmd = ctl->in;
        b->cmd_on = 1;
        phys_state_save(b->car);
        ahead_push(b, ctl->is_sc);
        return 1;
    }
    return 0;
}

/* The advantage memory fading, and a parked car or one without physics this tick; 1 when that is its whole
   controller. */
static int control_parked(CarControl *ctl, const TickArgs *tick) {
    Bot *b = ctl->b;
    /* Every 5 s, every car the AI drives but the player's (the AI's control type, a state above 4 and a current
       waypoint, in any session): the advantage memory fades. */
    if (!ctl->is_pl && !ctl->parked && b->car && g_hold && tick->dt > 0 && (b->state == ST_TRACK || b->state == ST_PIT) && b->wp >= 0 &&
        b->adv_next < tick->clock) {
        b->adv_next = tick->clock + 5.0f;
        fade_advantage(b);
    }
    if (ctl->parked || !b->car || !g_hold || !(tick->dt > 0)) {
        if (ctl->parked) b->speed = 0;
        /* A car that finished the race, put away: 15 s later its driver has left it (bot_removal's rule for a car
           that stands still; a parked car's physics is not run). */
        if (ctl->parked && b->finished && !b->driver_out && tick->dt > 0 && b->car) {
            b->rm_t += tick->dt;
            if (b->rm_t > 15.0f) {
                /* Its engine smoke goes out (every 15 s, in any session); in a race the driver leaves the car. */
                b->rm_t = 0;
                phys_state_use(b->car);
                phys_ai_effects_off();
                phys_state_save(b->car);
                if (g_race.race) b->driver_out = 1;
            }
        }
        return 1;
    }
    return 0;
}

/* The car's state taken in before its plan: the crew, the jacks, an impulse owed, the fuel and the service, the way
   out of the garage or the stall, the waypoints, the retirement, the line in formation and the caution's mode. */
static void control_prepare(CarControl *ctl, const TickArgs *tick) {
    Bot *b = ctl->b;
    /* Its buffer is the live car until its save below (no copy; PORTING "Cost of the simulation"). */
    phys_state_use(b->car);
    if (!ctl->is_sc && !ctl->is_pl) crew_track(b, tick->clock);
    if (b->svc_jacks) {
        /* The service is over: off its jacks. */
        static const float down[4] = {0, 0, 0, 0};
        phys_ai_jacks(down);
        b->svc_jacks = 0;
    }
    if (b->pend_on) {
        phys_apply_impulse(b->pend_imp, b->pend_pt);
        b->pend_on = 0;
    }
    pull_car(b);
    if (b->need_fuel) {
        phys_set_fuel(b->fuel_target > 0 ? b->fuel_target : AV->cap);
        b->need_fuel = 0;
        b->fuel = phys_fuel();
        b->lap_fuel = b->fuel;
    }
    if (b->need_service) {
        /* The tyres and the repair were done at the service's start (service_start): the crew's plan is over. */
        b->need_service = 0;
        b->svc_mask = b->svc_repair = 0;
    }
    if (b->leaving) {
        float ref[2], lx, lz;
        bot_ref(b, ref);
        lx = ref[0] - b->home[0];
        lz = ref[1] - b->home[2];
        if (lx * lx + lz * lz >= g_ai_garage_depth * g_ai_garage_depth) {
            b->leaving = 0;
            b->lat_set = 0;
            /* "lanelog": the end of the straight out of the garage, its speed (manual, "AI: the launch holds the
               engine's speed (the game's rule)") */
            if (g_lane_log) lane_note(b, "garage-out", b->veh_file);
        }
    }
    if (b->exit_phase == 10 && fabsf(wrap_pi(b->yaw - b->stall_yaw)) > 0.37f) {
        b->exit_phase = 19;
        b->force_on = 0;
        b->lat_set = 0;
    } else if (b->exit_phase == 19) {
        TrackPoint cur;
        exit_line(b);
        if (b->wp >= 0 && wp_line(b->wp, &cur) && fabsf(wrap_pi(b->yaw - track_heading(&cur))) < 0.25f) b->exit_phase = 0;
    }
    /* The waypoint step's passage and search run for every car at every AI tick, whatever its state: on the
       straight out of the garage too (state 11), where the nose passes the lane's waypoint it was given at once. */
    reacquire(b);
    approach_stall(b);
    retire_check(b, tick->clock);
    if (b->retired == 1) retire_aim(b);
    /* The line's wander rises from a reset; not for the player's car (spec_controle_ia 4.3: it stays 0). */
    if (b->wob_rho < 1.0f && !ctl->is_pl) b->wob_rho += tick->dt;
    if (b->form || b->keep_file) {
        /* Formation and the run to the line: the parity line, set directly, no lateral offset. */
        b->line = b->fline;
        b->fade_w = 0;
        b->off1 = b->off2 = 0;
    }
    if (b->keep_file && !b->form) {
        /* Mode 7: a high side timer still running is held 1 s ahead, the low one always is: no pass on the low
           side, none on the high side while a car is there. */
        if (tick->clock < b->side_hi) b->side_hi = tick->clock + 1.0f;
        if (tick->clock > b->side_lo) b->side_lo = tick->clock + 1.0f;
    }
    /* The caution's mode this tick (its A below): the file's of the last tick, or 22 by the anti-contact rule. */
    ctl->ymode = b->yel;
    if (b->yel == 21 || b->yel == 22) yel_drive(b, ctl->self);
    /* t*: for 2 s after a car joins the caution queue, every car marks its own waypoint at its speed. */
    if (!ctl->is_sc && tick->clock < g_tstar && b->state == ST_TRACK && !b->retired) post_full(b, ctl->self, 0.1f);
    aim_prepare(b);
    if (b->pro_o1) pl_prologue_offset(b);
}

/* The speeds the car may drive at: its plan, its margin, ceiling A as its mode sets it, then the traffic's ceilings. */
static void control_speed_caps(CarControl *ctl, const TickArgs *tick) {
    Bot *b = ctl->b;
    uint64_t prof_t1;
    arm_mistake(b);
    prof_t1 = prof_now();
    plan_speed(b, ctl->self);
    prof_add(PROF_AI_PLAN, prof_now() - prof_t1);
    {
        int k, slot = b->hist_i;
        if (slot < 0 || slot > 2) slot = 0;
        if (!b->hist_on) {
            for (k = 0; k < 3; k++) b->spd_hist[k] = b->h_now;
            b->hist_on = 1;
        }
        b->margin_h = sign_damper(b, blend3(b->spd_hist, slot, b->h_now, 2.0f, 1.5f, 1.0f, 4.5f));
    }
    /* A as the mode sets it before the traffic: the file law in formation; in the caution queue the first file at
       least 0.8 Vf, the second file Vf until t* and at least 0.75 Vf with several lines, to the pits the file law
       alone. The traffic lowers it further; the anti-contact rule reads this one. */
    b->a_mode = 500.0f;
    if (b->form) b->a_mode = sim_fminf(b->a_mode, file_speed(b));
    /* The way down to a slot without its branch (the port's profile, slot_approach): with the file law. */
    if (ctl->slot_law == 2) b->a_mode = sim_fminf(b->a_mode, ctl->slot_want);
    if ((ctl->ymode == 21 || ctl->ymode == 22 || ctl->ymode == 14) && b->state == ST_TRACK) {
        float fs = file_speed(b);
        if (ctl->ymode == 22) fs = sim_fmaxf(fs, 0.8f * g_vf);
        if (ctl->ymode == 21) {
            if (tick->clock < g_tstar && fs < g_vf) fs = g_vf;
            if (g_lines > 1 && fs < 0.75f * g_vf) fs = 0.75f * g_vf;
        }
        b->a_mode = sim_fminf(b->a_mode, fs);
    }
    prof_t1 = prof_now();
    traffic_step(b, ctl->self, ctl->pd, tick->player_speed, tick->clock, tick->dt);
    prof_add(PROF_AI_TRAFFIC, prof_now() - prof_t1);
    if (ctl->is_sc) {
        /* Its traffic step keeps the lateral bounds only; A and B are what they were before it (spec_safetycar
           3.3.2). */
        b->cap_a = 500.0f;
        b->cap_b = 999999.0f;
    }
    b->cap_a = sim_fminf(b->cap_a, b->a_mode);
    /* ~Shared Stall Waits A Lap: held short of its taken stall (hold_for_stall), without the traffic's 5 m/s floor. */
    if (b->stall_hold) b->cap_a = sim_fminf(b->cap_a, b->hold_v);
    /* ~AI Careful In Pit Lane: behind a car in its path in the lane (lane_care), without the floor either. */
    if (b->care_on) b->cap_a = sim_fminf(b->cap_a, b->care_v);
}

/* The gear and the steering, the line chosen after them, the recovery's reverse. */
static void control_steer(CarControl *ctl, const TickArgs *tick) {
    Bot *b = ctl->b;
    memset(&ctl->in, 0, sizeof(ctl->in));
    ctl->in.select_gear = choose_gear();
    /* Stopped at its stall this tick (approach_stall): the stop puts the gear in neutral at once (the real game's
       recordings 035, 037 and 039: gear 0 from the row the car is set on its stall), as the service's tick does
       after it. */
    if (b->state == ST_STOP) ctl->in.select_gear = 0;
    ctl->in.ai_engine_cut = b->engine_cut;
    b->engine_cut = 0;
    aim_steer(b, &ctl->in);
    /* Each side free of a car alongside, for the next tick's bounds (not the safety car). */
    if (!ctl->is_sc) {
        b->free_lo = tick->clock > b->side_lo;
        b->free_hi = tick->clock > b->side_hi;
    }
    /* The line part of the same block (after the traffic, the lateral law, the steering and the pedals of the
       tick): the state 8's inside line, the preferred line; its change is read from the next tick on. The traffic's
       own requests of this tick (side by side with several lines) come first. */
    if (!ctl->is_sc && b->rec == REC_NONE && !b->retired && !b->form && !b->keep_file && b->yel != 21 && b->yel != 22)
        choose_line(b, ctl->self, ctl->pp, tick->clock);
    if (b->leaving) ctl->in.steer = 0;
    if (b->rec == REC_BACK || b->rec == REC_UNSTICK) {
        /* Reverse: gear -1 and the steering mirrored. */
        ctl->in.steer = -ctl->in.steer;
        ctl->in.select_gear = -1;
    } else if (b->rec == REC_STOP) {
        ctl->in.steer = 0;
    }
    if (b->rec != REC_BACK && b->rec != REC_UNSTICK && b->state == ST_TRACK && phys_gear() < 1) ctl->in.select_gear = 1;
    if (!b->form && !ctl->is_sc) recover_step(b, tick->clock);
    if (b->rec == REC_STOP) ctl->in.steer = 0;
    /* The marks of the recovery, the retirement and the return to health: the tick's, before the passes. */
    if (!ctl->is_sc) warn_behind(b, ctl->self, tick->clock, 0);
}

/* The pedals: the planner's pass, the ceilings' passes, the brake scale, the overrides of the recovery, the
   retirement and the slot, then the smoothing over the last three ticks. */
static void control_pedals(CarControl *ctl, const TickArgs *tick) {
    Bot *b = ctl->b;
    float hold, thr, brk, err, cut, bmax, coast, capb, x, v = b->speed;
    int slot, road, fwd = PT->drive == 2;
    slot = b->hist_i;
    if (slot < 0 || slot > 2) slot = 0;
    err = b->margin_h;
    {
        hold = phys_ai_hold(v);
        bmax = phys_ai_brake_max();
        /* The coasting band: the drag at the car's speed less what its wake takes away (drafting), at least
           0.05 (pedal_pass). */
        coast = PT->ok ? PT->kt * v * v / PT->m - drafting(b, PT) : 0.05f;
        thr = 1.0f;
        brk = 0;
        /* Planner pass: brake band 2 dt / f1, wide in a corner taken near the limit. */
        pedal_pass(err, 0.5f, 2.0f * tick->dt / sim_fmaxf(b->f1, 0.01f), b, coast, hold, bmax, fwd, &thr, &brk);
        /* The stop at the stall (approach_stall) is the walk's own output (throttle 0 and brake 1 among the
           planner's pedals), so the passes keep it and the brake scale below weighs it: above 20 m/s f1 (0.5 on
           a lane outside a race), up to 1 at 15 m/s. The real game's recordings 035, 037 and 039 (the stop 10 m
           past the stall at Brianza_JR, from 22 m/s): the brake 0.50 down to 20 m/s, then rising to 1.0 at 15
           m/s. */
        if (b->stall_brake || (b->stall_hold && b->hold_v < 0.5f) || (b->care_on && b->care_v < 0.5f)) {
            thr = 0;
            brk = 1.0f;
        }
        /* Steering cut, after the planner, not on front-wheel drive. */
        if (!fwd) {
            cut = ctl->in.steer >= 0 ? ctl->in.steer : -ctl->in.steer;
            if (cut > 0.2f) {
                if (cut > 0.7f) cut = 0.7f;
                if (v > 20.0f) thr *= 1.0f - 0.25f * cut;
            }
        }
        /* Ceiling B (the pit limit enters here in the lane), then ceiling A. */
        capb = b->cap_b;
        if (!ctl->is_sc && b->state == ST_PIT && pit_limited(b) && g_pit_ms < capb) capb = g_pit_ms;
        if (ctl->is_sc) {
            /* Its line speed Vf is a hard ceiling, never reset (in the lane going in, none), with a floor of
               0.9 Vp while it wants the pits, 5 m/s otherwise. The ceiling only lifts in a lane it took from
               the track since it asked for the pits (state 8): leaving its place through the lane ([AUX] 1,
               outbound) it keeps Vf. */
            float line_v = (b->state == ST_PIT && g_lead.want_pit && !b->outbound) ? 500.0f : g_vf;
            float floor_v = g_lead.want_pit ? 0.9f * g_vp_form : 5.0f;
            capb = sim_fmaxf(sim_fminf(capb, line_v), floor_v);
            b->cap_b = capb;
        }
        /* While the safety car is out (its state's first byte), every controller, the safety car's own
           included: within 5 m/s of ceiling A and with the hold throttle h not above the throttle, the throttle
           goes no higher than h (1 + x) under A or h (1 - x) + x over it, x = 0.2 (A - v); before the passes of
           B and A. The queue behind the safety car thus closes on its file law on a throttle near the hold one
           instead of the passes' full throttle and lift (spec_speed 3.4 point 6, the flag identified). */
        if (sc_is_on() && fabsf(v - b->cap_a) < 5.0f && hold <= thr) {
            float x = (b->cap_a - v) * 0.2f, t = x <= 0 ? hold * (x + 1.0f) : hold * (1.0f - x) + x;
            if (t < thr) thr = t;
        }
        pedal_pass(capb - v, 0.5f, 2.0f * tick->dt, b, coast, hold, bmax, fwd, &thr, &brk);
        pedal_pass(b->cap_a - v, 0.5f, sim_fmaxf(tick->dt, 0.5f - 0.02f * (float)b->queue), b, coast, hold, bmax, fwd, &thr, &brk);
        slip_freeze_mark(b, tick->dt);
        if (g_ai_clock > b->place_t + 1.0f) slip_reaction(b, &thr);
        if (g_ai_clock < b->half_brk_until) brk *= 0.5f;
        if (g_ai_clock < b->half_thr_until) thr *= 0.5f;
        road = b->aim_ok ? b->on_track : 1;
        if (!road && thr > 0.8f) thr = 0.8f;
        /* Brake scale above 15 to 20 m/s: f1 + 0.1 per m/s behind the target. */
        x = sim_fminf(1.0f, b->f1 + 0.1f * sim_fmaxf(-err, 0));
        if (v > 20.0f) {
            brk *= x;
        } else if (v > 15.0f) {
            float w = (20.0f - v) / 5.0f;
            brk *= w + x * (1.0f - w);
        }
        {
            float t = b->l0, up;
            if (b->wp >= 0 && b->wp < AV->lim_n && AV->lim && AV->lim[b->wp] < t) t = AV->lim[b->wp];
            if (t > 80.0f) t = 80.0f;
            t *= 0.92f;
            up = b->rec_target + sim_fmaxf(b->a_m, 0) * tick->dt;
            if (t > up) t = up;
            /* Held to ceiling B as the pedals left it: in the lane B is lowered to the line speed Vp there, so
               the expected speed, and with it the next tick's acceleration a_m and the throttle's band max(a_m,
               0.1) x 0.5, is the one at Vp. The real game's recordings 035, 037 and 039: the lane held at 22.04
               m/s (BMW) and 22.07 (Hammer) for a Vp of 22.22, the hold throttle reached 0.15 to 0.18 m/s under
               it. */
            if (t > capb) t = capb;
            /* In the caution queue the file law is the expected speed: a car at Vf is not a slow car. */
            if (b->yel && b->yq && t > b->cap_a) t = b->cap_a;
            b->rec_target = t;
        }
        /* Top gear: the throttle held to 0.65 + 0.35 pace once past (1 + pace) / 2. */
        {
            float pc = b->pace_now > 0 ? b->pace_now : 1.0f;
            if (phys_gear() >= phys_gear_count() && thr > 0.5f * (1.0f + pc) && thr > 0.65f + 0.35f * pc) thr = 0.65f + 0.35f * pc;
        }
        /* Recovery and retirement pedals replace the driving ones before the smoothing. */
        if (b->rec == REC_BRAKE || b->rec == REC_STOP || (b->retired == 1 && retire_braking(b))) {
            thr = 0;
            brk = 1.0f;
        } else if (b->rec == REC_BACK) {
            float gw[4];
            phys_wheel_grip(gw);
            thr = 1.0f;
            brk = (b->speed >= 4.0f && (gw[2] <= 0.9f || gw[3] <= 0.9f)) ? 1.0f : 0;
        }
        if (ctl->slot_law == 1) {
            /* Last 10 m to the slot: too fast, brake 0.8 - r under r = 0.5 and throttle hold x r;
               too slow, throttle hold x r' + (1 - r'). */
            float h = phys_ai_hold(v);
            if (v > ctl->slot_want) {
                float r = ctl->slot_want > 0 ? ctl->slot_want / v : 0;
                brk = r < 0.5f ? 0.8f - r : 0;
                thr = h * r;
            } else {
                float r = ctl->slot_want > 1.0e-3f ? v / ctl->slot_want : 0;
                brk = 0;
                thr = h * r + (1.0f - r);
            }
        }
        thr = blend3(b->thr_hist, slot, thr, 3.0f, 2.0f, 1.0f, 6.0f);
        brk = blend3(b->brk_hist, slot, brk, 3.0f, 2.0f, 1.0f, 6.0f);
        if (brk < b->brk_hist[slot]) brk = b->brk_hist[slot];
    }
    b->hist_i = (slot + 1) % 3;
    if (thr < 0) thr = 0;
    if (thr > 1.0f) thr = 1.0f;
    if (brk < 0) brk = 0;
    if (brk > 1.0f) brk = 1.0f;
    ctl->in.throttle = thr;
    ctl->in.brake = brk;
}

/* The A/B of the walks run ahead (~AI Walk Ahead -1): this tick's time counted on the mode it ran. */
static void walk_ahead_measure(void) {
    if (g_wab_t0) {
        g_wab.us[g_wab_mode] += prof_now() - g_wab_t0;
        g_wab.ticks[g_wab_mode]++;
        g_wab_t0 = 0;
        if (++g_wab.n >= WAB_BLOCK) {
            g_wab.n = 0;
            if (++g_wab.block >= WAB_BLOCKS) g_wab.kept = g_wab.us[1] * (uint64_t)g_wab.ticks[0] < g_wab.us[0] * (uint64_t)g_wab.ticks[1];
        }
    }
}

/* Every car advanced to the tick's end without its collision pass. */
static void advance_field(const TickArgs *tick) {
    int i;
    /* The game's general pass (spec_contact 16.1): every car first advances to the tick's end, without its collision pass
       (its passes run ahead on a worker, else here); then every car runs its pass in the game's order, the safety car,
       the player's car (slot 0), the field, each one meeting the others as they stand, a car struck taking its share at
       once in its state (cur). */
    for (i = 0; i < g_cap + 2; i++) g_bot[i].cur = 0;
    for (i = -2; i < g_count; i++) {
        int is_sc = i == -2, is_pl = i == -1;
        Bot *b = is_sc ? sc_bot() : is_pl ? &g_bot[PL_ID] : &g_bot[i];
        AiAhead *ah = &g_ahead[is_sc ? SC_I : is_pl ? PL_ID : i];
        uint64_t aip_c0;
        int ahead;
        if (!b->cmd_on) continue;
        aip_c0 = prof_now();
        veh_sel(b);
        /* Its passes done ahead stand unless a car owes it an impulse from the player's step (they ran without it). */
        ahead = ah->on && !b->pend_on;
        if (ah->on && !ahead) g_ahead_redone++;
        if (ahead) g_ahead_cars++;
        ah->on = 0;
        if (ahead) {
            b->fuel0 = phys_state_fuel(b->car);
            b->mv = ah->r;
            b->cur = ah->buf;
            /* The sides of its bottom's sparks, drawn here at its turn as the game draws them in its passes (effects). */
            phys_ai_bottom_sides(ah->buf);
            g_aip[AIP_SETUP] += prof_now() - aip_c0;
            prof_count(PROFC_AI_PASSES, ah->passes);
            continue;
        }
        phys_state_use(b->car);
        if (b->pend_on) {
            /* An impulse the player's step owes it (spec_contact 8), before its own passes. */
            phys_apply_impulse(b->pend_imp, b->pend_pt);
            b->pend_on = 0;
        }
        b->fuel0 = phys_fuel();
        phys_set_ai_wake(b->wake);
        {
            /* AI physics passes of 1/(40 N) s, N = AIMinPassesPerTick (+1 when spinning). */
            int n = spin_passes(), passes = ai_call_passes_of(tick->dt, n);
            uint64_t t1 = prof_now();
            g_aip[AIP_SETUP] += t1 - aip_c0;
            if (passes < n) passes = n;
            if (!phys_step_ai_move(&b->cmd, tick->dt, passes, &b->mv)) b->mv.ok = 0;
            /* The sides of its bottom's sparks, drawn right after its passes as the game draws them in them (effects). */
            phys_ai_bottom_sides(0);
            prof_add(PROF_AI_PHYS, prof_now() - t1);
            prof_count(PROFC_AI_PASSES, passes);
        }
        phys_state_save(b->car);
        b->cur = b->car;
    }
}

/* The objects advance once every car has: the awake list in its order, each car put back in the grid's cells where
   it stands, each awake object integrated (spec_contact 17.1). */
static void objects_tick(float clock) {
    int i;
    Bot *sc = sc_bot();
    if (g_coll_player && g_hold) grid_place(AI_GRID_PLAYER, g_hold);
    else if (g_pl_ai && g_bot[PL_ID].car) grid_place(AI_GRID_PLAYER, g_bot[PL_ID].cur ? g_bot[PL_ID].cur : g_bot[PL_ID].car);
    else if (g_hold) grid_place(AI_GRID_PLAYER, g_hold);
    if (sc->car) grid_place(AI_GRID_SC, sc->cur ? sc->cur : sc->car);
    for (i = 0; i < g_count; i++) {
        if (g_bot[i].car) grid_place(AI_GRID_FIELD + i, g_bot[i].cur ? g_bot[i].cur : g_bot[i].car);
    }
    objects_set_clock(clock);
    objects_advance(clock);
}

/* The human player's own car, driven by the player: its pass at its place in the order; 1 when the car is his. */
static int pass_human(CarPass *pass) {
    if (pass->is_pl && !g_pl_ai) {
        /* The player's car, driven by the player: its pass at its place in the order, on its state of this step
           (g_hold, the step being stopped at its 9th, ai_general_pass). */
        if (g_coll_player && g_hold) {
            uint64_t t1 = prof_now();
            phys_state_use(g_hold);
            set_traffic(PL_HUMAN);
            phys_set_ai_track(0, g_form != 0);
            phys_set_pass_self(-1, 0);
            phys_set_pass_front(spin_front_z(0));
            phys_set_pass_grid(AI_GRID_PLAYER);
            phys_player_pass();
            phys_set_rivals(0, 0);
            /* What the pass owes a remote car (the multiplayer's), its share given now, the player's car its source;
               none off line (every other rival takes its share in its state at once). */
            g_react_by = -1;
            route_reactions();
            phys_state_save(g_hold);
            prof_add(PROF_AI_PHYS, prof_now() - t1);
        }
        return 1;
    }
    return 0;
}

/* The car's collision pass: what it meets, then its passes (or its whole call for a car off the AI's model). */
static void pass_run(CarPass *pass, const TickArgs *tick) {
    Bot *b = pass->b;
    uint64_t prof_t1;
    pass->aip_c0 = prof_now();
    g_aip_cars++;
    b->cmd_on = 0;
    veh_sel(b);
    pass->in = b->cmd;
    phys_state_use(b->cur ? b->cur : b->car);
    memcpy(b->prev, b->pos, sizeof(b->pos));
    b->prev_valid = 1;
    pass->before = b->fuel0;
    /* The safety car meets the others with Safety Car Collidable, as an AI car; it takes nothing from them
       (spec_contact 16.7). */
    if (pass->is_sc && settings_value("Safety Car Collidable", 1.0f) < 1.0f) phys_set_rivals(0, 0);
    else set_traffic(pass->is_sc ? SC_I : pass->is_pl ? PL_ID : pass->i);
    phys_set_pass_self(pass->is_sc ? SC_I : pass->is_pl ? PL_ID : pass->i, pass->is_sc);
    phys_set_pass_front(b->front_z);
    phys_set_pass_grid(pass->is_sc ? AI_GRID_SC : pass->is_pl ? AI_GRID_PLAYER : AI_GRID_FIELD + pass->i);
    {
        PhysAiTrack t;
        ai_track_ctx(b, &t);
        phys_set_ai_track(&t, g_form != 0);
    }
    prof_t1 = prof_now();
    g_aip[AIP_SETUP] += prof_t1 - pass->aip_c0;
    if (b->mv.ok) {
        phys_ai_pass(&pass->in, tick->dt, &b->mv);
    } else {
        /* A car not on the AI's model: its whole call here. */
        int n = spin_passes(), passes = ai_call_passes_of(tick->dt, n);
        phys_set_ai_wake(b->wake);
        phys_step_ai(&pass->in, tick->dt, passes > n ? passes : n);
    }
    pass->aip_c1 = prof_now();
    prof_add(PROF_AI_PHYS, pass->aip_c1 - prof_t1);
}

/* What the passes left on the car: the lines it crossed, its wheels' water, its hits and its scraping. */
static void pass_marks(CarPass *pass, const TickArgs *tick) {
    Bot *b = pass->b;
    /* The lines its collision pass cut and met (spec_collisions_joueur 26); the player's car's go to race_results.c's timing. */
    b->trig = phys_trigger_bits(&b->trig_met);
    {
        /* The time of each line it met: the vehicle's step instant, this tick's clock, less the part of the tick
           before the line. */
        int k;
        for (k = 0; k < TRIGGER_N; k++) {
            if (b->trig_met >> k & 1) b->cross_t[k] = g_clock_s - phys_trigger_part(1 << k);
            if (pass->is_pl && (b->trig_met >> k & 1) && !(g_pl_trig >> k & 1)) g_pl_cross[k] = b->cross_t[k];
        }
    }
    if (water_any()) {
        /* ~Standing Water: its wheels of this tick throw their water out at the step's end (race_session.c
           step_field), never while another car's passes may read it */
        float wx[4], wz[4], ws[4], ww[4];
        int wm = phys_water_wheels(wx, wz, ws, ww), wi;
        for (wi = 0; wi < 4; wi++) {
            if (wm & (1 << wi)) water_eject_add(pass->is_sc ? -1 : pass->is_pl ? 0 : 1 + pass->i, wx[wi], wz[wi], ws[wi] * tick->dt, ww[wi]);
        }
    }
    if (water_surface_present()) dry_wheels(b, pass->is_sc ? -1 : pass->is_pl ? 0 : 1 + pass->i, tick->dt);
    else if (g_dry_log) dry_note(b, pass->is_sc ? -1 : pass->is_pl ? 0 : 1 + pass->i, 0, 0, 0);
    if (pass->is_pl) g_pl_trig |= b->trig_met;
    {
        /* Its passes' strongest record, for its hit sound (spec_contact 16.10). */
        float hj, hp[3];
        int hs;
        if (phys_take_hit(&hj, &hs, hp) && hj > b->hit_j) {
            b->hit_j = hj;
            b->hit_surf = hs;
            memcpy(b->hit_pt, hp, sizeof(b->hit_pt));
        }
        /* Its body scraping as its last collision pass left it (the collision pass sets it, the car's sound asks
           sound 39 each frame from it: spec_son 13.2); sound only. */
        phys_scrape_sound(&b->scr_vol, &b->scr_pitch, b->scr_pt);
    }
}

/* The car's effects and sounds of the tick. */
static void pass_effects(CarPass *pass, const TickArgs *tick) {
    Bot *b = pass->b;
    if (!pass->is_sc) {
        /* The effects of its tick (spec_effets 1, 3.2, 7.1): its backfire event, then its 40 Hz pass from its state
           (nothing of the car moves). The safety car is not a recorded car: no effects (port). */
        PhysFxEvents fev;
        phys_take_fx(&fev);
        if (fev.backfire) vfx_backfire(pass->is_pl ? 0 : 1 + pass->i, tick->clock);
        if (fev.pass) {
            /* What the car's sounds read of its tick (ai_sound; nothing of the car changes). */
            PhysSound ps;
            phys_sound(&ps);
            b->snd_shaft = ps.shaft_rpm;
            b->snd_torque = ps.torque;
            b->snd_frac = ps.speed_frac;
        }
        if (fev.pass && (b->state != ST_GARAGE || (!pass->is_pl && pass->i == g_ai_watched))) {
            PhysFx fx;
            phys_fx(&fx);
            if (!pass->is_pl && pass->i == g_ai_watched) {
                /* The tyre sounds of the car watched read its wheels of this tick (spec_son 3.1). */
                int wi;
                for (wi = 0; wi < 4; wi++) {
                    g_watch_tyre.g[wi] = fx.g[wi];
                    g_watch_tyre.fmax[wi] = fx.fmax[wi];
                    g_watch_tyre.vc[wi] = fx.vc[wi];
                    g_watch_tyre.roll[wi] = fx.ter[wi] ? fx.ter[wi]->snd_roll : 0;
                    g_watch_tyre.skid[wi] = fx.ter[wi] ? fx.ter[wi]->snd_skid : 0;
                }
                /* and what the force feedback reads of it (on the vehicle watched) */
                phys_ffb_wheels(g_watch_tyre.omega, g_watch_tyre.contact, g_watch_tyre.surface);
                g_watch_tyre.on = 1;
            }
            if (b->state != ST_GARAGE) {
                /* Its discs' glow for its compact state (spec_objets_etat 7: a replay shows the recorded one). */
                float glow[4];
                int c;
                for (c = 0; c < 4; c++) glow[c] = spin_body_disc_glow(b->body, c, b->disc_t[c]);
                vfx_set_glow(pass->is_pl ? 0 : 1 + pass->i, glow);
                vfx_pass(pass->is_pl ? 0 : 1 + pass->i, &fx, &fev, tick->clock, 1.0f / 60.0f, pass->in.throttle);
            }
        }
    }
}

/* The rules after the passes: the reactions owed, the tables rebuilt, the once-a-second update, the discs, the crash
   recovery and the removal, the fuel's burn. */
static void pass_rules(CarPass *pass, const TickArgs *tick) {
    Bot *b = pass->b;
    g_react_by = pass->is_sc ? -2 : pass->is_pl ? -1 : pass->i;
    route_reactions();
    pull_car(b);
    phys_accel(b->acc);
    /* An aero hit or a lost wing in these passes changed the car's drag or downforce: its tables again, as the game
       builds them at once (spec_degats_ia 1). */
    if (phys_ai_take_redo()) {
        perf_build(&b->perf);
        PT = &b->perf;
    }
    if (tick->sec_due) {
        /* Once a second, as the game's 360th step: the tyres (wear, warm-up, grip), then every 5.5 + 2r s the car's
           own tables with that grip (spec_ia_pneus 1.1, 3.4). */
        phys_ai_line_wet(water_surface_present() ? line_wet_of(b) : -1.0f);
        phys_ai_second(1.0f);
        phys_ai_line_wet(-1.0f);
        /* Its failure timers run from the green, never while it is in a caution queue (status 10). */
        phys_ai_failures(1.0f, tick->release && b->ystat != 10);
        if (fabsf(tick->clock - b->perf_ref) > 5.5f) {
            b->perf_ref = tick->clock + 2.0f * (2.0f * unit_rand() - 1.0f);
            perf_build(&b->perf);
            PT = &b->perf;
        }
        pull_car(b);
    }
    if (tick->disc_due) phys_ai_discs(0.125f);
    phys_ai_disc_temps(b->disc_t);
    if (g_tick_n % 5 == 0) {
        /* The safety car (slot 104) is in neither list of CrashRecovery nor of Vehicle Removal (the game's check
           runs for slots 0 to 103 only, spec_replacements 8.1): broken under a caution it stays where it stands. */
        if (g_ai_crash && !pass->is_sc) crash_recovery(b);
        if (!pass->is_sc) bot_removal(b, tick->release);
    }
    if ((pass->is_pl ? AV->burn1 : AV->burn) >= 0 && (pass->is_pl ? AV->burn1 : AV->burn) != 1.0f && pass->before > phys_fuel()) {
        phys_set_fuel(pass->before - (pass->before - phys_fuel()) * (pass->is_pl ? AV->burn1 : AV->burn));
        b->fuel = phys_fuel();
    }
}

/* The lines the car crossed: the file's end, the pit lane's entry and exit, the sectors, the standing start's slot. */
static void pass_lines(CarPass *pass, const TickArgs *tick) {
    Bot *b = pass->b;
    if (b->keep_file && (b->trig_met & TRIGGER_FINISH)) {
        /* At the line, free racing; with one driving line the dry line is set at once and the file's latitude
           carried as the start-lane offset, which then fades 0.02 m per tick. */
        TrackPoint lp;
        b->keep_file = 0;
        if (g_lines <= 1 && b->wp >= 0 && wp_line(b->wp, &lp) && lp.branch == 0) {
            b->start_off = line_lat(&lp, b->fline) - lp.dry;
            b->start_run = 100.0f;
            b->line = 8;
            b->fade_w = 0;
        }
    }
    {
        int trig = b->trig_met;
        if (b->state != ST_PIT) b->lane_out = 0;
        if (g_lane_log && !pass->is_sc && (trig & TRIGGER_PITIN)) {
            char d[64];
            snprintf(d, sizeof(d), "vmax=%.1f lane_d=%.1f", b->jl_vmax, lane_d(b->wp));
            lane_note(b, "xpitin", d);
        }
        /* The pit entry's line (the trigger XPITIN, code -11 of the message PITSTOP; out of the formation's phase):
           a car from the track takes the game's state 9 here, its line speed Vp (pit_limited), the lane's file
           (pit_file), the floor of its ceilings back to 5 m/s, and its stop state (its rain light, ai_rain_forced).
           It asks there for the line of the AIW's pitlanepaths (its first value, 7 by default; rate 0.02, forced,
           the default hold), refused with one driving line unless it is the dry line 8 (or under the safety
           car). */
        if (!pass->is_sc && (trig & TRIGGER_PITIN) && g_race.phase != 3 &&
            ((b->state == ST_PIT && !b->outbound) || (b->state == ST_TRACK && b->want_pit))) {
            b->lane_entry = 1;
            if (b->wp >= 0) line_ask(b, g_pit_path, 0.02f, 1, -1.0f);
        }
        if (!pass->is_sc && (trig & TRIGGER_PITOUT)) pit_out_line(b);
        /* The record's byte 0x3DD9: the first intermediate crossed in a race's formation phase, whatever the car's
           state; the player's car takes it from its own timing (player_line, pl_sync). */
        if (!pass->is_sc && !pass->is_pl && g_race.race && g_race.phase == 3 && (trig & TRIGGER_SECTOR1)) b->sec1 = 1;
        /* Its sector and place along the lap; at the line, the queue's count (spec_safetycar 3.5). */
        if (pass->is_sc && g_sc_cross_hook && b->trig_met) {
            /* The multiplayer's server: its safety car's crossings to the clients (slot 104's, spec_multijoueur 8.9). */
            int k;
            for (k = 0; k < 3; k++) {
                if (b->trig_met >> k & 1) g_sc_cross_hook(k == 0 ? 0 : k, b->cross_t[k]);
            }
        }
        {
            float fx_was = b->fx;
            int line = bot_line(b);
            if (line) {
                if (pass->is_sc) sc_line_event();
                else if (!pass->is_pl) line_event(pass->i, tick->clock_s);
            }
            if (pass->is_sc) sc_lap_seam(b, fx_was, line);
        }
        if (b->form == 24 && (trig & TRIGGER_FINISH)) {
            /* Before a standing start, the first crossing of the line arms the approach of the slot: any crossing,
               in sector order or not (a car on a slot before the line crosses it at once from sector 0; armed
               only at the in-order crossing, it passed its slot and went round again). */
            b->form = 25;
            /* Its slot aimed at, when it has one (slot_wp_of: none on an AIW without the slots' branches with
               ~AI Parks On Its Grid Slot at 0, the game's 0x57BC left at 0). */
            b->slot_armed = b->slot_wp >= 0;
            b->slot_in = 0;
            b->arm_x = b->fx;
        }
    }
    if (pass->is_sc && tick->dt > 0) {
        g_lead.a = (b->speed - g_lead.v_prev) / tick->dt;
        g_lead.v_prev = b->speed;
    }
}

/* The car's tick ends: its crossing, its acceleration trend, its journal, its retirement, its waypoint, its buffer
   and its capture. */
static void pass_end(CarPass *pass, const TickArgs *tick) {
    Bot *b = pass->b;
    uint64_t now;
    if (tick->release && !pass->is_sc && !pass->is_pl) cross(b);
    /* The acceleration trend the others' gap keeping reads (+0x57C8, set at each waypoint step from the 40 Hz
       object): 0.2 (|V + A 1 s| - |V|), V the velocity and A the acceleration of the last pass (the force over the
       mass, b->acc), the form the human player's already had. In a corner the turn's acceleration counts: |V + A| -
       |V| is about the speed change plus a^2 / 2v of the lateral one, so a car cornering at a steady speed has a
       positive trend. */
    if (tick->dt > 0) {
        float s0 = sqrtf(b->vel[0] * b->vel[0] + b->vel[1] * b->vel[1] + b->vel[2] * b->vel[2]), u[3];
        int k;
        for (k = 0; k < 3; k++) u[k] = b->vel[k] + b->acc[k];
        b->acc_trend = 0.2f * (sqrtf(u[0] * u[0] + u[1] * u[1] + u[2] * u[2]) - s0);
    }
    if (g_lane_log && !pass->is_sc) lane_journal(b, pass->is_pl ? 0 : tick->drive_pos, tick->player_speed);
    /* Retiring and under 1 m/s, outside a race: to its garage at once (spec_erreurs 3.7: the relay planned, the
       fuel put back, the car put away). In a race the game leaves it where it stopped, engine cut, still in the
       race for the monitor, until Vehicle Removal records its retirement (bot_removal). The safety car has no such
       status: it stays at the roadside, still leading if it was. */
    if (!pass->is_sc && b->retired == 1 && b->speed < 1.0f && !g_race.race) {
        b->retired = 2;
        park_home(b, "garage-retired");
    }
    if (!b->leaving && b->state != ST_STOP && b->state != ST_GARAGE) reacquire(b);
    if (b->state == ST_STOP) pull_car(b);
    if (b->cur && b->cur != b->car) {
        /* Its passes ran ahead in its AiAhead buffer, the live car now: that buffer becomes the car's and the old
           one takes the next tick's passes (the copy capture made, without copying). */
        AiAhead *own = &g_ahead[pass->is_sc ? SC_I : pass->is_pl ? PL_ID : pass->i];
        void *was = b->car;
        b->car = b->cur;
        own->buf = was;
    }
    capture(b);
    /* The later passes of the tick give it their share in its own buffer now. */
    b->cur = b->car;
    now = prof_now();
    g_aip[AIP_POST] += now - pass->aip_c1;
}

/* After every car's pass: the objects' own pass, then the live car back. */
static void tick_end(const TickArgs *tick) {
    int i;
    uint64_t aip_t0;
    /* After every car's pass, the objects' own: objects against objects. */
    if (tick->dt > 0) objects_pass(tick->clock);
    for (i = 0; i < g_cap + 2; i++) g_bot[i].cur = 0;
    aip_t0 = prof_now();
    av_set(&g_veh0);
    /* The live car back: the player's, or its AI copy as the AI drove it. */
    if (g_pl_ai && g_bot[PL_ID].car) phys_state_load(g_bot[PL_ID].car);
    else if (g_hold) phys_state_load(g_hold);
    /* Test word "telem": the game sends its telemetry after the general pass while the AI drives the player's car. */
    if (g_telem.on && tick->dt > 0 && g_pl_ai && g_bot[PL_ID].car) telem_row(&g_bot[PL_ID].cmd, tick->dt);
    /* No car's buffer stays the live car after the tick (none is in use without g_hold: the copy kept as before). */
    phys_state_release();
    if (g_player_pend && g_player_on && !g_pl_ai) phys_apply_impulse(g_player_imp, g_player_pt);
    g_player_pend = 0;
    if (g_lf_watch && tick->dt > 0) lf_journal();
    phys_set_rivals(0, 0);
    g_aip[AIP_END] += prof_now() - aip_t0;
}

/* One car's controller in the tick (control_car): the safety car first (the game steps it before the field), then the
   player's car when the AI drives it (slot 0), then the field. */
static void control_car(const TickArgs *tick, int i) {
    CarControl ctl;
    int is_sc = i == -2, is_pl = i == -1;
    Bot *b = is_sc ? sc_bot() : is_pl ? &g_bot[PL_ID] : &g_bot[i];
    if (is_sc && g_sc_remote) {
        /* A multiplayer client's safety car: the server's, shown from its states. */
        if (g_lead.shown && b->car) {
            /* Its pose at the tick's start, which the drawing carries the pose from (pose_now). */
            memcpy(b->tpos, b->pos, sizeof(b->tpos));
            memcpy(b->trot, b->rot, sizeof(b->trot));
            sc_remote_tick(b, tick->dt, tick->clock_s);
        }
        return;
    }
    if (is_sc && (!g_lead.shown || !b->car)) return;
    if (is_pl && (!g_pl_ai || !b->car)) return;
    if (is_pl) pl_sync(b, tick->clock);
    veh_sel(b);
    memcpy(b->tpos, b->pos, sizeof(b->tpos));
    memcpy(b->trot, b->rot, sizeof(b->trot));
    b->brake = 0;
    if (b->remote && !is_sc && !is_pl) {
        remote_tick(b, tick->dt, tick->clock_s, tick->release);
        return;
    }
    ctl.b = b;
    ctl.i = i;
    ctl.is_sc = is_sc;
    ctl.is_pl = is_pl;
    ctl.self = is_sc ? SC_I : is_pl ? PL_ID : i;
    /* The human player for its traffic (drive_pos: the pit lane included) and its other rules (pp: on the track),
       the lane's register (pr: his waypoint on the pit branch). */
    ctl.pp = is_pl ? 0 : tick->player_pos;
    ctl.pd = is_pl ? 0 : tick->drive_pos;
    ctl.pr = is_pl ? 0 : tick->reg_pos;
    ctl.slot_law = 0;
    ctl.slot_want = 0;
    control_session(&ctl, tick);
    if (b->state == ST_GRID && !tick->release && g_race.race && g_race.lights_t0 >= 0 && b->car && g_hold && tick->dt > 0) {
        grid_rev(b, tick->dt);
        return;
    }
    control_green(&ctl, tick);
    control_garage_exit(&ctl, tick);
    control_stall_exit(&ctl, tick);
    control_pit_wish(&ctl, tick);
    if (control_player_waits(&ctl, tick)) return;
    ctl.parked = b->state == ST_STOP || b->state == ST_GRID || b->state == ST_GARAGE;
    if (control_serviced(&ctl, tick)) return;
    if (control_parked(&ctl, tick)) return;
    control_prepare(&ctl, tick);
    if (b->slot_armed) {
        ctl.slot_law = slot_approach(b, &ctl.slot_want);
        if (ctl.slot_law < 0) {
            phys_halt();
            capture(b);
            return;
        }
    }
    control_speed_caps(&ctl, tick);
    control_steer(&ctl, tick);
    control_pedals(&ctl, tick);
    b->brake = ctl.in.brake;
    b->thr_out = ctl.in.throttle;
    if (ctl.in.select_gear == 1 && g_race.race && g_race.t_start >= 0 && tick->clock < g_race.t_start + 1.0f &&
        phys_ai_first_gear_ready()) {
        /* First gear from neutral in a race in the second after the green (from the gearbox of the AI's
           controller): the change takes 0.22 + 0.03 nu, nu the shared table's next, drawn here at the request on
           the steps' thread, in the controllers' order, before the passes (spec_ai_physics 19). */
        ctl.in.ai_first_timer = particles_nu() * 0.03f + 0.22f;
    }
    /* Every controller reads the same physics snapshot; the cars move afterwards, all together. */
    b->cmd = ctl.in;
    b->cmd_on = 1;
    phys_state_save(b->car);
    /* Stage E: its passes on a worker while the next controllers run. */
    ahead_push(b, is_sc);
}

/* One car's turn in the game's general pass (spec_contact 16.1): the safety car, the player's car (slot 0), the
   field, each one meeting the others as they stand. */
static void car_pass(const TickArgs *tick, int i) {
    CarPass pass;
    pass.i = i;
    pass.is_sc = i == -2;
    pass.is_pl = i == -1;
    pass.b = pass.is_sc ? sc_bot() : pass.is_pl ? &g_bot[PL_ID] : &g_bot[i];
    if (pass_human(&pass)) return;
    if (!pass.b->cmd_on) return;
    pass_run(&pass, tick);
    pass_marks(&pass, tick);
    pass_effects(&pass, tick);
    pass_rules(&pass, tick);
    pass_lines(&pass, tick);
    pass_end(&pass, tick);
}

/* clock_s: the session's double at the tick; clock its float, the controller's copy (+0x5838). The tick reads as its
   steps: the periodic updates due, the player's car, the formation and the field's rules, every car's controller, the
   cars' passes run ahead, every car advanced, the objects, every car's collision pass and what follows it, the end. */
void ai_tick(float dt, int release, float pit_vp, double clock_s, const float player_pos[3], float player_speed, int pit_open) {
    TickArgs tick;
    int i;
    uint64_t prof_t0, prof_t1, aip_t0 = prof_now();
    tick.dt = dt;
    tick.release = release;
    tick.clock_s = clock_s;
    ai_plugin_tick(clock_s, dt);
    tick.clock = (float)clock_s;
    tick.player_speed = player_speed;
    tick.sec_due = 0;
    tick.disc_due = 0;
    /* The human's place while he drives (the pack's, drive_pos), the pit lane included; on the track only for every
       other rule (player_pos). */
    tick.drive_pos = player_pos;
    tick.player_pos = player_pos;
    tick.reg_pos = 0;
    if (player_pos && g_race.player_in_pits) tick.player_pos = 0;
    g_player_on = tick.player_pos != 0;
    g_pl_drive = tick.drive_pos != 0;
    tick_due(&tick);
    av_set(&g_veh0);
    if (g_pl_drive) tick_player_place(&tick);
    tick_shared_state(&tick, pit_vp, pit_open);
    if (g_pl_drive && dt > 0) player_motion(&tick);
    if (g_form && dt > 0) form_track(dt, clock_s);
    if (dt > 0) yellow_tick(clock_s);
    if (dt > 0) formwatch_tick(clock_s);
    if (g_form && release) formation_green(&tick);
    field_rules(&tick);
    prof_t0 = prof_now();
    g_aip[AIP_PRE] += prof_t0 - aip_t0;
    if (dt > 0) g_aip_ticks++;
    /* The human player in the lane's register this tick (after his waypoint, order_step). */
    tick.reg_pos = pl_register(tick.drive_pos);
    for (i = -2; i < g_count; i++) control_car(&tick, i);
    prof_add(PROF_AI_CTRL, prof_now() - prof_t0);
    /* Stage E: the cars' passes run ahead are done (nothing without workers). */
    prof_t1 = prof_now();
    ahead_end();
    walk_ahead_measure();
    prof_add(PROF_AI_PHYS, prof_now() - prof_t1);
    advance_field(&tick);
    if (dt > 0) objects_tick(tick.clock);
    for (i = -2; i < g_count; i++) car_pass(&tick, i);
    tick_end(&tick);
}

/* Means per frame over `frames`: ticks, cars stepped per tick, the tick's parts in ms (before the controllers: the
   player's line, flags, drafting; per car before its physics: its state in, traffic, track; after it: reactions,
   tyres once a second, triggers, the line; after the field: the player's state back), the AI collision passes, the
   state copies (count and KiB). */
void ai_prof_line(char *out, size_t cap, int frames) {
    float f = frames > 0 ? 1.0f / (float)frames : 0.0f;
    unsigned copies = 0, coll_us = 0, coll_n = 0;
    phys_prof_copies(&copies, &coll_n, &coll_us);
    snprintf(out, cap,
             "prof ai: %.2f ticks, %.1f cars/tick; pre %.2f, setup %.2f, post %.2f, end %.2f ms; coll %.2f ms (%.1f passes); state copies %.1f "
             "(%.0f KiB) per frame; corner speeds %.0f cached %.0f computed per frame (checked %u, differing %u); passes ahead "
             "(stage E) in %.2f ticks, %.1f cars a tick, %u redone",
             (float)g_aip_ticks * f, g_aip_ticks ? (float)g_aip_cars / (float)g_aip_ticks : 0.0f, (float)g_aip[AIP_PRE] / 1000.0f * f,
             (float)g_aip[AIP_SETUP] / 1000.0f * f, (float)g_aip[AIP_POST] / 1000.0f * f, (float)g_aip[AIP_END] / 1000.0f * f,
             (float)coll_us / 1000.0f * f, (float)coll_n * f, (float)copies * f, (float)copies * (float)phys_state_bytes() / 1024.0f * f,
             (float)g_cv_hits * f, (float)g_cv_miss * f, g_cv_checked, g_cv_bad, (float)g_ahead_runs * f,
             g_ahead_runs ? (float)g_ahead_cars / (float)g_ahead_runs : 0.0f, g_ahead_redone);
    {
        /* With the test word "statecheck": the states used in place and checked (physics.h). */
        char chk[160];
        size_t at = strlen(out);
        if (phys_state_check_line(chk, (int)sizeof(chk)) && at + 3 < cap) snprintf(out + at, cap - at, "; %s", chk);
    }
    {
        /* The braking walks run ahead: given, taken, walked again, waited for; checked against a walk here ("walkcheck"). */
        size_t at = strlen(out);
        if (at + 3 < cap)
            snprintf(out + at, cap - at, "; walks ahead %.1f per frame, taken %.1f, walked again %.1f, waited for %.1f%s", (float)g_walk_ahead * f,
                     (float)g_walk_taken * f, (float)g_walk_again * f, (float)g_walk_waits * f, g_walk_check ? "" : "");
        at = strlen(out);
        if (g_walk_check && at + 3 < cap) snprintf(out + at, cap - at, " (checked %u, differing %u)", g_walk_checked, g_walk_bad);
        at = strlen(out);
        if ((g_wab.ticks[0] || g_wab.ticks[1]) && at + 3 < cap)
            snprintf(out + at, cap - at, "; walks A/B us/tick here %.1f ahead %.1f%s", g_wab.ticks[0] ? (double)g_wab.us[0] / g_wab.ticks[0] : 0.0,
                     g_wab.ticks[1] ? (double)g_wab.us[1] / g_wab.ticks[1] : 0.0,
                     g_wab.kept < 0 ? " (measuring)" : g_wab.kept ? ", ahead kept" : ", here kept");
        g_walk_ahead = g_walk_taken = g_walk_again = g_walk_waits = 0;
    }
    g_ahead_runs = g_ahead_cars = g_ahead_redone = 0;
    memset(g_aip, 0, sizeof(g_aip));
    g_aip_ticks = g_aip_cars = 0;
    g_cv_hits = g_cv_miss = 0;
}

/* At the player's 9th step (phys_set_general_pass): one AI tick, the cars advanced to that step and every pass run in
   the game's order, the player's at its place (spec_contact 16.1). 0 without a field nor a safety car (sc_wants_ticks):
   the player's step runs its own. Its time goes to the AI's line of the profile, not the player's. */
int ai_general_pass(float t_into_call) {
    uint64_t t0, us;
    float pos[3], rot[9], speed;
    if (!g_hk.set || (g_count <= 0 && !sc_wants_ticks()) || g_pl_ai || !g_hold) return 0;
    t0 = prof_now();
    /* As the game's controllers at the 9th step (spec_contact 17.5): the player's car as its step left it, the session
       clock of that step; the race's state (green, pit lane, the player on the track) as the frame's logic last set
       it, which the game also runs once a frame, after its steps. */
    phys_pose(pos, rot);
    speed = phys_speed();
    g_player_prev_v = speed;
    g_coll_player = 1;
    ai_tick(AI_TICK, g_hk.release, g_hk.pit_vp, g_hk.clock + t_into_call, g_hk.has_pos ? pos : 0, speed, g_hk.pit_open);
    g_coll_player = 0;
    g_hk.ticked++;
    g_hk.t_last = t_into_call;
    us = prof_now() - t0;
    prof_add(PROF_AI, us);
    prof_sub(PROF_PLAYER, us);
    return 1;
}

/* Test word "aifuelat=T,L" (port tool, PORTING "AI: two cars of one stall"): at the session's clock T the tank of
   every AI car of the field set to L litres; "aifuelat=T,L,mates": only those of the player's pit. Their stops for
   fuel then fall on the same laps (the pit's queue, ~Shared Stall Waits A Lap); once a session (a restarted race sets
   it again: its clock goes back). With "fuelat=" (main.c) and the AI driving the player's car, both cars of a pit. */
static float g_tfuel_t = -1.0f, g_tfuel_l, g_tfuel_seen;
static int g_tfuel_mates, g_tfuel_done;

void ai_test_fuel_at(const char *text) {
    const char *t = text ? strstr(text, "aifuelat=") : 0;
    char tail[8] = "";
    g_tfuel_t = -1.0f;
    g_tfuel_done = 0;
    if (!t || sscanf(t + 9, "%f,%f,%7[a-z]", &g_tfuel_t, &g_tfuel_l, tail) < 2) {
        g_tfuel_t = -1.0f;
        return;
    }
    g_tfuel_mates = strcmp(tail, "mates") == 0;
}

void test_fuel_step(float clock) {
    void *keep;
    char line[160];
    int i;
    if (g_tfuel_t < 0) return;
    if (clock < g_tfuel_seen) g_tfuel_done = 0;
    g_tfuel_seen = clock;
    if (g_tfuel_done || clock < g_tfuel_t || g_count <= 0 || !g_bytes) return;
    g_tfuel_done = 1;
    keep = xmalloc((size_t)g_bytes);
    phys_state_save(keep);
    for (i = 0; i < g_count; i++) {
        Bot *b = &g_bot[i];
        if (!b->car || b->booted || (g_tfuel_mates && b->team != g_pl_pit)) continue;
        phys_state_load(b->car);
        phys_set_fuel(g_tfuel_l);
        b->fuel = phys_fuel();
        phys_state_save(b->car);
        snprintf(line, sizeof(line), "the tank set to %.1f L (aifuelat, pit %d)", b->fuel, b->team);
        stall_note(b, line);
    }
    phys_state_load(keep);
    free(keep);
}

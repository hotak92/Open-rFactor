/* SPDX-License-Identifier: MPL-2.0 */
/* Copyright (c) 2026 retromodding90 and the Open-rFactor contributors */
/* The safety car and the formation (spec_formation): the files, the safety car's place, arrival and control, the
   formation's laws and slots, the remote safety car, the rolling start. */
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

/* The car one rank up in the other file. */
int form_partner(int file, int rank) {
    int o = 1 - file;
    return rank >= 0 && rank < g_file_n[o] ? g_file[o][rank] : -1;
}

/* A car's index in a file (-2 not in it), and its place in the queue's order: its index in the second file when it is
   there, else in the first. */
int file_index(int e, int f) {
    int k;
    for (k = 0; k < g_file_n[f]; k++) {
        if (g_file[f][k] == e) return k;
    }
    return -2;
}

int queue_index(int e) {
    int k = file_index(e, 1);
    return k >= 0 ? k : file_index(e, 0);
}

/* The safety car (spec_safetycar 3.3, 3.4). A car of its own: the rFm's SafetyCar (else the player's vehicle), its own
   physics and tables, planted like an AI car and driven by the same controller, steering, pedals and gearbox, on the
   line 12 (the inside line + 1.75 m, or the dry line with ultracarefulyellow). Not one of the field: no scoring, no
   strategy, no recovery, pace 1, unseen by the others' traffic (the head of the queue reads it by the file law); its
   line speed is Vf (B never above it), with a floor of 0.9 Vp while it wants the pits; it ignores the pit-exit light.
   It parks on [AUX] 1 and stays in the session there (drawn and, with Safety Car Collidable, solid as an immovable car:
   a car that hits it takes the whole impulse, it takes none), leaves under a caution when the leader is between
   SafetyCarReleaseDist (0.85, 0.95) of its lap, posed on the line 12 and waiting for the head of the queue (no line
   request until the head is within -50..30 m), goes in at the last caution lap, and stops leading where it enters the
   lane unless the lane point is linked to the main line and 2 v short of the end of the lap. */
/* The main point that opens onto the lane line: its pit branch leads back to the main loop (a stall or garage
   stub that ends in itself is not the lane). -1 when none. */
static int g_lane_in = -2;
int lane_entry(void) {
    int i, n = track_line_count();
    if (g_lane_in != -2) return g_lane_in;
    g_lane_in = -1;
    for (i = 0; i < n && g_lane_in < 0; i++) {
        TrackPoint p, q;
        int w, guard = 0;
        /* pit_to is the branch the point opens onto in the AIW itself (WP_PTRS, third value, read by track.c). Before,
           track.c took any branch point whose previous point was on the main line (at Jacksonville the garage paths
           gave point 0 a lane) and this test read the third value again to filter it. */
        if (!wp_line(i, &p) || p.branch != 0 || p.pit_to < 0) continue;
        for (w = p.pit_to; w >= 0 && guard++ < n && wp_line(w, &q); w = q.next) {
            if (q.branch == 0) {
                g_lane_in = i;
                break;
            }
            if (q.next == w) break;
        }
    }
    return g_lane_in;
}

Bot *sc_bot(void) {
    return &g_bot[SC_I];
}

int sc_is_on(void) {
    return g_lead.on;
}


/* Its place in the pits: the lane point nearest [AUX] 1, on the lane from the entry (not a stall stub); without
   [AUX] 1 the last lane point before the lane rejoins the track. */
static int lead_park_wp(void) {
    float bd = 1.0e12f;
    int n = track_line_count(), w = -1, best = -1, last = -1, guard = 0, in = lane_entry();
    TrackPoint p, q;
    if (in >= 0 && wp_line(in, &p)) w = p.pit_to;
    while (w >= 0 && guard++ < n && wp_line(w, &p) && p.branch != 0) {
        if (g_lead.park_ok) {
            float d = (p.x - g_lead.park[0]) * (p.x - g_lead.park[0]) + (p.z - g_lead.park[2]) * (p.z - g_lead.park[2]);
            if (d < bd) {
                bd = d;
                best = w;
            }
        }
        if (p.next >= 0 && wp_line(p.next, &q) && q.branch != 0) last = w;
        if (p.next == w) break;
        w = p.next;
    }
    return best >= 0 ? best : last;
}

/* The nearest point of one branch to pos, by the 3D distance to its line point; when pos is already past it along the
   point's direction (the line to the next point), the point after it. -1: none. */
int near_on(const float pos[3], int branch) {
    int i, n = track_line_count(), best = -1;
    float bd = 1.0e30f;
    TrackPoint p, q;
    for (i = 0; i < n; i++) {
        float dx, dy, dz, d;
        if (!wp_line(i, &p) || p.branch != branch) continue;
        dx = pos[0] - p.x;
        dy = pos[1] - p.y;
        dz = pos[2] - p.z;
        d = dx * dx + dy * dy + dz * dz;
        if (d < bd) {
            bd = d;
            best = i;
        }
    }
    if (best >= 0 && wp_line(best, &p) && p.next >= 0 && p.next != best && wp_line(p.next, &q) &&
        (p.x - pos[0]) * (q.x - p.x) + (p.z - pos[2]) * (q.z - p.z) < 0)
        return p.next;
    return best;
}

/* How far pos is outside a point's road (the game's road test with its flag set, spec_ai_physics 10): the side
   overshoot against wp_width, the overshoot past each neighbour's half-way (0.51 of the way), joined as a distance when
   both are out, the height off the point's plane minus 3 m when larger; 50 when a neighbour sits on the point. */
static float road_out(const TrackPoint *p, const float pos[3]) {
    float c[3], d[3], lat, e, a = -1.0e30f, o, v;
    int k;
    wp_center(p, c);
    d[0] = pos[0] - c[0];
    d[1] = pos[1] - c[1];
    d[2] = pos[2] - c[2];
    lat = d[0] * p->px + d[1] * p->py + d[2] * p->pz;
    e = lat >= 0 ? lat - p->width_r : -(lat + p->width_l);
    for (k = 0; k < 2; k++) {
        TrackPoint q;
        float qc[3], u[3], len, s;
        if (!wp_line(k ? p->prev : p->next, &q)) continue;
        wp_center(&q, qc);
        u[0] = qc[0] - c[0];
        u[1] = qc[1] - c[1];
        u[2] = qc[2] - c[2];
        len = sqrtf(u[0] * u[0] + u[1] * u[1] + u[2] * u[2]);
        if (len == 0) return 50.0f;
        s = (d[0] * u[0] + d[1] * u[1] + d[2] * u[2]) / len - 0.51f * len;
        if (s > a) a = s;
    }
    o = a > e ? a : e;
    if (a > 0 && e > 0) o = sqrtf(e * e + a * a);
    v = fabsf(d[0] * p->nx + d[1] * p->ny + d[2] * p->nz) - 3.0f;
    return v > o ? v : o;
}

/* In the pits, as the AI reset finds a car's place (spec_ai_physics 10): among the points of the main line and the
   first pit lane (and the second with pitlanes 2 or more), in the table's order, the nearest P by wp_pos with the
   height counted four times; while the least overshoot o* found is above 0, each point nearer than o* + 30 m is weighed
   by road_out and the least (the last of equals) kept as C. P when pos is on P's road (its overshoot below 0), else C.
   The car is in the pits when that point is of branch 1 and not linked to the main line. */
int pits_at(const float pos[3]) {
    int i, n = track_line_count(), best = -1, cand = -1;
    float bd = 1.0e30f, bo = 1.0e9f, reach = 3.4028235e38f, c[3];
    TrackPoint p, l;
    for (i = 0; i < n; i++) {
        float dx, dy, dz, d;
        int ok;
        if (!wp_line(i, &p)) continue;
        ok = p.branch == 0 || p.branch == 1 || (p.branch == 2 && g_aw_pitlanes > 1);
        wp_center(&p, c);
        dx = pos[0] - c[0];
        dy = 4.0f * (pos[1] - c[1]);
        dz = pos[2] - c[2];
        d = dx * dx + dy * dy + dz * dz;
        if (d < bd) {
            if (!ok) continue;
            bd = d;
            best = i;
        }
        if (bo > 0 && d < reach) {
            float o = road_out(&p, pos);
            if (o <= bo && ok) {
                cand = i;
                bo = o;
                reach = (o + 30.0f) * (o + 30.0f);
            }
        }
    }
    if (best >= 0 && wp_line(best, &p) && !(road_out(&p, pos) < 0)) best = cand;
    if (best < 0 || !wp_line(best, &p) || p.branch != 1) return 0;
    return !(p.link >= 0 && wp_line(p.link, &l) && l.branch == 0);
}

/* The game loads its safety car with the track for every session, parked at its place outside the race, except in a
   test day (spec_safetycar 3.3.3): the port's test day is the only session of kind 0. */
int sc_in_session(void) {
    return g_race.kind != 0;
}

/* The AI's ticks also run for the safety car alone, with no AI car (the game steps every vehicle of its session, the
   safety car among them, whatever the number of opponents): from the session's start until its first tick has tried to
   make it, then while it is there; on a multiplayer client once the server's is there (ai_net_sc). */
int sc_wants_ticks(void) {
    if (!sc_in_session()) return 0;
    return g_lead.shown || (!g_lead.tried && !g_sc_remote);
}

/* The session's safety car's model loaded with its field (ai_start, under the loading screen), -1 none: its car is
   still made at the session's first tick (sc_setup), which takes this model instead of loading it then. */
static int g_sc_preloaded = -1;

void sc_preload(void) {
    char path[PATH_CAP];
    g_sc_preloaded = -1;
    if (!sc_in_session() || g_sc_body >= 0) return;
    if (apps_safety_car(path, sizeof(path), g_sc_dir, sizeof(g_sc_dir), g_sc_livery, sizeof(g_sc_livery)))
        g_sc_preloaded = spin_load_body(path);
}

/* Once per session: the car of the rFm's SafetyCar (its vehicle, body and paint). 0 without one. */
static int sc_setup(void) {
    char path[PATH_CAP];
    Bot *b = sc_bot();
    if (g_lead.loaded) return 1;
    if (!apps_safety_car(path, sizeof(path), g_sc_dir, sizeof(g_sc_dir), g_sc_livery, sizeof(g_sc_livery))) return 0;
    if (g_sc_body < 0) g_sc_body = g_sc_preloaded >= 0 ? g_sc_preloaded : spin_load_body(path);
    g_sc_preloaded = -1;
    if (!g_bytes || !g_scratch) return 0;
    phys_full_free(b->car);
    free(b->car);
    bot_wipe(b);
    str_copy(b->veh_file, sizeof(b->veh_file), path);
    str_copy(b->name, sizeof(b->name), "Safety Car");
    b->body = g_sc_body;
    b->veh = veh_for(path, g_sc_body);
    b->pace = b->pace_now = 1.0f;
    b->aggr = 1.0f;
    b->min_skill = 1.0f;
    b->plan_ready = 1;
    b->done = 1;
    b->thr_cap = 1.0f;
    b->wob_per = 2.0f + (float)(game_rand() % 8);
    b->wob_amp = 0.1f + 0.01f * (float)(game_rand() % 90);
    b->front_z = spin_front_z(b->body);
    b->stop_wp = -1;
    b->stall_g = b->stall_lk = -1;
    b->stall_turn = 0;
    b->wp = -1;
    b->line = 12;
    g_lead.park_ok = track_aux(1, g_lead.park, &g_lead.park_yaw);
    g_lead.loaded = 1;
    return 1;
}

/* The safety car stopped at pos / yaw: a new car of its vehicle there, on the waypoint ahead on its branch (branch, or
   -1 the nearest), full tank. parked: standing at its place. The live car (the player's) is kept. */
static void sc_place(const float pos[3], float yaw, int parked, int branch) {
    Bot *b = sc_bot();
    AiVeh *was = AV;
    PerfT *was_pt = PT;
    void *keep;
    if (!g_lead.loaded) return;
    keep = xmalloc((size_t)g_bytes);
    phys_state_save(keep);
    memcpy(b->pos, pos, sizeof(b->pos));
    b->yaw = yaw;
    yaw_rot(yaw, b->rot);
    spin_use_body(b->body);
    plant(b);
    spin_use_body(0);
    b->fuel_target = veh_of(b)->cap;
    b->need_fuel = 1;
    b->branch = branch >= 0 ? branch : branch_near(pos[0], pos[2]);
    b->wp = ahead_of(b, b->branch);
    if (b->wp < 0) b->wp = nearest_any(pos[0], pos[2]);
    b->state = parked ? ST_GARAGE : (b->branch == 0 ? ST_TRACK : ST_PIT);
    b->lane_out = 0;
    b->outbound = b->branch != 0;
    b->to_box = b->want_pit = 0;
    b->leaving = 0;
    b->exit_phase = 0;
    b->force_on = b->stall_brake = 0;
    b->lat_set = 0;
    b->pass_w0 = -1;
    b->fade_w = 0;
    b->off1 = b->off2 = 0;
    b->rec = REC_NONE;
    b->flaps = 0;
    b->retired = 0;
    b->check_next = 0;
    if (g_lead.park_ok) {
        memcpy(b->stall, g_lead.park, sizeof(b->stall));
        b->stall_yaw = g_lead.park_yaw;
    } else {
        memcpy(b->stall, pos, sizeof(b->stall));
        b->stall_yaw = yaw;
    }
    b->stop_wp = lead_park_wp();
    /* Its place of [AUX] 1 is its stop point, slowed for as a stall's link (the port's reading of its parking). */
    b->stall_g = -1;
    b->stall_lk = b->stop_wp;
    b->stall_turn = 0;
    bot_line_init(b);
    g_lead.parked = parked;
    g_lead.shown = 1;
    g_lead.was_track = 0;
    g_lead.lane_in = 0;
    g_lead.v_prev = 0;
    g_lead.a = 0;
    phys_state_load(keep);
    free(keep);
    AV = was;
    PT = was_pt;
}

/* Parked on [AUX] 1 for the session (any but a test day), before anything calls it out. */
void sc_park_home(void) {
    float pos[3], yaw;
    if (!sc_setup()) return;
    if (g_lead.park_ok) {
        sc_place(g_lead.park, g_lead.park_yaw, 1, -1);
    } else {
        /* No [AUX] 1: at the end of the lane. */
        int w = lead_park_wp();
        TrackPoint p;
        if (w < 0 || !wp_line(w, &p)) return;
        pos[0] = p.x;
        pos[1] = p.y;
        pos[2] = p.z;
        yaw = track_heading(&p);
        sc_place(pos, yaw, 1, p.branch);
    }
    if (g_lead.on) g_sc_off = 1;
    g_lead.on = 0;
    g_lead.want_pit = 0;
}

/* Activated (spec_safetycar 3.3.4, 3.3.5): leading, its caution laps from 0, its sector 0, its lap distance s0.
   Under a caution: waiting for the head and posed on the line 12 at once. In the formation: the line 12 with a 5 s fade
   from the parity line of its grid number (104), and the pits wanted from the first moment. */
void sc_activate(int formation, int pole_side) {
    Bot *b = sc_bot();
    int sec, br, w;
    if (!g_lead.shown) return;
    /* Its waypoints are dropped and found again from where it stands (spec_safetycar 3.3.4): the release starts it out
       of the pits, on the nearest point of the pit lane, branch 1; in the formation the phase's AI reset that follows
       keeps the lane only if the car is in the pits, else the nearest point of the main line. */
    br = (!formation || pits_at(b->pos)) ? 1 : 0;
    w = near_on(b->pos, br);
    if (w >= 0) {
        float s;
        b->branch = br;
        b->wp = w;
        b->pass_w0 = -1;
        if (b->state != ST_GARAGE) {
            b->state = br == 0 ? ST_TRACK : ST_PIT;
            b->lane_out = 0;
            b->outbound = br != 0;
        }
        /* Its place along the lap from that point (its timing sector kept). */
        s = bot_lap_s(b, &sec);
        bot_place(b, s, sec);
    }
    g_lead.on = 1;
    g_lead.parked = 0;
    g_lead.ylaps = 0;
    g_lead.side_until = 0;
    g_sc_out_t = g_ai_clock;
    g_lead.want_pit = formation;
    g_lead.wait = !formation;
    /* Its timing sector: 0 for the formation, as every car; under a caution it keeps the 1 set when the caution came
       out (then moved on by the triggers): a car released past sector 2 is not taken for one a lap behind. */
    if (formation) b->tsec = 0;
    g_lead.s0 = bot_lap_s(b, &sec);
    if (b->state == ST_GARAGE) {
        b->state = b->branch == 0 ? ST_TRACK : ST_PIT;
        b->lane_out = 0;
        b->outbound = b->branch != 0;
        b->place_t = g_ai_clock;
    }
    b->off1 = b->off2 = 0;
    b->fade_w = 0;
    b->line = formation ? parity_line(104, pole_side) : 12;
    b->want_pit = 0;
    b->to_box = 0;
}

/* At its place: posed exactly on [AUX] 1, stopped, parked for the rest of the session (until called out again). */
void sc_arrive(Bot *b) {
    b->state = ST_GARAGE;
    b->speed = 0;
    b->to_box = 0;
    b->want_pit = 0;
    b->stall_brake = 0;
    b->force_on = 0;
    if (g_lead.park_ok) {
        float from[3];
        memcpy(from, b->pos, sizeof(from));
        b->yaw = g_lead.park_yaw;
        yaw_rot(b->yaw, b->rot);
        phys_place_aiw(g_lead.park, b->yaw, b->front_z);
        phys_halt();
        phys_pose(b->pos, b->rot);
        ai_reloc_note(-2, "sc-park", from, b->pos, 0);
    } else {
        phys_halt();
    }
    g_lead.parked = 1;
    if (g_lead.on) g_sc_off = 2;
    g_lead.on = 0;
    g_lead.want_pit = 0;
}

/* Each tick before its controller: the line (12, the lucky dog's 9 for 2 s, nothing while waiting), the pit request,
   and the peel-off when it enters the lane from the track. */
void sc_control(Bot *b, float clock) {
    TrackPoint p;
    int on_main = b->wp >= 0 && wp_line(b->wp, &p) && p.branch == 0;
    if (g_lead.on && on_main && b->state == ST_TRACK && !g_lead.wait) {
        int want = clock < g_lead.side_until ? 9 : 12;
        if (b->line != want && (b->fade_w <= 0 || want == 9)) line_request(b, want, 0.005f);
    }
    b->want_pit = g_lead.want_pit;
    {
        /* "In the lane" is its pit state, not the nearest waypoint: on the track beside a lane that runs along the
           main line (Jacksonville), the nearest point can be a lane point. */
        int lane = b->state == ST_PIT;
        if (!lane) g_lead.lane_in = 0;
        else if (g_lead.was_track) g_lead.lane_in = 1;
        g_lead.was_track = b->state == ST_TRACK;
        if (g_lead.on && lane && g_lead.lane_in && b->wp >= 0 && wp_line(b->wp, &p) && p.branch != 0) {
            /* In the lane from the track: it keeps leading only on a lane point linked to the main line, 2 v short of
               the end of the lap; tested at each tick there (spec_formation 3.4.6). */
            float L = lap_len();
            if (!(p.link >= 0 && aiw_score(b->wp, &p) + 2.0f * b->speed <= L)) {
                g_lead.on = 0;
                g_sc_off = 3;
            }
        }
    }
}

/* Who follows whom, each second: the chain is intact from the leader while each car is at most 10 m ahead of
   and 80 m behind the one before; a car more than 40 m ahead of the one it follows (the head: of the leader)
   has "passed". A car follows the nearest car up its file that is not passed, still racing, and either at
   most 12 m behind it (30 m for the one it already follows) or in the intact chain; else the leader. */
void form_follow(double clock) {
    int f, k, j;
    for (f = 0; f < 2; f++) {
        int n = g_file_n[f], intact[n + 1], passed[n + 1];
        float prev_x = g_lead.on ? sc_bot()->fx : 0;
        int chain = 1;
        for (k = 0; k < n; k++) {
            int e = g_file[f][k], fol;
            float x = ent_ok(e) ? ent_x(e) : -1.0e9f, gap;
            if (k == 0 && !g_lead.on) {
                intact[k] = chain;
            } else {
                gap = prev_x - x;
                if (gap < -10.0f || gap > 80.0f) chain = 0;
                intact[k] = chain;
            }
            prev_x = x;
            fol = ent_follow(e);
            if (k == 0) passed[k] = g_lead.on && x > sc_bot()->fx + 40.0f;
            else passed[k] = fol >= 0 && ent_ok(fol) && x > ent_x(fol) + 40.0f;
        }
        for (k = 0; k < n; k++) {
            int e = g_file[f][k], cur = ent_follow(e), pick = -2;
            float x;
            if (!ent_ok(e)) continue;
            x = ent_x(e);
            for (j = k - 1; j >= 0; j--) {
                int c = g_file[f][j];
                float lim = c == cur ? 30.0f : 12.0f;
                /* A player out of place (too far ahead, or dropping back) is no car to follow. */
                if (!ent_ok(c) || passed[j] || (c == FORM_PLAYER && !g_pl_followable)) continue;
                if (ent_x(c) - x >= -lim || intact[j]) {
                    pick = c;
                    break;
                }
            }
            if (pick != cur) {
                if (pick >= 0 && ent_x(pick) - 1.0f < x) g_ts = clock;
                if (e == FORM_PLAYER) g_fpl.follow = pick;
                else g_bot[e].follow = pick;
            }
        }
    }
}

/* File law: behind car L (speed V_L, anticipated change a_L): V_L' = V_L + 2 a_L when a_L > 0, else V_L + a_L; closing
   in, V_L' + 0.4 (d - (length + 2 + 2 (V - V_L'))), else V_L' + 0.2 (d - (length + 2)); the same on the car the row
   partner follows (3D distance + 3 m; with ~Queue Places Kept a car ahead of it keeps the signed gap + 3 m); at most
   2 Vf. The head goes on the leader (about 20 m behind it, at its speed) or, without one, at Vf in the formation's
   phase before a standing start (type 1 and phase 3 only) and 2 Vf otherwise (a rolling formation, the
   reconnaissance's states 17 and 25). With ~Queue Places Kept, in a formation, at most row_hold. Floor 5 m/s; the
   output climbs by S per tick, drops to the target at once below o - 0.1, else by 0.1. */
static float law_on(const Bot *b, int lead_e, float extra, int use3d) {
    AiVeh *const AV = veh_sel(b);
    float V = b->speed, VL = ent_v(lead_e), aL = ent_a(lead_e), VLt = aL > 0 ? VL + 2.0f * aL : VL + aL;
    float d = ent_x(lead_e) - b->fx;
    TrackPoint here;
    int main_loop = b->wp >= 0 && wp_line(b->wp, &here) && here.branch == 0;
    float pl[3], pb[3];
    ent_point(lead_e, pl);
    bot_point(b, pb);
    if (use3d) {
        if (!main_loop || (d < 50.0f && (d >= 0 || !port_on(PORT_QUEUE_PLACES_KEPT)))) d = sim_dist3(pl, pb) + extra;
        else if (d < 0) d += extra;
    } else if ((d >= 0 && d < 50.0f) || !main_loop) {
        d = sim_dist3(pl, pb);
    }
    if (VLt <= V) return VLt + 0.4f * (d - (AV->len + 2.0f + 2.0f * (V - VLt)));
    return VLt + 0.2f * (d - (AV->len + 2.0f));
}

/* A car the file law may read: in the formation and the caution the files are kept up each second (a car in its garage
   or out of the race is followed by nobody, ent_ok); the files of the race's loading are not (before the formation):
   the law reads the car before it wherever it stands, its garage too (the game reads the file's car with no test, and
   drops the gap only for a remote car gone 0.8 s). */
static int law_ok(int e) {
    if (!g_files_load) return ent_ok(e);
    if (e == FORM_PLAYER) return g_player_on;
    return e >= 0 && e < g_count && g_bot[e].car;
}

/* ~Queue Places Kept, in a formation: the car of a row with the later grid place at most 2 m ahead of its row partner,
   from 2 m behind it on (the partner's speed a second ahead, plus 0.4 of the signed gap along the lap, + 2 m), while
   the partner is within 80 m behind it and is a car to follow (a player out of place is not). Further behind, the
   game's law alone: held there, the second of the grid fell 10 m and more behind a pole speeding away to the green, and
   the green's test (both heads at least 1.5 s from the line, the second's head in its last 0.25 s) never passed. With
   the file law's 2 s for a car speeding up, the car out of a turn ran 6 m/s faster than a partner speeding up slowly (a
   player's) and was 10 m ahead of it. A large value where it does not hold. */
static float row_hold(const Bot *b) {
    int self = (int)(b - g_bot), pe;
    float VP, d;
    if (!g_form || !port_on(PORT_QUEUE_PLACES_KEPT)) return 1.0e9f;
    pe = form_partner(b->ffile, b->frank);
    if (pe < 0 || pe == self || !ent_ok(pe) || (pe == FORM_PLAYER && !g_pl_followable)) return 1.0e9f;
    if (ent_grid(pe) <= 0 || ent_grid(pe) >= ent_grid(self)) return 1.0e9f;
    d = ent_x(pe) - b->fx;
    if (d > 2.0f || d < -80.0f) return 1.0e9f;
    VP = ent_v(pe) + ent_a(pe);
    return VP + 0.4f * (d + 2.0f);
}

float file_speed(Bot *b) {
    float c, S, o, hard = 1.0e9f;
    int fl = b->follow;
    if (fl >= 0 && law_ok(fl)) {
        float VL = ent_v(fl), aL = ent_a(fl), VLt = aL > 0 ? VL + 2.0f * aL : VL + aL;
        int pe = form_partner(b->ffile, b->frank);
        c = law_on(b, fl, 0, 0);
        if (pe >= 0 && law_ok(pe)) {
            int pf = ent_follow(pe);
            if (pf >= 0 && pf != (int)(b - g_bot) && law_ok(pf)) c = sim_fminf(c, law_on(b, pf, 3.0f, 1));
        }
        if (c > 2.0f * g_vf) c = 2.0f * g_vf;
        S = 0.005f * VLt + (aL > 0 ? aL : 0.1f);
    } else {
        float vref, g;
        if (g_lead.on) {
            float vx = 0, vz = 0;
            vref = fabsf(sc_bot()->speed + 0.4f * g_lead.a);
            (void)vx;
            (void)vz;
            g = sc_bot()->fx - b->fx;
            if (fabsf(g) < 20.0f) {
                float fx, fz;
                heading_fwd(b->yaw, &fx, &fz);
                g = (sc_bot()->pos[0] - b->pos[0]) * fx + (sc_bot()->pos[2] - b->pos[2]) * fz;
            }
        } else {
            int pe = form_partner(b->ffile, b->frank);
            TrackPoint here;
            vref = 2.0f * g_vf;
            g = 50.0f;
            if (pe >= 0 && law_ok(pe) && b->wp >= 0 && wp_line(b->wp, &here) && here.branch == 0) {
                float L = lap_len(), sh = ent_prog(pe) - b->fprog;
                while (sh > 0.5f * L) sh -= L;
                while (sh < -0.5f * L) sh += L;
                if (sh + 15.0f < g) g = sh + 15.0f;
            }
        }
        if (g_form == 1) c = sim_fminf(vref + 0.2f * (g - 10.0f), g_vf);
        else c = sim_fminf(vref + 0.2f * (g - 10.0f), g_lead.on ? g_vf + g - 20.0f : 2.0f * g_vf);
        if (g < 20.0f) hard = vref - 4.0f + 0.1f * sim_fmaxf(g, 0);
        if (c > hard) c = hard;
        S = 0.1f;
    }
    if (c < 5.0f) c = 5.0f;
    o = b->fout;
    if (c > o + S) o += S;
    else if (c <= o - 0.1f) o = c;
    else o -= 0.1f;
    if (o < 0) o = 0;
    b->fout = o;
    o += 2.0f * sim_fmaxf(0, b->fboost - g_ai_clock);
    /* The row's hold is a ceiling over the law's smoothed speed, not in it: kept in the smoothed speed, a hold while the
       partner brakes would leave a file's head climbing back at 4 m/s a second when the partner speeds away. */
    hard = sim_fminf(hard, sim_fmaxf(row_hold(b), 5.0f));
    return o < hard ? o : hard;
}

/* Grid parity line: odd grid numbers on the outside line (9) and even on the inside (7), the other way round
   when the fourth slot's column is on the other side of the pole's (slots 1, 3, 4). */
int parity_line(int grid, int pole_side) {
    int odd = grid % 2 == 1;
    return (odd != (pole_side != 0)) ? 9 : 7;
}

static void slot_pose(const Bot *b, float pos[3], float *yaw) {
    if (b->grid <= 0 || !track_grid(b->grid - 1, pos, yaw)) {
        memcpy(pos, b->pos, sizeof(float) * 3);
        *yaw = b->yaw;
    }
}

/* Lined up: under 1 m/s, within 2 m of the slot, at most 1.375 m past it, heading within 0.85. A car on the port's way
   to a slot without its branch (park_speed) is lined up once set on its slot: its profile stops it there about a
   second after it is within those bounds, and the lights' placing would stop it at once, still rolling. */
int slot_aligned(const Bot *b) {
    float pos[3], yaw, ref[2], fx, fz, dx, dz, along, cl, dot;
    if (b->state == ST_GARAGE || b->grid <= 0 || !track_grid(b->grid - 1, pos, &yaw)) return 1;
    if (b->slot_armed && !b->slot_stub && g_park_a > 0 && b->state != ST_GRID) return 0;
    bot_ref(b, ref);
    fx = -sim_sinf(yaw);
    fz = -sim_cosf(yaw);
    dx = ref[0] - pos[0];
    dz = ref[1] - pos[2];
    along = dx * fx + dz * fz;
    cl = sqrtf(b->rot[6] * b->rot[6] + b->rot[8] * b->rot[8]);
    dot = cl > 1.0e-4f ? (-b->rot[6] * fx - b->rot[8] * fz) / cl : 0;
    return b->speed <= 1.0f && dx * dx + dz * dz <= 4.0f && along <= 1.375f && dot >= 0.85f;
}

/* Back onto the grid slot, stopped. */
void put_on_slot(Bot *b) {
    float pos[3], yaw, from[3];
    if (!b->car || b->grid <= 0 || !track_grid(b->grid - 1, pos, &yaw)) return;
    memcpy(from, b->pos, sizeof(from));
    phys_state_load(b->car);
    b->yaw = yaw;
    yaw_rot(b->yaw, b->rot);
    phys_place_aiw(pos, yaw, b->front_z);
    phys_halt();
    capture(b);
    b->place_t = g_ai_clock;
    ai_reloc_note(bot_who(b), "grid-slot", from, b->pos, 0);
}

/* The waypoint of a car's grid slot, the one a formation stop aims at (0x57BC): the last waypoint of the AIW's branch
   grid number + pitlanes, the slot's one-point branch, hung from a point of the main loop (its third pointer) and its
   own next; stub 1. The car's wanted branch (0x5904) is that branch: the car and its walk take it from the main point
   it hangs from. An AIW without the grid's branches (Brianza_JR) has none: the game aims at no slot there (0x57BC stays
   0, neither the walk's 0 nor the approach): the field drives on at the file law until the lights, which only Space
   brings (spec_formation 9.7, the real game's recording 042); -1, with ~AI Parks On Its Grid Slot at 0. At 1 (the
   user's choice, port.h) the slot is aimed at all the same, as if the AIW had its branch: stub 0, the slot's place in
   pos, and the main loop's waypoint it is taken to hang from (returned): the one whose segment to its next holds the
   slot, the point before it as the AIW's branches hang theirs (the car goes into the slot there, Bot.slot_in; its walk
   ends on the slot, plan_walk). */
int slot_wp_of(const Bot *b, int *stub, float pos[3]) {
    float sp[3], sy;
    int i, n, br = b->grid + track_pitlanes();
    TrackPoint p, q;
    *stub = 0;
    if (b->grid <= 0 || !track_grid(b->grid - 1, sp, &sy)) return -1;
    for (i = track_line_count() - 1; i >= 0; i--) {
        if (wp_line(i, &p) && p.branch == br) {
            *stub = 1;
            return i;
        }
    }
    if (!port_on(PORT_AI_PARKS_ON_GRID_SLOT)) return -1;
    n = nearest_branch(sp[0], sp[2], 0);
    if (n < 0 || !wp_line(n, &p)) return -1;
    memcpy(pos, sp, sizeof(sp));
    if (p.next >= 0 && p.next != n && wp_line(p.next, &q) && (sp[0] - p.x) * (q.x - p.x) + (sp[2] - p.z) * (q.z - p.z) >= 0)
        return n;
    return p.prev >= 0 && p.prev != n && wp_line(p.prev, &q) && q.branch == 0 ? p.prev : n;
}

void form_reset(void) {
    g_form = 0;
    /* The player's timing sector and lap-open mark start each session afresh, as the cars' do. */
    memset(&g_fpl, 0, sizeof(g_fpl));
    g_sc_body = g_sc_preloaded = -1;
    memset(&g_lead, 0, sizeof(g_lead));
    phys_full_free(g_bot[SC_I].car);
    free(g_bot[SC_I].car);
    bot_wipe(&g_bot[SC_I]);
    memset(&g_ai_yel, 0, sizeof(g_ai_yel));
    g_lane_in = -2;
    g_yel_prev = g_yel_track = 0;
    g_tstar = -1.0f;
    g_pl_ystat = g_pl_passes = 0;
    g_restart_head = -3;
    g_restart_crossed = 0;
    g_ydouble = 0;
    g_file_n[0] = g_file_n[1] = 0;
    g_files_load = 0;
}

/* The safety car while it is in the session (parked, leading or going in): its pose carried on between two ticks like
   the AI cars', wheel turn and front steer, body and paint. */
int ai_safety_car(float pos[3], float rot[9], float *roll, float *steer, int *body, char *dir, size_t dcap, char *livery, size_t lcap) {
    const Bot *b = sc_bot();
    if (!g_lead.shown || g_sc_body < 0 || !b->car) return 0;
    pose_now(b, pos, rot);
    if (roll) *roll = b->roll;
    if (steer) *steer = b->steer;
    if (body) *body = g_sc_body;
    if (dir && dcap) str_copy(dir, dcap, g_sc_dir);
    if (livery && lcap) str_copy(livery, lcap, g_sc_livery);
    return 1;
}

int ai_safety_car_place(float ref[3], float place[3]) {
    const Bot *b = sc_bot();
    if (!g_lead.shown || !b->car) return 0;
    memcpy(ref, b->ref, 3 * sizeof(float));
    if (g_lead.park_ok) memcpy(place, g_lead.park, 3 * sizeof(float));
    else memset(place, 0, 3 * sizeof(float));
    return 1;
}

/* ---- The multiplayer's safety car (spec_multijoueur 8.9: on a client, the server's: class 3 subtypes 24 to 27 switch
   it on and off; its states travel as slot 104's, its line crossings as the server's, slot 104 too) ---- */
int g_sc_remote;
AiRemoteFn g_remote_fn;
AiRemoteCrossFn g_remote_cross_fn;

void ai_set_sc_remote(int on) {
    g_sc_remote = on != 0;
}

/* The server's: shown (in the session: its car made, parked at its place until its states come), leading, waiting for
   the head of the queue, going in, parked. */
void ai_net_sc(int bits) {
    if (!g_sc_remote) return;
    if ((bits & 1) && !g_lead.shown) {
        g_lead.tried = 1;
        sc_park_home();
    }
    if (!(bits & 1)) return;
    g_lead.on = (bits & 2) != 0;
    g_lead.wait = (bits & 4) != 0;
    g_lead.want_pit = (bits & 8) != 0;
    g_lead.parked = (bits & 16) != 0;
}

int ai_sc_bits(void) {
    if (!g_lead.shown) return 0;
    return 1 | (g_lead.on ? 2 : 0) | (g_lead.wait ? 4 : 0) | (g_lead.want_pit ? 8 : 0) | (g_lead.parked ? 16 : 0);
}

/* The safety car's line crossings on the server (its clients take them, slot 104): set by net.c. */
void (*g_sc_cross_hook)(int line, double crossing);

void ai_set_sc_cross_hook(void (*hook)(int line, double crossing)) {
    g_sc_cross_hook = hook;
}

/* A client's safety car at each tick: its pose from the server's states (the remote source, index -2), its waypoint
   found again from there, its crossings the server's (sc_line_event at the line); nothing driven here. */
void sc_remote_tick(Bot *b, float dt, double clock) {
    static const int bit[3] = {TRIGGER_FINISH, TRIGGER_SECTOR1, TRIGGER_SECTOR2};
    AiRemote r;
    int k, line, crossed = 0;
    double cross_t;
    float into, fx_was;
    memset(&r, 0, sizeof(r));
    if (!g_remote_fn || !g_remote_fn(-2, clock, &r) || !r.shown) {
        b->speed = 0;
        return;
    }
    memcpy(b->pos, r.pos, sizeof(b->pos));
    memcpy(b->rot, r.rot, sizeof(b->rot));
    memcpy(b->vel, r.vel, sizeof(b->vel));
    memcpy(b->show_v, r.cvel, sizeof(b->show_v));
    memcpy(b->show_w, r.cw, sizeof(b->show_w));
    b->yaw = sim_atan2f(b->rot[6], b->rot[8]);
    b->speed = sqrtf(r.vel[0] * r.vel[0] + r.vel[1] * r.vel[1] + r.vel[2] * r.vel[2]);
    for (k = 0; k < 4; k++) {
        if (dt > 0) b->wroll[k] += r.wheel[k] * dt;
        b->wspin[k] = r.wheel[k];
        b->woff[k][0] = b->woff[k][2] = 0;
        b->woff[k][1] = r.susp[k];
    }
    b->roll = b->wroll[0];
    b->state = g_lead.parked ? ST_GARAGE : r.in_pits ? ST_PIT : ST_TRACK;
    if (b->car) {
        phys_state_use(b->car);
        phys_set_motion(r.pos, r.rot, r.vel, r.w);
        phys_ref_point(b->front_z, b->ref);
        phys_cg_world(b->cgw);
        phys_state_save(b->car);
    }
    reacquire(b);
    b->trig_met = 0;
    fx_was = b->fx;
    while (g_remote_cross_fn && g_remote_cross_fn(-2, &line, &cross_t, &into)) {
        if (line < 0 || line > 2) continue;
        b->trig_met = bit[line];
        if (bot_line(b)) {
            sc_line_event();
            crossed = 1;
        }
        b->trig_met = 0;
    }
    bot_line(b);
    sc_lap_seam(b, fx_was, crossed);
    b->prev_valid = 1;
}

/* ~Safety Car Pickup: under a caution, the safety car's place kept continuous where its lap distance passes the AIW's
   start in the timing sector 1 the caution gave it (no crossing of the line moved its frame there): its counter goes up
   a lap (spec_safetycar 3.5.3 freezes it: the place would drop by a lap). fx_was: its place before its step's
   crossings; crossed: one of them was the line. */
void sc_lap_seam(Bot *b, float fx_was, int crossed) {
    float L = lap_len();
    if (crossed || g_ai_yel.state <= 0 || b->tsec != 1 || !port_on(PORT_SAFETY_CAR_PICKUP)) return;
    if (b->fx < fx_was - 0.5f * L) {
        b->flaps++;
        b->fx += L;
    }
}

/* The safety car's place for the Automap (the Automap draws it while it is shown): its scoring distance. */
int ai_sc_score(AiScore *o) {
    const Bot *b = sc_bot();
    if (!o) return 0;
    memset(o, 0, sizeof(*o));
    if (!g_lead.shown || !b->car) return 0;
    o->tsec = b->stsec;
    o->mark = 1;
    o->dist = b->fprog;
    o->hold = b->sdist;
    return 1;
}

/* The safety car while it is shown, for the vehicle labels (its name over it whatever Safety Car Collidable): its pose
   and the top of its box (1.2 m without one). */
int ai_sc_label(float pos[3], float rot[9], float *top) {
    const Bot *b = sc_bot();
    const AiVeh *v;
    if (!g_lead.shown || !b->car) return 0;
    memcpy(pos, b->pos, sizeof(b->pos));
    memcpy(rot, b->rot, sizeof(b->rot));
    v = veh_of(b);
    *top = v->box ? v->box_hi[1] : 1.2f;
    return 1;
}

/* The safety car as a car the others can hit (Safety Car Collidable, 1 by default): immovable, it takes nothing back. */
int ai_sc_rival(PhysRival *r) {
    const Bot *b = sc_bot();
    const AiVeh *v;
    if (!r || !g_lead.shown || !b->car || settings_value("Safety Car Collidable", 1.0f) < 1.0f) return 0;
    memset(r, 0, sizeof(*r));
    memcpy(r->pos, b->pos, sizeof(r->pos));
    memcpy(r->rot, b->rot, sizeof(r->rot));
    memcpy(r->vel, b->vel, sizeof(r->vel));
    r->id = -2;
    r->grid = AI_GRID_SC;
    v = veh_of(b);
    r->box = v->box;
    memcpy(r->lo, v->box_lo, sizeof(r->lo));
    memcpy(r->hi, v->box_hi, sizeof(r->hi));
    memcpy(r->cg, v->cg, sizeof(r->cg));
    r->fixed = 1;
    return 1;
}

/* The two files (at the race's loading): grid slots 1 and 2 and the main loop's waypoint nearest the pole (its
   perpendicular); the odd grid numbers make file A when slot 2 lies on that side (or no such waypoint), else file B;
   the cars added by grid number, each following the one before it in its file, the head the leader (-2); the player
   like any car. The cars on their grid slots (the formation's start) or, with garage_too, every car of the field (the
   loading, the cars in their garages). Fills the files and each car's file, rank and followed car (the player's in
   g_fpl); ents gets the cars in grid order as they went in, pole_side where the fourth slot's column lies from the
   pole's. */
static int files_make(int player_grid, int garage_too, int *ents, int *pole_side) {
    float g0[3], g1[3], g2[3], g3[3], yaw;
    int odd_a = 1, i, f, grids[g_count + 1], all[g_count + 1], n = 0, m = 0;
    TrackPoint p;
    *pole_side = 0;
    g_file_n[0] = g_file_n[1] = 0;
    /* Pole side: where the fourth slot's column lies from the pole's. Files: the column of slot 1 is file A
       when slot 2 lies on the waypoint's perpendicular side. */
    if (track_grid(0, g0, &yaw) && track_grid(2, g2, &yaw) && track_grid(3, g3, &yaw))
        *pole_side = (g0[0] - g2[0]) * (g3[2] - g2[2]) - (g3[0] - g2[0]) * (g0[2] - g2[2]) < 0;
    if (track_grid(0, g0, &yaw) && track_grid(1, g1, &yaw)) {
        int w = nearest_branch(g0[0], g0[2], 0);
        if (w >= 0 && wp_line(w, &p) && !(p.px * g1[0] + p.pz * g1[2] >= p.px * g0[0] + p.pz * g0[2])) odd_a = 0;
    }
    /* Entries by grid number: every car on its slot, the player's like the others (spec_formation 3.3). On a server a
       remote driver's car is on its slot too, though its state is its machine's (on the track): in the files, so that
       the cars behind follow it and its driver is told the car he follows (protocol 24); a client's files keep its own
       car (its queue is the server's). */
    for (i = 0; i < g_count; i++) {
        const Bot *b = &g_bot[i];
        if (b->grid > 0 && (b->state == ST_GRID || (b->remote && !g_sc_remote && b->car && b->state == ST_TRACK))) {
            all[n] = i;
            grids[n] = g_bot[i].grid;
            n++;
        } else if (garage_too && g_bot[i].car && g_bot[i].gnum > 0) {
            all[n] = i;
            grids[n] = g_bot[i].gnum;
            n++;
        }
    }
    if (player_grid >= 0) {
        all[n] = FORM_PLAYER;
        grids[n] = player_grid + 1;
        n++;
    }
    for (i = 1; i < n; i++) {
        int j;
        for (j = i; j > 0 && grids[j] < grids[j - 1]; j--) {
            int t = grids[j];
            grids[j] = grids[j - 1];
            grids[j - 1] = t;
            t = all[j];
            all[j] = all[j - 1];
            all[j - 1] = t;
        }
    }
    for (i = 0; i < n; i++) {
        int odd = grids[i] % 2 == 1, e = all[i], fol;
        f = (odd == odd_a) ? 0 : 1;
        if (g_file_n[f] >= GAME_FIELD_MAX) continue;
        fol = g_file_n[f] > 0 ? g_file[f][g_file_n[f] - 1] : -2;
        if (e == FORM_PLAYER) {
            g_fpl.file = f;
            g_fpl.rank = g_file_n[f];
            g_fpl.follow = fol;
        } else {
            g_bot[e].ffile = f;
            g_bot[e].frank = g_file_n[f];
            g_bot[e].follow = fol;
        }
        g_file[f][g_file_n[f]++] = e;
        ents[m++] = e;
    }
    return m;
}

/* The files of the race's loading, for a formation or a rolling start: every car of the
   field in them, in its garage too (the reconnaissance), the player too. Vf and Vp of the session (the file law reads
   them from the loading on). A car in its garage stands still: its lap distance and position along the files (counter
   0) are taken at its place once, as the game's lap distance reads it there (the nearest waypoint of any
   branch, the timing sector's cut). The formation's start makes the files again from the grid (ai_form_begin); the
   game keeps those of the loading, which hold the same cars in the same order. */
void ai_files_load(int type, float vf, float vp, int player_grid) {
    int ents[g_count + 1], n, i, ps;
    g_files_load = 0;
    g_file_n[0] = g_file_n[1] = 0;
    if (type != 1 && type != 2) return;
    if (g_ai_no_player) player_grid = -1;
    g_vf = vf > 1.0f ? vf : game_kph_ms(80.0f);
    g_vp_form = vp > 1.0f ? vp : game_kph_ms(80.0f);
    n = files_make(player_grid, 1, ents, &ps);
    for (i = 0; i < n; i++) {
        Bot *b = &g_bot[ents[i]];
        float pt[3], s;
        int w, sec;
        if (ents[i] == FORM_PLAYER) continue;
        bot_point(b, pt);
        w = nearest_branch(pt[0], pt[2], -1);
        if (w < 0) continue;
        s = lap_s(w, pt, &sec);
        b->fprog = s_cut(s, b->tsec, sec);
        b->fx = (float)b->flaps * lap_len() + b->fprog;
    }
    g_files_load = 1;
}

void ai_form_begin(int type, float vf, float vp, int rolling_loc, int player_grid, double clock) {
    float L = lap_len();
    int pole_side = 0, i, ents[g_count + 1], n;
    /* Without the local player's car (the kiosk) the files are the field's alone. */
    if (g_ai_no_player) player_grid = -1;
    g_form = type == 1 || type == 2 ? type : 0;
    g_form_t0 = clock;
    g_vf = vf > 1.0f ? vf : game_kph_ms(80.0f);
    g_vp_form = vp > 1.0f ? vp : game_kph_ms(80.0f);
    g_park_a = port_value(PORT_AI_GRID_PARK_DECEL);
    g_file_n[0] = g_file_n[1] = 0;
    g_files_load = 0;
    g_ts = clock;
    g_follow_t = clock;
    g_roll_d = 50.0f + 50.0f * unit_rand();
    memset(&g_fpl, 0, sizeof(g_fpl));
    g_bot[PL_ID].left_form = 0;
    if (!g_form) return;
    n = files_make(player_grid, 0, ents, &pole_side);
    for (i = 0; i < n; i++) {
        int e = ents[i];
        if (e == FORM_PLAYER) {
            /* The player sits on their slot: counted from there (their pose reaches the AI only at its next tick). */
            float sp[3], sy;
            g_fpl.on = 1;
            g_fpl.flaps = 0;
            if (track_grid(player_grid, sp, &sy)) {
                int w = nearest_branch(sp[0], sp[2], 0), sec;
                float s = lap_s(w, sp, &sec);
                g_fpl.seen = 1;
                g_fpl.tsec = 0;
                g_fpl.met = 0;
                g_fpl.prog = s_cut(s, g_fpl.tsec, sec);
                g_fpl.x = g_fpl.prog;
            }
        } else {
            Bot *b = &g_bot[e];
            b->fline = parity_line(b->grid, pole_side);
            b->form = g_form == 1 ? 24 : 17;
            b->slot_armed = 0;
            b->slot_in = 0;
            b->form_done = 0;
            b->keep_file = 0;
            b->left_form = 0;
            b->fout = 99999.9f;
            b->fboost = 0;
            b->sec1 = 0;
            b->slot_wp = slot_wp_of(b, &b->slot_stub, b->slot_pos);
            leave_slot(b);
            b->lat_set = 0;
            b->line = b->fline;
            b->fade_w = 0;
            /* Queue counters from 0 at the formation (spec_safetycar 3.5.1). */
            b->flaps = 0;
            bot_line_init(b);
        }
    }
    g_pl_tok = 0;
    (void)L;
    if (g_form == 2 && !g_sc_remote && sc_setup()) {
        /* The safety car leads from [AUX] 0 (RollingStartLoc 0), else from its place [AUX] 1 (on a multiplayer client
           the server's, ai_net_sc). */
        float pos[3], yaw;
        if (rolling_loc == 0 && track_aux(0, pos, &yaw)) sc_place(pos, yaw, 0, 0);
        else if (g_lead.park_ok) sc_place(g_lead.park, g_lead.park_yaw, 0, -1);
        else sc_park_home();
        sc_activate(1, pole_side);
    }
}

/* Positions along the lap, the leader and, each second, who follows whom. */
void form_track(float dt, double clock) {
    int i;
    if (!g_form) return;
    /* The positions move with each car's step (bot_line, player_line); the first crossing of the line arms the approach
       of the slot before a standing start (line_event). */
    (void)i;
    (void)dt;
    /* Each second: the clock's double less the last one's float, at 24 bits, at least 1 s away; the new one the
       double's float. */
    if (fabsf(CLK24(g_follow_t - clock)) >= 1.0f) {
        g_follow_t = clock;
        /* ArcadeSupport at a rolling start: the steward does no upkeep of the files in the formation
           (spec_petits_systemes 1); who follows whom stays as the files were made. */
        if (!(g_ai_arcade && g_form == 2)) form_follow(clock);
    }
}

void ai_set_arcade(int on) {
    g_ai_arcade = on;
}

/* ~AI Parks On Its Grid Slot on a slot without its branch: the way down to the slot (the port's, no rule of the game
   parks a car there; manual, "Formation before a standing start on an AIW without the slots' branches: the real game
   and the port's choice"). Every car follows the same speed profile of its distance to its own slot, a ceiling with the
   file law (ceiling A): from the formation's Vf it slows at ~AI Grid Park Deceleration (g_park_a, 2 m/s^2) to a
   walking pace, rolls the last metres at that pace and stops gently 0.25 m short of the slot, then is set on it once
   stopped. A car nearer its slot than the car before it in its file is to its own (the field closer than the grid)
   is always as slow or slower: the gaps open to the grid's and never close. The values below are the port's: */
#define PARK_CRAWL_V 2.0f    /* m/s, the walking pace of the last metres (7.2 km/h) */
#define PARK_CRAWL_M 6.0f    /* m rolled at that pace before the stop (a car's length and a half) */
#define PARK_STOP_DECEL 1.0f /* m/s^2, the stop from that pace (0.1 g: 2 m, 2 s) */
#define PARK_STOP_AT 0.25f   /* m short of the slot where the profile stops the car: the middle of the approach's 0.5 m */
#define PARK_HALT_V 0.1f     /* m/s, stopped: under it, within the approach's 0.5 m, the car is set on its slot */
#define PARK_LEAD_S 0.5f     /* s the profile is read ahead of the car: ceiling A's pass brakes in proportion to the
                                excess over half a second of the car's braking (pedal_pass, its a4), so a car following
                                a falling ceiling runs that much above it; read that far ahead, it is on the profile */

/* The profile's speed at go m short of the stop point (go = distance to the slot - PARK_STOP_AT). */
static float park_speed(float go, float a) {
    float stop_m = PARK_CRAWL_V * PARK_CRAWL_V / (2.0f * PARK_STOP_DECEL);
    if (go <= 0) return 0;
    if (go <= stop_m) return sqrtf(2.0f * PARK_STOP_DECEL * go);
    if (go <= stop_m + PARK_CRAWL_M) return PARK_CRAWL_V;
    return sqrtf(PARK_CRAWL_V * PARK_CRAWL_V + 2.0f * a * (go - stop_m - PARK_CRAWL_M));
}

/* Approach of the slot once the line is crossed, the slot ahead of the car: within 40 m the aimed latitude is the
   slot's; within 10 m (along and in 3D) the wanted speed is 0.8 x the distance left; under 0.5 m left the car stops on
   its slot (the game's state 1; the slot no longer aimed at). Returns 1 while the speed law applies, with the wanted
   speed. The game's approach needs the slot aimed at (0x57BC, whatever the state), the byte "first intermediate crossed
   in the formation's phase" (sec1) and the phase 3; sec1 is set only in that phase and every placement clears both. A
   slot without its branch with ~AI Grid Park Deceleration over 0 (the port's profile, park_speed): the latitude the
   same; the wanted speed is the profile's at the car's distance to the slot along the lap (its 3D distance along the
   slot's heading within 10 m), a ceiling of the pedals (returns 2) in place of the game's law, and the car is set on
   its slot within the 0.5 m once under 0.1 m/s (the profile's 0 holds it there until then). */
int slot_approach(Bot *b, float *want) {
    float pos[3], yaw, ref[2], fx, fz, dx, dz, d, along;
    int port = !b->slot_stub && g_park_a > 0;
    TrackPoint pc;
    if (!b->slot_armed || !b->sec1 || g_race.phase != 3) return 0;
    slot_pose(b, pos, &yaw);
    bot_ref(b, ref);
    fx = -sim_sinf(yaw);
    fz = -sim_cosf(yaw);
    dx = pos[0] - ref[0];
    dz = pos[2] - ref[1];
    d = sqrtf(dx * dx + dz * dz);
    along = dx * fx + dz * fz;
    /* A slot left behind (just after the line on a grid behind it) is not approached; the profile reads the lap
       beyond 10 m, where the slot's heading says nothing of the way. */
    if (along < -1.0f && (!port || d < 10.0f)) return 0;
    if (d < 40.0f && b->aim_ok && wp_line(b->aim_wp, &pc)) {
        b->force_on = 1;
        b->force_lat = point_lat(&pc, pos);
    }
    if (port) {
        float go;
        if (d < 10.0f) {
            go = along - PARK_STOP_AT;
        } else {
            float r3[3];
            r3[0] = ref[0];
            r3[1] = 0;
            r3[2] = ref[1];
            go = wrap_lap(lap_s(b->slot_wp, b->slot_pos, 0) - lap_s(b->wp, r3, 0)) - PARK_STOP_AT;
        }
        go -= b->speed * PARK_LEAD_S;
        if (!(along < 0.5f && d < 10.0f && b->speed < PARK_HALT_V)) {
            *want = (along < 0.5f && d < 10.0f) ? 0 : park_speed(go, g_park_a);
            return 2;
        }
    }
    if (along < 0.5f && d < 10.0f) {
        float cl = sqrtf(b->rot[6] * b->rot[6] + b->rot[8] * b->rot[8]);
        slot_note(b, along, dx * fz - dz * fx, cl > 1.0e-4f ? (-b->rot[6] * fx - b->rot[8] * fz) / cl : 0);
        b->form = 0;
        b->form_done = 1;
        b->force_on = 0;
        b->slot_armed = 0;
        b->state = ST_GRID;
        return -1;
    }
    if (along < 10.0f && d < 10.0f) {
        *want = 0.8f * along;
        return 1;
    }
    return 0;
}

/* Formation before a standing start: AI cars that count for the lights. The player's car is the caller's (race.c, the
   game's rule for the player's), but while the AI drives it on the port's way to a slot without its branch (slot_aligned)
   it is also one not lined up here until it is set on its slot: the lights' placing would stop it at once, still
   rolling, or move it the last metre. */
void ai_form_alignment(int *cars, int *misaligned, int *moving) {
    int i, n = 0, m = 0, mv = 0;
    for (i = 0; i < g_count; i++) {
        const Bot *b = &g_bot[i];
        if (b->grid <= 0) continue;
        n++;
        if (!slot_aligned(b)) {
            m++;
            if (b->vel[0] * b->vel[0] + b->vel[2] * b->vel[2] > 1.0f) mv++;
        }
    }
    {
        const Bot *b = &g_bot[PL_ID];
        if (g_pl_ai && b->car && b->grid > 0 && b->slot_armed && !b->slot_stub && g_park_a > 0 && b->state != ST_GRID) {
            m++;
            if (b->vel[0] * b->vel[0] + b->vel[2] * b->vel[2] > 1.0f) mv++;
        }
    }
    if (cars) *cars = n;
    if (misaligned) *misaligned = m;
    if (moving) *moving = mv;
}

/* The lights launch: every AI car not lined up goes onto its slot, stopped; the player's car too when the AI drives it
   (an AI car of the game's, type 1). The phase's placing makes every car's AI again (lined up or not): waiting (state
   0), its stuck watch started afresh (the port's 4 s check: a car that ended its formation within 1 m of its last check
   backed off its slot at the green). */
void ai_form_teleport(void) {
    int i;
    for (i = -1; i < g_count; i++) {
        Bot *b = i < 0 ? &g_bot[PL_ID] : &g_bot[i];
        if (i < 0 && (!g_pl_ai || !b->car)) continue;
        if (b->grid <= 0 || b->state == ST_GARAGE) continue;
        if (!slot_aligned(b)) put_on_slot(b);
        b->form = 0;
        b->form_done = 0;
        b->force_on = 0;
        b->slot_armed = 0;
        b->state = ST_GRID;
        b->stuck_next = 0;
        b->rec = REC_NONE;
        opp_place_reset(b);
    }
    /* The loaded car: the player's, or its copy when the AI drives it. */
    if (g_pl_ai && g_bot[PL_ID].car) phys_state_load(g_bot[PL_ID].car);
    else if (g_hold) phys_state_load(g_hold);
}

/* The rolling start's skip (spec_formation 3.8), 3 s after it was asked. Only with a [TELEPORT] of index 0: every car
   of the field out of its garage goes to the [TELEPORT] of its grid number - 1 (held to 0 .. field - 1), not set on the
   ground (the placement without it), moving at v along its nose, its timing sector 2, its pit lane left (without a true
   exit: nothing for a car on the track); every car's queue counter from 0 and its AI made again (the smoothed output 2
   Vf, 1 s of boost, the nearest point of the main line, the formation's mode); the safety car back to its place and out
   of service. The player's car is the AI's (slot PL_ID) when the AI drives it, else pl_pose gets its pose (pos, yaw; 0
   when it is in its garage or has no grid slot). Returns 0 without [TELEPORT] 0 (the formation goes on). */
int ai_form_skip(float v, int field, double clock, float pl_pos[3], float *pl_yaw) {
    float tp[3], ty;
    int i, n = field > 0 ? field : 1;
    if (pl_pos) pl_pos[0] = pl_pos[1] = pl_pos[2] = 0;
    if (!track_teleport(0, tp, &ty) || (tp[0] == 0 && tp[1] == 0 && tp[2] == 0)) return 0;
    for (i = -1; i < g_count; i++) {
        int is_pl = i < 0, grid = is_pl ? (g_fpl.on ? g_pl_grid + 1 : 0) : g_bot[i].grid, k;
        Bot *b = is_pl ? &g_bot[PL_ID] : &g_bot[i];
        float pos[3], yaw, ang[3], org[3], from[3];
        if (is_pl) g_fpl.flaps = 0;
        if (grid <= 0) continue;
        k = grid - 1;
        if (k > n - 1) k = n - 1;
        if (k < 0) k = 0;
        if (!track_teleport(k, pos, &yaw)) continue;
        if (is_pl && !(g_pl_ai && b->car)) {
            if (pl_pos) memcpy(pl_pos, pos, sizeof(float) * 3);
            if (pl_yaw) *pl_yaw = yaw;
            g_fpl.tsec = 2;
            /* The human car's AI is made again too: its slow-car test's last good instant the double + 5 s. */
            g_pl_tok = (float)(clock + 5.0);
            continue;
        }
        if (!b->car || b->state == ST_GARAGE) continue;
        memcpy(from, b->pos, sizeof(from));
        phys_state_load(b->car);
        ang[0] = ang[2] = 0;
        ang[1] = yaw;
        phys_origin_for(b->front_z, pos, ang, org);
        phys_recover(org, ang);
        phys_set_forward_speed(v);
        capture(b);
        b->place_t = clock;
        b->state = ST_TRACK;
        b->wp = nearest_branch(b->pos[0], b->pos[2], 0);
        b->lat_set = 0;
        b->force_on = 0;
        b->flaps = 0;
        b->tsec = 2;
        {
            int sec;
            float s = bot_lap_s(b, &sec);
            bot_place(b, s, sec);
        }
        if (b->form) b->form = g_form == 1 ? 24 : 17;
        b->fout = 2.0f * g_vf;
        b->fboost = (float)clock + 1.0f;
        /* The slow-car tests' last good instant the session's double + 5 s: moving at 0.75 Vf, far under its line
           speed, the car posts no slow-car mark for 6 s. */
        b->ok_t = (float)(clock + 5.0);
        b->sec1 = 0;
        ai_reloc_note(is_pl ? -1 : i, "skip-formation", from, b->pos, 0);
    }
    if (g_hold) phys_state_load(g_hold);
    /* The safety car leaves the formation: at its place, out of service (a multiplayer client's is the server's). */
    if (g_lead.shown && !g_sc_remote) sc_park_home();
    if (!g_sc_remote) g_lead.on = 0;
    return 1;
}

/* Rolling start: green 1 s after the leader is out of the way, the head of file B (else A) is in the last
   quarter of the lap, past the pole's rolling position + D (while more than 1.75 s from the line), both
   heads at least 1.5 s from the line, and the files settled for 2 s. */
int g_rr_why;  /* the last green test's failing condition (test log) */
float g_rr_s;
int g_rr_calls;

int roll_ready(double clock) {
    float L = lap_len(), sH, vH;
    int H;
    g_rr_calls++;
    g_rr_why = 1;
    if (g_lead.on) return 0;
    H = g_file_n[1] > 0 ? g_file[1][0] : (g_file_n[0] > 0 ? g_file[0][0] : -1);
    g_rr_why = 2;
    if (H < 0 || !ent_ok(H)) return 0;
    sH = ent_prog(H);
    vH = ent_v(H);
    g_rr_s = sH;
    g_rr_why = 3;
    if (sH < 0.75f * L) return 0;
    g_rr_why = 4;
    {
        float pos[3], yaw;
        TrackPoint w;
        int wi;
        if (track_teleport(0, pos, &yaw) && (wi = nearest_branch(pos[0], pos[2], 0)) >= 0 && wp_line(wi, &w) &&
            sH < L - 1.75f * vH) {
            float rel = sH - aiw_score(wi, &w);
            while (rel > 0.5f * L) rel -= L;
            while (rel < -0.5f * L) rel += L;
            if (rel < g_roll_d) return 0;
        }
    }
    g_rr_why = 5;
    if (sH + 1.5f * vH > L) return 0;
    g_rr_why = 6;
    if (g_file_n[0] > 0 && g_file[0][0] != H && ent_ok(g_file[0][0]) && ent_prog(g_file[0][0]) + 1.5f * ent_v(g_file[0][0]) > L) return 0;
    g_rr_why = 7;
    if (clock < CLK24(g_ts + 2.0f)) return 0;
    g_rr_why = 0;
    return 1;
}

int ai_rolling_ready(double clock) {
    return g_form == 2 && roll_ready(clock);
}

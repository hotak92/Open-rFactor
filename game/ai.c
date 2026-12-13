/* SPDX-License-Identifier: MPL-2.0 */
/* Copyright (c) 2026 retromodding90 and the Open-rFactor contributors */
/* The AI cars (ai.h): the field's state, a car's reset and its notes, the AI's update and its views, its tests'
   lines, and what the rest of the game reads of an AI car. The rest is in the ai_*.c files, by system; ai_internal.h is
   what they share. */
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

/* The AI runs on fixed ticks of 1/40 s, like rFactor: every per-tick step, rate and smoothing of the
   controller is set for that tick. A frame runs as many ticks as its time allows; the rest carries over. */
static void ai_update_ticks(float dt, int release, float pit_vp, double clock, const float player_pos[3], float player_speed, int pit_open);

/* The session's tables hold g_cap AI cars (ai_capacity: the game's 103 at most, the port's ~Max Opponents on the
   console; spec_nombre_adversaires): AI index 0 .. g_cap - 1, then PL_ID the player in the opponent tables (an
   opponent's id, a car followed or drafted), then the safety car's bot SC_I. Set when ai_start makes the tables. */
int g_cap;

/* The field (g_cap bots), an unused bot at PL_ID (the player is no bot), then the safety car at SC_I: g_cap + 2 bots,
   made with their opponent tables by bots_room for the session's capacity. Before the first session, the two bots of
   an empty field. */
Opp g_opp0[2 * 1];
Bot g_bot0[2] = {{.opp = &g_opp0[0]}, {.opp = &g_opp0[1]}};
Bot *g_bot = g_bot0;
Opp *g_opp = g_opp0;
int g_count;
/* A session without the local player's car (the kiosk; ai_set_no_player) and Autocalibrate AI Mode's tables (below). */
int g_ai_no_player;
/* ~AI Player Physics (ai_set_full_physics): the field's cars planted on the player's physics. */
int g_ai_full;
/* The running order's ring (order_step): its head, -1 to make it again, and its count of cars. */
int g_ro_head = -1, g_ro_n;

/* A bot made empty: what it remembers of the others emptied too, its table kept; the running order made again (its
   links were in the bot). */
void bot_wipe(Bot *b) {
    Opp *o = b->opp;
    free(b->lt_lat);
    free(b->lt_spd);
    memset(b, 0, sizeof(*b));
    memset(o, 0, sizeof(Opp) * (size_t)(g_cap + 1));
    b->opp = o;
    b->wline = -1.0f;
    g_ro_head = -1;
}
float g_ai_run;
/* The session clock as the AI reads it (spec_multicorps 28): g_clock_s, the game's double at the tick, which the
   readers of the world pass that take the double read at 53 bits, on both machines as the race's clock (the marks'
   poster, the first mistake's schedule, the lights' phase, the scoring's crossing, the stall's jacks and fuel);
   g_ai_clock, the controller's own float copy of it (+0x5838, the float of the double, set at each tick by the waypoint
   step), which the rest of the controller reads. */
double g_clock_s;
float g_ai_clock;
float g_pit_ms;
/* HDV AIAimSpeedsPerWP. The constructor's values, replaced when the file has the key. */
float *g_lim_in, *g_lim_out;
int g_pit_open, g_bytes;
void *g_hold, *g_scratch;
/* PLR fractions of the theoretical tyre, used when the HDV AIPerfUsage entry is negative. */
int g_ai_crash = 3;      /* CrashRecovery bits */
float g_removal = 30.0f; /* Vehicle Removal, s (PLR) */

/* The relocations' journal (port tool, PORTING "Car replacements (the game's rule)"): one line "reloc:" per car
   moved at once during a session (who, why, from, to), kept by the steps' thread and written to log.txt with the steps'
   test lines (race_simlog_take). Never from a worker (stage E): the moves are the controllers' and the race's. */
char g_reloc_buf[4096];
size_t g_reloc_len;
static unsigned g_reloc_count;

void ai_reloc_note(int who, const char *why, const float from[3], const float to[3], const char *detail) {
    char line[320], name[16];
    float dx = to[0] - from[0], dy = to[1] - from[1], dz = to[2] - from[2];
    size_t n;
    if (who == -1) snprintf(name, sizeof(name), "player");
    else if (who == -2) snprintf(name, sizeof(name), "sc");
    else snprintf(name, sizeof(name), "ai%d", who);
    g_reloc_count++;
    n = (size_t)snprintf(line, sizeof(line), "reloc: %u t=%.2f %s why=%s from (%.2f %.2f %.2f) to (%.2f %.2f %.2f) moved %.2f m%s%s",
                         g_reloc_count, g_ai_clock, name, why, from[0], from[1], from[2], to[0], to[1], to[2],
                         sqrtf(dx * dx + dy * dy + dz * dz), detail && *detail ? " " : "", detail ? detail : "");
    if (n >= sizeof(line)) n = sizeof(line) - 1;
    if (g_reloc_len + n + 2 > sizeof(g_reloc_buf)) return;
    memcpy(g_reloc_buf + g_reloc_len, line, n);
    g_reloc_len += n;
    g_reloc_buf[g_reloc_len++] = '\n';
    g_reloc_buf[g_reloc_len] = 0;
}

/* The journal's name of a car: -2 the safety car, else its index. */
int bot_who(const Bot *b) {
    return b == &g_bot[SC_I] ? -2 : (int)(b - g_bot);
}

/* Test word "lanelog" (port tool; PORTING "AI: lane entry, from the pit request to the XPITIN line"): one
   line "lane:" in the relocations' journal when an AI car coming from the track takes the pit branch (enter), passes
   the wp_wpse point (wpse), crosses the XPITIN line (xpitin, with its highest speed on the branch since it took it),
   marks its waypoint braking on the branch (mark, lane_brake_mark), meets a timing point in order (timing, point 1 or
   2 the sectors, 0 the line; every car, the player's under the AI too), and at each new contact record of a car in the
   lane (contact: the nearest other car, its gap along my heading, positive ahead, its
   side offset, and the closing speed, positive when I come onto it). Steps' thread only; it reads, never writes, the
   simulation. */
int g_lane_log;

void ai_test_lanelog(int on) {
    g_lane_log = on;
}

/* Test word "mechlog" (port tool; PORTING "AI: the launch holds the engine's speed (the game's rule)"): one line
   "mech:" in the relocations' journal at each change of a car's mechanical state (spec_degats_ia 1): the rule that set
   it (drag over 0.15, a wing lost, a wheel torn off, a failure, Vehicle Removal, the repair), for an impact the
   record's impulse, surface and point in the car's axes, and the car's state, speed and place (mech_notes). Steps'
   thread only; it reads, never writes, the simulation. */
int g_mech_log;

void ai_test_mechlog(int on) {
    g_mech_log = on;
}

void lane_note(const Bot *b, const char *what, const char *detail) {
    char line[320];
    size_t n;
    int who = bot_who(b);
    n = (size_t)snprintf(line, sizeof(line), "lane: t=%.2f %s%d %s st=%d le=%d ob=%d lo=%d v=%.1f x=%.1f z=%.1f wp=%d %s", g_ai_clock,
                         who == -2 ? "sc" : "ai", who == -2 ? 0 : who, what, b->state, b->lane_entry, b->outbound, b->lane_out,
                         b->speed, b->pos[0], b->pos[2], b->wp, detail ? detail : "");
    if (n >= sizeof(line)) n = sizeof(line) - 1;
    if (g_reloc_len + n + 2 > sizeof(g_reloc_buf)) return;
    memcpy(g_reloc_buf + g_reloc_len, line, n);
    g_reloc_len += n;
    g_reloc_buf[g_reloc_len++] = '\n';
    g_reloc_buf[g_reloc_len] = 0;
}

/* One line "slot:" in the relocations' journal when the approach sets a car on its grid slot (slot_approach): where its
   point stands from the slot (short of it along the slot's heading, aside, the heading's gap in degrees) and the slot's
   kind (the AIW's branch, or the port's approach of a slot without one). Steps' thread only. */
void slot_note(const Bot *b, float along, float aside, float dot) {
    char line[200], name[16];
    size_t n;
    if (b == &g_bot[PL_ID]) snprintf(name, sizeof(name), "player");
    else snprintf(name, sizeof(name), "ai%d", bot_who(b));
    n = (size_t)snprintf(line, sizeof(line), "slot: t=%.2f %s on its grid slot %d: %.2f m short, %.2f m aside, heading off %.1f deg (%s)",
                         g_ai_clock, name, b->grid, along, aside, sim_acosf(dot < -1.0f ? -1.0f : dot > 1.0f ? 1.0f : dot) * 57.29578f,
                         b->slot_stub ? "the AIW's branch" : "no branch: the port's approach");
    if (n >= sizeof(line)) n = sizeof(line) - 1;
    if (g_reloc_len + n + 2 > sizeof(g_reloc_buf)) return;
    memcpy(g_reloc_buf + g_reloc_len, line, n);
    g_reloc_len += n;
    g_reloc_buf[g_reloc_len++] = '\n';
    g_reloc_buf[g_reloc_len] = 0;
}

void ai_reloc_take(void (*emit)(const char *line)) {
    char *p = g_reloc_buf, *e;
    if (!g_reloc_len) return;
    while (*p && (e = strchr(p, '\n')) != 0) {
        *e = 0;
        emit(p);
        p = e + 1;
    }
    g_reloc_len = 0;
    g_reloc_buf[0] = 0;
}

int g_ai_watched = -1;   /* car shown on the monitor */
/* Its wheels for the tyre sounds (ai_tyre_sound), taken at its 40 Hz tick; on = taken since the car was chosen. */
WatchedTyres g_watch_tyre;
unsigned g_tick_n;    /* AI ticks run */
float g_mistakes;
/* Race form: field order pushed by race.c, PLR AI Limiter, slumps running across the field. */
int g_order_race, g_field;
int g_place[GAME_OPPONENTS_MAX];
float g_ai_limiter;
int g_slumps;
/* Race control from race.c, the first AI finisher, and the one-time standing-start lane split. */
AiRace g_race = {0, -1.0f, 0, -1.0f, 0, -1, 0};
int g_ai_flag, g_start_done;
/* Full-course yellow pushed by race.c (see the caution block). */
AiYellow g_ai_yel;
/* Pit strategy: planned litres per lap, laps per litre as the player estimate counts them, the
   session fuel multiplier, the pit timings, and the 18 s spacing of garage exits. */
float g_mf;
float g_last_out = -1000.0f;
/* GDB GarageDepth: the straight run out of the garage, wheel centred (0 when absent). */
float g_ai_garage_depth;
/* HDV AISlipReaction (front grip-loss prediction, throttle recovery rate), each at least 1;
   PLR AI Power Calibration bits (1 power, 2 gearing, 4 fuel); AI burn multiplier. */
int g_calib = 7;
/* Traffic: lines of the AIW, free distance ahead per waypoint, side and lateral step (k = 0..7 m),
   car length and width, the player's speed trend. */
int g_lines = 1;
int g_pit_path = 7; /* the AIW's pitlanepaths (first value): the line asked for in the pit lane */
float *g_ai_free;
int g_free_n;
float g_player_acc, g_player_prev_v;
PhysRival g_player_rival;
/* The human player's car's place, world: the position of its vehicle's 40 Hz object (+0x2898), which the full model's
   step writes at every step: the body's CG + R o, the whole car's CG aimed at by the placement (phys_draft_point;
   spec_controle_ia 16). Every reader of another car's place takes it (the pack, the lane, the slow car's marks, the
   formation's and the safety car's distances), the AI cars being read at theirs (their CG). Set at each tick
   (ai_tick). */
float g_pl_x[3];
float g_tick_acc;
/* The marks' writes (post_mark, post_full, the player's, a reset): a braking walk run ahead read them as they stood
   (walk_ahead_begin). */
unsigned g_mk_gen;
/* Contact impulse an AI car gave the player, applied once the player's state is back. */
float g_player_imp[3], g_player_pt[3];
int g_player_pend;
int g_player_on;
/* The human player drives (race.c gives his place, the pit lane and his garage included; g_player_on: on the track, out
   of the pits). The game's waypoint step and pack see every car that is out of its garage (the vehicle's +0x5F08: the
   waypoint step runs for each of them, the human's included): the pack takes him wherever he drives but at his garage's
   spot or his stall (gather_near), the lane's register while his waypoint is on the pit branch (lane_busy_behind). His
   point R (the one the game compares with his garage's spot and his stall). */
int g_pl_drive;
float g_pl_ref[3];
/* Toggle AI Control (spec_controle_ia): the player's car driven by the AI controller, as the bot PL_ID (the game's
   vehicle slot 0, after the safety car and before the field), its car the player's AI copy (phys_player_to_ai). While
   it drives, the others see the player's car as an AI car (spec 4.6): in their traffic, their drafting, at the AI to AI
   collision rate, without the slow human car's marks. The player's pit menu sets its service (race.c pushes it), its
   laps are the player's (race.c), and its stops and retirement are read back by race.c. */
int g_pl_ai, g_pl_prologue, g_pl_stops;
/* The AI put the player's car in its garage at the end of a stop with the car's scoring status not 0: race.c gives the
   car back to the player there (ai_player_home). */
int g_pl_home;
/* The session's phase the player's car last saw while the AI held it waiting (state 0): its change to the green resets
   the car's AI outside a race. -1: none seen since the bot was made. */
int g_pl_phase = -1;
float g_pl_fuel_to = -1.0f;
int g_pl_mask, g_pl_repair;
/* Next once-a-second update of the AI cars (tyres, tables). */
float g_sec_next;
/* The next of the AI discs' 8 Hz updates (spec_objets_etat 7). */
float g_disc_next;
/* The track's GDB (ai_set_track_files): its event block, and the AIW beside it. */
char g_gdb_path[PATH_CAP];
int g_pit_window;
Strat *g_strat;
int g_strat_n, g_strat_room;

void ai_update(float dt, int release, float pit_vp, double clock, const float player_pos[3], float player_speed, int pit_open) {
    uint64_t t0 = prof_now();
    int stepped;
    test_fuel_step(clock);
    stepped = phys_take_player_steps();
    phys_set_general_pass(ai_general_pass);
    phys_set_contact_hook(ai_contact);
    if (dt > 0) wet_line_step();
    if (stepped > 0 && g_hk.set && (g_count > 0 || sc_wants_ticks()) && !g_pl_ai && g_hold && dt > 0) {
        /* The player's step ran this frame's ticks (ai_general_pass): none here; the pose between ticks goes on from
           the last one. */
        g_tick_acc = g_hk.ticked ? dt - g_hk.t_last : g_tick_acc + dt;
        if (g_tick_acc < 0) g_tick_acc = 0;
        if (g_tick_acc > AI_TICK) g_tick_acc = AI_TICK;
    } else {
        ai_update_ticks(dt, release, pit_vp, clock, player_pos, player_speed, pit_open);
    }
    g_hk.ticked = 0;
    g_hk.set = 1;
    g_hk.release = release;
    g_hk.pit_vp = pit_vp;
    g_hk.clock = clock;
    g_hk.has_pos = player_pos != 0;
    if (player_pos) memcpy(g_hk.pos, player_pos, sizeof(g_hk.pos));
    g_hk.speed = player_speed;
    g_hk.pit_open = pit_open;
    prof_add(PROF_AI, prof_now() - t0);
}

static void ai_update_ticks(float dt, int release, float pit_vp, double clock, const float player_pos[3], float player_speed, int pit_open) {
    int n, k;
    if (g_count <= 0 && !g_pl_ai && !sc_wants_ticks()) {
        phys_set_rivals(0, 0);
        return;
    }
    if (dt > 0.1f) dt = 0.1f;
    if (!(dt > 0)) {
        ai_tick(0, release, pit_vp, clock, player_pos, player_speed, pit_open);
        return;
    }
    g_player_prev_v = player_speed;
    g_tick_acc += dt;
    n = (int)(g_tick_acc / AI_TICK);
    for (k = 0; k < n; k++) {
        g_tick_acc -= AI_TICK;
        ai_tick(AI_TICK, release, pit_vp, clock - g_tick_acc, player_pos, player_speed, pit_open);
    }
    if (g_tick_acc < 0) g_tick_acc = 0;
}

/* The frame's game clock past the state the drawing reads (main.c: the time not yet stepped), ai_set_display_lead. */
static float g_disp_lead;

void ai_set_display_lead(float lead) {
    g_disp_lead = lead;
}

/* A car's pose carried dt seconds on (the game's frame update of every vehicle's graphics): the origin by v dt, the
   axes turned exactly by the spin w dt (a rotation about w, Rodrigues), dt held to [-1, 1] s. Display only: what the
   game draws, its cameras and effects read; nothing of the simulation. */
void ai_pose_carry(const float pos[3], const float rot[9], const float v[3], const float w[3], float dt, float out_pos[3],
                   float out_rot[9]) {
    float a2 = w[0] * w[0] + w[1] * w[1] + w[2] * w[2];
    int k;
    if (dt > 1.0f) dt = 1.0f;
    if (dt < -1.0f) dt = -1.0f;
    for (k = 0; k < 3; k++) out_pos[k] = pos[k] + v[k] * dt;
    if (a2 > 0) {
        float wl = sqrtf(a2), th = wl * dt, u[3] = {w[0] / wl, w[1] / wl, w[2] / wl}, c = sim_cosf(th), s = sim_sinf(th), r[9];
        int i;
        for (i = 0; i < 3; i++) {
            const float *e = rot + i * 3;
            float ue = u[0] * e[0] + u[1] * e[1] + u[2] * e[2];
            float x[3] = {u[1] * e[2] - u[2] * e[1], u[2] * e[0] - u[0] * e[2], u[0] * e[1] - u[1] * e[0]};
            for (k = 0; k < 3; k++) r[i * 3 + k] = e[k] * c + x[k] * s + u[k] * ue * (1.0f - c);
        }
        memcpy(out_rot, r, sizeof(r));
    } else {
        memcpy(out_rot, rot, 9 * sizeof(float));
    }
}

/* Pose between ticks for the steps' own readers (the player's rivals, the pit lane's checks, the replay's record, the
   player's car under the AI): carried on from the last tick by the step of that tick (no carry after a jump). A port's
   rule, kept as it was: the simulation reads it. The drawing reads pose_shown. */
/* The model's place from the object's pose (the drawn poses: pose_shown, ai_player_pose): the player's car under the AI
   draws its model pl_shift behind its object's frame (phys_player_shift: the full model's frame, as the game's object
   offset of the model). The place, the rivals and the controller keep the object's frame. */
void pose_model(const Bot *b, float pos[3], const float rot[9]) {
    int k;
    for (k = 0; k < 3; k++) pos[k] -= rot[k] * b->pl_shift[0] + rot[3 + k] * b->pl_shift[1] + rot[6 + k] * b->pl_shift[2];
}

void pose_now(const Bot *b, float pos[3], float rot[9]) {
    float a = g_tick_acc / AI_TICK, dx = b->pos[0] - b->tpos[0], dy = b->pos[1] - b->tpos[1], dz = b->pos[2] - b->tpos[2];
    int k;
    if (a > 1.0f) a = 1.0f;
    if (!(dx * dx + dy * dy + dz * dz < 25.0f)) a = 0;
    for (k = 0; k < 3; k++) pos[k] = b->pos[k] + (b->pos[k] - b->tpos[k]) * a;
    for (k = 0; k < 9; k++) rot[k] = b->rot[k] + (b->rot[k] - b->trot[k]) * a;
}

/* The pose drawn (the game's frame update of every vehicle's graphics): the state of its last tick carried to the
   frame's game clock by its velocity and spin, dt = the time since that tick (g_tick_acc, to the end of the steps) +
   the time not yet stepped (g_disp_lead). The drawing, its cameras and the effects read it. */
static void pose_shown(const Bot *b, float pos[3], float rot[9]) {
    static const float rest[3] = {0, 0, 0};
    /* A car standing in its garage, on the grid or at its stall is not stepped: it stands (its velocity of before it was
       put there is not its own any more). */
    int still = b->state == ST_GARAGE || b->state == ST_GRID || b->state == ST_STOP;
    ai_pose_carry(b->pos, b->rot, still ? rest : b->show_v, still ? rest : b->show_w, g_tick_acc + g_disp_lead, pos, rot);
    pose_model(b, pos, rot);
}

void ai_pose_shown(int index, float pos[3], float rot[9]) {
    if (index < 0 || index >= g_count) return;
    pose_shown(&g_bot[index], pos, rot);
}

int ai_sc_pose_shown(float pos[3], float rot[9]) {
    const Bot *b = sc_bot();
    if (!g_lead.shown || g_sc_body < 0 || !b->car) return 0;
    pose_shown(b, pos, rot);
    return 1;
}

void ai_player_pose_shown(float pos[3], float rot[9]) {
    pose_shown(&g_bot[PL_ID], pos, rot);
}

int ai_tick_state(int index, float rot[9], float w[3], float *since) {
    const Bot *b;
    if (index < 0) {
        if (!g_pl_ai) return 0;
        b = &g_bot[PL_ID];
    } else {
        if (index >= g_count) return 0;
        b = &g_bot[index];
    }
    memcpy(rot, b->rot, 9 * sizeof(float));
    memcpy(w, b->show_w, 3 * sizeof(float));
    *since = g_tick_acc;
    return 1;
}

int ai_weather_line(char *out, size_t cap) {
    TrackPoint p, q;
    size_t l;
    int i;
    if (!out || !cap) return 0;
    if (!track_line(0, &p)) p.dry = p.wet = 0;
    if (!wp_line(0, &q)) q.dry = 0;
    snprintf(out, cap, "ai weather: k %.3f, wp0 dry %.4f wet %.4f line %.4f, pass %d, compounds", g_wk, p.dry, p.wet, q.dry, g_wpass);
    for (i = 0; i < g_count; i++) {
        l = strlen(out);
        if (l + 8 >= cap) break;
        snprintf(out + l, cap - l, " %d", g_bot[i].compound);
    }
    return 1;
}

int ai_debug_line(int index, char *out, size_t cap) {
    const Bot *b;
    TrackPoint p;
    float cl = 0, hd = 0;
    if (index < 0 || index >= g_count || !out) return 0;
    b = &g_bot[index];
    /* Where the car really is across the road and its heading against the waypoint's. */
    if (b->wp >= 0 && wp_line(b->wp, &p)) {
        cl = point_lat(&p, b->pos);
        hd = wrap_pi(b->yaw - track_heading(&p));
    }
    snprintf(out, cap,
             "ai%d st=%d v=%.1f x=%.2f z=%.2f yaw=%.2f wp=%d lap=%d pit=%d box=%d out=%d lv=%d held=0 rec=%d ret=%d fin=%d "
             "fuel=%.1f lat=%.2f cl=%.2f hd=%.3f sw=%.3f ln=%d lo=%.1f hi=%.1f A=%.0f B=%.0f thr=%.2f brk=%.2f fm=%d fo=%d fx=%.0f g=%d L0=%.1f H=%.1f f1=%.2f kap=%.4f ys=%d yel=%d yq=%d fl=%d gr=%d rpm=%.0f veh=%d "
             "tw=%.4f wg=%.3f th=%.2f mc=%d dx=%.2f tb=%.2f ts=%d sp=%.0f pf=%d dr=%d wk=%.2f ct=%d cr=%d",
             index, b->state, b->speed, b->pos[0], b->pos[2], b->yaw, b->wp, b->laps, b->want_pit, b->to_box, b->outbound,
             b->leaving, b->rec, b->retired, b->finished, b->fuel, b->lat, cl, hd, b->steer, b->line, b->lo_b,
             b->hi_b, b->cap_a, b->cap_b, b->thr_out, b->brake, b->form, b->follow, b->fx, b->grid, b->l0, b->margin_h, b->f1,
             (b->wp >= 0 && b->wp < g_geo_n && g_kap[0]) ? g_kap[0][b->wp] : 0.0f, b->ystat, b->yel, b->yq, b->flaps, b->gear, b->rpm, b->veh,
             sim_fminf(sim_fminf(b->tread[0], b->tread[1]), sim_fminf(b->tread[2], b->tread[3])), sim_fminf(sim_fminf(b->wg[0], b->wg[1]), sim_fminf(b->wg[2], b->wg[3])),
             0.25f * (b->warm[0] + b->warm[1] + b->warm[2] + b->warm[3]), b->mech, b->dmg_x, b->perf.ok ? b->perf.lat[7] / sim_fmaxf(1.0f, veh_of(b)->perf.lat[7]) : 0.0f,
             b->tsec, b->fprog, b->pref, b->draft, sqrtf(b->wake[0] * b->wake[0] + b->wake[2] * b->wake[2]), b->ctest, b->crec);
    return 1;
}

/* Emulator test only ("aiwear", "aihit"): every AI car's tyres worn to tread w, or AI car index hit as by an
   aerodynamic impact of size a. The player's car stays the loaded one. */
/* Test word "aipit" (port tool, main.c): every AI car on the track asks for a stop now (its plan's service: fuel for its
   next relay, its menu's tyres), as at the decision 2 s past the line: a field's stops in one lap (the animated crews'
   tests, ~AI Pit Crews). */
void ai_test_pit(void) {
    int i;
    for (i = 0; i < g_count; i++) {
        Bot *b = &g_bot[i];
        if (b->state == ST_TRACK && !b->finished && !b->retired && !b->want_pit && !b->to_box) b->want_pit = 1;
    }
}

int ai_test_pit_car(int index) {
    Bot *b;
    if (index == -1) {
        if (!g_pl_ai) return 0;
        b = &g_bot[PL_ID];
    } else {
        if (index < 0 || index >= g_count || g_bot[index].remote) return 0;
        b = &g_bot[index];
    }
    if (b->state != ST_TRACK || b->finished || b->retired || b->to_box) return 0;
    b->want_pit = 1;
    return 1;
}

/* Test word "lanefollow=B,G[,E]" (port tool, main.c; manual "AI: the human player in the pit lane"): the human
   player's stall's lane point (the point of the pit branch 1 nearest his PitPos) and the lane distances the driving
   script reads; the trigger that puts his car on the pit branch ahead of an AI car going to a stall past his; the journal
   of the AI cars behind him in the lane. */
static int g_lf_said;

static int lf_stall_point(float stall[3], float *yaw) {
    int pit = g_pl_pit >= 0 ? g_pl_pit : 0, w;
    TrackPoint p;
    if (!track_pit(pit, stall, yaw)) return -1;
    w = nearest_branch(stall[0], stall[2], 1);
    if (w >= 0 && wp_line(w, &p) && p.branch != 1) w = -1;
    return w;
}

int ai_test_lane_probe(const float place[3], float look, AiLaneProbe *o) {
    TrackPoint p, q;
    float yaw, d, dx, dz, along = 0, rest;
    int w, s, cur, k;
    memset(o, 0, sizeof(*o));
    o->wp = -1;
    s = lf_stall_point(o->stall, &yaw);
    if (s < 0 || !g_lane_d) return 0;
    w = nearest_branch(place[0], place[2], 1);
    if (w < 0 || !wp_line(w, &p) || p.branch != 1) return 0;
    if (p.next >= 0 && wp_line(p.next, &q)) {
        dx = q.x - p.x;
        dz = q.z - p.z;
        d = sqrtf(dx * dx + dz * dz);
        if (d > 1.0e-3f) along = ((place[0] - p.x) * dx + (place[2] - p.z) * dz) / d;
    }
    o->wp = w;
    o->to_stall = lane_d(s) - (lane_d(w) + along);
    if (wp_line(s, &q)) o->stall_lat = point_lat(&q, o->stall);
    /* The lane's line point look metres on. */
    rest = look + along;
    cur = w;
    q = p;
    for (k = 0; k < 400 && rest > 0; k++) {
        TrackPoint n;
        float l;
        if (q.next < 0 || q.next == cur || !wp_line(q.next, &n) || n.branch != 1) break;
        l = sqrtf((n.x - q.x) * (n.x - q.x) + (n.z - q.z) * (n.z - q.z));
        if (l >= rest) {
            float f = l > 1.0e-3f ? rest / l : 0;
            o->aim[0] = q.x + f * (n.x - q.x);
            o->aim[1] = q.y + f * (n.y - q.y);
            o->aim[2] = q.z + f * (n.z - q.z);
            return 1;
        }
        rest -= l;
        cur = q.next;
        q = n;
    }
    o->aim[0] = q.x;
    o->aim[1] = q.y;
    o->aim[2] = q.z;
    return 1;
}

int ai_test_lane_trigger(float back, float gap, float pos[3], float *yaw, int *who) {
    TrackPoint p, n;
    float stall[3], sy, ds, dp;
    int s, w, i, k;
    s = lf_stall_point(stall, &sy);
    if (s < 0 || !g_lane_d) return 0;
    ds = lane_d(s);
    /* The lane point back metres before the stall's. */
    w = s;
    for (k = 0; k < 400 && w >= 0 && wp_line(w, &p) && lane_d(w) > ds - back; k++) {
        if (p.prev < 0 || p.prev == w || !wp_line(p.prev, &n) || n.branch != 1) break;
        w = p.prev;
    }
    if (w < 0 || !wp_line(w, &p) || p.next < 0 || !wp_line(p.next, &n)) return 0;
    dp = lane_d(w);
    if (!g_lf_said) {
        char line[200];
        size_t m;
        g_lf_said = 1;
        m = (size_t)snprintf(line, sizeof(line), "lanefollow: the player's stall's lane point %d at %.1f m along the lane, the placement's %d at %.1f m; stalls past it:", s, ds, w, dp);
        for (i = 0; i < g_count && m + 12 < sizeof(line); i++)
            if (lane_d(g_bot[i].stop_wp) > ds + 5.0f) m += (size_t)snprintf(line + m, sizeof(line) - m, " ai%d", i);
        if (g_reloc_len + m + 2 <= sizeof(g_reloc_buf)) {
            memcpy(g_reloc_buf + g_reloc_len, line, m);
            g_reloc_len += m;
            g_reloc_buf[g_reloc_len++] = 10;
            g_reloc_buf[g_reloc_len] = 0;
        }
    }
    for (i = 0; i < g_count; i++) {
        const Bot *b = &g_bot[i];
        TrackPoint bw;
        float d;
        int st = bot_stop_state(b), clear = 1;
        if (!b->car || (st != 1 && st != 2) || b->outbound || b->wp < 0 || !wp_line(b->wp, &bw)) continue;
        /* Going to a stall past the human's: it drives by his. */
        if (!(lane_d(b->stop_wp) > ds + 5.0f)) continue;
        if (bw.branch == 1) {
            AiLaneProbe bp;
            if (!ai_test_lane_probe(b->cgw, 0, &bp) || bp.wp < 0) continue;
            d = dp - (ds - bp.to_stall);
        } else {
            /* Still on the track: the lap distance to the point (the main loop's point the pit branch links to). */
            float L = lap_len();
            d = ro_wp_s(w) - b->ro_s;
            while (L > 1.0f && d < 0) d += L;
            while (L > 1.0f && d >= L) d -= L;
        }
        if (!(d <= gap && d > gap - 10.0f)) continue;
        /* No other car driving on the lane from it to 40 m past the point (a car standing at its stall is beside the
           lane). */
        for (k = 0; k < g_count && clear; k++) {
            const Bot *o = &g_bot[k];
            TrackPoint ow;
            float od;
            if (k == i || !o->car || o->state != ST_PIT || o->wp < 0 || !wp_line(o->wp, &ow) || ow.branch != 1) continue;
            od = lane_d(o->wp);
            if (od > lane_d(b->wp) && od < dp + 40.0f) clear = 0;
        }
        if (!clear) continue;
        pos[0] = p.x;
        pos[1] = p.y;
        pos[2] = p.z;
        *yaw = sim_atan2f(-(n.x - p.x), -(n.z - p.z));
        *who = i;
        return 1;
    }
    return 0;
}

void ai_test_lane_watch(int on) {
    g_lf_watch = on;
}

/* "lanefollow": each tick, every AI car on the pit branch within 60 m behind the human player along the lane (and 10 m
   ahead): its lane gap to him (place to place), the gap between the two boxes along its heading, the half widths' sum,
   both speeds, its pedals and ceilings, its walk's deceleration. Reads only. */
void lf_journal(void) {
    AiLaneProbe me;
    float hv, hb;
    int i;
    float at[3];
    if (!g_lf_watch || g_pl_ai || !pl_place(at) || !g_hold || !ai_test_lane_probe(at, 0, &me) || me.wp < 0) return;
    /* The player's car is the live one again (the end of ai_tick). */
    hv = phys_speed();
    hb = phys_brake_input();
    for (i = 0; i < g_count; i++) {
        const Bot *b = &g_bot[i];
        AiLaneProbe it;
        TrackPoint bw;
        float g, fx, fz, along, across, box;
        char line[320];
        size_t n;
        if (!b->car || b->state == ST_GARAGE || b->wp < 0 || !wp_line(b->wp, &bw) || bw.branch != 1 || !ai_test_lane_probe(b->cgw, 0, &it) ||
            it.wp < 0)
            continue;
        g = it.to_stall - me.to_stall;
        if (g < -10.0f || g > 60.0f) continue;
        heading_fwd(b->yaw, &fx, &fz);
        along = (at[0] - b->cgw[0]) * fx + (at[2] - b->cgw[2]) * fz;
        across = (at[0] - b->cgw[0]) * fz - (at[2] - b->cgw[2]) * fx;
        box = along - 0.5f * (veh_of(b)->len + g_veh0.len);
        n = (size_t)snprintf(line, sizeof(line),
                             "lanefollow: t=%.3f ai%d lane_gap=%.2f along=%.2f across=%.2f box=%.2f wsum=%.2f v=%.2f hv=%.2f thr=%.2f brk=%.2f hbrk=%.2f capA=%.1f capB=%.1f st=%d ob=%d to_stall=%.1f h_to_stall=%.1f bdec=%.1f",
                             g_ai_clock, i, g, along, across, box, 0.5f * (veh_of(b)->wid + g_veh0.wid), b->speed, hv, b->cmd.throttle, b->brake, hb, b->cap_a,
                             b->cap_b > 9999.0f ? 9999.0f : b->cap_b, b->state, b->outbound, it.to_stall, me.to_stall, b->b_dec);
        if (n >= sizeof(line)) n = sizeof(line) - 1;
        if (g_reloc_len + n + 2 > sizeof(g_reloc_buf)) return;
        memcpy(g_reloc_buf + g_reloc_len, line, n);
        g_reloc_len += n;
        g_reloc_buf[g_reloc_len++] = '\n';
        g_reloc_buf[g_reloc_len] = 0;
    }
}

void ai_test_tyres(float w) {
    void *keep;
    int i, k;
    if (g_count <= 0 || !g_bytes) return;
    keep = xmalloc((size_t)g_bytes);
    phys_state_save(keep);
    for (i = 0; i < g_count; i++) {
        Bot *b = &g_bot[i];
        if (!b->car) continue;
        phys_state_load(b->car);
        for (k = 0; k < 4; k++) phys_set_tyre_wear(k, w);
        phys_ai_tyres(b->tread, b->wg, b->warm, b->wpit);
        phys_state_save(b->car);
    }
    phys_state_load(keep);
    free(keep);
}

/* Test only ("aipart"): AI car index takes the damage of a hit of j N s at a car-space point (0: the front of its nose,
   (0, 0.3, -2)), pushed back, as a contact record's: its pieces within the radius may come off (spec_circuits 4.9). */
void ai_test_part(int index, float j, const float at[3], const float dir[3]) {
    static const float nose[3] = {0.0f, 0.3f, -2.0f}, back[3] = {0.0f, 0.0f, 1.0f};
    void *keep;
    Bot *b;
    if (index < 0 || index >= g_count || !g_bytes || !g_bot[index].car) return;
    b = &g_bot[index];
    keep = xmalloc((size_t)g_bytes);
    phys_state_save(keep);
    phys_state_load(b->car);
    phys_test_damage(j, at ? at : nose, dir ? dir : back);
    b->mech = phys_ai_mech(&b->dmg_x);
    phys_ai_mech_why(&b->mwhy);
    phys_state_save(b->car);
    phys_state_load(keep);
    free(keep);
}

void ai_test_hit(int index, float a) {
    void *keep;
    Bot *b;
    if (index < 0 || index >= g_count || !g_bytes || !g_bot[index].car) return;
    b = &g_bot[index];
    keep = xmalloc((size_t)g_bytes);
    phys_state_save(keep);
    phys_state_load(b->car);
    phys_test_ai_hit(a);
    b->mech = phys_ai_mech(&b->dmg_x);
    phys_state_save(b->car);
    phys_state_load(keep);
    free(keep);
}

int ai_count(void) {
    return g_count;
}

/* Laps added to the race ("Adding n lap(s) to avoid finishing under caution"): every planned stop still to come
   moves by the same number (spec_stands 1.8). */
void ai_add_laps(int n) {
    int i, k;
    for (i = 0; i < g_count; i++) {
        Bot *b = &g_bot[i];
        for (k = b->relay; k < 6; k++) b->plan_lap[k] += n;
    }
}

/* The rain light forced (spec_phares 3.4): an engine with SpeedLimiter, the car between the pit entry and the exit (the
   game's stop states 2 to 4: from the XPITIN trigger to the exit; a car that left its garage has not crossed it),
   unless it stands under 1 m/s within 2 m of its garage. The safety car never crosses the lane's triggers: never (it is
   not one of these cars). */
int ai_rain_forced(int index) {
    const Bot *b;
    const AiVeh *v;
    TrackPoint p;
    int lane;
    if (index < 0 || index >= g_count) return 0;
    b = &g_bot[index];
    v = veh_of(b);
    /* Past the exit's line the car is out of the lane (its stop state 0). */
    if (!b->car || !v || !v->limiter || !b->lane_entry || b->lane_out) return 0;
    lane = b->state == ST_PIT || b->state == ST_STOP || (b->state == ST_TRACK && b->wp >= 0 && wp_line(b->wp, &p) && p.branch != 0);
    if (!lane) return 0;
    if (b->speed < 1.0f) {
        float dx = b->pos[0] - b->home[0], dy = b->pos[1] - b->home[1], dz = b->pos[2] - b->home[2];
        if (dx * dx + dy * dy + dz * dz < 4.0f) return 0;
    }
    return 1;
}

/* In the pit lane (its garage, stall or a lane point, a grid slot of [ALTGRID] there too). */
int ai_in_lane(int index) {
    const Bot *b;
    TrackPoint p;
    if (index < 0 || index >= g_count) return 0;
    b = &g_bot[index];
    if (b->state != ST_TRACK && b->state != ST_GRID) return 1;
    return b->wp >= 0 && wp_line(b->wp, &p) && p.branch != 0;
}

int ai_finish_status(int index) {
    const Bot *b;
    if (index < 0 || index >= g_count) return 0;
    b = &g_bot[index];
    /* DNF once the retirement is recorded (retired 2); a car leaving the road to retire is still in the race. */
    if (b->retired == 2) return 2;
    if (b->dq) return 3;
    return b->finished ? 1 : 0;
}

void ai_result(int index, float *finish_t, int *dnf_why) {
    const Bot *b = (index >= 0 && index < g_count) ? &g_bot[index] : 0;
    if (finish_t) *finish_t = b && b->finished ? b->finish_t : 0;
    if (dnf_why) *dnf_why = b && b->retired == 2 ? b->dnf_why : 0;
}

/* The lap time of a car's vehicle profile (the time the game's +0xD8 gives the main loop): from the first point of the
   main line round to it, each segment's 3-D length over the mean of its two points' speeds. 0 when the profile is not
   known. */
static float profile_lap(const Bot *b) {
    const AiVeh *v;
    int n = g_geo_n, start = -1, cur, guard = 0;
    float t = 0;
    if (!g_len3) return 0;
    v = veh_of(b);
    if (!v->lim || v->lim_n != n) return 0;
    for (cur = 0; cur < n && start < 0; cur++) {
        TrackPoint p;
        if (wp_line(cur, &p) && p.branch == 0) start = cur;
    }
    if (start < 0) return 0;
    cur = start;
    do {
        TrackPoint p;
        float v0, v1;
        if (!wp_line(cur, &p) || p.next < 0 || p.next >= n) return 0;
        v0 = sim_fmaxf(v->lim[cur], 1.0f);
        v1 = sim_fmaxf(v->lim[p.next], 1.0f);
        t += g_len3[cur] * 2.0f / (v0 + v1);
        cur = p.next;
    } while (cur != start && ++guard < n);
    if (cur != start) return 0;
    return t;
}

/* A car's maximum power over its mass at the last build of its tables (the vehicle's +14332): an AI car's own tables;
   the player's (index -1) those the game builds for him when he takes the track, or his car's own under Toggle AI
   Control when they are newer. 0 when none was built. */
float ai_power_weight(int index) {
    if (index == -1) {
        const PerfT *t = &g_bh_perf;
        if (g_bot && g_bot[PL_ID].perf.ok && (!t->ok || g_bot[PL_ID].perf.ver > t->ver)) t = &g_bot[PL_ID].perf;
        return t->ok ? t->pw : 0;
    }
    if (index < 0 || index >= g_count) return 0;
    /* Before its own first build (5.5 s into the session), the tables its vehicle was given at the load. */
    if (g_bot[index].perf.ok) return g_bot[index].perf.pw;
    return veh_of(&g_bot[index])->perf.ok ? veh_of(&g_bot[index])->perf.pw : 0;
}

int ai_sim_get(int index, AiSim *o) {
    const Bot *b;
    if (!o || index < 0 || index >= g_count) return 0;
    b = &g_bot[index];
    memset(o, 0, sizeof(*o));
    o->laps = b->laps;
    o->best = b->best;
    o->last = b->last_lap;
    o->status = bot_status(b);
    o->finish_t = b->finished ? b->finish_t : 0;
    o->dnf_why = b->dnf_why;
    o->lap_start = b->lap_open && b->state != ST_GARAGE ? g_stamp[index] : -1.0f;
    o->crash = b->crash;
    o->done_laps = b->done_laps;
    o->fuel = veh_of(b)->cap > 0 ? b->fuel / veh_of(b)->cap : 0;
    o->wheels_off = b->wheels_off;
    o->mech = b->mech;
    o->booted = b->booted;
    /* The game's simulation: its talent Speed (+0x589C), 1.05 x its vehicle profile's lap, the lap of its current
       planned stop (the last outing's end of a practice). */
    o->skill = b->skill;
    o->base = 1.05f * profile_lap(b);
    o->plan_lap = b->plan_lap[b->relay > 0 && b->relay < 6 ? b->relay - 1 : 0];
    return 1;
}

/* The end of the session simulated (race.c): laps, best and last lap, the flag or the retirement; the car is put back
   in its garage and stays there. */
void ai_sim_set(int index, const AiSim *s) {
    Bot *b;
    if (!s || index < 0 || index >= g_count) return;
    b = &g_bot[index];
    b->laps = s->laps;
    b->best = s->best;
    b->last_lap = s->last;
    if (s->status == 1 && !g_race.race) {
        /* Outside a race the simulation's end finishes every car still running: its results' "Finished Normally". */
        b->sess_done = 1;
    } else if (s->status == 1 && !b->finished) {
        b->finished = 2;
        b->finish_t = s->finish_t;
    } else if (s->status == 2 && !b->retired) {
        b->retired = 2;
        b->dnf_why = s->dnf_why;
    }
    b->done = 1;
    b->lap_open = 0;
    b->want_pit = b->to_box = 0;
    if (b->state != ST_GARAGE && b->car && g_bytes) {
        void *keep = xmalloc((size_t)g_bytes);
        phys_state_save(keep);
        phys_state_load(b->car);
        park_home(b, 0);
        phys_state_save(b->car);
        phys_state_load(keep);
        free(keep);
    }
    b->state = ST_GARAGE;
}

void ai_set_watch(int index) {
    if (index != g_ai_watched) g_watch_tyre.on = 0;
    g_ai_watched = index;
}

int ai_sound(int index, AiSound *o) {
    Bot *b;
    const AiVeh *v;
    if (index < 0 || index >= g_count || !o) return 0;
    b = &g_bot[index];
    o->hit_j = b->hit_j;
    o->hit_surface = b->hit_surf;
    memcpy(o->hit_pt, b->hit_pt, sizeof(o->hit_pt));
    b->hit_j = 0;
    o->scrape = b->state != ST_GARAGE ? b->scr_vol : 0;
    o->scrape_pitch = b->scr_pitch;
    memcpy(o->scrape_pt, b->scr_pt, sizeof(o->scrape_pt));
    v = veh_of(b);
    o->present = b->state != ST_GARAGE;
    o->gear = b->gear;
    o->rpm = b->rpm;
    o->throttle = b->thr_out;
    o->idle_rpm = v->idle;
    o->rev_limit = v->rev;
    o->shaft_rpm = b->snd_shaft;
    o->torque = b->snd_torque;
    o->speed_frac = b->snd_frac;
    o->veh_file = b->veh_file;
    return 1;
}

int ai_tyre_sound(int index, float g[4], float fmax[4], float vc[4], int roll[4], int skid[4]) {
    if (index < 0 || index != g_ai_watched || !g_watch_tyre.on) return 0;
    memcpy(g, g_watch_tyre.g, sizeof(g_watch_tyre.g));
    memcpy(fmax, g_watch_tyre.fmax, sizeof(g_watch_tyre.fmax));
    memcpy(vc, g_watch_tyre.vc, sizeof(g_watch_tyre.vc));
    memcpy(roll, g_watch_tyre.roll, sizeof(g_watch_tyre.roll));
    memcpy(skid, g_watch_tyre.skid, sizeof(g_watch_tyre.skid));
    return 1;
}

int ai_ffb_wheels(int index, float omega[4], int contact[2], int surface[4]) {
    if (index < 0 || index != g_ai_watched || !g_watch_tyre.on) return 0;
    memcpy(omega, g_watch_tyre.omega, sizeof(g_watch_tyre.omega));
    memcpy(contact, g_watch_tyre.contact, sizeof(g_watch_tyre.contact));
    memcpy(surface, g_watch_tyre.surface, sizeof(g_watch_tyre.surface));
    return 1;
}

int ai_replay_upgrade_code(int index, unsigned char *code) {
    if (index < 0 || index >= g_count || !g_bot[index].up_has) return 0;
    memcpy(code, g_bot[index].up_code, 8);
    return 1;
}

/* /setmass on a field car (on every machine): its car's penalty mass, the player's own state kept. */
void ai_set_ballast(int index, float kg) {
    Bot *b;
    void *keep;
    if (index < 0 || index >= g_count) return;
    b = &g_bot[index];
    if (!b->car) return;
    keep = xmalloc((size_t)g_bytes);
    phys_state_save(keep);
    phys_state_load(b->car);
    phys_set_ballast(kg, 0);
    phys_state_save(b->car);
    phys_state_load(keep);
    free(keep);
}

/* The same on the AI's copy of the player's car while the AI drives it (the tick's live car, g_bot[PL_ID].car). */
void ai_player_ballast(float kg) {
    void *keep;
    Bot *b = &g_bot[PL_ID];
    if (!g_bot || !b->car) return;
    keep = xmalloc((size_t)g_bytes);
    phys_state_save(keep);
    phys_state_load(b->car);
    phys_set_ballast(kg, 0);
    phys_state_save(b->car);
    phys_state_load(keep);
    free(keep);
}

float ai_ballast(int index) {
    void *keep;
    float kg;
    if (index < 0 || index >= g_count || !g_bot[index].car) return 0.0f;
    keep = xmalloc((size_t)g_bytes);
    phys_state_save(keep);
    phys_state_load(g_bot[index].car);
    kg = phys_ballast();
    phys_state_load(keep);
    free(keep);
    return kg;
}

int ai_upgrade_code(int index, unsigned char *code) {
    memset(code, 0, 8);
    if (index < 0 || index >= g_count || !g_bot[index].car) return 0;
    return phys_def_upgrade_code(phys_state_def(g_bot[index].car), code);
}

int ai_dash(int index, AiDash *d) {
    const Bot *b;
    if (index < 0 || index >= g_count || !d) return 0;
    b = &g_bot[index];
    memset(d, 0, sizeof(*d));
    d->rpm = b->rpm;
    d->gear = b->gear;
    d->throttle = b->thr_out;
    d->brake = b->brake;
    d->speed = b->speed;
    d->fuel = b->fuel;
    d->laps = b->laps;
    d->last_lap = b->last_lap;
    d->lap_start = b->lap_open ? g_stamp[index] : -1.0f;
    d->water_c = b->water_c;
    d->oil_c = b->oil_c;
    d->oil_kpa = b->oil_kpa;
    d->fuel_kpa = b->fuel_kpa;
    d->steer = b->steer;
    d->pit = b->want_pit || b->state == ST_PIT || b->state == ST_STOP;
    {
        const AiVeh *v = veh_of(b);
        d->idle_rpm = v->idle;
        d->rev_limit = v->rev;
        d->up_rpm = v->up;
        d->rev_logic = v->rev_logic;
        d->downshift_delay = v->down_delay;
        d->mass = v->perf.m;
    }
    str_copy(d->veh_file, sizeof(d->veh_file), b->veh_file);
    return 1;
}

/* A car's caution status (the game's +15604 of its score): 10 in the queue, 9 green given and line not crossed, 0
   racing. The HUD's yellow of a watched car reads it. */
int ai_caution_status(int index) {
    return index >= 0 && index < g_count ? g_bot[index].ystat : 0;
}

void ai_pose(int index, float pos[3], float rot[9]) {
    if (index < 0 || index >= g_count) return;
    pose_now(&g_bot[index], pos, rot);
}

void ai_point(int index, float out[3]) {
    const Bot *b = index == -1 ? &g_bot[PL_ID] : (index >= 0 && index < g_count ? &g_bot[index] : 0);
    float pos[3], rot[9];
    const float *l;
    int k;
    if (!b) return;
    pose_now(b, pos, rot);
    l = veh_of(b)->cg;
    for (k = 0; k < 3; k++) out[k] = pos[k] + rot[k] * l[0] + rot[3 + k] * l[1] + rot[6 + k] * l[2];
}

void ai_timing(int index, int *laps, float *best, float *progress, float *speed) {
    const Bot *b;
    if (index < 0 || index >= g_count) return;
    b = &g_bot[index];
    if (laps) *laps = b->laps;
    if (best) *best = b->best;
    if (progress) *progress = b->fprog;
    if (speed) *speed = b->speed;
}

/* Where a car stands for the order (spec_classement): timing sector, lap-open mark (1 outside a race), lap distance cut
   on the line, scoring distance, grid slot. A retired car keeps the sector and the distance it had. */
int ai_score(int index, AiScore *o) {
    const Bot *b;
    if (!o) return 0;
    memset(o, 0, sizeof(*o));
    if (index < 0 || index >= g_count) return 0;
    b = &g_bot[index];
    o->tsec = b->stsec;
    o->mark = g_race.race ? b->mark : 1;
    o->dist = b->fprog;
    o->hold = b->sdist;
    o->grid = b->grid;
    return 1;
}

/* The same for the player at pos, with the timing sector and the mark their ticks keep. */
int ai_player_score(const float pos[3], AiScore *o) {
    int w, sec;
    float s;
    if (!o) return 0;
    memset(o, 0, sizeof(*o));
    o->tsec = g_fpl.tsec;
    o->mark = g_race.race ? g_fpl.mark : 1;
    if (!pos || (w = nearest_branch(pos[0], pos[2], -1)) < 0) return 0;
    s = lap_s(w, pos, &sec);
    o->dist = s_cut(s, o->tsec, sec);
    o->hold = s_hold(s, o->tsec, sec);
    return 1;
}

void ai_best_splits(int index, float out[3]) {
    const Bot *b;
    out[0] = out[1] = out[2] = 0;
    if (index < 0 || index >= g_count) return;
    b = &g_bot[index];
    out[0] = b->best > 0 ? b->best : 0;
    out[1] = b->best > 0 ? b->best_split[0] : 0;
    out[2] = b->best > 0 ? b->best_split[1] : 0;
}

void ai_lap_splits(int index, float now[2], float *prev_best) {
    const Bot *b;
    now[0] = now[1] = 0;
    *prev_best = 0;
    if (index < 0 || index >= g_count) return;
    b = &g_bot[index];
    now[0] = b->cur_split[0];
    now[1] = b->cur_split[1];
    *prev_best = b->prev_best;
}

float ai_player_fuel_k(void) {
    return g_veh0.k;
}

float ai_steer(int index) {
    if (index < 0 || index >= g_count) return 0;
    return g_bot[index].steer;
}

float ai_steer_input(int index) {
    const Bot *b;
    if (index < 0 || index >= g_count) return 0;
    b = &g_bot[index];
    return sim_fmaxf(-1.0f, sim_fminf(1.0f, b->cmd.steer));
}

float ai_brake(int index) {
    if (index < 0 || index >= g_count) return 0;
    return g_bot[index].brake;
}

void ai_wheels(int index, float steer[4], float roll[4], float offset[4][3]) {
    const Bot *b;
    int k;
    if (index < -1 || index >= g_count) return;
    b = index < 0 ? sc_bot() : &g_bot[index];
    for (k = 0; k < 4; k++) {
        if (steer) steer[k] = b->wsteer[k];
        if (roll) roll[k] = b->wroll[k];
        if (offset) memcpy(offset[k], b->woff[k], sizeof(b->woff[k]));
    }
}

void ai_disc_temps(int index, float t[4]) {
    const Bot *b;
    if (index < -1 || index >= g_count) return;
    b = index < 0 ? sc_bot() : &g_bot[index];
    memcpy(t, b->disc_t, sizeof(b->disc_t));
}

void ai_wheel_spin(int index, float spin[4], int tread[4]) {
    const Bot *b;
    int k;
    if (index < -1 || index >= g_count) return;
    b = index < 0 ? sc_bot() : &g_bot[index];
    memcpy(spin, b->wspin, sizeof(b->wspin));
    /* ~Tread Per Wheel (port.h): each wheel its own compound's image; the game's: the car's, on the four. */
    for (k = 0; tread && k < 4; k++) tread[k] = port_on(PORT_TREAD_PER_WHEEL) ? b->tread_w[k] : b->tread_img;
}

int ai_body(int index) {
    if (index < 0 || index >= g_count) return 0;
    return g_bot[index].tmp_body > 0 ? g_bot[index].tmp_body : g_bot[index].body;
}

int ai_own_body(int index) {
    return index >= 0 && index < g_count ? g_bot[index].body : 0;
}

int ai_vehicle_rules(int index) {
    if (index == -2) return g_lead.loaded ? veh_of(sc_bot())->rules : 0;
    if (index < 0) return g_veh0.rules;
    if (index >= g_count) return 0;
    return veh_of(&g_bot[index])->rules;
}

const char *ai_vehicle_file(int index) {
    if (index == -2) return g_lead.loaded ? sc_bot()->veh_file : "";
    return index >= 0 && index < g_count ? g_bot[index].veh_file : "";
}

/* The pieces knocked off an AI car, or the safety car, and not put back (physics.h PHYS_GONE_* bits): its own state's. */
unsigned ai_parts_gone(int index) {
    if (index >= 0 && index < g_count && g_bot[index].remote) return 0x3FFFFu & ~g_bot[index].rm_parts;
    if (index < 0 || index >= g_count || !g_bot[index].car) return 0;
    return phys_state_parts_gone(g_bot[index].car);
}

unsigned ai_sc_parts_gone(void) {
    const Bot *b = sc_bot();
    return b->car ? phys_state_parts_gone(b->car) : 0;
}

int ai_sc_body(void) {
    return g_sc_body;
}

/* Parked within 2 m of its garage spot (spec_perf 3.1, 3.5: Garage Detail and the visible-car weight). */
int ai_driver_out(int index) {
    return index >= 0 && index < g_count && g_bot[index].driver_out;
}

int ai_in_garage(int index) {
    const Bot *b;
    float dx, dz;
    if (index < 0 || index >= g_count) return 0;
    b = &g_bot[index];
    dx = b->pos[0] - b->home[0];
    dz = b->pos[2] - b->home[2];
    return b->speed < 0.5f && dx * dx + dz * dz < 4.0f;
}

int ai_rival_box(int index, float lo[3], float hi[3], float cg[3]) {
    const AiVeh *v;
    if (index < 0 || index >= g_count) return 0;
    v = veh_of(&g_bot[index]);
    if (!v->box) return 0;
    memcpy(lo, v->box_lo, sizeof(v->box_lo));
    memcpy(hi, v->box_hi, sizeof(v->box_hi));
    memcpy(cg, v->cg, sizeof(v->cg));
    return 1;
}

int ai_rival(int index, float pos[3], float rot[9], float vel[3]) {
    const Bot *b;
    if (index < 0 || index >= g_count || !pos || !rot || !vel) return 0;
    b = &g_bot[index];
    if (b->state == ST_GARAGE || (b->remote && (b->rm_hidden || !b->rm_collide))) return 0;
    pose_now(b, pos, rot);
    memcpy(vel, b->vel, sizeof(float) * 3);
    return 1;
}

int ai_shown(int index, float pos[3], float rot[9], float vel[3]) {
    const Bot *b;
    if (index < 0 || index >= g_count || !pos || !rot || !vel) return 0;
    b = &g_bot[index];
    if (!b->remote) return ai_rival(index, pos, rot, vel);
    if (b->rm_hidden) return 0;
    pose_now(b, pos, rot);
    memcpy(vel, b->vel, sizeof(float) * 3);
    return 1;
}

int ai_garage_line(char *out, size_t cap) {
    size_t n;
    int k;
    if (!out || cap == 0) return 0;
    n = (size_t)snprintf(out, cap, "garages: player %d/%d", g_pl_pit, g_pl_spot);
    for (k = 0; k < g_count && n < cap; k++) {
        const Bot *b = &g_bot[k];
        const char *stem = strrchr(b->veh_file, '/');
        int d = b->slot - 1;
        if (b->booted || d < 0 || d >= g_wk_room) continue;
        n += (size_t)snprintf(out + n, cap - n, " %d:%s=%d/%d", b->slot, stem ? stem + 1 : b->veh_file, g_wk_pit[d], g_wk_spot[d]);
    }
    return 1;
}

int ai_pit_info(int index, int *pit, int *place) {
    if (index < 0 || index >= g_count) return 0;
    *pit = g_bot[index].team;
    *place = g_bot[index].place;
    return 1;
}

void ai_livery(int index, char *dir, size_t dcap, char *livery, size_t lcap) {
    const Bot *b;
    if (dir && dcap) dir[0] = 0;
    if (livery && lcap) livery[0] = 0;
    if (index < 0 || index >= g_count) return;
    b = &g_bot[index];
    if (dir && dcap) str_copy(dir, dcap, b->veh_dir);
    if (livery && lcap) str_copy(livery, lcap, b->livery);
}

/* A remote car's driver at the wheel now (a multiplayer hot swap, spec_multijoueur 6.2: the vehicle's current
   driver). */
void ai_net_driver(int index, const char *name) {
    if (index < 0 || index >= g_count || !name || !name[0]) return;
    str_copy(g_bot[index].name, sizeof(g_bot[index].name), name);
}

void ai_driver(int index, char *name, size_t ncap, char *team, size_t tcap, char *cls, size_t ccap) {
    const Bot *b;
    if (index < 0 || index >= g_count) return;
    b = &g_bot[index];
    if (name && ncap) str_copy(name, ncap, b->name[0] ? b->name : "AI");
    if (team && tcap) str_copy(team, tcap, b->team_name);
    if (cls && ccap) str_copy(cls, ccap, b->cls);
}

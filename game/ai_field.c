/* SPDX-License-Identifier: MPL-2.0 */
/* Copyright (c) 2026 retromodding90 and the Open-rFactor contributors */
/* The AI's field (spec_nombre_adversaires): the brake help, the cars placed and pulled, the talents, the vehicles
   and their setups, the weekend's entries, the pit groups and garages, a car made, the field's start, added cars and
   the session's end. */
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

static void bh_free(void) {
    free(g_bh_v);
    g_bh_v = 0;
    g_bh_n = 0;
}

/* lines: the build moves the lines first; 0 the port's profile at the session's start, the lines left. */
static void bh_build(int lines) {
    PerfT *was = PT;
    int n = track_line_count(), i;
    bh_free();
    if (n <= 0) return;
    if (g_geo_n != n) geo_build(n);
    phys_pace_skill(1.0f);
    perf_build_mode(&g_bh_perf, 1);
    if (lines) lines_build();
    g_bh_v = xmalloc(sizeof(float) * (size_t)n);
    for (i = 0; i < n; i++) g_bh_v[i] = corner_v(g_kap[0][i], i, 0);
    brake_back(g_bh_v, n);
    g_bh_n = n;
    /* The rest of that profile (+0xD4, +0xD8): the steward's reference times (cut track, blue flag). */
    ref_build(g_bh_v, n);
    PT = was;
    phys_pace_skill(skill_scale());
}

/* The player getting in (race.c): the game builds the profile of the player's car again in reference mode, the lines'
   adjustment included. */
void ai_brake_help_build(void) {
    bh_build(1);
}

float ai_brake_help_speed(int wp) {
    return (g_bh_v && wp >= 0 && wp < g_bh_n) ? g_bh_v[wp] : -1.0f;
}

int g_form; /* (the formation, defined with it below) */

/* The branch a car of a race leaves its grid slot on (at a race's reset the AI's path is the start location,
   spec_nombre_adversaires 6.5): the pit lane when the field lines up on [ALTGRID], else the track. */
static int start_branch(void) {
    int loc = g_race.race ? track_start_loc() : 0;
    return loc > 0 ? loc : 0;
}

/* A car leaving its grid slot (the formation, the green): on the start branch; from the pit lane, as a car leaving
   its stall (out of the lane, then the track). */
void leave_slot(Bot *b) {
    int br = start_branch();
    b->pit_mark = 0;
    if (br > 0) {
        b->wp = ahead_of(b, br);
        if (b->wp < 0) b->wp = nearest_branch(b->pos[0], b->pos[2], br);
        b->state = ST_PIT;
        b->lane_out = 0;
        b->outbound = 1;
        b->to_box = 0;
    } else {
        b->state = ST_TRACK;
        b->wp = ahead_of(b, 0);
    }
}

void pull_car(Bot *b) {
    float steer[4], roll[4], off[4][3];
    int k;
    phys_pose(b->pos, b->rot);
    phys_player_shift(b->pl_shift);
    phys_ref_point(b->front_z, b->ref);
    phys_cg_world(b->cgw);
    phys_body(0, 0, b->vel);
    phys_shown_motion(b->show_v, b->show_w);
    b->yaw = sim_atan2f(b->rot[6], b->rot[8]);
    b->speed = phys_speed();
    b->mass = phys_ai_mass();
    phys_ai_coll_count(&b->ctest, &b->crec);
    b->fuel = phys_fuel();
    b->rpm = phys_rpm();
    b->gear = phys_gear();
    b->eng_dead = phys_engine_dead();
    {
        int wing;
        float susp;
        b->wheels_off = phys_damage_state(&wing, &susp);
    }
    phys_ai_tyres(b->tread, b->wg, b->warm, b->wpit);
    b->mech = phys_ai_mech(&b->dmg_x);
    phys_ai_mech_why(&b->mwhy);
    if ((int)(b - g_bot) == g_ai_watched) {
        PhysProbe pr;
        phys_probe(&pr);
        b->water_c = pr.water_temp;
        b->oil_c = pr.oil_temp;
        b->oil_kpa = pr.oil_kpa;
        b->fuel_kpa = pr.fuel_kpa;
    }
    phys_wheels(steer, roll, off);
    phys_wheel_spin(b->wspin);
    b->tread_img = phys_tread_image();
    phys_tread_wheels(b->tread_w);
    b->steer = steer[0];
    b->roll = roll[0];
    for (k = 0; k < 4; k++) {
        b->wsteer[k] = steer[k];
        b->wroll[k] = roll[k];
        memcpy(b->woff[k], off[k], sizeof(off[k]));
    }
}

void capture(Bot *b) {
    if (!g_bytes) g_bytes = phys_state_bytes();
    if (!b->car) b->car = xmalloc((size_t)g_bytes);
    phys_state_save(b->car);
    pull_car(b);
}

/* One settled copy of the car of its vehicle (the player's car for the player's vehicle), brakes on. */
void plant(Bot *b) {
    AiVeh *const AV = veh_sel(b);
    PhysInput in;
    /* ~AI Player Physics: every car of the field but the safety car (docs/AI_PLAYER_PHYSICS.md). */
    int full = g_ai_full && b != sc_bot();
    /* A car planted again: the model of its last state goes (phys_full_free; nothing without one). */
    phys_full_free(b->car);
    if (AV->tmpl) phys_state_load(AV->tmpl);
    else if (g_hold) phys_state_load(g_hold);
    /* AI Power Calibration: gearing with bit 2, full-throttle torque with bit 1. */
    /* (not on the player's physics: its body is the human's, skill or not) */
    phys_gear_skill(!full && (g_calib & 2) ? skill_scale() : 1.0f);
    phys_power_skill(!full && (g_calib & 1) ? skill_scale() : 1.0f);
    /* Launch rpm and clutch rate drawn once per car: the shared table's next u, then its next nu. On the player's
       physics, its model made (an AI copy as before when its PM gives no car the model can run). */
    {
        float lu = particles_u(), lnu = particles_nu();
        if (!full || !phys_full_make(lu, lnu)) phys_ai_launch(lu, lnu);
    }
    /* Its vehicle's AI suspension, and new tyres (the game mounts them when it prepares an AI car: tread 1, cold). */
    phys_ai_rates(AV->even, AV->spring, AV->damp);
    phys_new_tyres(15);
    b->perf.ok = 0;
    b->perf_ref = 0;
    b->draft = -1;
    b->pref = 8;
    b->pref_next = 0;
    /* The placement's line: the dry line 8, no fade; choose_line leaves the line of a car off the main loop as it is.
       The safety car placed at its place has it too; it takes its line 12 when it is called out (sc_activate). */
    b->line = 8;
    b->fade_w = 0;
    /* The approach's stall distance 0. */
    b->stall_d = 0;
    /* The slip reaction's 50 N deadline (+0x3E6C) at -1: not frozen. */
    b->slip_until = -1.0f;
    /* The last instant above its line speed's 0.8 (+0x57E4) at 0 (with the expected speed +0x5AAC). */
    b->ok_t = 0;
    phys_place_aiw(b->pos, b->yaw, b->front_z);
    b->place_t = g_ai_clock;
    memset(&in, 0, sizeof(in));
    in.brake = 1.0f;
    in.select_gear = 0;
    /* Settled alone: not against the list given to another car's step, where it would meet itself. */
    phys_set_rivals(0, 0);
    phys_set_pass_front(b->front_z);
    phys_step_ai(&in, 1.0f / 60.0f, AV->passes > 0 ? AV->passes : 1);
    phys_halt();
    capture(b);
}

static void vehs_free(void) {
    int v;
    for (v = 0; v < AI_VEH_MAX; v++) {
        AiVeh *e = g_veh[v];
        if (!e) continue;
        free(e->lim);
        free(e->walk_v);
        free(e->cmp);
        if (e->tmpl && e->tmpl != g_hold) free(e->tmpl);
        veh_defaults(e);
        if (v > 0) {
            free(e);
            g_veh[v] = 0;
        }
    }
    av_set(&g_veh0);
    bh_free();
}

/* The game's general pass driven by the player's step (spec_contact 16.1, phys_set_general_pass): while the player's
   car steps, the AI ticks at the player's 9th steps, all cars then running their passes in the game's order with the
   player's among them; ai_update keeps its arguments for those ticks (the frame's, a frame old) and counts what they
   advanced. */
AiHooks g_hk;

void ai_reset(void) {
    int i;
    ai_plugin_end();
    g_hk.set = 0;
    for (i = 0; i < g_cap; i++) {
        phys_full_free(g_bot[i].car);
        free(g_bot[i].car);
        g_bot[i].car = 0;
    }
    /* The player's car driven by the AI: its bot and its copy go with the session (race.c gave the car back first). */
    phys_full_free(g_bot[PL_ID].car);
    free(g_bot[PL_ID].car);
    g_bot[PL_ID].car = 0;
    ai_player_session();
    g_sec_next = 0;
    g_disc_next = 0;
    vehs_free();
    g_count = 0;
    g_ai_run = 0;
    g_slumps = 0;
    g_order_race = 0;
    g_field = 0;
    g_ai_flag = 0;
    g_start_done = 0;
    form_reset();
}

void ai_set_race(const AiRace *r) {
    if (r) g_race = *r;
}

/* The game's rule (spec_nombre_adversaires 1): 103 opponents at most; the port's ~Max Opponents on the console. */
int ai_opponents_max(void) {
    int port = (int)port_value(PORT_MAX_OPPONENTS);
    return port > 0 && port < GAME_OPPONENTS_MAX ? port : GAME_OPPONENTS_MAX;
}

int ai_capacity(void) {
    return g_bot != g_bot0 ? g_cap : ai_opponents_max();
}

int ai_checkered(void) {
    return g_ai_flag;
}

static float unit_jitter(const char *s) {
    unsigned h = 2166136261u;
    for (; s && *s; s++) h = (h ^ (unsigned char)*s) * 16777619u;
    return (float)(h % 10000u) / 9999.0f;
}

static int name_has(const char *name, const char *token) {
    size_t n = token ? strlen(token) : 0;
    const char *p;
    if (n < 4 || !name) return 0;
    for (p = name; *p; p++) {
        if (strncasecmp(p, token, n) == 0) return 1;
    }
    return 0;
}

static int header_matches(const char *text, const char *driver) {
    char buf[160];
    char *t;
    size_t i = 0;
    if (!text || !driver || !driver[0]) return 0;
    while (text[i] && text[i] != '\n' && text[i] != '\r' && text[i] != '{' && i + 1 < sizeof(buf)) {
        buf[i] = text[i];
        i++;
    }
    buf[i] = 0;
    for (t = buf; *t;) {
        char *start;
        while (*t == ' ' || *t == '/' || *t == '\t') t++;
        if (!*t) break;
        start = t;
        while (*t && *t != ' ' && *t != '/' && *t != '\t') t++;
        if (*t) *t++ = 0;
        if (name_has(driver, start)) return 1;
    }
    return 0;
}

static int talent_folder(char *out, size_t cap) {
    char cur[320], up[320], gd[PATH_CAP];
    int n;
    if (g_count <= 0 || !g_bot[0].veh_dir[0]) return 0;
    str_copy(cur, sizeof(cur), g_bot[0].veh_dir);
    for (n = 0; n < 8 && cur[0]; n++) {
        if (find_ci(cur, "Talent", out, cap)) return 1;
        if (find_ci(cur, "GameData", gd, sizeof(gd)) && find_ci(gd, "Talent", out, cap)) return 1;
        parent_of(cur, up, sizeof(up));
        if (!up[0] || strcasecmp(up, cur) == 0) break;
        str_copy(cur, sizeof(cur), up);
    }
    return 0;
}

/* (AI Realism + 1) / 2, then never under 0.01. The game has no "AI Aggression" key; AI Realism defaults to 0.5. */
static void scale_aggression(void) {
    float scale = (settings_value("AI Realism", 0.5f) + 1.0f) * 0.5f;
    int i;
    for (i = 0; i < g_count; i++) {
        if (!(g_bot[i].aggr > 0)) g_bot[i].aggr = 1.0f;
        g_bot[i].aggr *= scale;
        if (g_bot[i].aggr < 0.01f) g_bot[i].aggr = 0.01f;
    }
}

/* After the talent files: PLR aggression scale, MinRacingSkill pulled toward 1 as AI Limiter falls,
   and the running pace starting on its target with no slump. */
static void finish_talent(void) {
    int i;
    scale_aggression();
    for (i = 0; i < g_count; i++) {
        Bot *b = &g_bot[i];
        b->min_skill = b->min_skill * g_ai_limiter + 1.0f - g_ai_limiter;
        b->pace_now = b->pace;
        b->slump = 0;
        b->form_next = 0;
    }
    g_slumps = 0;
}

/* One race form check (every 5 s). place is 1 for the leader, field the cars in the order. */
void form_check(Bot *b, int place, int field) {
    float n = (float)field, share, chance, room, top;
    if (field < 4) {
        b->pace_now = b->pace;
        return;
    }
    share = (float)place / n;
    if (b->slump > 0) {
        float floor_pace = b->pace * (share + (1.0f - share) * b->min_skill);
        b->pace_now -= b->slump;
        if (b->pace_now <= floor_pace) {
            b->pace_now = floor_pace;
            b->slump = 0;
            if (g_slumps > 0) g_slumps--;
        }
        return;
    }
    if (g_ai_limiter > 0.1f) {
        if (place <= 1) {
            /* The leader eases off, never more than 0.05 under the target. */
            float low = b->pace - 0.05f;
            b->pace_now -= 0.01f;
            if (b->pace_now < low) b->pace_now = low;
        } else {
            /* The others climb back toward a little over their target. */
            top = b->pace + 0.02f;
            if (top > 1.0f) top = 1.0f;
            b->pace_now += b->form_step;
            if (b->pace_now > top) b->pace_now = top;
        }
    }
    /* Slumps hit the front of the field most and get rarer as more of them run. */
    room = (n - (float)g_slumps) / n;
    chance = room * room * ((n - (float)place) / n) * ((n - (float)place) / n) * 0.05f;
    if ((float)(game_rand() % 1000) * 0.001f < chance) {
        g_slumps++;
        b->slump = b->form_step;
    }
}

void ai_set_order(int race, const int *place, int count, int field) {
    int i;
    g_order_race = race;
    g_field = field;
    for (i = 0; i < GAME_OPPONENTS_MAX; i++) g_place[i] = (place && i < count) ? place[i] : 0;
}

/* One talent file read for bot b, when its header names b's driver (sp its Speed, 100 without). */
static void talent_file(Bot *b, const char *data, float sp, const TrackAi *ai) {
    const char *ag, *co;
    float raw, skill, pace, jit;
    if (!header_matches((char *)data, b->name)) return;
    jit = unit_jitter(b->name) * 0.33333334f * 0.05f;
    raw = sp * 0.01f + jit;
    skill = raw < 0 ? 0 : (raw > 1.0f ? 1.0f : raw);
    b->skill = skill;
    pace = 1.0f - (1.0f - skill) * ai->range;
    if (pace > 1.0f) pace = 1.0f;
    if (pace < 0) pace = 0;
    b->pace = pace;
    ag = strstr(data, "Aggression=");
    if (ag) {
        raw = (float)atof(ag + 11) * 0.01f + jit;
        if (raw < 0) raw = 0;
        if (raw > 1.0f) raw = 1.0f;
        b->aggr = raw * 0.95f;
    }
    co = strstr(data, "Composure=");
    if (co) {
        b->composure = (float)atof(co + 10);
        b->form_step = b->composure * 0.0001f;
    }
    co = strstr(data, "MinRacingSkill=");
    if (co) b->min_skill = (float)atof(co + 15) * 0.01f;
    co = strstr(data, "Crash=");
    if (co) b->crash = (float)atof(co + 6);
    co = strstr(data, "CompletedLaps=");
    if (co) b->done_laps = (float)atof(co + 14);
}

/* The talent of the player's car when the AI drives it (spec_controle_ia 4.2): the file of its driver (the player's
   name) if one names it, else the defaults; then the PLR's scales as for the field. */
void talent_player(Bot *b) {
    char folder[PATH_CAP], path[PATH_CAP];
    PlatDirEntry ent;
    TrackAi ai;
    int fd;
    float scale = (settings_value("AI Realism", 0.5f) + 1.0f) * 0.5f, lim = settings_value("AI Limiter", 1.0f);
    track_ai(&ai);
    b->pace = 1.0f;
    b->aggr = 1.0f;
    b->composure = 0;
    b->min_skill = 0.88f;
    b->form_step = 0.005f;
    b->crash = 0;
    b->done_laps = 90.0f;
    b->skill = 1.0f;
    if (settings_value("Autocalibrate AI Mode", 0) != 0) {
        /* The game's talent reader stops at once (spec_petits_systemes 2): no file, no scale. */
        b->pace_now = b->pace;
        b->slump = 0;
        return;
    }
    if (talent_folder(folder, sizeof(folder)) && (fd = plat_dir_open(folder)) >= 0) {
        memset(&ent, 0, sizeof(ent));
        while (plat_dir_read(fd, &ent) > 0) {
            uint8_t *data = 0;
            size_t size = 0, nlen = strlen(ent.name);
            if (!ent.st.is_dir && nlen >= 5 && strcasecmp(ent.name + nlen - 4, ".rcd") == 0 && find_ci(folder, ent.name, path, sizeof(path)) &&
                read_file(path, &data, &size) && data) {
                const char *speed = strstr((char *)data, "Speed=");
                talent_file(b, (const char *)data, speed ? (float)atof(speed + 6) : 100.0f, &ai);
            }
            free(data);
            memset(&ent, 0, sizeof(ent));
        }
        plat_dir_close(fd);
    }
    if (!(b->aggr > 0)) b->aggr = 1.0f;
    b->aggr *= scale;
    if (b->aggr < 0.01f) b->aggr = 0.01f;
    b->min_skill = b->min_skill * lim + 1.0f - lim;
    b->pace_now = b->pace;
    b->slump = 0;
}

/* Speed from the talent block, then 1 - (1 - speed) * AIRange, capped at 1. No block leaves the speed at 1.
   Aggression is the same 0..1 clamp times 0.95. Composure is the raw talent number. */
static void apply_talent(void) {
    char folder[PATH_CAP], path[PATH_CAP];
    int fd;
    PlatDirEntry ent;
    TrackAi ai;
    int i;
    track_ai(&ai);
    g_ai_limiter = settings_value("AI Limiter", 1.0f);
    for (i = 0; i < g_count; i++) {
        g_bot[i].pace = 1.0f;
        g_bot[i].aggr = 1.0f;
        g_bot[i].composure = 0;
        g_bot[i].min_skill = 0.88f;
        g_bot[i].form_step = 0.005f;
        g_bot[i].crash = 0;
        g_bot[i].done_laps = 90.0f;
        g_bot[i].skill = 1.0f;
    }
    if (settings_value("Autocalibrate AI Mode", 0) != 0) {
        /* Autocalibrate AI Mode (spec_petits_systemes 2): the game's talent reader stops at once, before the RCD and
           before the PLR's scales; each car keeps a car's values without a talent block. */
        for (i = 0; i < g_count; i++) {
            g_bot[i].pace_now = g_bot[i].pace;
            g_bot[i].slump = 0;
            g_bot[i].form_next = 0;
        }
        g_slumps = 0;
        return;
    }
    if (!talent_folder(folder, sizeof(folder))) {
        finish_talent();
        return;
    }
    fd = plat_dir_open(folder);
    if (fd < 0) {
        finish_talent();
        return;
    }
    memset(&ent, 0, sizeof(ent));
    while (plat_dir_read(fd, &ent) > 0) {
        uint8_t *data = 0;
        size_t size = 0;
        const char *speed;
        float sp;
        size_t nlen;
        if (ent.st.is_dir) {
            memset(&ent, 0, sizeof(ent));
            continue;
        }
        nlen = strlen(ent.name);
        if (nlen < 5 || strcasecmp(ent.name + nlen - 4, ".rcd") != 0) {
            memset(&ent, 0, sizeof(ent));
            continue;
        }
        if (!find_ci(folder, ent.name, path, sizeof(path)) || !read_file(path, &data, &size) || !data) {
            memset(&ent, 0, sizeof(ent));
            continue;
        }
        speed = strstr((char *)data, "Speed=");
        sp = speed ? (float)atof(speed + 6) : 100.0f;
        for (i = 0; i < g_count; i++) talent_file(&g_bot[i], (const char *)data, sp, &ai);
        free(data);
        memset(&ent, 0, sizeof(ent));
    }
    plat_dir_close(fd);
    finish_talent();
}

/* The vehicle of an AI car: 0 when it uses the player's physics files (a copy of the player's car), else a
   definition of its own (its HDV, engine, tyres, model wheels, default setup), with its tables, profile and
   fuel plan built once for every car that uses it. */
/* The test log's line 0: the AIW, the season plan, a vehicle that could not be read (ai_vehicle_line). */
static char g_note0[640];

/* The Classes of a .veh (the vehicle class the fixed setups are kept under). */
void ai_veh_classes(const char *veh, char *out, size_t cap) {
    uint8_t *data = 0;
    size_t size = 0;
    const char *p;
    out[0] = 0;
    if (!read_file(veh, &data, &size) || !data) return;
    data = xrealloc(data, size + 1);
    data[size] = 0;
    for (p = (const char *)data; *p;) {
        const char *s = p, *e;
        while (*p && *p != '\n') p++;
        while (*s == ' ' || *s == '\t') s++;
        if (strncasecmp(s, "Classes", 7) == 0 && (s = strchr(s, '=')) && s < p) {
            s++;
            while (*s == ' ' || *s == '\t' || *s == '"') s++;
            for (e = s; e < p && *e != '"' && *e != '\r' && *e != '\n'; e++) {
            }
            snprintf(out, cap, "%.*s", (int)(e - s), s);
            break;
        }
        if (*p) p++;
    }
    free(data);
}

/* An AI car's setup file, at each session's loading of the cars:
   - with Fixed Setups and Fixed AI Setups, the setup assigned to the track and the car's vehicle class (none: the HDV's);
   - else the track's SettingsFolder (the GDB's; without it, the track's name) + ".qual.svm" in practices 3 and 4 and
     the qualifying, + ".race.svm" in the other sessions, then + ".svm", looked for in the .veh's folder and each parent
     folder up to VehiclesDir (the walk of the .veh's own files);
   - else UserData/ + the GDB's SettingsAIQual (those three sessions), SettingsAI or SettingsCopy, the last one written
     winning in that order; the game takes that name without looking for it, and a missing file leaves the HDV's setup.
   out is the file when it is there, else "". why says which rule gave it. */
static void ai_setup_file(const char *veh, char *out, size_t cap, char *why, size_t wcap) {
    char folder[PATH_CAP], name[PATH_CAP], dir[PATH_CAP], key[PATH_CAP];
    int qual = g_race.kind >= 3 && g_race.kind <= 5, step;
    out[0] = 0;
    str_copy(why, wcap, "HDV");
    if (settings_value("Fixed Setups", 0) != 0 && settings_value("Fixed AI Setups", 0) != 0) {
        char cls[128];
        ai_veh_classes(veh, cls, sizeof(cls));
        if (garage_fixed_setup(cls, out, cap)) str_copy(why, wcap, "fixed");
        return;
    }
    if (!track_gdb_text("SettingsFolder", folder, sizeof(folder)) || !folder[0]) {
        const char *g = phys_track_gdb(), *s = strrchr(g, '/'), *b = strrchr(g, '\\'), *dot;
        if (b && (!s || b > s)) s = b;
        str_copy(folder, sizeof(folder), s ? s + 1 : g);
        dot = strrchr(folder, '.');
        if (dot) folder[dot - folder] = 0;
    }
    parent_of(veh, dir, sizeof(dir));
    for (step = 0; step < 2; step++) {
        snprintf(name, sizeof(name), "%s%s.svm", folder, step ? "" : qual ? ".qual" : ".race");
        if (veh_ref_find(dir, vref_vehicles_dir(), name, ".svm", out, cap)) {
            str_copy(why, wcap, step ? "veh .svm" : qual ? "veh .qual.svm" : "veh .race.svm");
            return;
        }
    }
    out[0] = 0;
    name[0] = 0;
    if (track_gdb_text("SettingsCopy", key, sizeof(key)) && key[0]) str_copy(name, sizeof(name), key);
    if (track_gdb_text("SettingsAI", key, sizeof(key)) && key[0]) str_copy(name, sizeof(name), key);
    if (qual && track_gdb_text("SettingsAIQual", key, sizeof(key)) && key[0]) str_copy(name, sizeof(name), key);
    if (!name[0]) return;
    snprintf(dir, sizeof(dir), "%s/UserData", plat_own_root(apps_root()));
    step = find_ci(dir, name, out, cap);
    snprintf(why, wcap, "UserData/%s%s", name, step ? "" : " (absent)");
    if (!step) out[0] = 0;
}

int veh_for(const char *file, int body) {
    AiVeh *was = AV, *v;
    PerfT *was_pt = PT;
    int d;
    char setup[PATH_CAP], why[PATH_CAP];
    /* Its setup: never the player's garage setup, so a car of the player's vehicle has its own definition too. */
    ai_setup_file(file, setup, sizeof(setup), why, sizeof(why));
    if (!phys_def_load_setup(file, setup, body, g_scratch)) {
        snprintf(g_note0, sizeof(g_note0), "vehicle not readable, player's car used: %s", file);
        return 0;
    }
    d = phys_state_def(g_scratch);
    if (d <= 0 || d >= AI_VEH_MAX) return 0;
    if (!g_veh[d]) {
        g_veh[d] = xmalloc(sizeof(AiVeh));
        memset(g_veh[d], 0, sizeof(AiVeh));
    }
    v = g_veh[d];
    if (!v->on) {
        /* Its parameters are read with its template loaded; the live car is put back after. The safety car is set up
           during the race (rolling start, caution), with the player's car live, so that car is never left as the safety
           car's template (at the origin with no orientation, it would fall through the track). */
        void *live = xmalloc((size_t)g_bytes);
        phys_state_save(live);
        veh_defaults(v);
        v->tmpl = xmalloc((size_t)g_bytes);
        memcpy(v->tmpl, g_scratch, (size_t)g_bytes);
        v->body = body;
        v->on = 1;
        av_set(v);
        phys_state_load(v->tmpl);
        load_params();
        /* With its collision feelers: read from its HDV or generated from its race model (spec_contact 3.1). */
        snprintf(v->note, sizeof(v->note), "vehicle %d %s: setup %s, top %.1f m/s, vmin %.1f, wb %.2f, len %.2f wid %.2f, %.0f kg, body %d; %s",
                 d, file, why, v->top, v->vmin, v->wb, v->len, v->wid, v->perf.m, body, phys_def_feelers_note(d));
        {
            /* Its compounds as the port reads them: the game's rain names, and the slicks of ~Slicks In The Wet
               (physics_files.c compound_slick); the log's only */
            size_t n = strlen(v->note);
            int c;
            for (c = 0; c < v->ncmp && n + 64 < sizeof(v->note); c++)
                n += (size_t)snprintf(v->note + n, sizeof(v->note) - n, "%s%d %s (%s)", c ? ", " : "; compounds: ", c, v->cmp[c].name,
                                      v->cmp[c].rain ? "rain" : (v->cmp[c].sw_s[0] | v->cmp[c].sw_s[2]) ? "slick" : "treaded");
        }
        AV = was;
        PT = was_pt;
        phys_state_load(live);
        free(live);
    }
    return d;
}

int ai_vehicle_line(int v, char *out, size_t cap) {
    const char *note = v == 0 ? g_note0 : v > 0 && v < AI_VEH_MAX && g_veh[v] ? g_veh[v]->note : "";
    if (!note[0] || !out || cap == 0) return 0;
    snprintf(out, cap, "ai %s", note);
    return 1;
}
static int g_wk_n = -1;
/* Per entry (g_wk_room of them, grown with the weekend's entries: no bound but the field's): booted out, the 0-based
   race grid slot from the qualifying (-1 none), and its pit and garage spot (-1 none: not searched yet, or no garage
   left; see garage_search). */
static unsigned char *g_wk_gone;
/* The weekend's entries driven on another machine (the multiplayer's remote cars, ai_set_remote): a field made again
   (ai_start: a new session, the start's placings) keeps them remote. */
unsigned char *g_wk_remote;
static int *g_grid_of;
int *g_wk_pit, *g_wk_spot;
int g_wk_room;
static int g_grid_set;
static unsigned char g_grid_free[GAME_FIELD_MAX]; /* grid slots given this field to entries without a qualifying place */
/* The player's pit and garage spot for the weekend (ai_player_garage), -1 without. */
int g_pl_pit = -1, g_pl_spot = -1, g_pl_grid, g_slots;

/* Room for n entries of the weekend: a new one is not booted, has no qualifying place and no garage yet. */
static void wk_room(int n) {
    int d;
    if (n <= g_wk_room) return;
    g_wk_gone = xrealloc(g_wk_gone, (size_t)n);
    g_wk_remote = xrealloc(g_wk_remote, (size_t)n);
    g_grid_of = xrealloc(g_grid_of, sizeof(int) * (size_t)n);
    g_wk_pit = xrealloc(g_wk_pit, sizeof(int) * (size_t)n);
    g_wk_spot = xrealloc(g_wk_spot, sizeof(int) * (size_t)n);
    for (d = g_wk_room; d < n; d++) {
        g_wk_gone[d] = 0;
        g_wk_remote[d] = 0;
        g_grid_of[d] = -1;
        g_wk_pit[d] = g_wk_spot[d] = -1;
    }
    g_wk_room = n;
}

static int wk_gone(int d) {
    return d >= 0 && d < g_wk_room && g_wk_gone[d];
}

void ai_weekend_begin(void) {
    int d;
    g_wk_n = -1;
    if (g_wk_room > 0) memset(g_wk_gone, 0, (size_t)g_wk_room);
    if (g_wk_room > 0) memset(g_wk_remote, 0, (size_t)g_wk_room);
    for (d = 0; d < g_wk_room; d++) g_wk_pit[d] = g_wk_spot[d] = -1;
    g_pl_pit = g_pl_spot = -1;
    g_grid_set = 0;
}

void ai_set_grid(const int *grid_of_slot, int n) {
    int d;
    wk_room(n - 1);
    for (d = 0; d < g_wk_room; d++) g_grid_of[d] = -1;
    g_grid_set = 0;
    if (!grid_of_slot || n <= 0) return;
    for (d = 0; 1 + d < n; d++) g_grid_of[d] = grid_of_slot[1 + d];
    g_grid_set = 1;
}

int ai_entries(void) {
    return g_wk_n > 0 ? g_wk_n : 0;
}

/* The VEH's PitGroup, else its Team (as the player's car, race.c). */
static void veh_group(const char *file, char *out, size_t cap) {
    static const char *const keys[2] = {"PitGroup", "Team"};
    uint8_t *text = 0;
    size_t size = 0;
    int k;
    out[0] = 0;
    if (!file || !file[0] || !read_file(file, &text, &size) || !text) return;
    text = xrealloc(text, size + 1);
    text[size] = 0;
    for (k = 0; k < 2 && !out[0]; k++) {
        const char *p = (const char *)text;
        size_t kl = strlen(keys[k]);
        while (p && *p && !out[0]) {
            const char *e = strchr(p, '\n');
            char line[160], *c;
            size_t n = e ? (size_t)(e - p) : strlen(p);
            if (n >= sizeof(line)) n = sizeof(line) - 1;
            memcpy(line, p, n);
            line[n] = 0;
            p = e ? e + 1 : 0;
            c = strstr(line, "//");
            if (c) *c = 0;
            c = str_trim(line);
            if (strncasecmp(c, keys[k], kl) == 0) {
                char *v = str_trim(c + kl);
                if (*v != '=') continue;
                v = str_trim(v + 1);
                if (*v == '"') {
                    char *q = strchr(++v, '"');
                    if (q) *q = 0;
                }
                str_copy(out, cap, v);
            }
        }
    }
    free(text);
}

/* The pits of the game's table (spec_nombre_adversaires 3.3): pit t is the t-th group of the rFm's PitGroupOrder (the
   lines the game keeps, rfm.c), counted from the end with the track's ReversePitOrder. The index of that group in the
   file's order. */
static int pit_group_at(const Rfm *rfm, int t) {
    return track_reverse_pits() ? rfm->pit_group_count - 1 - t : t;
}

/* How many cars share pit t: its group's number; a pit past the groups takes the first pit's, 2 without any group. */
static int pit_share(int t) {
    const Rfm *rfm = rfm_current();
    if (!rfm || rfm->pit_group_count <= 0) return 2;
    if (t < 0 || t >= rfm->pit_group_count) t = 0;
    return rfm->pit_share[pit_group_at(rfm, t)];
}

/* The pit of a car (spec_placement 3.9, spec_modeles_voiture 6.4.4): in a race session when the rFm orders the pits by
   qualifying, its grid place (0..51); otherwise the first pit of the table whose group is the VEH's PitGroup, the
   vehicle slot modulo 15 when no group has that name. */
static int group_pit(const char *group, int slot, int race, int grid) {
    const Rfm *rfm = rfm_current();
    int t;
    if (race && rfm && rfm->pit_by_qualifying) {
        t = grid;
        if (t < 0) t = 0;
        if (t > 51) t = 51;
        return t;
    }
    if (rfm) {
        for (t = 0; t < rfm->pit_group_count && t < 52; t++) {
            if (strcasecmp(rfm->pit_groups[pit_group_at(rfm, t)], group) == 0) return t;
        }
    }
    return slot % 15;
}

/* Garage spot `spot` of pit `pit` held by another car of the session: the player (self -1) or an entry still in the
   weekend (self its index). A car without a pit holds nothing. */
static int garage_held(int pit, int spot, int self) {
    int d;
    if (self != -1 && g_pl_pit == pit && g_pl_spot == spot) return 1;
    for (d = 0; d < g_wk_room; d++) {
        if (d != self && !g_wk_gone[d] && g_wk_pit[d] == pit && g_wk_spot[d] == spot) return 1;
    }
    return 0;
}

static int garage_ok(int pit, int spot) {
    float pos[3], yaw;
    return track_garage(pit, spot, pos, &yaw);
}

/* The game's garage search (spec_nombre_adversaires 3.3), for a car whose own pit is `own` (self: -1 the player, else
   its entry). The spots of a pit are tried in the order 0, 2, 1, as many as cars share the pit (pit_share). First its
   own pit, when its stall and its garage 0 are defined: a spot of that count that is not defined opens the three (the
   game's "tried to assign invalid garage location"). Then every pit 0 to 51 with a defined stall, in three rounds: the
   spots of its count, then the next spot of the order, then the rest. A spot is free when it is defined and no other
   car of the session holds it. Nothing free: no pit, -1 / -1 (the car is then posed on garage 0 of pit 0 and stops at
   pit 0's stall). Returns 1 when a spot was found. */
static int garage_search(int own, int self, int *pit, int *spot) {
    static const int order[3] = {0, 2, 1};
    int n, k, round, t;
    *pit = *spot = -1;
    if (track_pit_valid(own) && garage_ok(own, 0)) {
        n = pit_share(own);
        if (n > 3) n = 3;
        for (k = 0; k < n; k++) {
            int s = order[k];
            if (!garage_ok(own, s)) {
                if (n < 3) n = 3;
            } else if (!garage_held(own, s, self)) {
                *pit = own;
                *spot = s;
                return 1;
            }
        }
    }
    for (round = 0; round < 3; round++) {
        for (t = 0; t < 52; t++) {
            int share = pit_share(t), next, lo, hi;
            if (share > 3) share = 3;
            if (share < 0) share = 0;
            next = share + 1 < 3 ? share + 1 : 3;
            lo = round == 0 ? 0 : round == 1 ? share : next;
            hi = round == 0 ? share : round == 1 ? next : 3;
            if (lo >= hi || !track_pit_valid(t)) continue;
            for (k = lo; k < hi; k++) {
                if (garage_ok(t, order[k]) && !garage_held(t, order[k], self)) {
                    *pit = t;
                    *spot = order[k];
                    return 1;
                }
            }
        }
    }
    return 0;
}

/* The player's garage: searched at the car's first placement of the weekend and kept for it (the game sets a car's pit
   to -1 only when it loads or unloads the vehicle); a car without one searches again at each placement. */
int ai_player_garage(const char *group, int race, int grid, int *pit, int *spot) {
    if (g_pl_pit < 0) garage_search(group_pit(group ? group : "", 0, race, grid), -1, &g_pl_pit, &g_pl_spot);
    *pit = g_pl_pit;
    *spot = g_pl_spot;
    return g_pl_pit >= 0;
}

/* ---- The multiplayer's garages (spec_multijoueur 8.10) ---- The game searches a car's garage on each machine when the
   car loads there (its pit set to -1 first), seeing the cars loaded before it, and at a race's start in multiplayer
   every car again in the slots' order. The port's server keeps its own search (the cars it loads: its player, its AI,
   each joiner) and its clients take its result for every car (net.c), so that every machine has the same garages. */

static void occupy_pits(void);

static int entry_of(int index) {
    int d;
    if (index < 0 || index >= g_count) return -1;
    d = g_bot[index].slot - 1;
    return d >= 0 && d < g_wk_room ? d : -1;
}

int ai_garage(int index, int *pit, int *spot) {
    int d;
    *pit = *spot = -1;
    if (index < 0) {
        *pit = g_pl_pit;
        *spot = g_pl_spot;
        return 1;
    }
    d = entry_of(index);
    if (d < 0) return 0;
    *pit = g_wk_pit[d];
    *spot = g_wk_spot[d];
    return 1;
}

/* A field car's pit and garage (bot_make's): its home, its stall and the stall's waypoint. */
static void bot_garage(Bot *b, int pit, int spot) {
    float pos[3], yaw = 0;
    int placed = pit >= 0 && spot >= 0 && track_garage(pit, spot, pos, &yaw);
    if (!placed && !track_garage(0, 0, pos, &yaw)) return;
    b->team = placed ? pit : -1;
    memcpy(b->home, pos, sizeof(b->home));
    b->home_yaw = yaw;
    if (!track_pit(b->team >= 0 ? b->team : 0, b->stall, &b->stall_yaw)) {
        memcpy(b->stall, pos, sizeof(b->stall));
        b->stall_yaw = yaw;
    }
    stall_wp(b);
}

void ai_set_garage(int index, int pit, int spot) {
    int d;
    if (pit < 0 || spot < 0 || pit > 51 || spot > 2) pit = spot = -1;
    if (index < 0) {
        g_pl_pit = pit;
        g_pl_spot = spot;
    } else {
        d = entry_of(index);
        if (d < 0) return;
        g_wk_pit[d] = pit;
        g_wk_spot[d] = spot;
        if (g_bot[index].car) bot_garage(&g_bot[index], pit, spot);
    }
    occupy_pits();
}

/* The race's search again in multiplayer (on each car of the slot table, after the grid's places): the player's car
   (slot 0) first, then the field's entries in their order, each seeing the others' garages as they stand (none cleared
   first), its own pit by its group, or by its grid place when the rFm orders the pits by qualifying. */
void ai_garages_again(const char *player_group, int player_grid) {
    int d;
    if (!g_ai_no_player) garage_search(group_pit(player_group ? player_group : "", 0, 1, player_grid), -1, &g_pl_pit, &g_pl_spot);
    for (d = 0; d < g_wk_n && d < g_wk_room; d++) {
        char file[192], group[64];
        if (g_wk_gone[d]) continue;
        group[0] = 0;
        if (apps_ai_file(d, file, sizeof(file))) veh_group(file, group, sizeof(group));
        garage_search(group_pit(group, 1 + d, 1, g_grid_of[d]), d, &g_wk_pit[d], &g_wk_spot[d]);
    }
}

/* The pits with a car (the player's and every car of the field): doors, tents and boxes (track_occupy_pits). */
static void occupy_pits(void) {
    int teams[g_count + 1], nt = 0, i, k;
    if (g_pl_pit >= 0) teams[nt++] = g_pl_pit;
    for (i = 0; i < g_count; i++) {
        int seen = 0;
        if (g_bot[i].booted) continue;
        for (k = 0; k < nt; k++) if (teams[k] == g_bot[i].team) seen = 1;
        if (!seen) teams[nt++] = g_bot[i].team;
    }
    track_occupy_pits(teams, nt);
}

/* The car of entry d into the field (g_bot[g_count]): its pit and garage spot, its grid slot in the race (the qualifying's
   order once known, else the slots in order with the player's left out), its vehicle and look. *slot / *place are the
   cursors of the grid slots taken in order. 0 when it finds no place. */
/* The lane point a car stops at for its stall (b->stall): its branch and point. */
void stall_wp(Bot *b) {
    b->branch = branch_near(b->stall[0], b->stall[2]);
    b->stop_wp = nearest_branch(b->stall[0], b->stall[2], b->branch);
    {
        /* A stall stub (a point at PitPos whose next is itself, hung on the lane, as in the ISI AIWs) is never on
           the car's route: the car stops at the lane point beside it, the stall then lies across the lane. With
           the stub itself the approach had no direction and needed the car within 0.5 m of PitPos, so the car
           drove past its stall and on round the lap in the pit state. */
        TrackPoint sp, rp;
        if (b->stop_wp >= 0 && wp_line(b->stop_wp, &sp) && (sp.next == b->stop_wp || sp.next < 0)) {
            int ref = sp.link >= 0 ? sp.link : sp.prev;
            if (ref >= 0 && wp_line(ref, &rp) && rp.branch != sp.branch)
                b->stop_wp = nearest_branch(b->stall[0], b->stall[2], rp.branch);
        }
    }
    {
        /* The game's stall waypoint (at each session): the stall stub of the car's pit, the one point of the branch
           GAME_SLOTS + pitlanes + pit (the stall branches follow the lanes' and the grid slots'; the nearest of that
           branch to PitPos), else the waypoint nearest PitPos (the main loop and the lanes). Its link (wp_ptrs' third
           value) is the lane point the walk slows for (curvature 0.8): a stub's lane point beside the stall; none for a
           lane point. Brianza_JR's AIW has no stall stubs (its branches are the main loop and the lane), so every car's
           stall waypoint there is the lane point nearest its PitPos, without a link (approach_stall). A car without a
           pit takes pit 0's (the game's tables bound a negative index to 0). */
        int n = track_line_count(), br = GAME_SLOTS + track_pitlanes() + (b->team >= 0 ? b->team : 0), i;
        float best = 3.4e38f;
        TrackPoint p;
        b->stall_g = -1;
        for (i = 0; i < n; i++) {
            float dx, dy, dz, d;
            if (!wp_line(i, &p) || p.branch != br) continue;
            dx = p.x - b->stall[0];
            dy = p.y - b->stall[1];
            dz = p.z - b->stall[2];
            d = dx * dx + dy * dy + dz * dz;
            if (d < best) {
                best = d;
                b->stall_g = i;
            }
        }
        if (b->stall_g < 0) b->stall_g = track_nearest_wp(b->stall, -1, 0);
        b->stall_lk = b->stall_g >= 0 && wp_line(b->stall_g, &p) && p.link >= 0 && p.link < n ? p.link : -1;
        /* ~AI Turns Into Its Stall (port.h): a stall without a link is approached as a stub's (approach_stall). */
        b->stall_turn = b->stall_lk < 0 && b->stall_g >= 0 && port_on(PORT_AI_TURNS_INTO_STALL);
    }
}

static int bot_make(int d, int on_grid, int *slot, int *place, int at) {
    Bot *b = &g_bot[at];
    float pos[3], yaw = 0, hint, garage_yaw;
    float garage[3];
    char file[192];
    int team, spot = 0, placed, grid = -1;
    phys_full_free(b->car);
    free(b->car);
    bot_wipe(b);
    file[0] = 0;
    if (!apps_ai_file(d, file, sizeof(file))) file[0] = 0;
    /* Its race grid place: the qualifying's order, else the slots in order, the player's left out (the pit box rule
       reads it, 6.4.4). */
    if (g_grid_set && d < g_wk_room && g_grid_of[d] >= 0) {
        grid = g_grid_of[d];
    } else if (g_grid_set) {
        /* An entry without a qualifying place (added since): the first slot nobody else has. */
        int s2, x, used;
        for (grid = -1, s2 = 0; s2 < GAME_FIELD_MAX && grid < 0; s2++) {
            used = s2 == g_pl_grid || g_grid_free[s2];
            for (x = 0; x < g_wk_room && !used; x++) used = g_grid_of[x] == s2 && !g_wk_gone[x];
            if (!used) grid = s2;
        }
        if (grid >= 0) g_grid_free[grid] = 1;
    } else {
        while (*place == g_pl_grid) (*place)++;
        grid = (*place)++;
    }
    b->gnum = grid >= 0 ? grid + 1 : 0;
    /* Its garage (spec_nombre_adversaires 3.3): kept from its first placement of the weekend; a car without one (none
       searched yet, or none left then) searches at this placement, seeing every other car of the session. */
    if (g_wk_pit[d] < 0) {
        char group[64];
        veh_group(file, group, sizeof(group));
        garage_search(group_pit(group, 1 + d, g_race.race, grid), d, &g_wk_pit[d], &g_wk_spot[d]);
    }
    team = g_wk_pit[d];
    spot = g_wk_spot[d];
    placed = team >= 0 && track_garage(team, spot, pos, &yaw);
    if (!placed) {
        /* No garage left in any pit (a field bigger than the track's garages): no pit (-1), posed on garage 0 of pit 0,
           over the car that may be there, and stopping at pit 0's stall (the game's tables bound a negative index to
           0). No spot is held. */
        team = -1;
        placed = track_garage(0, 0, pos, &yaw);
    }
    b->team = team;
    garage[0] = pos[0];
    garage[1] = pos[1];
    garage[2] = pos[2];
    garage_yaw = yaw;
    if (!track_pit(team >= 0 ? team : 0, b->stall, &b->stall_yaw)) {
        b->stall[0] = pos[0];
        b->stall[1] = pos[1];
        b->stall[2] = pos[2];
        b->stall_yaw = yaw;
    }
    stall_wp(b);
    if (on_grid) {
        int s = grid;
        if (!g_grid_set) {
            while (*slot < g_slots && *slot == g_pl_grid) (*slot)++;
            s = *slot;
        }
        if (s >= 0 && s < g_slots && track_grid(s, pos, &yaw)) {
            if (!g_grid_set) (*slot)++;
            b->grid = s + 1;
            b->state = ST_GRID;
        } else if (!placed) {
            return 0;
        } else {
            b->state = ST_GARAGE;
        }
    } else if (!placed) {
        if (!track_pit(team >= 0 ? team : 0, pos, &yaw)) return 0;
        b->state = ST_GARAGE;
        garage[0] = pos[0];
        garage[1] = pos[1];
        garage[2] = pos[2];
        garage_yaw = yaw;
    } else {
        b->state = ST_GARAGE;
    }
    hint = pos[1];
    b->pos[0] = pos[0];
    b->pos[1] = pos[1];
    b->pos[2] = pos[2];
    b->yaw = yaw;
    yaw_rot(yaw, b->rot);
    b->body = 0;
    b->veh = 0;
    b->veh_file[0] = 0;
    if (file[0]) {
        str_copy(b->veh_file, sizeof(b->veh_file), file);
        /* A replayed car's own levels, its entry's code, for its body and its physics. */
        b->up_has = (unsigned char)apps_ai_upgrade_code(d, b->up_code);
        phys_ai_code_begin(b->up_has ? b->up_code : 0);
        b->body = spin_load_body(file);
        /* ~AI Player Physics: its vehicle's tables, profile and compounds on the player's tyre (a car of the field;
           the safety car's vehicle, ai_formation.c, stays on the AI's) */
        if (g_ai_full) phys_ai_plan_player(1);
        b->veh = veh_for(file, b->body);
        if (g_ai_full) phys_ai_plan_player(0);
        phys_ai_code_end();
    }
    spin_use_body(b->body);
    snap(b, hint);
    if (b->pos[1] == hint) b->pos[1] = hint + spin_ground_lift();
    /* Home is the AIW garage position; every pose converts it the same way. */
    b->home[0] = garage[0];
    b->home[1] = garage[1];
    b->home[2] = garage[2];
    b->home_yaw = garage_yaw;
    b->front_z = spin_front_z(b->body);
    b->release = g_count * 0.8f;
    b->leaving = 0;
    b->wp = b->state == ST_GRID ? ahead_of(b, start_branch()) : -1;
    /* Its place along the lap from the start: on a slot before the line, s - L (spec_classement 1). */
    bot_line_init(b);
    b->lap_open = 0;
    b->wob_per = 2.0f + (float)(game_rand() % 8);
    b->wob_amp = 0.1f + 0.01f * (float)(game_rand() % 90);
    b->wob_rho = 0;
    b->thr_cap = 1.0f;
    if (!apps_ai_info(d, b->name, sizeof(b->name), b->team_name, sizeof(b->team_name), b->cls, sizeof(b->cls))) {
        b->name[0] = 0;
    }
    apps_ai_paint(d, b->veh_dir, sizeof(b->veh_dir), b->livery, sizeof(b->livery));
    /* Autocalibrate AI Mode: its <scene>.ini (in every session) and the learning step's reset (armed, nothing due). */
    lrn_read(b);
    b->lr_armed = 1;
    b->lr_due = 3.4028235e38f;
    plant(b);
    b->lap_fuel = b->fuel;
    b->place = grid;
    b->slot = 1 + d;
    if (d < g_wk_room && g_wk_remote[d]) {
        /* A remote car stays one (ai_set_remote). */
        b->remote = 1;
        b->rm_hidden = 1;
        b->rm_parts = 0x3FFFFu;
        b->rm_fade = 1.0f;
    }
    spin_use_body(0);
    if (at == g_count) g_count++;
    return 1;
}

int ai_field_plan(int *cars) {
    int want = g_wk_n >= 0 ? g_wk_n : apps_ai_count(), most = ai_opponents_max(), d, n = 0, c = 0, i;
    char(*gens)[96] = xmalloc(sizeof(*gens) * (size_t)(most > 0 ? most : 1));
    for (d = 0; d < want && c < most; d++) {
        char file[192], gen[96];
        if (g_wk_n >= 0 && wk_gone(d)) continue;
        c++;
        if (!apps_ai_file(d, file, sizeof(file)) || !spin_veh_graphics(file, gen, sizeof(gen)) || !gen[0]) continue;
        for (i = 0; i < n && strcasecmp(gens[i], gen) != 0; i++) {
        }
        if (i == n) str_copy(gens[n++], sizeof(gens[0]), gen);
    }
    free(gens);
    if (cars) *cars = c;
    return n;
}

void ai_start(int player_grid, int on_grid) {
    walk_ab_reset();
    int want, slot = 0, place = 0, d;
    /* The safety car's model, loaded with the session's field, stays for the weekend like the field's. */
    int sc_model = g_sc_body;
    /* The field's files are found in folder listings read once (fsutil.c, the same answers), unless the caller keeps
       its own already: the vehicles' setups, talents and models search the same folders car after car. */
    int own_listings = !fs_cache_on();
    if (own_listings) fs_cache_begin();
    ai_reset();
    phys_defs_clear();
    g_note0[0] = 0;
    phys_set_rivals(0, 0);
    /* The models of the cars: those of the last field are kept, the field takes them again (spin_load_body finds them
       loaded); the ones it leaves are freed once it is planted. */
    spin_bodies_begin();
    spin_field_room(ai_opponents_max() + 1);
    memset(g_grid_free, 0, sizeof(g_grid_free));
    /* The session's tables for its capacity (the cars of the last field were freed by ai_reset). */
    bots_room(ai_opponents_max());
    g_bytes = phys_state_bytes();
    if (!g_hold) g_hold = xmalloc((size_t)g_bytes);
    if (!g_scratch) g_scratch = xmalloc((size_t)g_bytes);
    phys_state_save(g_hold);
    /* The track's AI tyre wear and grip (GDB), before any AI car mounts its tyres. */
    phys_set_ai_track_mults(track_gdb_value("AITireWear", 1.0f), track_gdb_value("AIDryGrip", 1.0f), track_gdb_value("AIWetGrip", 1.0f));
    g_count = 0;
    g_ai_run = 0;
    /* The AIW's line keys first: every line latitude below reads them; then where the timing lines cut the lap. */
    aiw_lines();
    lines_find();
    snprintf(g_note0, sizeof(g_note0), "aiw: %s, %d points, lap %.1f m (track.c %.1f), lines %d, line at %.1f, sector 1 %.1f, sector 2 %.1f, "
             "SafetyCarReleaseDist %.2f %.2f, ultracarefulyellow %d, AIDraftStickiness %.2f",
             g_aw_ok ? "keys read" : "keys not read", g_aw_n, g_aw_L, track_lap_length(), track_lines_n(), g_tline_s[0], g_tline_s[1], g_tline_s[2],
             g_sc_rel[0], g_sc_rel[1], g_ucy, g_draft_stick);
    /* The line with the session's wetness (spec_meteo 6.2), before its geometry and every speed profile. */
    wet_line_start();
    geo_build(track_line_count());
    /* The AIW's learned offsets (Autocalibrate AI Mode): zero at a new AIW, kept otherwise. */
    lrn_room();
    /* Vehicle 0: the player's; its AI cars are copies of the player's car. Then Brake Help's profile, from the
       player's car (race.c builds it again when the player drives). */
    veh_defaults(&g_veh0);
    g_veh0.on = 1;
    g_veh0.tmpl = g_hold;
    av_set(&g_veh0);
    /* The builds of the session's load move the lines (spec_ai_physics 15): with no lap estimate yet (the first session
       on this AIW), the player's car in reference mode first; then each vehicle in race mode, the player's first, and
       each opponent's vehicle as it is loaded. */
    g_build_lines = 1;
    if (!g_lap_known) bh_build(1);
    /* ~AI Player Physics: the player's vehicle's AI cars plan on the player's tyre too (bot_make) */
    if (g_ai_full) phys_ai_plan_player(1);
    load_params();
    if (g_ai_full) phys_ai_plan_player(0);
    /* Port: Brake Help's profile and the steward's reference times from the player's car in reference mode from the
       start (the game keeps the last vehicle's race profile until the player gets in), the lines left. */
    bh_build(0);
    /* The weekend's field: the opponents at its first session, the same entries afterwards (Add AI, Boot). */
    if (g_wk_n < 0) g_wk_n = apps_ai_count();
    wk_room(g_wk_n);
    want = g_wk_n;
    g_slots = track_grid_count();
    if (player_grid < 0 || player_grid >= g_slots) player_grid = 0;
    /* Without the local player's car (the kiosk): no slot is kept for it, the field takes the grid from the first. */
    g_pl_grid = g_ai_no_player ? -1 : player_grid;
    if (g_ai_no_player) g_pl_pit = g_pl_spot = -1;
    /* The vehicles are prepared in their list's order, the player's first: every vehicle's 40 Hz object draws its
       launch speed and clutch rate there, the player's too (the shared table's next u, then its next nu), before the
       field's (plant). */
    if (!g_ai_no_player) {
        float lu = particles_u(), lnu = particles_nu();
        phys_player_launch(lu, lnu);
    }
    for (d = 0; d < want && g_count < g_cap; d++) {
        if (g_wk_gone[d]) continue;
        /* The game's loading screen during a race load: a picture after each car (loadbar.h; nothing otherwise). */
        if (bot_make(d, on_grid, &slot, &place, g_count)) loadbar_vehicle();
    }
    /* Entries past a full field are not drawn: the next Add AI takes the one after the last car. */
    if (d < g_wk_n) g_wk_n = d;
    g_build_lines = 0;
    av_set(&g_veh0);
    apply_talent();
    season_plan_read();
    {
        /* The test log names the season plan found in the event's GDB. */
        int k, j, hits = 0;
        size_t l = strlen(g_note0);
        for (k = 0; k < g_count; k++) {
            for (j = 0; j < g_strat_n; j++) {
                if (strcasecmp(g_strat[j].name, g_bot[k].name) == 0) hits++;
            }
        }
        if (l < sizeof(g_note0))
            snprintf(g_note0 + l, sizeof(g_note0) - l, "; season plan: PitWindow %d, %d strategies, %d for this field", g_pit_window,
                     g_strat_n, hits);
        /* The line adjustment of the load's builds (spec_ai_physics 15): builds, points moved, time (the load's cost). */
        l = strlen(g_note0);
        if (l < sizeof(g_note0))
            snprintf(g_note0 + l, sizeof(g_note0) - l, "; lines: %u builds, %u points moved, %.1f ms", g_ls_builds, g_ls_moved,
                     (double)g_ls_us / 1000.0);
        g_ls_builds = g_ls_moved = 0;
        g_ls_us = 0;
    }
    marks_reset();
    build_free();
    phys_state_load(g_hold);
    occupy_pits();
    /* The session's safety car's model with the field's, under the loading screen (sc_preload), not at its first tick. */
    sc_preload();
    spin_body_keep(sc_model);
    spin_bodies_end();
    if (own_listings) fs_cache_end();
    /* The cars in the game's search grid, in the order their vehicles are loaded: the player's, the field's, the safety
       car (spec_collisions_joueur 25). */
    objects_cars_clear();
    if (!g_ai_no_player) objects_car_enter(AI_GRID_PLAYER);
    for (d = 0; d < g_count; d++) objects_car_enter(AI_GRID_FIELD + d);
    objects_car_enter(AI_GRID_SC);
    ai_plugin_start();
}

/* Add AI (spec_menus_seance_options 2.6): the next opponent of the filter's draw joins the session in its pit's garage.
   The player's car stays the live one. Returns its index, -1 when the field is full or no place is found. */
float g_stamp[GAME_OPPONENTS_MAX]; /* (defined with cross below) */

int ai_add(void) {
    char file[192];
    void *keep;
    int slot = 0, place, made, at = g_count, i;
    /* A full array takes the place of a car booted out (the field counts the cars present, as the game's). */
    for (i = 0; at >= g_cap && i < g_count; i++) {
        if (g_bot[i].booted) at = i;
    }
    if (at >= g_cap || g_wk_n < 0 || !g_bytes || !apps_ai_file(g_wk_n, file, sizeof(file))) return -1;
    wk_room(g_wk_n + 1);
    keep = xmalloc((size_t)g_bytes);
    phys_state_save(keep);
    place = g_slots;
    if (at < g_count) {
        /* The other cars forget what they knew of the car that was there. */
        for (i = 0; i < g_count; i++) memset(&g_bot[i].opp[at], 0, sizeof(g_bot[i].opp[at]));
        g_stamp[at] = 0;
    }
    made = bot_make(g_wk_n, 0, &slot, &place, at);
    if (made) {
        objects_car_leave(AI_GRID_FIELD + at);
        objects_car_enter(AI_GRID_FIELD + at);
        g_wk_n++;
        /* Its talent: the blocks are read again for the field (outside a race, where Add AI is offered, every car runs
           at its target pace). */
        av_set(&g_veh0);
        apply_talent();
        g_bot[at].garage_until = g_ai_clock;
    }
    av_set(&g_veh0);
    phys_state_load(keep);
    free(keep);
    occupy_pits();
    if (made) ai_plugin_add(&g_bot[at]);
    return made ? at : -1;
}

int ai_present_count(void) {
    int i, n = 0;
    for (i = 0; i < g_count; i++) n += !g_bot[i].booted;
    return n;
}

/* Boot: the car leaves the session. It is put back in its garage, out of the order, of the drawing and of every
   contact, and its entry does not come back at the next session. */
void ai_boot(int index) {
    void *keep;
    Bot *b;
    if (index < 0 || index >= g_count || !g_bytes) return;
    b = &g_bot[index];
    if (b->booted) return;
    ai_plugin_boot(b->slot);
    b->booted = 1;
    /* Out of the running order: the ring is made again (the game resets it). */
    g_ro_head = -1;
    b->retired = 2;
    b->done = 1;
    b->grid = 0;
    b->want_pit = b->to_box = 0;
    /* Its vehicle unloaded, it leaves the search grid. */
    objects_car_leave(AI_GRID_FIELD + index);
    if (b->slot >= 1 && b->slot <= g_wk_room) {
        /* The vehicle is unloaded: its pit and garage go back to -1, the spot is free. */
        g_wk_gone[b->slot - 1] = 1;
        g_wk_pit[b->slot - 1] = g_wk_spot[b->slot - 1] = -1;
    }
    if (b->car) {
        keep = xmalloc((size_t)g_bytes);
        phys_state_save(keep);
        phys_state_load(b->car);
        park_home(b, "boot");
        phys_state_save(b->car);
        phys_state_load(keep);
        free(keep);
    } else {
        b->state = ST_GARAGE;
    }
    occupy_pits();
}

int ai_present(int index) {
    return index >= 0 && index < g_count && !g_bot[index].booted;
}

int ai_slot(int index) {
    return index >= 0 && index < g_count ? g_bot[index].slot : -1;
}
const char *ai_bot_name(int index) {
    if (index == -2) return sc_bot()->name;
    return index >= 0 && index < g_count ? g_bot[index].name : "";
}

/* Outside a race a car is finished (status 1) at a crossing that reaches the lap limit or comes at the end's time or
   later (spec_seances 3.3): kept for its results' FinishStatus. The time is the crossing's (the game compares the
   session's end with the crossing's time it is given, the event's on a remote car), not the tick's: a remote car's
   crossing is scored when it arrives, and its machine and every other one must judge it alike. */
void session_done_test(Bot *b, double crossing) {
    if (g_race.race || b->sess_done || g_race.kind == 0) return;
    if ((g_race.laps > 0 && b->laps >= g_race.laps) || (g_race.t_end > 0 && (float)crossing >= g_race.t_end)) b->sess_done = 1;
}

/* The car's scoring status (the vehicle's +0x3D24): 2 retired, 3 disqualified, 1 finished (the flag in a race, the lap
   limit or a crossing after the end outside one), else 0. */
int bot_status(const Bot *b) {
    return b->retired == 2 ? 2 : b->dq ? 3 : (b->finished || b->sess_done) ? 1 : 0;
}

int ai_session_done(int index) {
    return index >= 0 && index < g_count && g_bot[index].sess_done;
}

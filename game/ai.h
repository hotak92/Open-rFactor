/* SPDX-License-Identifier: MPL-2.0 */
/* Copyright (c) 2026 retromodding90 and the Open-rFactor contributors */
/* Other cars. Each Graphics file is its own GEN (one slot per file, the player's mesh when it is
   the same file). Each one rebinds its own DefaultLivery. They follow the AIW dry line and are
   stepped with the player's vehicle solver. */
#pragma once

#include "common.h"

#include <stddef.h>

void ai_reset(void);
/* The track's GDB (its .aiw beside it): the season plan of the event (PitWindow, PitStopStrategies) and the AIW keys
   the AI reads itself. Set before ai_start. */
void ai_set_track_files(const char *gdb_path);
/* player_grid is the player's grid slot. on_grid puts the field on the other slots; otherwise in a garage. Each car
   keeps the garage of its first placement of the weekend (the game's search, spec_nombre_adversaires 3.3: its pit's
   spots 0, 2, 1 as many as share it, then every pit in three rounds; none left: no pit), the player's taken first
   (ai_player_garage). The field is the weekend's: the opponents drawn at its first session, plus Add AI, less Boot. */
void ai_start(int player_grid, int on_grid);
/* A session without the local player's car (the kiosk, [AUTOLAUNCH] QuickRace; the game's player flag at 0): set before
   ai_start; no grid slot, garage or search-grid cell for the player, and the field's count is the AI's alone. */
void ai_set_no_player(int on);
/* ~AI Player Physics (port.h, docs/AI_PLAYER_PHYSICS.md): set before ai_start, 1 when the session's AI cars (the safety
   car excepted) run on the player's physics (phys_full_make at their planting); race.c gives 0 in a network session. */
void ai_set_full_physics(int on);
/* Autocalibrate AI Mode (spec_petits_systemes 2): race.c's hook for what the learning says (what: 1 started, 2 a lap
   off the tolerance (value: the lap's error), 3 deactivated, 4 successful (value: the error), 5 the reply to "status"
   (value: the tolerance), 6 the reply to "finish"; for the test log, 7 the file written and 8 the car's lap); the chat's
   lines given to the cars (status, finish, the reply draws); 1 while the AIW's learning flag is up. */
void ai_set_learn_hook(void (*learn)(int what, float value));
void ai_chat(const char *line);
int ai_learning(void);
/* The last <scene>.ini the learning wrote (in the port's UserData/LearnedAI), "" none: the test log. The learning car's
   steps since its last lap and their mean time, its tolerance and lap error (the "learn:" line; hook's what 7 and 8). */
const char *ai_learn_file(void);
void ai_learn_stats(unsigned *steps, double *us_each, float *tol, float *err);
/* The <scene>.ini files the field's cars read since the last call, the last one's path (test log). */
int ai_learn_read_take(char *path, size_t cap);
/* The player's garage for the weekend: searched at its first placement (group: its VEH's PitGroup, else Team; race and
   grid: a race session and its 0-based grid slot, for PitOrderByQualifying), then kept; searched again while it has
   none. *pit / *spot -1 without (posed on garage 0 of pit 0, stopping at pit 0's stall). 1 when it has one. */
int ai_player_garage(const char *group, int race, int grid, int *pit, int *spot);
/* The multiplayer's garages (spec_multijoueur 8.10): a car's pit and garage spot (index -1 the player's car, else the AI
   index; -1/-1 none), and set from the server's (the car's home and stall with it). 1 known. */
int ai_garage(int index, int *pit, int *spot);
void ai_set_garage(int index, int pit, int spot);
/* The server's race in multiplayer: every car's garage searched again in the slots' order, the player's car first (its
   group and 0-based grid slot), each seeing the others' as they stand. */
void ai_garages_again(const char *player_group, int player_grid);
/* Test log: the player's and each car's pit / garage spot (-1/-1 none), by vehicle slot. */
int ai_garage_line(char *out, size_t cap);
/* A new weekend (track loaded): its field is drawn again at the next ai_start, no qualifying grid. */
void ai_weekend_begin(void);
/* The race grid from the qualifying: grid_of_slot[s] is the 0-based grid slot of vehicle slot s (0 the player, 1 + n
   the AI entries), -1 unknown; n entries. Read by every later ai_start of the weekend. */
void ai_set_grid(const int *grid_of_slot, int n);
/* Add AI: the next opponent of the draw joins the session in its pit's garage; its index, -1 when the field is full. */
int ai_add(void);
/* Boot: the car leaves the session (parked, out of the order and the drawing); its entry stays out of the weekend. */
void ai_boot(int index);
/* 0 for a car taken out by Boot; the cars still in the session. */
int ai_present(int index);
int ai_present_count(void);
/* Vehicle slot of the session (1 + the entry; the player is 0): what the results and their stream name it by. */
int ai_slot(int index);
/* The driver's name of AI car index (-2 the safety car), "" none. */
const char *ai_bot_name(int index);
/* The simulated end of a session (spec_menus_seance_options 2.6), read and written by race.c. */
typedef struct AiSim {
    int laps, status, dnf_why;  /* status: 0 running, 1 took the flag, 2 retired */
    float best, last, finish_t;
    float lap_start;            /* clock its lap in progress began, -1 not on a timed lap */
    float crash, done_laps;     /* talent Crash and CompletedLaps (%) */
    float fuel;                 /* fraction of its tank */
    int wheels_off, mech, booted;
    float skill;                /* talent Speed kept (0..1, 1 without a block) */
    float base;                 /* 1.05 x its vehicle profile's lap, 0 unknown */
    int plan_lap;               /* the lap of its current planned stop */
} AiSim;
/* A car's maximum power over its mass (W/kg) at the last build of its tables, the vehicle's +14332 (index -1 the
   player); 0 when unknown. */
float ai_power_weight(int index);
int ai_sim_get(int index, AiSim *out);
/* Laps, best, flag or retirement set; the car goes back to its garage for the rest of the session. */
void ai_sim_set(int index, const AiSim *s);
/* release is 1 once the session lets them leave the garage or the grid (a race waits for the green).
   pit_open is the pit-exit lamp, read in a race only (outside one the field's garage exit follows the session's phase,
   as no AI function of the game reads the lamp). player_pos is the human player's car while he drives, the pit lane and
   his garage included (AiRace.player_in_pits: he is in the pits); a driver at the monitor is not one. pit_vp is the
   lane's limit Vp in m/s as the game keeps it (race_pit_vp). clock is the session's double (race_clock), which the AI
   reads as the game's, at 53 bits or as its controller's float copy (spec_multicorps 28). */
void ai_update(float dt, int release, float pit_vp, double clock, const float player_pos[3], float player_speed, int pit_open);
/* Race order for the AI form drift: race is 1 in a race session, place[i] is AI i's place
   (1 = leader, 0 = not classified), field the cars in that order, the player included. */
void ai_set_order(int race, const int *place, int count, int field);
/* Race control seen by the AI, pushed by race.c before ai_update. */
typedef struct AiRace {
    int race;          /* 1 in a race session */
    float lights_t0;   /* clock of the first start light; < 0 when no light sequence is running */
    int laps;          /* race length in laps, 0 for a timed race */
    float end_clock;   /* timed race: the first crossing after this clock finishes; < 0 otherwise */
    int checkered;     /* the player has taken the checkered flag */
    int player_grid;   /* the player's grid slot, 0-based; -1 when not starting from the grid */
    int qualifying;    /* 1 in a qualifying session (no line wander) */
    int kind;          /* 0 test, 1-4 practice, 5 qualifying, 6 warmup, 7 race */
    float t_start;     /* clock of the green */
    float t_end;       /* clock the session ends (< 0 open) */
    int non_leader_laps; /* TimedRaceNonLeaderLaps (2 without the key): a car not leading takes a timed race's flag at
                            that crossing after the end (spec_seances 4.3) */
    int player_laps;   /* the player's laps (the leader test of a timed race's end) */
    int flag_rules;    /* Flag Rules: an AI car out of the pits under the exit's red light in a race is disqualified */
    int phase;         /* the session's phase (the steward's): 0 before the start, 1 the reconnaissance's open pit, 2
                          the start's presentation, 3 the formation, 4 the lights, 5 green, 6 the caution, 8 over */
    int form_type;     /* the race's start: 0 standing, 1 formation then standing, 2 rolling */
    int player_status; /* the player's car's scoring status (the vehicle's +0x3D24): 0 running, 1 finished,
                          2 retired, 3 disqualified */
    int player_stop;   /* the player's car's stop state (its pit object's +0x279C, spec_stands 0): 0 none, 1 asked,
                          2 in the lane for its stall, 3 served, 4 done or placed in its garage, until it leaves the lane;
                          its pit's AI cars read it (their queue, spec_stands 3.4 a) */
    float player_fuel; /* the player's car's fuel, litres (the same queue's laps of fuel, spec_stands 3.4 b) */
    int player_in_pits; /* the player's car is in the pits (from the XPITIN line to the XPITOUT line, or placed in its
                           garage or the lane): the AI's pack and the lane's register see the human player there
                           (spec_peloton2 9), its other rules only on the track */
} AiRace;
void ai_set_race(const AiRace *r);
/* 1 once an AI car has finished the race: everyone else takes the flag at their next crossing. */
int ai_checkered(void);
/* Most AI cars a session takes (spec_nombre_adversaires 1): the game's 103, or the port's ~Max Opponents on the console;
   the menus bound the opponents' spinner with it. */
int ai_opponents_max(void);
/* The AI cars the session's tables hold (ai_start makes them for ai_opponents_max); before the first session, what the
   next would take. */
int ai_capacity(void);
/* The entries of the weekend's field so far (opponents drawn, Add AI): the vehicle slots 1 .. ai_entries() (ai_slot). */
int ai_entries(void);
/* The multiplayer's remote cars (spec_multijoueur 11, 12: controller type 2): a car of the field simulated on another
   machine and shown here from its messages, never simulated here. Its pose comes from the remote source (net.c) at
   each tick, at the tick's clock: shown 0 hides it (silent past Extrapolation Time), collide 0 keeps it out of the
   contacts (older than Collision Fade Thresh); its line crossings are its own machine's (net_take_cross). */
typedef struct AiRemote {
    int shown, collide;
    float fade;                         /* a contact's impulse factor, max(0, 1 - age / Collision Fade Thresh) */
    float pos[3], rot[9], vel[3], w[3]; /* world; w the angular velocity */
    float cvel[3], cw[3];               /* the velocities the drawing carries the pose by between ticks (the game's: the
                                           target's; ~MP Smooth Cars: the shown car's own) */
    float susp[4], wheel[4];            /* each hub's height from its modelled place (m), each wheel's spin (rad/s) */
    float steer, throttle, brake, rpm;  /* steer -1..1, rpm rev/min */
    int gear, headlights, in_pits;
    unsigned parts;                     /* present parts (replay.h ReplayCar.parts) */
} AiRemote;
typedef int (*AiRemoteFn)(int index, double clock, AiRemote *out);
/* A crossing of its machine: the line (0 the lap's), its time on the common clock, the time into the lap there (-1
   none: the lap its machine timed at the line). */
typedef int (*AiRemoteCrossFn)(int index, int *line, double *crossing, float *into);
/* A contact's share given to a remote car (world dv, dw: its whole change of velocity; dp its whole share of the depth,
   world m, or 0; the source keeps 75 % of them, spec_contact 8 and 9); by: the car of this machine whose pass found the
   contact (-1 the player's car, -2 the safety car, else its AI index). */
typedef void (*AiRemoteKickFn)(int index, int by, const float dv[3], const float dw[3], const float dp[3]);
void ai_set_remote_source(AiRemoteFn pose, AiRemoteCrossFn cross);
void ai_set_remote_kick(AiRemoteKickFn kick);
/* The multiplayer's safety car (spec_multijoueur 8.9): on a client the server's (on: never driven here, shown from the
   remote source's index -2, its crossings the server's; ai_net_sc its state, NET_SC_* bits: shown, leading, waiting for
   the head, going in, parked); on the server its state for the race control and its crossings (the hook, on the steps'
   thread: the line 0..2 and its time). */
void ai_set_sc_remote(int on);
void ai_net_sc(int bits);
int ai_sc_bits(void);
void ai_set_sc_cross_hook(void (*hook)(int line, double crossing));
/* Test word "formwatch" (ai_formwatch.c): the formation's and the caution's queue watched, its lines given to hook (0
   none: off). */
void ai_set_formwatch(void (*hook)(const char *line));
/* The share of a contact's impulse a remote car cuts (1 - its fade; 0 for every other car). */
float ai_rival_fade_cut(int index);
/* A field car becomes (on) or stops being a remote car; 1 when it is one. */
void ai_set_remote(int index, int on);
int ai_remote(int index);
/* A remote car hidden now (no state younger than Extrapolation Time). */
int ai_remote_hidden(int index);
/* A field car's spark places, rims' radii and engine point from its loaded car (phys_fx_places), for a remote car's
   effects passed from its machine's compact states (vfx_set_places; protocol 15); 0 without its car. */
int ai_fx_places(int index, float places[25][3], float rim_r[4], float engine_at[3]);
/* A field car's top speed by its vehicle's gearing with the AI's setup (m/s: phys_top_speed of its template, the
   AI's own reference), for the server's checks of a remote car (netcheat.h); 0 without its own vehicle. */
float ai_top_speed(int index);
/* Step 5 (the port's: the server's migration, a departed driver's car the AI holds): a remote car driven by this
   machine's AI from now, from the state its latest messages gave it (its pose, velocities and lane; its wheels rolling,
   the gear it showed, phys_ai_resume_moving), in (may be 0) the inner state its machine last sent. 1 done. */
struct PhysInner;
int ai_take_remote(int index, const struct PhysInner *in);
/* A field car's inner state (fuel, tyres' wear, damage, engine life: its AI body's) and its gear, for the server's
   backup. */
int ai_net_inner_get(int index, struct PhysInner *out);
int ai_net_gear(int index);
/* A returning driver's laps given back to his remote car (spec_multijoueur 8.8). */
void ai_remote_laps(int index, int laps);
/* A car's scoring as a driver swap hands it over (spec_multijoueur 6.2: the game's class 5 subtype 4, the car's scoring
   record, follows the swap's state): its laps, its lap open and that lap's start (the crossing's time, the session's
   clock), the lap's sector times so far, its best lap and that lap's sectors, its last lap, the race's mark of the line
   (1 past sector 1 since the green, 2 past the line). Read from a field car or given to one (the machine that shows it
   after the swap, the game's same vehicle there). */
typedef struct AiNetScore {
    int laps, lap_open, s1;
    float lap_start, split[2], best, best_split[2], last;
} AiNetScore;
int ai_net_score_get(int index, AiNetScore *o);
void ai_net_score_set(int index, const AiNetScore *s);
/* Delay Vehicle Graphics (spec_multijoueur 2): a remote car shown with the temporary vehicle's model (body; 0 its own
   again); ai_body gives it to the drawing, the effects, the sounds and the crews meanwhile. ai_temp_bodies_off gives
   every car its own again and returns how many changed. */
void ai_net_temp_body(int index, int body);
int ai_temp_bodies_off(void);
/* A remote car's finish status from its own machine (1 the flag at finish_t, 2 retired for why, 3 disqualified;
   spec_multijoueur 12: the machine that drives a car decides its flag and its retirement). */
void ai_remote_status(int index, int status, int why, float finish_t);
/* Laps added to or taken from a field car by the server's administrator (/changelaps, -10..10). */
void ai_change_laps(int index, int delta);
/* A field car's place on the session's grid (1-based, 0 none) and that place set (the server's Edit Grid, /editgrid). */
int ai_grid_number(int index);
void ai_set_grid_number(int index, int gnum);
/* The AI path where a remote car is predicted (Path Prediction, spec_multijoueur 11.2): from waypoint *hint (else the
   nearest; set to the waypoint found), the path's velocity at pos (its direction times the reference profile's speed,
   between the waypoint's and the next one's) and its normal (wp_normal); 0 without a path or a reference profile. */
int ai_path_at(const float pos[3], int *hint, float vel[3], float up[3]);
/* A car of the field shown here (a remote car while it is not hidden: its sounds), its pose and velocity. */
int ai_shown(int index, float pos[3], float rot[9], float vel[3]);
/* A contact impulse the player's car gave AI car index (world N s at a world point). */
void ai_push_impulse(int index, const float imp[3], const float pt[3]);
int ai_count(void);
/* Port tool: the "prof ai:" line, the AI tick's parts per frame since the last call (means over frames). */
void ai_prof_line(char *out, size_t cap, int frames);
/* Laps added to the race to avoid finishing under caution: the AI's remaining planned stops move with them. */
void ai_add_laps(int n);
/* Race finish status of an AI car: 0 running, 1 took the flag, 2 retired, 3 disqualified. */
int ai_finish_status(int index);
/* An AI car in the pit lane (garage, stall, a lane point). */
int ai_in_lane(int index);
/* An AI car's rain light forced in the pit lane (engine with SpeedLimiter, spec_phares 3.4). */
int ai_rain_forced(int index);
/* Test words "pitstrat=" and "pitwindow=" (autotest.txt): a strategy line "Name=N - lap,lap" ('_' for a space) and a
   PitWindow added to the event's season plan. */
void ai_test_season_plan(const char *strat, int window);
/* Outside a race, an AI car finished at the lap limit or the end's time (its results' "Finished Normally"). */
int ai_session_done(int index);
/* Race time at its flag (0 before) and retirement reason (0 none, 1 engine, 6 accident, 9 fuel) of an AI car. */
void ai_result(int index, float *finish_t, int *dnf_why);
/* Toggle AI Control (spec_controle_ia): the player's car driven by the AI controller (the bot of vehicle slot 0, run
   after the safety car and before the field; its car the player's AI copy, phys_player_to_ai).
   ai_player_take: the switch to the AI (spec 3.1): with reset (the command), the AI's reset by the
   session's phase and where the car stands (servicing: the player's service at the stall is under way), the line 8;
   without (the type alone, AI Controls Driver, the finish, the classification), the placement's state 0
   becomes the race's 6 where the car stands; the transition at its first tick. 0 when it cannot.
   ai_player_give: the switch back (spec 3.2): the full model posed in motion (phys_player_from_ai); limiter: the AI's
   limiter as it hands over; service_left: the time left of its service at the stall (0 none), the brakes held by the
   player's side. ai_player_driven: 1 while the AI drives. ai_player_session: a new session (the bot made again).
   The drawing's pose between ticks, the AI's commands of its last tick, the player's laps (the pit decision 2 s after
   the line), the player's pit menu (fuel to, tyre wheels, repair level) for its stops, its stops and retirement.
   pit_state: the player's pit object's state (0 none, 1 asked, 2 in the lane for the stall, 3 the service, 4 done);
   approach: the car's AI approach flag (0x57A0: set by the lane's entry line whoever drives, its event 4;
   cleared by its exit line and the placements); svc: the player's service under way at the stall (pit_state 3), else
   0. The reset finds the car's point R within 1.75 m of its stall with the stop under way (the state
   neither 0 nor 4): the AI holds the car there (the game's state 2) and, with svc, the service goes on as it began
   (ai_player_serving); elsewhere in the lane, racing, with the flag and the stop asked or coming in, it goes on to its
   stall and is served there (its state 9 with the flag). */
typedef struct AiPlayerService {
    float t0, until;               /* the service's start and its release (the crew's minimum stop in) */
    int lines;                     /* the tyre lines it applied (the jacks' law; ai.c tire_menu's bits) */
    int mask;                      /* the wheels changed (LF RF LR RR) */
    float tyres;                   /* the jacks' time from t0 (the tyres' part, its draw and the preparation) */
    float hold[4], down0[4];       /* ~Pit Crew Sets The Minimum Stop: each wheel's jacks held up until, the law's drop */
    float jack_delay;              /* and the law's start delayed by (the tyres after the fuel) */
    int lifted[4];                 /* the law lifts that wheel */
    int one_lift;                  /* the whole car lifted as one (an air-jack crew: AiStopTimes.one_lift) */
    int flow;                      /* the fuel flows */
    float from, to, flow_t0;       /* the tank at the start, the target, the flow's start */
    int repair;                    /* the repair's level (0 none) */
} AiPlayerService;
int ai_player_take(int pit_state, int approach, const AiPlayerService *svc, double clock, int reset);
/* The AI holds the player's car at its stall for the player's service it took over (ai_player_take's svc): its jacks
   and its fuel's flow go on in the AI's car, the release is the service's; race.c's pit object ends the service. */
int ai_player_serving(void);
/* The getting in of the player's car while the AI drives it: its starter armed. */
void ai_player_starter(void);
/* A race's start (the phase's placing) with the AI driving the player's car: the car put as the AI's onto its grid
   slot, engine running, waiting for the green. 0 when the AI does not drive it or it has no slot. */
int ai_player_to_slot(void);
int ai_player_give(int *limiter, float *service_left);
int ai_player_driven(void);
void ai_player_session(void);
void ai_player_pose(float pos[3], float rot[9]);
float ai_player_steer_input(void);
float ai_player_brake(void);
float ai_player_throttle(void);
void ai_player_lap(int laps, float clock);
void ai_player_pit_plan(float fuel_to, int mask, int repair);
int ai_player_stops(void);
/* The AI's stop of the player's car, for its pit object (race.c: the crew, the stop's information; the game's
   pitcrew.cpp runs it whatever the car's type): asked (the AI's request, up until the stall), stop (served at its
   stall), the service's start and end clocks, the fuel's flow (on, tank at the start, target, its start clock and
   FuelTime[0]), the fuel's, tyres' and repair's times (0 not done) and their concurrent shares. 0 when the AI does not
   drive the car. */
typedef struct AiPlayerStop {
    int asked, stop, flow;
    float t0, until, from, to, flow_t0, rate;
    float be, bp, bd, fuel_conc, tire_conc, dmg_conc;
    int repair; /* the service's repair (0 none, 1 the body, 2 all), from its start */
} AiPlayerStop;
int ai_player_stop_view(AiPlayerStop *s);
/* The animated pit crew (a port feature): each wheel's jacks of the AI's service of the player's car (lift full, drop;
   down <= up for a tyre not changed), the minimum stop's holds in (AiStopTimes). 0 when the AI is not serving the car. */
int ai_player_crew_jacks(float up[4], float down[4]);
/* The port's animated pit crews (crew.h; not the game's): a stop as begin_stop times it, given to the hook at the
   service's start so that ~Pit Crew Sets The Minimum Stop (port.h) can make it wait for its crew's gestures: a later
   release, each wheel's jacks held up longer, the fuel's flow started later (its length kept). No hook, or the hook
   leaving the times: the game's. Called in the AI's tick, the car loaded. */
typedef struct AiStopTimes {
    int index;               /* the AI car (0 .. ai_count() - 1), -1 the player's car under the AI */
    float t0, until;         /* the service's start and release */
    float up[4], down[4];    /* each wheel's lifted window (LF RF LR RR); down <= up: its tyre not changed; out: moved
                                later by lift_delay */
    int lifted[4];           /* the jacks' law lifts that wheel (only such a wheel is held up) */
    float flow_t0, flow_end; /* the fuel's flow; flow_end <= flow_t0: none */
    float call, app;         /* its crew's call and the car's approach (AiCrewStop), < 0 none */
    float stall[3], stall_yaw, home[3];
    int repair;              /* the service's repair (the DAMAGE line: 1 the body, 2 with the suspension), its time */
    float repair_t;
    unsigned parts;          /* the car's pieces knocked off before the service put them back (PHYS_GONE_* bits) */
    float hold[4];           /* out: each wheel's jacks up until (0 or <= down: the law's) */
    float lift_delay;        /* out: the jacks' law started that much later (crew.h CrewStop) */
    int one_lift;            /* out: an air-jack crew's stop (crew.h CrewStop): the whole car lifted as one */
} AiStopTimes;

/* An air-jack crew's stop (CrewStop.one_lift: the GT set's man plugs a lance into the car's back): the whole car goes
   up as the first wheel the jacks' law lifts goes up, stays up while any wheel is held up, and comes down at once with
   the last one; each wheel's lift is the highest of the four. */
static inline void jacks_one_lift(float lift[4]) {
    float m = lift[0];
    int w;
    for (w = 1; w < 4; w++) {
        if (lift[w] > m) m = lift[w];
    }
    for (w = 0; w < 4; w++) lift[w] = m;
}

/* The same for the lifted windows of the wheels whose tyres are changed (down > up; the others kept): each one from
   the first of them up to the last of them down. */
static inline void jacks_one_window(float up[4], float down[4]) {
    float u = 1e9f, d = -1e9f;
    int w;
    for (w = 0; w < 4; w++) {
        if (!(down[w] > up[w])) continue;
        if (up[w] < u) u = up[w];
        if (down[w] > d) d = down[w];
    }
    for (w = 0; w < 4; w++) {
        if (!(down[w] > up[w])) continue;
        up[w] = u;
        down[w] = d;
    }
}
typedef void (*AiStopHook)(AiStopTimes *t);
void ai_stop_hook(AiStopHook fn);
/* An AI car's stop as its own animated crew reads it (~AI Pit Crews, race_capture.c capture_crew). 0 past the field. */
typedef struct AiCrewStop {
    int heading;             /* in the lane for its stall, not served yet (the crew's state 2) */
    int stop;                /* served at its stall (state 3) */
    float call, app;         /* its crew's call (the lane's entry for its stall) and the car's approach (its point R within
                                30 m of its stall's mark), sim clock; call < 0: no crew called (none, or the stop over) */
    float t0, until;         /* its last service's start and release (t0 >= call: this stop's) */
    float up[4], down[4];    /* that service's windows, the minimum stop's holds in */
    float flow_t0, flow_end; /* its fuel's flow; flow_end <= flow_t0: none */
    int plan;                /* the tyres its stop changes (bit per wheel): the service's, or before it its plan */
    int stopgo;              /* a stop/go penalty served alone (the lollipop man only): a remote car's, from its machine */
    int repair;              /* its repair (1 the body, 2 with the suspension): the service's, or before it its plan;
                                0 a remote car's */
    float repair_t, susp;    /* that service's repair time and the suspension's share of it (the damage's severity) */
    float stall[3], stall_yaw, home[3], home_yaw;
    float wheel[4][3];       /* its physics' wheel centres from its point R, car axes (x left, z back) */
    float front_z;           /* its model's front (its point R's place) */
    int body;
    char veh_file[192];
} AiCrewStop;
int ai_crew_stop(int index, AiCrewStop *s);
/* A remote car's stop as its own machine serves it (net.c, protocol 15: NET_EV_STOP): its state, call, approach, service
   times, jacks, fuel's flow, tyres and stop/go; its stall, garage and wheels stay this machine's (ai_crew_stop). call < 0:
   no stop. */
void ai_remote_stop(int index, const AiCrewStop *s);
/* 1 once (then 0) when the AI has put the player's car in its garage at the end of a stop with the car's scoring status
   not 0: race.c gives the car back to the player there. */
int ai_player_home(void);
int ai_player_retired(int *why);
int ai_player_debug_line(char *out, size_t cap);
/* What the monitor shows of an AI car: engine, pedals, gauges, laps. */
typedef struct AiDash {
    float rpm, throttle, brake, speed, fuel, steer;
    int gear, laps, pit;
    float lap_start, last_lap; /* clock the lap began (< 0 before the first line), last lap time */
    float water_c, oil_c, oil_kpa, fuel_kpa; /* filled for the car set with ai_set_watch */
    float idle_rpm, rev_limit, downshift_delay, mass; /* its vehicle's (sound on the monitor) */
    float up_rpm, rev_logic;     /* its vehicle's upshift point and RevLimitLogic (the HUD's gear colour, the RPM LEDs) */
    char veh_file[PATH_CAP];
} AiDash;
int ai_dash(int index, AiDash *d);
/* A car's upgrade levels as the upgrade code (8 bytes, phys_def_upgrade_code: its vehicle definition's, its
   AIUpgradeClass then the track's configuration, or a replay's code): what a replay's entry records. 0 past the field. */
int ai_upgrade_code(int index, unsigned char *code);
/* The multiplayer's penalty mass (/setmass, spec_multijoueur 4.3) of a field car, kg 0..255 (phys_set_ballast on its
   car; the player's state kept). Main thread. */
void ai_set_ballast(int index, float kg);
/* A remote car's driver at the wheel after a multiplayer hot swap (its name for the monitor and the labels). */
void ai_net_driver(int index, const char *name);
/* The same on the AI's copy of the player's car (while the AI drives it). */
void ai_player_ballast(float kg);
float ai_ballast(int index);
/* A replayed car's own upgrade code, its replay entry's (8 bytes); 0 for a car that has none (a live session). */
int ai_replay_upgrade_code(int index, unsigned char *code);
/* A car's caution status: 10 in the queue, 9 green given and line not crossed yet, 0 racing. */
int ai_caution_status(int index);
/* The car the monitor shows (-1 none): its gauges are read at each step. */
void ai_set_watch(int index);
/* g7: the mean of a car's two wake samples (world, m/s), -1 the player's (the cockpit's vibration, spec_retros_cockpit 6). */
void ai_wake_mean(int index, float out[3]);
/* What an AI car's sounds read (spec_son 4), as its last tick left it: the engine (rpm, the throttle it applies, its
   idle and limit), the gear, the gearbox's output speed (rpm), the engine's torque (Nm, 0 in neutral), the driven
   wheels' share of the top speed; present: out of its garage. 0 past the field. */
typedef struct AiSound {
    int present, gear;
    float rpm, throttle, idle_rpm, rev_limit;
    float shaft_rpm, torque, speed_frac;
    const char *veh_file;
    /* The strongest record of its collision passes since the last call (the hit's sound, spec_contact 16.10): its size
       (N s, 0 none), what it hit (TERRAIN_SOUND_*) and its point in the car's axes. Taken by the call. */
    float hit_j, hit_pt[3];
    int hit_surface;
    /* The body scraping its last collision pass left (sound 39, spec_son 13.2): volume 0..1 (0 none), pitch, point in
       the car's axes. */
    float scrape, scrape_pitch, scrape_pt[3];
} AiSound;
int ai_sound(int index, AiSound *o);
/* The tyre sounds' inputs of the car the monitor shows (spec_son 3.1), as its last 40 Hz tick left its wheels: the AI
   tyre's grip fraction g, peak force Fmax (N, 0 in the air), sliding speed (m/s) and the rolling and skid sounds of the
   TDF block under each wheel (0 none). 0 when index is not that car or it has not ticked since it was chosen. */
int ai_tyre_sound(int index, float g[4], float fmax[4], float vc[4], int roll[4], int skid[4]);
/* What the force feedback reads of the car the monitor (or the camera while driving) shows, as its last 40 Hz tick left
   its wheels (phys_ffb_wheels): rotation, the front wheels' contact, the ground class under each. 0 when index is not
   that car or it has not ticked since it was chosen. */
int ai_ffb_wheels(int index, float omega[4], int contact[2], int surface[4]);
/* One line of AI state for the emulator test log. */
int ai_debug_line(int index, char *out, size_t cap);
/* The weather of the AI for the test log (spec_meteo 6): k of the wet line, waypoint 0's dry, wet and line latitudes,
   the pass in progress, each car's compound. */
int ai_weather_line(char *out, size_t cap);
/* Emulator test only: every AI car's tyres worn to tread w (0..1); AI car index hit as by an aerodynamic impact of
   size a (0..1). */
void ai_test_tyres(float w);
/* Test word "aipit": every AI car on the track asks for a stop now. */
void ai_test_pit(void);
/* Test word "mppit=T" (net.c): car index (-1 the player's, driven by the AI) asks for a stop now if it is on the track;
   1 when it did. A remote car is its own machine's: never here. */
int ai_test_pit_car(int index);
/* Test word "lanefollow=B,G[,E]" (main.c): the lane seen from a place (the human player's driving script): the lane
   distance to the human player's stall's lane point, the lane's line point look metres on, his PitPos and its latitude
   off the lane's line; wp -1 off the pit branch. The trigger: when an AI car going to a stall past the human's is G
   metres behind the point of the pit branch B metres before his stall's lane point (along the branch, or along the lap
   while it is on the track), that point and the branch's heading there, and the car. The journal of the AI cars behind
   him in the lane ("lanefollow:" lines, every tick). */
typedef struct AiLaneProbe {
    float to_stall, aim[3], stall[3], stall_lat;
    int wp;
} AiLaneProbe;
int ai_test_lane_probe(const float place[3], float look, AiLaneProbe *p);
int ai_test_lane_trigger(float back, float gap, float pos[3], float *yaw, int *who);
void ai_test_lane_watch(int on);
void ai_test_hit(int index, float a);
/* Test only: AI car index takes a contact record's damage of j N s at its nose (its pieces may come off). */
/* dir: the push, car space (0: backward, as a hit at the nose) */
void ai_test_part(int index, float j, const float at[3], const float dir[3]);
/* The vehicles of the field (one line each, autotest log); 0 past the last. */
int ai_vehicle_line(int v, char *out, size_t cap);
/* The pose the steps read between ticks (the port's carry by the last tick's move). */
void ai_pose(int index, float pos[3], float rot[9]);
/* A car's place at that pose: its 40 Hz object's position (its CG), what the readers of a car's place take (lap
   distances, flags, steward); index -1 the player's car while the AI drives it. */
void ai_point(int index, float out[3]);
/* The pose drawn (the game's frame update of the vehicles): the state of its last tick carried to the frame's game
   clock by its velocity and spin (ai_pose_carry): AI car index, the safety car (0 when not shown), the player's car
   while the AI drives it. lead: the frame's game clock past the end of the steps the state comes from (main.c, the time
   not yet stepped). Display only: nothing of the simulation reads them. */
void ai_pose_shown(int index, float pos[3], float rot[9]);
int ai_sc_pose_shown(float pos[3], float rot[9]);
void ai_player_pose_shown(float pos[3], float rot[9]);
/* Test word "camlog" (race.c): a car's state of its last tick (index -1: the player's car while the AI drives it), its
   spin carried to the drawing (show_w) and the time since that tick; 0 when there is none. Reads only. */
int ai_tick_state(int index, float rot[9], float w[3], float *since);
void ai_set_display_lead(float lead);
/* Test word "walkcheck": every braking walk taken from ahead is walked again on the steps' thread and compared ("prof ai:"). */
void ai_test_walkcheck(int on);
/* Test word "lanelog": the "lane:" lines of the pit lane's entry and contacts (journal only). */
void ai_test_lanelog(int on);
/* Test word "exitpush=D" (port tool, outside a race): a car waiting in its garage leaves it at once, without the game's
   traffic test, when a car coming down the lane is D to D + 2 m behind its stall: the contact at a garage's exit. 0 off. */
void ai_test_exitpush(float gap);
/* Test word "drylog" (port tool, ~Dry Line): the wetness each wheel of the first AI cars reads, once a second ("dry:"). */
void ai_test_drylog(int on);
/* Test word "aifuelat=T,L" ("aifuelat=T,L,mates": only the AI cars of the player's pit): at the session's clock T every
   such AI car's tank set to L litres, once a session; the autotest text is given, 0 none. */
void ai_test_fuel_at(const char *text);
/* Test word "mechlog": the "mech:" lines, each change of a car's mechanical state with its cause (journal only). */
void ai_test_mechlog(int on);
/* Test word "telem" (port tool): while the AI drives the player's car, its telemetry of each AI tick in
   UserData/LOG/rfvita_telem_NNN.csv, as the game's recorder writes it (PORTING "The port's telemetry"); the names of
   the rows' vehicle and track columns (the VEH's Description, the GDB's TrackName). */
void ai_test_telem(int on);
void ai_telem_names(const char *veh, const char *track);
/* A pose carried dt seconds on: origin + v dt, the axes turned exactly by w dt (world spin), dt held to [-1, 1] s. */
void ai_pose_carry(const float pos[3], const float rot[9], const float v[3], const float w[3], float dt, float out_pos[3],
                   float out_rot[9]);
/* progress: the lap distance cut on the timing line (spec_classement 1.2): the AIW's wp_score and the projection, moved
   by L with the timing sector, negative on a slot before the line. */
void ai_timing(int index, int *laps, float *best, float *progress, float *speed);
/* Where a car stands for the order and the gaps (spec_classement). */
typedef struct AiScore {
    int tsec;   /* timing sector: 0 past the line, 1 past sector 1, 2 past sector 2 */
    int mark;   /* lap open: 0 not yet (race), 1 past sector 1, 2 past the line; 1 outside a race */
    float dist; /* lap distance cut on the line (as ai_timing's progress) */
    float hold; /* scoring distance: held at L or 0 where the timing and AIW sectors differ */
    int grid;   /* grid slot, 1-based (0 none) */
} AiScore;
int ai_score(int index, AiScore *o);
/* The same for the safety car while it is shown (0 when not). */
int ai_sc_score(AiScore *o);
/* The same for the player's car at pos (timing sector and mark kept by the AI ticks). */
int ai_player_score(const float pos[3], AiScore *o);
/* A standing start's lights are set: every car's timing sector to 0 and its lap-open mark to 2. */
void ai_lights(void);
/* A race's formation or lights begin (the placings of the phases 3 and 4): every car's engine of the AI's type started
   at once, under its idle at its idle. */
void ai_engines_start(void);
/* The player's car while it is driven, pit lane included (NULL when not): its timing sector follows the trigger lines
   its collision passes met (met: TRIGGER_* bits, phys_trigger_take or ai_player_trig_take), its lap distance is
   measured at its place (race.c's player_place). */
void ai_player_timing(const float pos[3], const float place[3], int met);
/* The trigger lines the AI's passes of the player's car met since the last call (then cleared); cross (an array of
   TRIGGER_N, by TRIGGER_* bit k): the time of each one's first crossing, its tick's clock less the part of the tick
   before the line. */
int ai_player_trig_take(double *cross);
/* The splits of the car's best lap: [0] the lap, [1] sector 1, [2] sector 2 (cumulative), 0 if none (HUD). */
void ai_best_splits(int index, float out[3]);
/* This lap's sector 1 and 2 times (cumulative, 0 until crossed) and the best lap before the last one beat it (0 none):
   the cockpit's LCD of a watched AI car (spec_lcd_tableau 4.1). */
void ai_lap_splits(int index, float now[2], float *prev_best);
/* Laps per litre of the player's setup estimate (spec_stands 3.1), 0 unknown. */
float ai_player_fuel_k(void);
void ai_driver(int index, char *name, size_t ncap, char *team, size_t tcap, char *cls, size_t ccap);
/* Folder of the .veh and its DefaultLivery. Empty when this bot has no skin of its own. */
void ai_livery(int index, char *dir, size_t dcap, char *livery, size_t lcap);
/* The car's pit (its stand, 0..51) and its 0-based place on the race grid (the player's slot left out). */
int ai_pit_info(int index, int *pit, int *place);
/* GEN slot for this car. 0 is the player's mesh. */
int ai_body(int index);
/* The car's own GEN slot, whatever it is drawn with (a remote car shown with the temporary vehicle meanwhile, Delay
   Vehicle Graphics): its wheels for its effects and skids (race.c). */
int ai_own_body(int index);
/* The HDV's [GENERAL] Rules of a car's vehicle (0 none, 1 the stock car rules: spec_garage_moniteur 3.6), read with its
   vehicle: AI car index, -1 the player's vehicle, -2 the safety car's (0 before it is set up). Fixed through the session
   (the animated crew's stock cars). */
int ai_vehicle_rules(int index);
/* The .veh of AI car index (-2 the safety car, once set up), "" none. */
const char *ai_vehicle_file(int index);
/* The Classes line of a .veh file (the class its fixed setup is kept under in FavoriteAndFixedSetups.gal), "" none. */
void ai_veh_classes(const char *veh, char *out, size_t cap);
/* The pieces knocked off AI car index, the safety car (physics.h PHYS_GONE_* bits); the safety car's body (-1 none). */
unsigned ai_parts_gone(int index);
unsigned ai_sc_parts_gone(void);
int ai_sc_body(void);
/* Pose and world velocity of a car that is not sitting in its garage. 0 for a garage car. */
int ai_rival(int index, float pos[3], float rot[9], float vel[3]);
/* The AI car's own feeler box and CG (car space) for car contacts; 0 when unknown. */
int ai_rival_box(int index, float lo[3], float hi[3], float cg[3]);
/* The driver has left the car: an AI car that finished a race and has stood still 15 s (the game then hides the car's
   driver). For the drawing; the port draws no driver apart yet. */
int ai_driver_out(int index);
/* 1 when the AI car is parked within 2 m of its garage spot. */
int ai_in_garage(int index);
/* Front steer, radians, from the solver. */
float ai_steer(int index);
/* Steering command of the last AI tick, -1 left .. 1 right (what turns its steering wheel). */
float ai_steer_input(int index);
/* Brake pedal 0..1 from the last step. Brake lights use this, not the player's pedal. */
float ai_brake(int index);
/* Suspension and steer of all four wheels at the car's last tick, same layout as phys_wheels; index -1: the safety car
   (a vehicle of the AI's physics as the others, its wheels drawn the same way: spec_safetycar 3.3.2). */
void ai_wheels(int index, float steer[4], float roll[4], float offset[4][3]);
/* Each wheel's spin (rad/s) and the image of its TREAD materials at the car's last tick (spec_objets_etat 2, 3): the
   car's on the four wheels, each wheel's own with ~Tread Per Wheel (port.h); index -1: the safety car. */
void ai_wheel_spin(int index, float spin[4], int tread[4]);
/* Its discs' temperatures (each wheel its axle's, deg C) at its last tick, for their glow (spec_objets_etat 7); -1: the
   safety car. */
void ai_disc_temps(int index, float t[4]);
/* Formation lap. type 1: formation then standing start, 2: rolling start. vf the formation speed and vp the
   pit lane limit (m/s), rolling_loc RollingStartLoc, player_grid the player's 0-based slot (-1 none). */
void ai_form_begin(int type, float vf, float vp, int rolling_loc, int player_grid, double clock);
/* The race's loading: the two files of a formation (type 1) or a rolling start (2) with every car of the field, in its
   garage too, before the formation (the reconnaissance's states 17 and 25 of the player's car under the AI read them);
   vf, vp and player_grid as for ai_form_begin. Nothing for type 0. */
void ai_files_load(int type, float vf, float vp, int player_grid);
/* ArcadeSupport of the PLR for the session (spec_petits_systemes 1): not 0, a rolling start's files get no upkeep. */
void ai_set_arcade(int on);
/* AI cars counted for the lights after a formation: all, not lined up, and not lined up while moving. */
void ai_form_alignment(int *cars, int *misaligned, int *moving);
/* The lights launch: AI cars not lined up go onto their slot. */
void ai_form_teleport(void);
/* The rolling start's skip (spec_formation 3.8): every car on the [TELEPORT] of its grid number - 1 (held to the field
   of `field` cars), at v m/s; the player's car when the AI drives it, else its pose in pl_pos / pl_yaw (all 0 none).
   0 without [TELEPORT] 0: nothing done. */
int ai_form_skip(float v, int field, double clock, float pl_pos[3], float *pl_yaw);
/* The relocations' journal (port tool): a car moved at once during a session; who -1 the player, -2 the safety car,
   else the AI index; why a short word; detail what decided it (may be 0). One "reloc:" line each, taken by
   ai_reloc_take (race_simlog_take writes them to log.txt). Steps' thread only. */
void ai_reloc_note(int who, const char *why, const float from[3], const float to[3], const char *detail);
void ai_reloc_take(void (*emit)(const char *line));
/* Vehicle Removal's test of the place (spec_replacements 3): 1 when a car whose CG is at cg stands within 7 m beyond
   the road's edge, or on a side walled at the edge (collision width not wider than the road). */
int ai_removal_near_track(const float cg[3]);
/* Rolling start: 1 once the green can be given (it falls 1 s later). */
int ai_rolling_ready(double clock);
/* The safety car while it is shown (leading, in the lane or parked at its place): pose (between two ticks the
   pose carries on like the AI cars'), wheel turn, front wheel steer (rad), body, paint. */
int ai_safety_car(float pos[3], float rot[9], float *roll, float *steer, int *body, char *dir, size_t dcap, char *livery, size_t lcap);
/* The safety car's reference point (the point the game puts on a place: on its CG's axis at the front of its body,
   spec_placement 3.3) and its place ([AUX] 1); 0 when it is not shown, place 0 without an [AUX] 1. */
int ai_safety_car_place(float ref[3], float place[3]);
/* The safety car as a car the player can hit (Safety Car Collidable): immovable (fixed), id -2. 0 when not solid. */
struct PhysRival;
int ai_sc_rival(struct PhysRival *r);
/* The safety car while it is shown (the vehicle labels: its name whatever Safety Car Collidable): its pose and its box's
   top. 0 when it is not shown. */
int ai_sc_label(float pos[3], float rot[9], float *top);
/* The cars' keys in the game's search grid (objects.c; spec_collisions_joueur 25): the player's car (driven by the
   player or by the AI), the safety car, then AI car i at AI_GRID_FIELD + i. */
#define AI_GRID_PLAYER 0
#define AI_GRID_SC 1
#define AI_GRID_FIELD 2

/* Full-course yellow, run by race.c's steward and pushed before ai_update. state: 0 none, 1 pending (the
   cars race to the line), 2 pits closed, 3 pits open to the lead lap, 4 pits open, 5 last lap (the safety car
   goes in), 6 restart (green waved, the field keeps its file to the line). */
typedef struct AiYellow {
    int state;
    int pits_closed;  /* no new pit request; a car not yet in the lane gives it up */
    int freeze;       /* FreezeOrder: no passing while the caution is pending */
    int double_file;  /* split the queue in two files at state 5 */
    float vf, vp;     /* FormationSpeedKPH and the race pit limit, m/s as the game keeps them (game_kph_ms) */
    int player_laps;  /* the player's laps (the queue fills in the order of the race) */
    int player_out;   /* the player's finish status is not 0: its crossings no longer count (no queue) */
} AiYellow;
void ai_set_yellow(const AiYellow *y);
/* What the steward reads back. Entities: AI index, -2 the safety car, -1 none. */
typedef struct AiYellowInfo {
    int queued;          /* cars in the queue */
    int leader_in;       /* the race leader has taken the yellow (crossed the line into the queue) */
    int leader_laps;     /* line crossings of the race leader since the caution */
    int head_laps;       /* line crossings of the first car of the queue since the caution */
    int sc_on, sc_shown, sc_parked, sc_in_lane;
    int sc_laps;         /* the safety car's crossings of the line from sector 2 since the caution came out */
    int sc_at_ref;       /* it is passing X - 100 m (X the pit entry): the pits' reference of states 2 and 3 */
    int sc_ref_extra;    /* 1 when it was within the window before that reference at release / state 2: a lap more */
    int ready;           /* state 5: the safety car is in and the head of the queue at the restart point */
    int restart_crossed; /* state 6: the car that led the queue has crossed the line */
    int player_in, player_follow, player_rank, player_file; /* the player's place in the queue */
    int player_status;   /* 0 racing, 10 queued, 9 green given, line not crossed */
    int passes;          /* cars the player passed before the line since the last call: 1 on the +lateral side, 2 the other */
} AiYellowInfo;
void ai_yellow_info(AiYellowInfo *out);
/* The same without taking the passes (test log). */
void ai_yellow_info_peek(AiYellowInfo *out);
/* One line of the safety car's state for the emulator test log. */
int ai_lead_debug(char *out, size_t cap);
/* Closed-pit "longest line" penalty: the player to the tail of the queue. */
void ai_yellow_to_tail(void);
/* The steward's view of a car: where it is, its speed along the track and the line's speed there. */
typedef struct AiIncident {
    int where;       /* 0 off the course (garage, stall, finished), 1 main loop, 2 pit lane */
    float v_along;   /* speed along the track, m/s */
    float v_wp;      /* profile speed of the line at that waypoint, m/s */
    float heading;   /* |angle| between the nose and the track, rad */
    float lap_dist;  /* metres along the lap (wp_score and the projection, in [0, L)) */
    float back_v;    /* speed toward the car's own rear, m/s (spinning or reversing) */
    int off_road;    /* more than 2 m past the road edge of the waypoint */
    int crippled;    /* upside down or on its side, engine under 10 rad/s, or a wheel gone */
    int retired;     /* out of the race (DNF): not judged */
} AiIncident;
int ai_incident(int index, AiIncident *out);
/* The same for any pose (the player's car). */
int ai_incident_at(const float pos[3], const float rot[9], const float vel[3], AiIncident *out);
/* The blue flag's look at the field for the player (spec_penalites 3.4, race_results.c holds the rest): the player's
   car (pos, |v|, the length of its box), its race order (place, laps, timing sector) or its lap-open mark, the radius
   R, tau, the flag shown at the last pass, the reference profile's speed at its point and one hysteresis bit per AI
   car. Returns the nearest AI car showing the flag, -1 none. */
typedef struct AiBlue {
    float pos[3], speed, len;
    int race, place, laps, tsec, mark;
    float radius, tau, v_prof;
    int shown;
    unsigned char *bits;
} AiBlue;
int ai_blue_flag(const AiBlue *in);
/* The player's car on the AIW for the steward (spec_penalites 3.2, 3.3). */
typedef struct AiTrackHere {
    int wp, branch, sector;   /* its waypoint (-1 none), branch (0 the lap) and AIW sector */
    float lat;                /* (pos - wp_pos) . wp_perp */
    float road_l, road_r;     /* wp_width left, right */
    float cut_l, cut_r;       /* the cut limits: road + wp_dwidth's cut margins */
    float dir[3];             /* the point's direction (+0xF0): wp_pos to the next point's wp_pos, unit */
    float to_next[3];         /* the next point's wp_pos - this one's */
    float ref_t;              /* the reference time at pos for a car in timing sector tsec, -1 unknown */
    float v_prof;             /* the reference profile's speed at the point (+0xD4), 0 unknown */
} AiTrackHere;
int ai_track_here(const float pos[3], int tsec, AiTrackHere *out);
/* The AIW's reference lap time (the player's reference profile), 0 unknown. */
float ai_ref_lap(void);
/* A disqualified player leaves its caution queue. */
void ai_player_queue_leave(void);
/* Adjust Frozen Order (spec_drapeaux_joueur 3.14) for a car out of the queue weighing more than the threshold (AI
   index, -1 the player): it moves down the frozen order past each car that passed it. */
void ai_frozen_adjust(int who);
/* The player may be taken as a car to follow in the files (0: out of place, spec_drapeaux_joueur 3.8). */
void ai_player_followable(int on);
/* The player's place in the formation or caution files for the steward's rules (spec_drapeaux_joueur 1.1). force -9:
   the car the player follows in its file; else that car (AI index, -2 the safety car), kept by race.c once the files
   are gone at the green. Distances: s the lap distance cut on the line, r the raw one. */
typedef struct AiQueueView {
    int in, file, last, file0;  /* in a file, which (1 the game's +0x348, 0 its +4), last of it, the first file in use */
    int follow, have_f;         /* F: AI index, -2 the head (no safety car leading), -1 none; F's data are known */
    int f_crossed;              /* F (an AI car) is out of the queue and its green's lap (status neither 10 nor 9) */
    int sc_on;                  /* the safety car leads */
    float sc_out_t;             /* the clock of its last release */
    int nj, dn;                 /* the player's queue counter, minus F's (the safety car's is 0) */
    float sJ, sF, rJ, rF;       /* s(J), s(F) (within 20 m: along the player's point), r(J), r(F) */
    float vF;                   /* |v| of F */
    float R;                    /* r(F2) + 5, r(safety car) + 5, or s(F) + 15 */
    int head_ok, head_me;       /* the general head exists, is the player */
    float head_gap;             /* r(head) - r(J), within +-L/2 */
    float lamF, lamJ, muF, muJ; /* F and the player across (wp_perp) and along the player's point, from wp_pos */
    float wl, wr;               /* that point's road, left and right */
    float vF_u, vmean_u;        /* F's speed along the point, the others' weighted mean */
    int mean_ok;
    float L;                    /* the lap the files count */
} AiQueueView;
int ai_queue_view(int force, AiQueueView *out);
/* An AI car's place in the files, as the steward would announce it to its driver ("Stay Behind ..."): the server's
   for a remote driver's car (protocol 24, race control). 0 when the car is in no file. */
#define AI_FOLLOW_PLAYER (-3)
typedef struct AiQueueFollow {
    int follow;      /* the car before it: an AI index, AI_FOLLOW_PLAYER the local player's car, -2 the head (behind the
                        safety car when it leads) */
    int file, file0; /* its file (1 the single file's, the game's +0x348), the first file in use */
    int sc_on;       /* the safety car leads */
} AiQueueFollow;
int ai_queue_follow(int index, AiQueueFollow *out);
/* The player's lap-open mark (0, 1, 2 a timed lap) and its spoiling: any 1 sets a non-zero mark to 1 (a cut), any 0
   only a timed lap (the pits entered outside a race). */
int ai_player_mark(void);
void ai_player_lap_spoil(int any);
/* Lucky dog: this AI car (-1 none) is let past the safety car and rejoins the queue at its tail. */
void ai_lucky_dog(int index);
/* Brake Help's speeds (spec_aides 4.1): the backward pass of the waypoint speed profile on the dry line (waypoint
   +0xD0), which the game builds last for the player's vehicle, tables in reference mode, when the player drives.
   ai_brake_help_build makes it from the live car, which must be the player's (ai_start does it too).
   ai_brake_help_speed gives it at AIW waypoint wp (track_line's index), in m/s, -1 when unknown; the aid interpolates
   it at the car's CG. */
void ai_brake_help_build(void);
float ai_brake_help_speed(int wp);

/* GPU memory budget (port): the cars the next field will plant and the distinct car models (GEN names) among them,
   known before any is loaded. */
int ai_field_plan(int *cars);

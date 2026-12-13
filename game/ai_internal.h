/* SPDX-License-Identifier: MPL-2.0 */
/* Copyright (c) 2026 retromodding90 and the Open-rFactor contributors */
/* What the files of the AI share and nothing else reads (ai.h is the rest of the game's view): the AI car (Bot), its
   lines, its field and its session's state, and the functions one AI file calls in another. Included last by each of
   them, after simeval.h: its constants and inline functions are evaluated as the simulation's. */
#pragma once
extern int g_cap;
#define PL_ID g_cap
#define SC_I (g_cap + 1)

enum { ST_GRID, ST_GARAGE, ST_PIT, ST_STOP, ST_TRACK };

/* What a car remembers about one opponent (AI index, or PL_ID for the player). */
typedef struct Opp {
    int act;         /* 0 none, 1 pass on the high side, 2 pass on the low side, 5 behind, 16 follow */
    float act_until; /* the decision holds until then; < 0 = decide again */
    int beside;      /* seen alongside */
    float tight;     /* clock that runs ahead while slowing behind it */
    float adv;       /* accumulated advantage while held up */
    float adv_max;
    float adv_t0;    /* start of the current held-up stretch */
    float adv_cont;  /* the stretch continues until then */
    float chance;    /* passing opportunity open until then */
    float last_d;    /* longitudinal gap at the last step */
    float last_v;    /* its speed along the track at the last step */
    int mode;        /* as a draft target: 1, or 2 (1 in 100) to follow bumper to bumper */
} Opp;

/* Performance tables: braking, lateral and drive capacity by total vertical load (15 points up to the maximum load),
   corner speed by curvature (15 points up to 1 / min radius) and the brakes' deceleration by speed (32 points every
   3 m/s). Race mode: AIPerfUsage fractions applied. Each vehicle builds them once (its waypoint profile); each car
   then rebuilds its own every 5.5 + 2r s with its tyres' grip (warm-up, wear), as the game does. */
typedef struct PerfT {
    float a[15], lat[15], latb[15], d[15], v[15], dec[32]; /* lat: table C, latb: table B */
    float sl, sk;             /* scales: 14 / max load, 14 x min radius */
    float m, cl, kd, se;
    float rc, fr, rbar;       /* the acceleration estimate's rolling: tyres' RollingResistance / rate (sum), drag torques, driven radius */
    float kt;                 /* the tables' drag, the drag plus the tyres' rolling at 64 m/s (+0x37F4; kd is the drag alone) */
    int drive;                /* 0 rear, 1 all, 2 front wheel drive */
    int ok;
    unsigned ver;             /* port: a new number at each build (the corner speed cache, cv_cached) */
    float pw;                 /* maximum power over mass at the build, W/kg (the vehicle's +14332, phys_power_weight) */
    /* ~Slicks In The Wet (port.h): with a slick on a wet track the capacities' factor at each speed (perf_slick), from
       the wheels' grips and the wetness the tables were built with (phys_ai_slick_tables); sw_on 0 otherwise */
    int sw_on;
    float sw_w, sw_g[4][4];
    int sw_s[4];
    /* ~AI Player Physics: built on the player's tyre (phys_ai_plans_player), its ground the player's (geo_grip) at the
       wetness sw_w; 0 otherwise */
    int pl;
} PerfT;

/* Port cache of plan_speed: the corner speed corner_v gave for a waypoint, with what it was computed from (the
   curvature's bits, the tables and their build, the waypoint's geometry stamp). A hit is the value corner_v would give
   again, to the bit; anything changed is a miss. */
typedef struct CvEntry {
    int wp, side;
    unsigned kap, cl, ver, geo;
    const PerfT *pt;
    float v;
} CvEntry;
#define CV_CACHE 64

typedef struct Bot {
    int tmp_body; /* Delay Vehicle Graphics: the temporary vehicle's body it is drawn with meanwhile (0 its own) */
    float pos[3];
    float rot[9];
    float yaw;
    float speed;
    float vel[3];
    /* What the drawing carries its pose by between ticks (phys_shown_motion): its origin's velocity and its spin. */
    float show_v[3], show_w[3];
    /* Drafting (spec_annexes_physique 4): the body's mean acceleration over its last tick, and the mean of its two wake
       samples (world air speed), given to its physics at each tick. */
    float acc[3], wake[3];
    float mass; /* with its fuel: the other car's share of a contact's depth (spec_contact 9) */
    int ctest, crec; /* its collision passes that tested the track and its contact records (journal) */
    int jl_wp, jl_br, jl_crec; /* "lanelog" only: its waypoint, branch and contact records at the last tick */
    float jl_vmax;             /* "lanelog" only: its highest speed on the pit branch going in */
    float fuel;
    float lap_fuel;
    float last_burn;
    float best;
    float release;
    float stop_until;
    float stall[3];
    float stall_yaw;
    float home[3];
    float home_yaw;
    float nrm[3];
    float roll;
    float prev[3];
    int wp;
    int laps;
    int team;
    int branch;
    int stop_wp;
    /* The game's stall waypoint (0x56EC, set at each session): the stall stub of the car's pit (the one-point branch
       GAME_SLOTS + pitlanes + pit), else the waypoint nearest the stall; -1 for the safety car. stall_lk: the waypoint
       it links to (its wp_ptrs link, +0x19C: a stub's lane point beside the stall), which the braking walk gives the
       curvature 0.8; -1 for a waypoint without a link (no stub: Brianza_JR). stall_turn: such a waypoint without a link
       approached as a stub's, the car turning into its box (the port's choice ~AI Turns Into Its Stall, approach_stall;
       fixed for the session). */
    int stall_g, stall_lk, stall_turn;
    /* The stall's distance the approach keeps (0x597C): its waypoint's lane distance less the car's waypoint's, within
       -10 to 50 m the horizontal distance from R to it (with a link) or 100 (without); 0 after a placement and at the
       stop (the stop); the walk's factors read it (spec_garage 10.7). */
    float stall_d;
    int state;
    int outbound;
    /* Marked "in the pits" (the pit object's +2032): from its garage, or since it took the pit lane from the track; not
       when it left a grid slot (the rolling start's grid in the pit lane included). Only a marked car is checked for
       "Exiting Pits Under Red" at the exit. */
    int pit_mark;
    int to_box;
    int want_pit;
    /* It came into the lane by the pit entry: past the XPITIN line (event 4 to the controller, its state 9 and line
       speed Vp; its stop state 2 to 4), until the XPITOUT line (pit_out_line). Not a car that left its garage
       (spec_phares 3.4, spec_stands 8.4). On the pit branch before that line a car from the track is the game's state 8
       (lane_state8). */
    int lane_entry;
    /* Past the pit exit's line (XPITOUT, the game's event 5 to the controller): its line speed back to 500 (the lane's
       limit Vp off) and out of the lane's register, while its waypoints still run on the pit branch until they meet the
       main line. Down as soon as the car is out of the lane state. */
    int lane_out;
    int prev_valid;
    int lap_open;
    int leaving;
    int need_fuel;
    int line; /* 8 dry, 7 inside, 9 outside, 6 inside-3.5, 10 outside+3.5 */
    int lat_set;
    float lat;
    float pace;      /* target: 1 - (1 - Speed) * AIRange, at most 1 */
    float pace_now;  /* running pace that scales the line speed; drifts around pace in a race */
    float min_skill; /* MinRacingSkill / 100 after the AI Limiter mix */
    float form_step; /* Composure * 0.0001: how far the running pace moves per check */
    float slump;     /* step of a slump in progress, 0 when none */
    float form_next; /* session clock of the next 5 s form check */
    int grid;        /* 1-based grid slot (pole = 1), 0 when not starting from the grid */
    int gnum;        /* its place on the session's grid (grid + 1), also when it stands in its garage (the files of the
                        race's loading, ai_files_load); 0 none */
    int place;       /* 0-based place on the race grid, known whether it starts there or in the garage */
    int finished;    /* 1 took the checkered flag, 2 parked in the garage after it */
    int dq;          /* disqualified (finish status 3; out of the pits under the red light in a race): done as a finished car */
    int after_end;   /* its crossings after a timed race's end (spec_seances 4.3) */
    int sess_done;   /* outside a race: finished (status 1) at a crossing at the lap limit or after the end (results only) */
    float finish_at; /* clock of the pit request after the flag */
    float finish_t;  /* race time at the flag */
    int s1;          /* race: 1 once past the sector 1 line since the green, 2 once past the finish line */
    float start_off; /* standing-start lane offset added to the line target */
    float start_run; /* metres driven since the green, for the 100 m lane hold */
    float line_lock; /* no line change before this clock */
    /* The throttle's blips on the grid in the lights' phase: the clock the current part began (+0x5948) and the clock
       it ends (+0x594C), both 0 at every placement, and whether it is a press (+0x5950, turned over at each part's
       start, kept through the placements). */
    float blip_t0, blip_end;
    int blip_up;
    float line_until;
    float steer;
    float brake;
    float spd_hist[3];
    float thr_hist[3];
    float brk_hist[3];
    int hist_i;
    /* A remote car of the multiplayer (ai_set_remote): shown from its messages, never simulated; hidden, out of the
       contacts, its present parts as its machine sent them. */
    int remote, rm_hidden, rm_collide;
    unsigned rm_parts;
    float rm_fade; /* a remote car's contact impulse factor (AiRemote.fade) */
    int rm_st_due, rm_why_due; /* a remote car's finish status from its machine, applied after its crossings (ai_remote_status) */
    float rm_t_due;
    /* a remote car's pit stop from its machine (ai_remote_stop): the animated crew's, its wheel centres measured once a
       call (rm_wheels_due: at its next tick, the car loaded) */
    AiCrewStop rm_stop;
    int rm_stop_on, rm_wheels_due;
    int hist_on;
    float composure; /* talent Composure, raw, 0 when the block has none */
    float crash;     /* talent Crash and CompletedLaps (%), read for the simulated end of a session only */
    float done_laps;
    float skill;     /* talent Speed kept, 0..1 (1 without a block: the vehicle's +0x589C), the simulated laps' draw */
    int slot;        /* vehicle slot of the session: 1 + the order the car was added (the player is 0); never moves */
    int booted;      /* taken out of the session by the monitor's Boot */
    float aggr;      /* talent Aggression after the PLR scale, constructor 1 */
    /* The game's +0x5880, 4 - a from the AI's making for the session, 4 once its state 8 ran on the track (the game's
       tick writes 4 there each tick; nothing else writes it): 1 since then, until the next session (bot_wipe). The
       side-by-side release and the follow margin read it (relax_of). */
    int relax4;
    int yield_slot;  /* cars ahead that already forced a slower target */
    float lat_off;
    float mistake_next;
    int mistake_armed;
    int rec;          /* recovery step, REC_* (0 = driving) */
    int recovering;   /* back on an edge line after a recovery, until the car is healthy again */
    int retired;      /* 1 leaving the road to retire, 2 parked in the garage */
    int engine_cut;   /* its engine is cut at the next physics call (a retiring car's 5 s checks in a race) */
    int dnf_why;      /* retirement reason as the monitor names it: 0 none, 1 engine, 6 accident, 9 fuel */
    int wheels_off;   /* wheels torn off, from the car's own physics state */
    int eng_dead;     /* engine destroyed */
    float rec_lat;    /* latitude aimed at during a recovery or a retirement */
    float slip_n;     /* spin counter: +5 per step with more than 0.5 rad of drift, -1 otherwise */
    float rec_guard;  /* clock guard after a recovery move */
    float stuck_next; /* clock of the next 4 s stuck sample */
    float stuck_pos[3];
    /* The last instant the car was above 0.8 of its line speed (or 40 m/s), +0x57E4: 0 at a placement, the session's
       double + 5 s at the AI's reset, which holds its slow-car tests off for those 5 s. */
    float ok_t;
    float wob_amp, wob_per, wob_rho; /* slow sine wander on the line latitude */
    float check_next; /* clock of the next 5 s retirement check */
    float adv_next;   /* clock after which the advantage memory fades next (-1 at a placement) */
    /* The partner under a pending caution (0x5ACC: the opponent record of the first car met ahead or alongside with my
       nose ahead while a caution with the order frozen is pending; cleared by the game's tick once no caution is
       pending and by every placement): its index + 1 (PL_ID + 1 the player's car), 0 none. */
    int partner;
    int plan_ready;   /* the session plan is set */
    int plan_n;       /* planned stops */
    int plan_lap[6];  /* laps after which stop i is due */
    int plan_end[6];  /* stop i ends an outing (back to the garage) */
    int relay;        /* current relay index */
    int n0;           /* laps at the last stop */
    int done;         /* no more outings this session */
    float fuel_target;  /* litres the next refuel sets */
    float garage_until; /* not out of the garage before this clock */
    float garage_test;  /* next 4 s garage-exit test */
    int green_go;       /* outside a race: its first tick in the session's green (phase 5) has come since its AI was
                           made for the session; until then it waits in its garage (state 0) */
    float line_check;   /* clock of the pit decision after a line crossing (+2 s) */
    float thr_cap;      /* throttle ceiling of the slip reaction, back toward 1 each step */
    float u_prev;       /* front tyre use blend at the previous step, before its cap */
    float slip_until;   /* the clock up to which the slip reaction is frozen (+0x3E6C): a wheel under 50 N */
    float pend_imp[3];  /* contact impulse owed by another car, applied at this car's next step */
    float pend_pt[3];
    int pend_on;
    /* The game's general pass (spec_contact 16.1): where the car's state stands during the tick's passes (its passes run
       ahead, else its own buffer), what its call left for its collision pass, its fuel before the call. */
    void *cur;
    PhysAiAhead mv;
    float fuel0;
    float hit_j, hit_pt[3]; /* its strongest record since ai_sound (the hit's sound) */
    int hit_surf;
    float scr_vol, scr_pitch, scr_pt[3]; /* the body scraping its last collision pass left (sound 39, ai_sound) */
    Opp *opp;        /* one per AI index, then the player (PL_ID): g_cap + 1 (bots_room) */
    float cap_a;      /* traffic ceiling of the second pedal pass (500 = none) */
    float cap_b;      /* traffic ceiling of the target speed */
    float a_mode;     /* A as the mode leaves it before the traffic: the file law in formation and in the caution queue,
                         else 500 (read by the anti-contact rule) */
    /* The obstacle mark: the live mark of another car that gave the braking walk its smallest margin (at or under 0),
       kept 2 s after its last sight or until the car reaches its waypoint: its waypoint + 1 (0 none) and its band
       (inactive while hi <= lo; "none" is 1, -1). The lateral bounds pass it (aim_bounds). */
    int ob_at;
    float ob_lo, ob_hi, ob_until;
    int free_lo, free_hi; /* at the end of the last tick, no car alongside on that side */
    float lo_b, hi_b; /* traffic latitude bounds of this step */
    float lo_prev, hi_prev; /* held bounds, line latitudes (0.1 m looser) */
    float o1_lo, o1_hi;     /* side-by-side: the offset never aims past the car alongside */
    float side_lo, side_hi; /* a car is alongside on that side until then */
    int sigma;        /* passing side: -1 low, +1 high, 0 none */
    float sigma_until;
    int sigma_tick;   /* side being used for a pass this step */
    int queue;        /* cars queued ahead of this one */
    int bound_n;      /* bounds tightened by a pass this step */
    float margin_h;   /* speed margin of the planner (smoothed target - speed) */
    float acc_trend;  /* 0.2 (|V + A 1 s| - |V|): the acceleration trend the others read (+0x57C8) */
    float thr_out;    /* throttle sent at the last step (test log) */
    int exit_phase;   /* leaving the stall: 10 steering out at full lock, 19 rejoining the lane line */
    int force_on;     /* a lateral target is imposed (stall exit, stall approach) */
    float force_lat;
    int stall_brake;  /* at the stall (or past it): full brake until stopped */
    int stall_aim0;   /* within half K of the stall: the aim on the current waypoint (slot 0) */
    /* ~Shared Stall Waits A Lap (port choice): its stall taken by another car of its pit, the car holds on the lane
       short of it this tick (hold_for_stall: ceiling A hold_v, the brake at the hold point); hold_by the car it waits for
       + 1 (an AI index, PL_ID the player's car; 0 none) and since when, for the journal only. */
    int stall_hold;
    float hold_v;
    int hold_by;
    float hold_t0;
    /* ~AI Careful In Pit Lane (port choice): in the lane, a car in its path ahead this tick (lane_care: ceiling A care_v,
       without the traffic's 5 m/s floor; the brake 1 under 0.5 m/s). */
    int care_on;
    float care_v;
    float front_z;    /* front of this car's body (model frame), for AIW poses */
    float half_thr_until;
    float half_brk_until;
    float shove_until;
    float margin_until;
    float wsteer[4], wroll[4], woff[4][3];
    /* The player's car under the AI: its model drawn that far (car space) behind its object's frame (phys_player_shift);
       0 for the others. */
    float pl_shift[3];
    /* The trigger lines its last collision pass cut, and those it met there (the pass before did not cut them:
       phys_trigger_bits); each met line's crossing, the tick's clock less the part of the tick before it (by TRIGGER_*
       bit). */
    int trig, trig_met;
    double cross_t[TRIGGER_N];
    /* The drawing's (spec_objets_etat 2, 3): each wheel's spin at its last tick, the image of its TREAD materials. */
    float wspin[4];
    int tread_img, tread_w[4];
    /* Its discs' temperatures (its axle's, deg C), for their glow (spec_objets_etat 7). */
    float disc_t[4];
    void *car;
    unsigned char up_code[8], up_has; /* a replayed car's own upgrade code (its entry's), up_has 0 for none */
    char name[48];
    char team_name[32];
    char cls[16];
    char veh_dir[PATH_CAP];
    char livery[64];
    int body; /* GEN slot, 0 = the player's mesh */
    /* Lateral law and steering (one tick = 1/40 s). Latitudes from the waypoint centre. */
    float off1, off2;       /* offset of the aimed latitude from the line, and the inner offset */
    /* The point the waypoint step and the steering measure the car by (spec_steer 3.8 bis): the reference point R of
       the placement, on the CG's axis at the body's front, at the front contact level (world). The CG (world) for the
       tick's bounds. Both pulled with the car. */
    float ref[3], cgw[3];
    float pass_q[3];        /* where the car crossed the line of the waypoint it passed */
    float pass_len;         /* length of that waypoint's segment */
    int pass_w0;            /* current waypoint when that was recorded */
    int step_w;             /* the waypoint the step started from when it passed one (the waypoint step's latitude) */
    int pro_o1;             /* the human-to-AI prologue's lateral offset is due once the aim is known */
    int new_wp;             /* the current waypoint changed this tick */
    int aim_ok, aim_wp, aim_slot;
    float aim_frac;
    float lam_line;         /* line latitude at the aimed waypoint */
    float lam_car;          /* car latitude at the current waypoint */
    float lam_line_e, lam_car_e; /* the same from their waypoint's line point (the game's +0x573C, +0x5744) */
    int on_track;           /* within 1 m beyond the AIW road edges */
    float edge_lo, edge_hi; /* road edges over the aim window, from each line point */
    float wfar_lo, wfar_hi; /* far edges over the aim window, from each line point: the far band of the modes that keep
                               only the reachable range (17, 21, 22, 25) */
    float r_lo, r_hi;       /* reachable range at the aimed waypoint */
    float t_vel;            /* latitude of the velocity line there */
    int range_dirty;
    float rmin, rmax, bmin, bmax; /* far and road bands of the window */
    /* What the braking walk of the next tick reads of the lateral law (spec_speed 7), counted from the line point of
       the waypoint they were measured at, as the game keeps them: the aimed latitude (+0x56F8) and the road band's
       bounds (+0x5724, +0x5728, met at their middle when they crossed), and the bend summed by the last walk
       (+0x3ED8). */
    float lat_e, band_lo_e, band_hi_e;
    double bend_all;
    int fade_old;           /* line change in progress: old line, its offset, weight, rate, closest gap */
    float fade_off, fade_w, fade_rate, fade_emin;
    float tpos[3], trot[9]; /* pose at the start of the last tick, for the pose between ticks */
    /* Speed planner of the tick */
    float h_now;            /* smallest margin of the braking walk */
    float h_prev;           /* smoothed, damped margin of the last tick */
    int damp_mode;          /* sign damper: 0 settling, 1 braking, 2 comfortable */
    float f1;               /* factor of the first segment of the walk */
    float b_dec, a_m;       /* deceleration and acceleration available now */
    float place_t;          /* clock of the last placement: no grip reaction for 1 s */
    PhysInput cmd;          /* controls decided this tick, applied in the physics phase */
    /* Formation lap */
    int form;               /* 17 rolling, 24 before a standing start, 25 approaching the slot; 0 none */
    int ffile, frank, follow; /* file (0 A, 1 B), rank, car followed (index, PL_ID the player, -2 the leader) */
    int fline;              /* grid parity line */
    int flaps;              /* laps since the formation began */
    float fprog, fx;        /* lap distance and position along the formation */
    float fout, fboost;     /* smoothed file speed; +2 (boost - t) for 1 s after the start */
    /* slot_armed: the grid slot aimed at (the game's 0x57BC, set with the state 25 and kept until the approach ends or
       the car is placed: the walk brakes to 0 there, and the approach runs with sec1); stopped on the slot; keep the
       file to the line */
    int slot_armed, form_done, keep_file;
    int left_form;          /* left the rolling formation by the anti-contact rule (22, then 7): not put back in it */
    float arm_x, mis_t;     /* position when armed; clock of the last 6 s slot check */
    int sec1;               /* the first intermediate was crossed in a race's formation phase (the record's 0x3DD9) */
    int slot_wp;            /* waypoint of the grid slot, -1 none (slot_wp_of) */
    int slot_stub;          /* slot_wp is the AIW's own point of the slot (its one-point branch, grid + pitlanes): the car
                               and its walk take it from the main point it hangs from; 0: an AIW without the slot's
                               branch under ~AI Parks On Its Grid Slot, slot_wp the main loop's point the slot is taken
                               to hang from, slot_pos the slot */
    int slot_in;            /* stub 0: the car passed slot_wp with its slot aimed at, as a car of a slot with its branch
                               goes into the branch's point there (advance): its walk ends on the slot */
    float slot_pos[3];      /* stub 0: the slot's place (track_grid) */
    /* Full-course yellow */
    int ystat;              /* 0 racing, 10 in the caution queue, 9 green given, line not crossed yet */
    int yel;                /* 21 second file, 22 first file, 14 to the pits under the caution; 0 none */
    int yq;                 /* in a file of the queue */
    int yahead;             /* ahead of the player when the green was given (passing before the line) */
    int yst_prev;           /* state at the last tick (pit exit under the caution) */
    float yfail;            /* time the second-file line was refused */
    int lucky;              /* lucky dog: let past the safety car, back in the queue at its next line */
    /* Seen from the monitor */
    float rpm;              /* engine rpm of the last step */
    int gear;               /* gear of the last step */
    float last_lap;         /* last lap time */
    float cur_split[2], best_split[2]; /* HUD only: sector 1 and 2 times of this lap and of the best lap */
    float prev_best;        /* HUD only: the best lap before the last one beat it, 0 none */
    float water_c, oil_c, oil_kpa, fuel_kpa; /* gauges, filled for the watched car only */
    float l0;               /* limit of the walk's first point */
    float rec_target;       /* expected speed (planner target held under B), read by the slow/sound tests */
    float flip_t;           /* CrashRecovery: time upside down */
    float safe_pos[3], safe_ang[3]; /* CrashRecovery: last sound pose (origin, the game's angles) */
    int safe_ok, fail_n;    /* CrashRecovery: pose recorded, checks with two or more wheels without a ground triangle */
    float rm_t, rm_ref[3];  /* Vehicle Removal: time stationary, the point it is measured from */
    int cmd_on;
    int veh;                /* its vehicle (g_veh, the physics definition) */
    char veh_file[192];     /* its .veh */
    float snd_shaft, snd_torque, snd_frac; /* what its sounds read of its last tick (ai_sound); no part of the simulation */
    /* Tyres and damage as the strategy reads them, taken from its physics at each step (spec_ia_pneus,
       spec_degats_ia): wear grip, AIPitThreshold, tread and warm-up of each wheel, the mechanical state (0 sound, 1
       has to pit, 2 out) and the drag excess; the service chosen at the stall (wheels, repair level), done when the
       car leaves it. */
    float wg[4], wpit[4], tread[4], warm[4];
    int compound;        /* the compound mounted at the session's preparation (spec_meteo 6.1), or by the port's
                            ~AI Weather Tyre Stops at a stop; the player's car under the AI: its own when the AI took it */
    int wx_asked;        /* ~AI Weather Tyre Stops: its weather asked for the stop it is making (journal only) */
    int wx_back;         /* ~AI Weather Tyre Stops: the dry compound it had before its rain tyres (-1 none) */
    float wline;         /* ~Dry Line: the wetness its wheels met over its last lap's length (-1 none yet: w_on) */
    float dry_log_t;     /* test word "drylog": its last line's time, and the laps it said */
    int dry_laps;
    int mech;
    float dmg_x;
    PhysMechWhy mwhy;    /* what last changed the mechanical state (journal only, "mechlog") */
    int mech_seen;       /* "mechlog": the state of the last line */
    int svc_mask, svc_repair, need_service;
    /* The service's pit jacks: the clock it began at, the tyres' part of it (their time and its random delay, 0 without
       tyres), and whether the car stands on them (its physics then runs at its stall). */
    float svc_t0, svc_tyres;
    int svc_jacks;
    /* The player's car under the AI holding at its stall for the player's service it took over (pl_reset, the game's
       state 2 there; ai_player_serving): the service's own tyre lines for its jacks' law (svc_lines; the vehicle's
       offered lines tire_menu otherwise), its own times, its release race.c's pit object ends. */
    int svc_kept, svc_lines;
    /* The port's animated pit crews (crew.h, ai_crew_stop, AiStopTimes; nothing of the game reads these): its crew called
       (crew_on: in the lane for its stall, until it is back on the track or in its garage), at crew_call, the car's
       approach (its point R within 30 m of its stall's mark) at crew_app (< 0 not yet), its wheel centres from R then
       (car axes), the tyres of its last service; ~Pit Crew Sets The Minimum Stop's holds of that service's jacks (each
       wheel up until, 0 none) with the law's own drop of each wheel and whether the law lifts it, and the law's start
       delayed by svc_jack_delay (a set's TyresAfterFuel: the jacks once the fuel is in); svc_one_lift: an air-jack
       crew's whole car lifted as one (ai.h jacks_one_lift). */
    int crew_on, crew_mask;
    float crew_call, crew_app, crew_wheel[4][3];
    float svc_hold[4], svc_down0[4], svc_jack_delay;
    int svc_lifted[4], svc_one_lift;
    /* its repair for its crew (the GT set's damage crew, crew_jobs.c): the suspension's share of it (the damage's
       severity with the full repair, else 0) and its pieces knocked off before the service put them back */
    float svc_susp;
    unsigned svc_parts;
    /* The fuel's flow of the service: on when the target is above the tank at the service's start; the tank then, the
       clock the flow starts at (the start + FuelTime[2] + the draw x FuelTime[1]); the fuel's, tyres' and repair's
       times of the service (B_e, B_p, B_d, 0 when not done), for the player's car's description. svc_flow_dt: the
       flow's delay from the start, set by service_time. */
    int svc_flow;
    float svc_from, svc_flow_t0, svc_flow_dt, svc_be, svc_bp, svc_bd;
    int driver_out;         /* finished and stood 15 s in a race: the driver has left the car */
    int window;             /* PitWindow + a draw of -1..1 (laps between stops), 0 none (spec_stands 3.2) */
    int tsec;               /* timing sector: 0 past the line, 1 past sector 1, 2 past sector 2 (spec_safetycar 3.5) */
    int mark;               /* lap open (spec_classement 3): 0 not yet in a race, 1 past sector 1, 2 past the line */
    int stsec;              /* the timing sector and the scoring distance the order reads (spec_classement 1.3), */
    float sdist;            /* held from the retirement on */
    /* Several driving lines (spec_peloton 4.5, 4.10, 4.12): the preferred line and the clock of its next draw; the draft
       target (an AI index, PL_ID the player, -1 none), refreshed until draft_until, not changed before draft_lock, and
       the countdown before taking its line; the player's last four latitudes; the free lateral gaps, ahead and behind
       on each side (0 low, 1 high), of this tick and the last. */
    int pref, draft;
    float pref_next, draft_until, draft_lock, draft_timer;
    float pl_lat[4];
    int pl_lat_i;
    float gap_av[2], gap_ar[2], gap_av_prev[2], gap_ar_prev[2];
    /* The neighbours (manual, "AI: the neighbour slots, the overtaking candidate and the opportunity's cancellation"):
       the car's links in the running order (ro_next toward the cars behind on the lap, ro_prev toward those ahead), its
       place on the lap there (0x5974) and, for a car without a current waypoint, the waypoint the order measures it at;
       then what each of its five slots last measured of the car it held, along its heading and across it (0x3F3C and
       0x3F34 + 120 k): kept while the slot holds no car, a car 109.5 m away or more, a car at its garage or its stall,
       or a car whose waypoint is not found. */
    int ro_next, ro_prev, ro_wp;
    float ro_s;
    float sl_d[5], sl_y[5];
    /* The share of the half road free on each side of the car (at each step: +0x5840 high, +0x5844 low), at most 0.05
       less than at the last step; 1 on both while a line change fades in. rho_tick: the AI tick it was last taken in
       (rho_step). */
    float rho_hi, rho_lo;
    unsigned rho_tick;
    /* The braking walk's last step of the limit (+0x3EE0: the next point's corner speed x the pace less the limit
       before it) and its braking point (+0x56DC: the walk found a point whose limit is under the car's speed, held 0.5
       s). The pack's restraint on the stored advantage reads both. */
    double walk_dl;
    int brk_on;
    float brk_until;
    PerfT perf;             /* its own tables, rebuilt every 5.5 + 2r s with its tyres' grip */
    float perf_ref;
    CvEntry cv[CV_CACHE];   /* port: plan_speed's corner speeds (cv_cached) */
    /* Autocalibrate AI Mode (spec_petits_systemes 2): the tables of its <scene>.ini (lateral and speed offsets by
       waypoint index, lt_n points, 0 none), the learning's tolerance (+0x3E88) and lap error (+0x3E84), the learning
       step's state (+0x5748 the last latitude, +0x574C the bend's side, +0x5750 armed, +0x5754 the run of points off
       the line, +0x5758 the due clock), the bend summed to the aimed point by the last braking walk (+0x3EE8), its
       first tick of a test day seen, its garage exit asked by the start, and the chat's reply counter (+0x5A40). */
    float *lt_lat, *lt_spd;
    int lt_n;
    float lr_tol, lr_err, lr_prev, lr_due;
    double lr_bend;
    int lr_side, lr_armed, lr_run, lr_seen, lr_go, chat_k;
} Bot;
/* The steward's functions of the formation and of the caution (the lights: spec_multicorps 30) run in the game's frame,
   at Direct3D's 24 bits, on the clock's double: a comparison of the double exact, an operation on it rounded to a float
   at once (race.c's CLK24); the port runs them in the AI's tick (form_track, form_follow, roll_ready, yel_join,
   line_event's queue, yel_change, yellow_tick, ai_form_begin, ai_form_skip), given the tick's double. */
#define CLK24(x) ((float)(x))
/* The watched car's wheels for the tyre sounds (ai_tyre_sound). */
typedef struct WatchedTyres {
    int on;
    float g[4], fmax[4], vc[4];
    int roll[4], skid[4];
    /* the force feedback's (ai_ffb_wheels, Mimic Steering): each wheel's rotation, the front ones' contact, the ground
       class under each */
    float omega[4];
    int contact[2], surface[4];
} WatchedTyres;
/* The AI runs on fixed ticks of 1/40 s; the time left over since the last tick (poses between ticks). */
#define AI_TICK 0.025f
/* Season plan of the event (GDB): PitWindow, and the PitStopStrategies lines by driver (every line of the file: a
   driver of any car of the field, g_strat_room grown as they come). */
typedef struct Strat {
    char name[48], val[64];
} Strat;

/* ---- Speed: rFactor's performance tables, waypoint profile and live braking walk ---- */

/* One vehicle of the field: what the AI reads from its files (HDV, engine, setup) and builds from them (tables,
   waypoint speed profile, fuel plan, size). Index = the physics definition (0 the player's vehicle: AI cars of
   the player's vehicle are copies of the player's car, as before). AV is the vehicle of the car being driven. One
   per physics definition of the session (PHYS_DEF_MAX: the player's and one for every other car of the game's slots),
   made when a car first takes it. */
#define AI_VEH_MAX PHYS_DEF_MAX
typedef struct AiVeh {
    int on;
    void *tmpl;              /* the car the bots of this vehicle are planted from */
    int body;                /* spin body its wheels came from */
    float top, wb, lock, spin;
    float aim[8];
    float *lim;
    int lim_n;
    int passes;
    float fuel_mult, fill, insert, remove, cap;
    float corner_use, brake_use;
    float q, k, burn;
    float burn1;             /* the AI's consumption factor without AI Power Calibration's strength: the player's car */
    float fuel_rand, fuel_conc, tire4, tire_rand, tire_conc;
    int rules;
    float rp, rt;
    float len, wid;
    PerfT perf;
    float brake_power, brake_grip;
    float vmin;              /* slowest corner of the main line */
    float *walk_v;           /* speed the last braking walk expects at each waypoint */
    float box_lo[3], box_hi[3], cg[3];
    int box;                 /* feeler box known (car contacts) */
    int limiter;             /* the engine has SpeedLimiter */
    float idle, rev, down_delay; /* idle rpm, rev limit, DownshiftDelay: the monitor's sound of the car */
    float up, rev_logic;         /* its upshift point and RevLimitLogic, rpm (the HUD's gear colour, the RPM LEDs) */
    float even, spring, damp;    /* AIEvenSuspension, AISpringRate, AIDamperSlow + AIDamperFast (each car takes them) */
    /* Pit crew of the AI (spec_stands 3.8, [PITMENU]): the wheels its tyre lines change, DamagedTiresOnly, the Damage
       options, TireTime[0] (two tyres), DamageTime and the wing replacement times. */
    int tire_mask, damaged_only, dmg_opts;
    int tire_menu;           /* its tyre lines: 1 all four, 2 front pair, 4 rear pair, 8 left pair, 16 right pair, 32 << w wheel w */
    float tire2, dmg_t[4], fwing_t, rwing_t;
    /* ~AI Weather Tyre Stops (the port's): the compounds the game's preparation takes on a dry and on a wet track
       (phys_ai_compound_for at 0 and 1), and each compound of its TBC: its AI grip D and H (phys_compound_ai_grip) and
       whether its name is one of the game's rain compounds; with ~Slicks In The Wet, its wheels' grips and slicks
       (phys_compound_slick_grip; sw 0 without a slick or with the choice off). */
    int cmp_dry, cmp_wet, ncmp;
    struct AiCmp {
        float d, h, cold;
        int rain;
        int sw, sw_s[4];
        float sw_g[4][4];
        char name[32];       /* the journal's */
    } *cmp;
    char note[1024];         /* the test log's line on it (ai_vehicle_line) */
} AiVeh;

/* The braking walk's environment (port; PORTING "Cost of the simulation"): the car's tables and its live C_L', which
   the helpers below otherwise take from PT and g_cl_live, and the corner speed cache's counters (cv_cached). The
   braking walk runs with its own, on the steps' thread or ahead on a worker (walk_ahead_*); the other callers through
   the wrappers, with the globals. The same operations either way. */
typedef struct WalkEnv {
    const PerfT *pt;
    int cl_on;
    float cl;
    unsigned ver; /* the tables' version as the walk took them (a cache entry is kept under it) */
    unsigned hits, miss, checked, bad;
    int check_left; /* reads still to check against corner_v (the steps' thread only) */
} WalkEnv;


enum { REC_NONE, REC_BRAKE, REC_BACK, REC_UNSTICK, REC_STOP };
/* The hooks the rest of the game gives the AI. */
typedef struct AiHooks {
    int set, release, pit_open, has_pos, ticked;
    float pit_vp, pos[3], speed, t_last;
    double clock;
} AiHooks;

/* The cars of a pit (spec_stands 0, its "pit team-mates", 3.4 a and b): the game walks its whole list of cars (its
   vehicle list, for Value), the player's car among them whoever drives it, and takes every other car whose pit index
   (+0x5D3C) is the deciding car's; a car without a pit (-1) shares "pit -1" with every other such car
   (spec_nombre_adversaires 3.3). For each: its stop's state as its pit object keeps it (+0x279C: 0 none, 1 asked, 2 in
   the lane for its stall, 3 served, 4 done, until it leaves the lane; the port's ST_STOP is 3 until the car leaves its
   stall), its fuel and its own laps per litre (the game reads the car's own estimate). For the port's choice ~Shared
   Stall Waits A Lap besides: whether its body stands over the stall's mark, where a car of the pit stops (its place,
   the 40 Hz object's position the game's readers take, within its own length of the mark; the game's own test of a car
   "at its stall", within sqrt 3 m, only hides such a car from the others), whether it is on its way out of the stall
   (the game's states 10 and 19), and its place's square distance to the mark. */
typedef struct StallMate {
    int who;       /* an AI index, PL_ID the player's car */
    int stop;      /* its stop's state, 0 to 4 */
    int at_stall;  /* its place within its length of the stall's mark */
    int leaving;   /* on its way out of the stall */
    float fuel, k; /* litres, laps per litre */
    float d2;      /* its place's square distance to the stall's mark */
} StallMate;

/* The braking walk of the tick, from the waypoint just passed: each point's limit is its corner speed (line
   curvature averaged over three points) x pace - U^2; the speed the car would have there, braking on every
   segment by the available deceleration x a factor that grows with the margin at the segment's start
   (0.025 per m/s, 0.1 to 1, x AIBrakingStiffness), gives a margin at each point. The smallest margin H
   drives the pedals. The walk ends below 0.9 V_min (less the distance off the road) or at 2 m/s. */
/* What the walk reads of its car, taken from the Bot (walk_in): on the steps' thread at the walk itself, or at the start
   of the tick for a walk run ahead on a worker (walk_ahead_*), then compared with what the car has at its walk. out:
   the metres the car is off the road at its waypoint, the only use of its latitude there. Its vehicle and tables, its
   live C_L' (its last pass's), the marks' and the pit lane's state are part of it. */
typedef struct WalkIn {
    float speed, pace_now, out, u_front, margin_until, lat, ob_lo, ob_hi, ob_until, cl;
    /* The car's offsets from its line below and above it, weighted (lateral_offsets), and the road band's room below and
       above the line of the last tick (-B-, B+, from the line point); lines1: the AIW has one driving line. */
    float off_lo, off_hi, room_lo, room_hi;
    int lines1;
    float pos[3], pass_q[3];
    float stall_d; /* Bot.stall_d: the approach's stall distance (0x597C) */
    float draft;   /* the drag the car's wake takes away (drafting): the walk's every deceleration less it */
    int approach;  /* the approach of the stall runs (the flag 0x57A0 and a stall waypoint): approach_stall's test */
    /* slot_on: a grid slot is aimed at (Bot.slot_armed, the game's 0x57BC), its waypoint slot_wp; slot_in, slot_pos:
       Bot's (a slot without its branch) */
    int wp, state, line, sigma, outbound, stop_wp, slot_on, slot_stub, slot_wp, slot_in, want_pit, ob_at;
    int gline; /* the line whose geometry the walk reads (walk_in: the line change's rule) */
    float slot_pos[3];
    int stall_lk; /* Bot.stall_lk: the waypoint the stall's link gives the curvature 0.8, -1 none */
    int self, is_sc, lane_in, learning, lt_n;
    unsigned pt_ver, mk_gen;
    AiVeh *av;
    const PerfT *pt;
    const float *lt_spd;
} WalkIn;

/* What the walk gives its car: full = it walked (else it stopped at once: no l0, a_m stays 1). The walk_v it wrote, in
   its order, are kept apart (walk_vs) when the walk runs ahead. dl: the last step of the limit (+0x3EE0, dl_set when a
   step was walked); bp: a point whose limit is under the car's speed was met (the braking point, +0x56DC). */
typedef struct WalkOut {
    double lr_bend, bend_all, dl;
    float h_now, f1, b_dec, l0, ob_lo, ob_hi, ob_until;
    int ob_at, full, nv, dl_set, bp;
} WalkOut;
#define WALK_STEPS 400

/* ---- The braking walks run ahead (port; PORTING "Cost of the simulation", item 1 of chantier 9) ----
   A car's walk reads its own inputs (WalkIn) and the track; the controllers before it in the tick change them only
   rarely (simscan: of what the walk reads, the controller loop writes the selection of the current vehicle and tables,
   AV and PT, the live C_L' and the cache's counters, which the walk takes from its WalkIn and WalkEnv, the marks, the
   pit lane's index, and the car's own fields). So at the start of the tick every car's walk is given to the steps'
   workers on its inputs as they stand; at its walk the car compares its inputs then and now (the whole WalkIn,
   bit by bit, the marks' count of writes included): the same, it takes the walk done ahead (its outputs, then its
   walk_v in their order, at its place in the order of the cars); else it walks again on the steps' thread, as it always
   did. The result is the serial one to the bit, whatever the workers. "walkcheck" (test word) walks again every walk
   taken from ahead and compares. */
typedef struct WalkJob {
    WalkIn in;
    WalkEnv env;
    WalkOut out;
    int nx[WALK_STEPS];
    float rv[WALK_STEPS];
    double bend[WALK_STEPS];
    int done;  /* the worker's (release) */
    int on;    /* given in this tick */
} WalkJob;
/* ~AI Walk Ahead -1 (port): the first 8 blocks of 64 ticks of a session alternate the walks on the steps' thread and
   ahead; a tick's cost is the steps' thread's time from its controllers to the end of its workers' work (the controllers
   with their walks, the wait for the passes and walks ahead); then the faster per tick stays. */
#define WAB_BLOCK 64
#define WAB_BLOCKS 8
/* The A/B of the braking walk (walkcheck). */
typedef struct WalkTrial {
    int block, n, kept; /* kept: -1 not yet, 0 on the steps' thread, 1 ahead */
    uint64_t us[2];
    unsigned ticks[2];
} WalkTrial;
/* The AI's telemetry file (test word). */
typedef struct AiTelemetry {
    int on, fd;
    double t;
    char veh[96], track[96];
} AiTelemetry;

/* ---- Formation lap and rolling start (spec_formation, spec_drapeaux 3.4.6 and 3.5) ----
   Two files, A and B: each grid column is a file, filled by grid order; the player is in them like any car.
   Each car follows the nearest car ahead of it in its file that is still in the chain, the leader (the safety
   car, or here a virtual leader that drives its line and takes the pits) at the head. The speed is the file
   law, smoothed; the line is the grid parity line, offset 0. Before a standing start each car crosses the line,
   drives its lap and stops on its slot; a rolling start goes green from the head of the files. */
#define FORM_PLAYER PL_ID
/* The player's car's place in the file (formation). */
typedef struct PlayerFile {
    int on, follow, file, rank, flaps;
    float prog, x;
    int tsec, ev, seen, ran, mark, sec1;
    int met; /* the lines the player's car met since its last tick (ai_player_timing) */
} PlayerFile;
/* The head of the queue's race-control state. */
typedef struct QueueLead {
    int loaded, tried;          /* its car and vehicle are set up for the session; the set-up was tried */
    int on, shown, parked;      /* leading (the files read it); in the session (drawn, solid); standing at its place */
    int wait;                   /* released under a caution, waiting for the head of the queue: no line request */
    int want_pit;               /* goes in (formation, last caution lap, end) */
    int was_track;              /* on the track (state ST_TRACK) at the last tick */
    int lane_in;                /* in a lane it took from the track: only there the peel-off test runs (placed or parked
                                   in the lane, [AUX] 1, it leads out of it: Jacksonville's [AUX] 1 is 1650 m of lane
                                   before the exit) */
    int ylaps;                  /* its crossings of the line from sector 2 under a caution or in the formation */
    float s0;                   /* its lap distance when it was released, then when the caution's state 2 began */
    float a, v_prev;            /* speed change per second (the file law), speed at the last tick */
    float side_until;           /* lucky dog: the outside line until then */
    float park[3], park_yaw;    /* [AUX] 1, its place in the pits */
    int park_ok;
} QueueLead;
#define PL_HUMAN (-1)

/* ai.c: the AI cars. */
extern Opp g_opp0[2 * 1];
extern Bot g_bot0[2];
extern Bot *g_bot;
extern Opp *g_opp;
extern int g_count;
extern int g_ai_no_player;
extern int g_ai_full; /* ~AI Player Physics for this session (ai_set_full_physics) */
extern int g_ro_head, g_ro_n;
void bot_wipe(Bot *b);
extern float g_ai_run;
extern double g_clock_s;
extern float g_ai_clock;
extern float g_pit_ms;
extern float *g_lim_in, *g_lim_out;
extern int g_pit_open, g_bytes;
extern void *g_hold, *g_scratch;
extern int g_ai_crash;
extern float g_removal;
extern char g_reloc_buf[4096];
extern size_t g_reloc_len;
int bot_who(const Bot *b);
extern int g_lane_log;
extern int g_mech_log;
void lane_note(const Bot *b, const char *what, const char *detail);
void slot_note(const Bot *b, float along, float aside, float dot);
extern int g_ai_watched;
extern WatchedTyres g_watch_tyre;
extern unsigned g_tick_n;
extern float g_mistakes;
extern int g_order_race, g_field;
extern int g_place[GAME_OPPONENTS_MAX];
extern float g_ai_limiter;
extern int g_slumps;
extern AiRace g_race;
extern int g_ai_flag, g_start_done;
extern AiYellow g_ai_yel;
extern float g_mf;
extern float g_last_out;
extern float g_ai_garage_depth;
extern int g_calib;
extern int g_lines;
extern int g_pit_path;
extern float *g_ai_free;
extern int g_free_n;
extern float g_player_acc, g_player_prev_v;
extern PhysRival g_player_rival;
extern float g_pl_x[3];
extern float g_tick_acc;
extern unsigned g_mk_gen;
extern float g_player_imp[3], g_player_pt[3];
extern int g_player_pend;
extern int g_player_on;
extern int g_pl_drive;
extern float g_pl_ref[3];
extern int g_pl_ai, g_pl_prologue, g_pl_stops;
extern int g_pl_home;
extern int g_pl_phase;
extern float g_pl_fuel_to;
extern int g_pl_mask, g_pl_repair;
extern float g_sec_next;
extern float g_disc_next;
extern char g_gdb_path[PATH_CAP];
extern int g_pit_window;
extern Strat *g_strat;
extern int g_strat_n, g_strat_room;
void pose_now(const Bot *b, float pos[3], float rot[9]);
void lf_journal(void);
void pose_model(const Bot *b, float pos[3], const float rot[9]);

/* ai_lines.c: the AI's lines. */
int wp_line(int index, TrackPoint *out);
void yaw_rot(float yaw, float rot[9]);
void heading_fwd(float yaw, float *fx, float *fz);
void snap(Bot *b, float hint);
int nearest_branch(float x, float z, int branch);
int branch_near(float x, float z);
int nearest_any(float x, float z);
int lane_join(const Bot *b, int *branch_out);
int ahead_of(const Bot *b, int branch);
void wp_center(const TrackPoint *p, float out[3]);
int at_lat(int index, float lat, float out[3]);
extern float *g_aw_score, *g_aw_dl, *g_aw_dr;
extern unsigned char *g_aw_sec;
extern int g_aw_n, g_aw_ok;
extern float g_aw_L;
extern float g_tline_s[3];
extern int g_ucy;
extern float g_sc_rel[2];
extern float g_draft_stick;
int track_lines_n(void);
extern int g_wlam_n, g_wlam_on, g_wpass, g_wpass_i;
extern float g_wk;
void wet_line_start(void);
int floats_in(const char *p, float *out, int max);
extern int g_aw_pitlanes;
void aiw_lines(void);
float line_lat(const TrackPoint *p, int mode);
extern AiVeh g_veh0;
extern AiVeh *g_veh[AI_VEH_MAX];
extern AiVeh *AV;
extern PerfT *PT;
extern float *g_lane_d;
float lane_d(int w);
void geo_build(int n);
extern unsigned g_ls_builds, g_ls_moved;
extern uint64_t g_ls_us;
void lines_build(void);
void brake_back(float *v_wp, int n);
extern int g_build_lines;
void bake_speeds(void);
void wet_line_step(void);
extern float *g_mk_lo, *g_mk_hi, *g_mk_v, *g_mk_until;
extern int *g_mk_who;
extern int g_mk_n;
void marks_reset(void);
float car_span(void);
int mark_open(int k);
void post_mark(const Bot *b, int self);

/* ai_perf.c: the AI's vehicle values and performance tables. */
void av_set(AiVeh *v);
void veh_defaults(AiVeh *v);
AiVeh *veh_of(const Bot *b);
void bot_point(const Bot *b, float out[3]);
AiVeh *veh_sel(const Bot *b);
extern float g_pl_ep;
extern float g_pl_vprev[3];
extern float g_pl_gacc[3];
extern float g_pl_tok;
extern float *g_kap[3], *g_kv[3], *g_glat[3], *g_gn[3], *g_glong[3], *g_grip, *g_grip_pl[2];
extern int *g_ctri;
extern unsigned g_curv_serial;
extern int g_curv_n;
extern int g_lap_known;
extern float *g_len3;
extern float *g_rad;
extern unsigned *g_geo_stamp, g_geo_clock, g_perf_ver;
extern int g_geo_n;
extern int g_cl_live_on;
extern float g_cl_live;
float corner_v(float kap, int i, int s);
extern unsigned g_cv_hits, g_cv_miss, g_cv_checked, g_cv_bad;
float e_cv_cached(WalkEnv *E, CvEntry *cache, float kap, int i, int s);
float e_decel_at(const WalkEnv *E, float v, float kap, int i);
float decel_at(float v, float kap, int i);
float accel_at(float v, float kap, int i);
float table_speed(float kap);
void perf_build_mode(PerfT *t, int reference);
void perf_build(PerfT *t);
float skill_scale(void);
void load_params(void);
extern float *g_bh_v;
extern int g_bh_n;
extern PerfT g_bh_perf;

/* ai_field.c: the AI's field. */
extern int g_form;
void leave_slot(Bot *b);
void pull_car(Bot *b);
void capture(Bot *b);
void plant(Bot *b);
extern AiHooks g_hk;
void form_check(Bot *b, int place, int field);
void talent_player(Bot *b);
int veh_for(const char *file, int body);
extern unsigned char *g_wk_remote;
extern int *g_wk_pit, *g_wk_spot;
extern int g_wk_room;
extern int g_pl_pit, g_pl_spot, g_pl_grid, g_slots;
void stall_wp(Bot *b);
extern float g_stamp[GAME_OPPONENTS_MAX];
void session_done_test(Bot *b, double crossing);
int bot_status(const Bot *b);

/* ai_pits.c: the AI's pit strategy and stops. */
float unit_rand(void);
void season_plan_read(void);
/* ---------- The field of the weekend ---------- Entries drawn this weekend: the opponents of the session's setup, then
   one per Add AI; an entry booted out of the session (Boot) does not come back at the next session. The car of entry d
   is the vehicle slot 1 + d (the player is slot 0, the garage search's "slot"). */
void park_home(Bot *b, const char *why);
void cross(Bot *b);
void plan_session(Bot *b);
int bot_stop_state(const Bot *o);
int stall_mate(const Bot *b, int j, StallMate *m);
void stall_note(const Bot *b, const char *what);
const char *mate_name(int who, char *buf, size_t cap);
void stall_wait_lap(Bot *b, int f);
float line_wet_of(const Bot *b);
void decide_pit(Bot *b);
void service_plan_of(const Bot *b, const AiVeh *v, int *mask, int *repair);
int lane_busy_behind(const Bot *b, const float *player, float player_speed);
int end_like_race(const Bot *b);
int exit_push(const Bot *b);
int garage_exit(Bot *b, float clock, const float *player, float player_speed);
void bot_ref(const Bot *b, float out[2]);
void serve_home(Bot *b);
int svc_menu(const Bot *b, const AiVeh *v);
void jack_lifts(const AiVeh *v, int menu, float t, float tyres, float l[4]);
void bot_jack_windows(const Bot *b, int mask, float up[4], float down[4], int lifted[4]);
void crew_track(Bot *b, float clock);
void service_start(Bot *b);
void begin_stop(Bot *b);
int lane_door_of(int w, const TrackPoint *p, int lane_in);
int lane_door(int w, const TrackPoint *p);
void exit_line(Bot *b);
void pit_out_line(Bot *b);
int slot_into(int armed, int stub, int slot, const TrackPoint *p);
/* Pit decision under the caution, pits open (spec_stands 3.5): a finished car or one that has to pit for damage; worn
   tyres (the four wear grips under 0.815 on average, or half the PitWindow gone); in a race, fuel that would cross a
   multiple of a full tank on the next lap, under 2 laps of fuel, or a full tank now reaching the end (splash). */
int fuel_laps(float litres);
int session_laps(void);

/* ai_drive.c: the AI's driving along its line. */
float point_lat(const TrackPoint *p, const float *pos);
/* The pit exit's line crossed (the trigger XPITOUT of the scene: the game's message PITSTOP with the code -25, for the
   field's slots 0 to 103, the safety car never). Event 5 to the controller: a car that drives (its state not 0: the
   port's lane states and its cars on the track, the formation's and the caution's modes run through the lane) has two
   settings back to (2 ; 1) (port: none); out of the rolling formation (states 17 and 20), under no caution beyond its
   pending state (yellow <= 1), its line asked by a forced request at 0.005 a tick, 9 when its stall is on the + side,
   else 7 (one driving line: refused, it keeps 8), and its state the free race's (6: a 24 or a 25 leaves the formation's
   mode here, its grid slot still aimed, 0x57BC, which only the approach's end and the placements clear), else the
   caution's queue (21: the port's caution keeps its own states); in every case its line speed 500 (the lane's limit Vp
   lifted: it accelerates from here, not from the end of the pit branch), the lateral offset forced to 0, the approach
   disarmed, out of the lane's register. Then the lane's exit for its pit object: a car marked in the pits leaving under
   the exit's red light in a race, with Flag Rules, is disqualified, without a message (spec_drapeaux_joueur 3.13); the
   mark goes. */
int line_ask(Bot *b, int line, float rate, int forced, float hold);
int choose_gear(void);
void line_request(Bot *b, int line, float rate);
void road_band(const TrackPoint *p, float *lo, float *hi);
int follow_next(const Bot *b, const TrackPoint *p, int cur);
void reacquire(Bot *b);
float car_lat(const Bot *b, const TrackPoint *p);
int nearest_mode(const TrackPoint *p, float lat);
int lane_state8(const Bot *b);
void choose_line(Bot *b, int self, const float *player, float clock);
void aim_slot(float speed, float geo, int *slot, float *frac);
extern float *g_lrn_lat, *g_lrn_spd;
extern int g_lrn_n;
extern unsigned g_lrn_serial;
extern char g_lrn_written[PATH_CAP + 136];
extern char g_lrn_read_last[PATH_CAP];
extern int g_lrn_read_n;
void rho_step(Bot *b);
void step_lat(Bot *b);
void aim_prepare(Bot *b);
void aim_bounds(Bot *b);
void aim_steer(Bot *b, PhysInput *in);
int line_side(int line);
int line_side_next(int line);
float kap_avg(int i, int side);
int pit_limited(const Bot *b);
int bot_state8(const Bot *b);
float relax_of(const Bot *b);

/* ai_learn.c: the AI's learning of the track. */
void lrn_room(void);
void lrn_read(Bot *b);
extern int g_learning;
float lrn_lat_at(const Bot *b, int w, const TrackPoint *p);
extern unsigned g_lrn_steps;
extern uint64_t g_lrn_us;
void lrn_step(Bot *b, int w, float lat, int first, int depth);
void lrn_lap(Bot *b);
void lrn_begin(Bot *b);

/* ai_walk.c: the AI's braking walk. */
void walk_ab_reset(void);
int approach_on(const Bot *b);
float drafting(const Bot *b, const PerfT *pt);
void walk_in(const Bot *b, int self, const void *car, WalkIn *w);
extern WalkJob **g_walk_job;
extern int g_walk_room, g_walk_check;
extern unsigned g_walk_ahead, g_walk_taken, g_walk_again, g_walk_waits, g_walk_checked, g_walk_bad;
extern WalkTrial g_wab;
extern int g_wab_mode;
extern uint64_t g_wab_t0;
extern AiTelemetry g_telem;
void telem_row(const PhysInput *in, float dt);
void walk_item(void *arg, int k, int lane);
void plan_speed(Bot *b, int self);
float sign_damper(Bot *b, float h);
extern int g_ai_arcade;
extern float g_form_t0, g_vf, g_vp_form;
extern float g_park_a;
extern int g_file[2][GAME_FIELD_MAX], g_file_n[2];
extern float g_ts;
extern float g_follow_t;
extern float g_roll_d;
extern int g_files_load;
extern PlayerFile g_fpl;
extern QueueLead g_lead;
extern int g_sc_off;
extern float g_sc_out_t;
extern int g_pl_followable;
extern int g_sc_body;
extern char g_sc_dir[PATH_CAP], g_sc_livery[64];
extern int g_yel_prev, g_yel_track;
extern float g_tstar;
extern int g_pl_ystat, g_pl_passes, g_restart_head, g_restart_crossed, g_ydouble;
extern float g_pl_side;

/* ai_laps.c: the AI's laps and sectors, its place, the engines' start and lights, and the player's timing the AI reads. */
void lines_find(void);
void bot_line_init(Bot *b);
int pl_place(float out[3]);
float lap_len(void);
int ent_ok(int e);
float ent_x(int e);
float ent_prog(int e);
float ent_v(int e);
float ent_a(int e);
void ent_point(int e, float out[3]);
int ent_follow(int e);
int ent_grid(int e);
float aiw_score(int w, const TrackPoint *p);
int aiw_sector(int w, const TrackPoint *p);
float wrap_lap(float s);
float lap_s(int w, const float pos[3], int *sec);
float bot_lap_s(const Bot *b, int *sec);
float s_cut(float s, int tsec, int aiw_sec);
float s_hold(float s, int tsec, int aiw_sec);
void bot_place(Bot *b, float s, int sec);
int bot_line(Bot *b);
extern float g_pl_tx[3];
extern int g_pl_timed, g_pl_trig;
extern double g_pl_cross[TRIGGER_N];
int player_line(void);

/* ai_formation.c: the safety car and the formation. */
void form_reset(void);
/* The driver's name of AI car index (-2 the safety car), "" none. */
Bot *sc_bot(void);
void sc_arrive(Bot *b);
int lane_entry(void);
int parity_line(int grid, int pole_side);
/* A line change asked as the game asks it (spec_peloton 4.12): refused while the last change is held, with one driving
   line for anything but the dry line (except in the caution's modes 21 and 22, while the safety car leads, and for the
   safety car itself); unless forced, refused with one line toward a side where a car is alongside (side timers), and
   with several lines when a car alongside is between the car and the new line. Accepted: a fade at rate per tick from
   the old line, held for hold s (10.5 - 6.5 aggression when 0). */
int sc_is_on(void);
int form_partner(int file, int rank);
int file_index(int e, int f);
int queue_index(int e);
int near_on(const float pos[3], int branch);
int pits_at(const float pos[3]);
void sc_park_home(void);
int sc_in_session(void);
int sc_wants_ticks(void);
void sc_preload(void);
void sc_activate(int formation, int pole_side);
void sc_control(Bot *b, float clock);
void form_follow(double clock);
float file_speed(Bot *b);
int slot_aligned(const Bot *b);
void put_on_slot(Bot *b);
int slot_wp_of(const Bot *b, int *stub, float pos[3]);
extern int g_sc_remote;
extern AiRemoteFn g_remote_fn;
extern AiRemoteCrossFn g_remote_cross_fn;
extern void (*g_sc_cross_hook)(int line, double crossing);
void sc_remote_tick(Bot *b, float dt, double clock);
void sc_lap_seam(Bot *b, float fx_was, int crossed);
void form_track(float dt, double clock);
int slot_approach(Bot *b, float *want);
extern int g_rr_why;
extern float g_rr_s;
extern int g_rr_calls;
int roll_ready(double clock);

/* ai_yellow.c: the caution. */
void wp_dir(int w, const TrackPoint *p, float u[3]);
void yel_pit_decision(Bot *b);
void sc_line_event(void);
void post_full(const Bot *b, int self, float hold);
void line_event(int e, double clock);
void yellow_tick(double clock);
/* ai_formwatch.c: the test's watch of the queue, read only (ai_set_formwatch). */
void formwatch_tick(double clock);
void yel_drive(Bot *b, int self);
extern float *g_ref_v, *g_ref_t;
extern int g_ref_n;
extern float g_ref_lap;

/* ai_reactions.c: the AI's path and reference lap, its mistakes and reactions. */
void ref_build(const float *v_back, int n);
int spin_passes(void);
void arm_mistake(Bot *b);
void slip_freeze_mark(Bot *b, float dt);
void slip_reaction(Bot *b, float *thr);
void pedal_pass(float error, float a3, float a4, const Bot *b, float coast, float hold, float bmax, int fwd,
                float *throttle, float *brake);
float blend3(float hist[3], int i, float now, float w0, float w1, float w2, float div);
void wait_pedals(Bot *b, float *thr, float *brk);
extern AiRemoteKickFn g_remote_kick_fn;
extern int g_react_by;
void route_reactions(void);
extern int g_aiai_due;
extern int g_coll_player;

/* ai_traffic.c: the AI's traffic. */
void build_free(void);
/* Start of the tick's bounds: the reachable range +- 2 m, then the far band of the waypoints within
   0.5 v + 10 m and the road band within 1.5 v + 20 m (at most 2n + 5 waypoints from W0), each relative
   to its own line and re-centred on the aimed waypoint's line. The far band applies on the aim's branch;
   the road band once the car is within 2 m of the road (the edge pulled in 3.5 m on a side with a car
   alongside). Both narrow through the bound primitives, so the bounds never cross. */
int lower_hi(Bot *b, float x);
int raise_lo(Bot *b, float x);
void opp_place_reset(Bot *b);
void grid_place(int key, const void *state);
void set_traffic(int self);
void ai_contact(int id, float z_local, int mech);
void ai_track_ctx(const Bot *b, PhysAiTrack *t);
/* Free distance ahead of every waypoint on each side (0 low / width_l, 1 high / width_r) at whole
   lateral steps k = 1..7 m: the road ahead until the first waypoint whose half-width on that side
   is k or less, at most 500 m. k = 0 is always 500. */
void free_point(int i);
void crash_recovery(Bot *b);
void bot_removal(Bot *b, int release);
void fade_advantage(Bot *b);
const float *pl_register(const float *drive_pos);
float ro_wp_s(int w);
void order_step(const float *player);
void traffic_step(Bot *b, int self, const float *player, float player_speed, float clock, float dt);

/* ai_steps.c: the AI's steps besides the traffic. */
/* The port's animated crew of an AI car (ai_crew_stop): called once the car is in the lane for its stall (the game's
   state 2 of a stop), until it is back on the track or in its garage; the car's approach when its point R comes within
   30 m of its stall's mark, as the player's crew's lollipop man waves it in; its wheel centres from R at the call (the
   car loaded: its step). Nothing of the simulation reads these. */
int stall_taken_by(const Bot *b, int *state);
float track_heading(const TrackPoint *p);
/* ---------- Traffic on a one-line AIW: neighbours, gap keeping, passing by lateral bounds ---------- */

void start_lanes(const float *player, float clock);
void grid_rev(Bot *b, float dt);
void recover_step(Bot *b, float clock);
void retire_check(Bot *b, float clock);
void retire_aim(Bot *b);
int retire_braking(const Bot *b);
void warn_behind(Bot *b, int self, float clock, int step);
void step_marks(float clock, float dt);
void lane_journal(Bot *b, const float *player, float player_speed);
void approach_stall(Bot *b);
extern float g_player_wake[3];
void draft_update(void);

/* ai_tick.c: the AI's tick. */
void bots_room(int cap);
extern int g_lf_watch;
void ai_tick(float dt, int release, float pit_vp, double clock_s, const float player_pos[3], float player_speed, int pit_open);
int ai_general_pass(float t_into_call);
void test_fuel_step(float clock);

/* ai_plugin.c: the AI's plugin point (docs/AI_PLUGIN.md). Without a plugin named in the profile, and when one cannot
   be used, each of them does nothing. */
void ai_plugin_start(void);
void ai_plugin_end(void);
void ai_plugin_add(const Bot *b);
void ai_plugin_boot(int slot);
/* The AI's tick begins (ai_tick): the session's clock at the tick and its length, which the snapshots of its sub-steps
   are stamped from (the physics' step hook, ai_plugin.c). */
void ai_plugin_tick(double clock_s, float dt);

/* ai_player.c: the player's car under the AI. */
void pl_reset(Bot *b, int pit_state, int approach, const AiPlayerService *svc, double clock);
void pl_sync(Bot *b, float clock);
void pl_prologue_offset(Bot *b);

/* ~Slicks In The Wet: the factor of the tables' capacities at v, the grip a slick keeps in the wet at that speed over
   the WetLatLong the tables were built with (physics.h phys_slick_table_ratio, written once for the controller and the
   walks); 1 without a slick on a wet track. */
static inline float perf_slick(const PerfT *pt, float v) {
    return pt->sw_on ? phys_slick_table_ratio(pt->sw_w, pt->sw_g, pt->sw_s, v) : 1.0f;
}

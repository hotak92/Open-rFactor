/* SPDX-License-Identifier: MPL-2.0 */
/* Copyright (c) 2026 retromodding90 and the Open-rFactor contributors */
/* The race (race.h): the session's state, the sessions of the weekend, the player's place and crash recovery, the
   chat, the step of the race (race_update, the steps run, the pause and the time's speed), the exit menu, the HUD's
   views and the commands of the frame. The rest is in the race_*.c files, by system; race_internal.h is what they
   share. */
#include "race.h"

#include "ai.h"
#include "apps.h"
#include "cockpit.h"
#include "common.h"
#include "controls.h"
#include "crew.h"
#include "display.h"
#include "fsutil.h"
#include "gamerand.h"
#include "garage.h"
#include "glview.h"
#include "hud.h"
#include "lang.h"
#include "lights.h"
#include "loadbar.h"
#include "net.h"
#include "netreplay.h"
#include "objects.h"
#include "occl.h"
#include "particles.h"
#include "physics.h"
#include "prof.h"
#include "profile.h"
#include "rainfx.h"
#include "replay.h"
#include "scalar.h"
#include "sky.h"
#include "results.h"
#include "season.h"
#include "ffb.h"
#include "rearview.h"
#include "rfm.h"
#include "settings.h"
#include "shadows.h"
#include "simthread.h"
#include "plat.h"
#include "port.h"
#include "sound.h"
#include "spotter.h"
#include "spin.h"
#include "splash.h"
#include "steering.h"
#include "stepin.h"
#include "studio.h"
#include "track.h"
#include "vec3.h"
#include "vfx.h"
#include "water.h"
#include "weather.h"
#include "weather_fx.h"
#include "camera.h"
#include "cinema.h"
#include "pylon.h"
#include "drone.h"

#include <math.h>
#include <stdlib.h>
#include <strings.h>

#include "simmath.h" /* last: the C library's transcendental functions are poisoned after it */

#include "race_internal.h"

int g_active;
int g_driving;
/* A session without the local player's car (the kiosk's QuickRace, the game's player flag cleared; spec_petits_systemes
   9): the player's car is loaded (the AI's vehicle 0) but is no car of the field: not in the order, the results, the
   pictures or the sounds, no garage, never driven; the cameras watch the field's cars. */
int g_no_player;
/* The player's pit and garage spot for the weekend (ai_player_garage), -1 without. */
int g_spawn_pit = -1;
int g_spawn_spot = -1;
int g_watch = -1;
int g_monitor;
float g_look_yaw, g_look_pitch;
/* Glances of the driving cameras (spec_reglages C.2): pitch (up +), heading (right +), roll (right +) and the
   look commands held. */
float g_glance[3], g_look_cmd[6];
float g_eye[3];
int g_eye_valid;
float g_swing_yaw;
float g_pos[3];
float g_rot[9];
char g_race_status[640];
char g_message[96];
float g_message_time;

VehCams g_vc_player, g_vc_watch;
const VehCams *g_vc = &g_vc_player; /* cameras of the car being followed */
TrackCam g_tcam[TRACK_CAMS];        /* TrackingCams in file order, then StaticCams in file order */
int g_tcam_count, g_tcam_tracking;
int g_tcam_cur = -1;
const TrackCam *g_view_tc;          /* the trackside camera of the view being prepared (its listener) */
float g_tc_t;                       /* path parameter of the current TrackingCam */
int g_tc_dir = 1, g_tc_path_init, g_tc_reset;
int g_tmode = 9, g_tmask = 1;       /* trackside mode: 1, 2, 4, 8 = that group, 9 = CYCLE */
int g_tcycle_laps = -1;
int g_spectator, g_spec_presses, g_spec_pending;
/* The drone camera in place of the spectator cameras (port choice ~Drone Camera, drone.h): flown while g_drone is set
   with the spectator mode on the track's cameras (drone_on). The view shown last, for its start (prepare_view): eye,
   aim, up, lens and move, and when. */
int g_drone;
float g_dv_eye[3], g_dv_target[3], g_dv_up[3], g_dv_vel[3], g_dv_fov, g_drone_vel[3];
uint64_t g_dv_us;
int g_dv_ok;
/* The multiplayer's mode (race_net_mode: 0 off line, 1 the server, 2 a client), and the server's Must Be Stopped and
   Forced Driving View (spec_multijoueur 8.7: its information's bits, applied by every machine, the host's too):
   race_net_rules. */
int g_net_mode, g_net_must_stop, g_net_forced_view;
float g_swing_pitch;
int g_camera;      /* current view */
/* A cinematic script holds the cameras (CAMERA_ACQUIRE_CONTROL): the track camera's automatic choice stops
   (spec_mods_seuls 3). */
int g_cam_held;
int g_vcam;        /* vehicle camera kept while the view is on the track's cameras */
int g_drive_k = 1; /* Driving Cameras index: 0 nose, 1 cockpit, 2 TV cockpit */
int g_onboard;
float g_lc_ang[3]; /* smoothed world pitch, heading, bank of an attached camera */
int g_lc_valid;
int g_rear_look;
float g_steer_input; /* the player's steering input, -1..1: what turns their steering wheel */
int g_last_follow = -2;
float g_fvel[3];   /* world velocity of the followed car */
/* g7 (spec_retros_cockpit 6): the cockpit's vibration, its phases moved once a frame by the game time of the camera
   tick (g_frame_time, the change of the drawn clock, summed by cameras_step), and this frame's offset (world axes, the
   cockpit's eye; car axes, the rear view's eye) and rotation vector (car axes), set while the steps do not run. */
RvVibration g_vib;
float g_frame_time, g_vib_world[3], g_vib_local[3], g_vib_rot[3];

/* OrientationRate: an exponential approach per second, integrated in 1/512 s substeps. */
float smooth_angle(float cur, float target, float rate, float dt) {
    int n = (int)(fabsf(dt) * 512.0f) + 1, i;
    float h = fabsf(dt) / (float)n, f = 0;
    for (i = 0; i < n; i++) f = sim_fminf(1.0f, f + rate * h * (1.0f - f));
    return cur + f * wrap_pi(target - cur);
}
const char *const k_session_names[] = {"Test Day", "Practice 1", "Practice 2", "Practice 3", "Practice 4", "Qualifying", "Warmup", "Race"};

Session g_sessions[SESSIONS];
int g_session_count, g_session;
/* The session clock, seconds into the session: a double, the sum of each step's game time at 53 bits, as the game's end
   of frame adds the frame's (one of the functions that put the x87 at 53 bits: spec_multicorps 23, 26). The frame's
   code runs at Direct3D's 24 bits: an operation on the clock there is rounded to a float at once (CLK24), before it is
   compared or worked on further; a comparison of the clock itself is exact. The groups of the world pass (simeval.h)
   work on it at 53 bits. */
double g_clock;
int g_over;
int g_checkered; /* the player took the checkered flag in this race */
RaceWeekend g_weekend;
int g_sim_done;            /* the end of the session was simulated (Finish Session): every car is done */
int g_left_garage;         /* the player's car went out on the track since it was last put in the garage */
float g_time_scale = 1.0f; /* the session's time scale (the weather's) */
/* Pause and Time Acceleration (spec_commandes 11.2, 11.3; read by the main loop, main.c): the session paused by the
   command, and the game's time scale (1 or 30; the "*" after the monitor's session time), kept from one session to the
   next (M). Toggle use of hardware plugins (spec_commandes 15): its switch, on at the start (M). */
int g_paused;
float g_time_acc = 1.0f;
int g_hw_plugins = 1;
/* ArcadeSupport (PLR, 0 by default, 0 to 255; spec_petits_systemes 1), read at each session's start: not 0, no false
   start (the player's brake and clutch held, phys arcade_hold) and no formation upkeep at a rolling start; 1, the
   hardware plugins switched off at the player's finish. */
int g_arcade;
int g_exit_menu, g_exit_sel; /* the menu of Escape in the car (spec_menus_seance_options 2.9) */
static int g_exit_was_paused;       /* The session was paused already when that menu opened */
void (*g_next_hook)(int from_kind, int to_kind); /* Next Session's hook (apps.c: the championship) */
/* The career's hooks (apps.c, spec_carriere 2, 3): a session begins (Steward::Restart), a session closes, the race is
   restarted. Then what the steps count for it: the player car's time above 1 m/s under the player's control and under
   another (+23576 / +23572, reset at each session), its timed laps and its disqualifications not yet taken. */
void (*g_start_hook)(int kind, int grid);
void (*g_close_hook)(int kind, int laps, float best);
void (*g_restart_hook)(void);
float g_drive_own, g_drive_other;
int g_timed_laps;
/* The player's timed laps not yet paid, grouped by the AIW's reference lap time at each line crossing (the time the
   career's lap gain takes): it only changes when the player takes the track again. */
float g_timed_T[32];
int g_timed_k[32], g_timed_n;
float g_weekend_m;
char g_restart_note[64];   /* test log: what last started the race again */
int g_grid_slot0;          /* the player's grid slot of the weekend's setup, before any qualifying */
char g_player_veh_path[PATH_CAP];      /* the player's VEH */
int g_temp_body = -1;           /* Delay Vehicle Graphics: the temporary vehicle's body this track (-1 not tried yet) */
static void learn_read_note(void);
void start_field(int on_grid) {
    /* The AI reads the session's kind for its pit (the qualifying order in a race). */
    push_race_control();
    /* ~AI Player Physics: local sessions only (docs/AI_PLAYER_PHYSICS.md, "The choice"). */
    ai_set_full_physics(phys_full_wanted() && !net_active());
    ai_start(g_weekend.grid_slot, on_grid);
    field_sounds_prepare();
    pitboxes_update();
    results_field();
    learn_read_note();
}

/* Timing from the SCN trigger volumes. */
int g_lap;
float g_lap_start = -1.0f;
int g_s1_seen; /* race: 1 once past the sector 1 line since the green, 2 once past the finish line */
AiScore g_pl_score; /* where the player stands for the order (spec_classement), held once retired */
float g_last_lap, g_best_lap;
float g_sector[2];
/* HUD timing (spec_hud 7.1): the sector the car is in, the last crossing of each timing point ([0] the line, [1] and
   [2] the sector lines, cumulative from the line), the same points on the best lap, the best lap it beat. */
int g_cur_sector;
float g_split_now[3], g_best_split[3], g_prev_best, g_line_clock = -1.0f;
/* HUD damage picture: the dent severity of the eight places round the body (RaceHud.dent) and the wings knocked off. */
int g_zone_dent[8];
int g_wing_gone[2];
int g_in_pits;
int g_race_started;
char g_pit_group[64];
int g_limiter;
int g_limiter_hint = 1; /* The hint of the limiter left on, once in the run */
int g_horn; /* the Horn command held (the car's horn flag, spec_commandes 7.2) */
float g_seat[2], g_mir_adj[2];
int g_seat_dirty, g_seat_unsaved, g_seat_quiet;
/* Toggle Mirror (spec_commandes 7.3): the Rearview value to write (-1 none) and the rear view's picture to clear once. */
int g_rearview_set = -1, g_mirror_clear;
/* The cameras' manager (spec_commandes 10): the car watched from one's own (View Next / Previous / Original Vehicle; -1
   one's own), Push To change camera view's own latch, the swingman's adjustments (spec_cameras 1.6, 4.4: its
   orientation offset pitch and heading, its radius; kept from car to car, set 0 until first moved), the free view (on,
   its pitch / heading / bank and their speeds, its offset in the camera's axes (right, up, forward), its zoom on the
   field of view) and the frame's Cam Move offset with the free view off (right, down, forward, metres). */
int g_drive_watch = -1, g_cc_armed = 1;
int g_swing_set;
float g_swing_ori[2], g_swing_r;
int g_free;
float g_free_ang[3], g_free_spd[3], g_free_off[3], g_free_zoom = 1.0f, g_cam_move[3];
int g_headlights;
/* The steward's night check (spec_phares 4): the 40 Hz accumulator, the warnings' time, the warning of the last pass,
   and the headlights it lights itself while the game drives the car. */
float g_dark_acc, g_dark_t;
int g_dark_was, g_auto_lights;
int g_trig_step; /* the lines the player's car met this step (timing) */

float g_view_eye[3], g_view_target[3], g_view_up[3];
int g_view_valid;
float g_mass = 1000.0f;
/* The gear the heard car's gear-change sounds compare with, and whose it is (0 the player's car, 1 + i the AI car i, -1
   none yet). The game's gear-change sounds are events of each car's own gearbox (the player's and the AI's, spec_son
   4.3), never of a gear set by a reload or of another car heard before: when the car heard changes, or its car is
   reloaded (sound_gear_owner(-1, ...)), the comparison starts again from its gear without a sound. */
int g_sound_gear, g_sound_gear_car = -1;

void sound_gear_owner(int car, int gear) {
    if (car == g_sound_gear_car) return;
    g_sound_gear_car = car;
    g_sound_gear = gear;
}
/* What the tyre sounds read of the player's car (spec_son 3.1): the game copies its wheels' g, Fmax, sliding speed and
   ground block into the vehicle at the car's 40 Hz tick, and the sounds of each frame read that copy. Taken here at the
   player's 40 Hz pass; the sounds never read the physics between two passes. */
TyreSoundOwner g_snd_tyre;
int g_sound_start;
/* The loudest hit of the player's car since its last sound frame: its impulse in the first law's terms (hit_sound_j),
   what it met (SOUND_HIT_*) and its point in car space. */
float g_hit_j;
int g_hit_kind;
float g_hit_pt[3];
int g_green_said;
float g_downshift_time;

/* The session's messages in log.txt ("msg:" lines, written with the relocations' journal, race_simlog_take): the
   steward's warnings, penalties and disqualifications can be read back from a test run. */
char g_msg_notes[2048];
int g_msg_notes_len;

/* Messages go to the HUD's message centre (level 3, white), as the game posts them. */
void say(const char *text) {
    int n;
    str_copy(g_message, sizeof(g_message), text);
    g_message_time = 4.0f;
    hud_message(text, 3);
    replay_message(g_clock, 0, text, 3);
    n = snprintf(g_msg_notes + g_msg_notes_len, sizeof(g_msg_notes) - (size_t)g_msg_notes_len, "msg: %s (t %.2f s)\n", text, g_clock);
    if (n > 0 && g_msg_notes_len + n < (int)sizeof(g_msg_notes)) g_msg_notes_len += n;
    else g_msg_notes[g_msg_notes_len] = 0;
}

/* The chat box's colour of a line: with Colorcode Chat (the profile's Multiplayer.ini, on by default) the colour of the
   vehicle whose current driver's name begins the line (the first in the order of the vehicles, the player's then the
   field's), from the game's table of 132 dark colours (red, green and blue in steps of 0x11 up to 0x55, a^2 + g^2 + b^2
   <= 30, black left out), the entry 17 (slot + 1) mod 132; opaque black when no driver begins it; without the option,
   the font's (0). ARGB. */
unsigned chat_color(const char *line) {
    static unsigned table[132];
    static int made;
    char dir[PATH_CAP], path[PATH_CAP], file[PATH_CAP], name[64], team[8], cls[8];
    int on = 1, slot = -1, i;
    apps_driver(name, sizeof(name), team, sizeof(team), cls, sizeof(cls));
    snprintf(dir, sizeof(dir), "%s/UserData", plat_own_root(apps_root()));
    if (find_ci(dir, name, path, sizeof(path)) && find_ci(path, "Multiplayer.ini", file, sizeof(file))) on = ini_int(file, "Colorcode Chat", 1);
    if (!on) return 0;
    if (!made) {
        int n = 0, r, g, b;
        for (r = 0; r < 6; r++)
            for (g = 0; g < 6; g++)
                for (b = 0; b < 6; b++)
                    if (r * r + g * g + b * b <= 30 && (r || g || b) && n < 132)
                        table[n++] = 0xFF000000u | ((unsigned)(0x11 * r) << 16) | ((unsigned)(0x11 * g) << 8) | (unsigned)(0x11 * b);
        made = 1;
    }
    if (!g_no_player && strncmp(line, player_driver_now(), strlen(player_driver_now())) == 0) slot = 0;
    for (i = 0; slot < 0 && i < ai_count(); i++) {
        const char *d = ai_bot_name(i);
        if (strncmp(line, d, strlen(d)) == 0) slot = ai_slot(i);
    }
    return slot < 0 ? 0xFF000000u : table[(17 * (slot + 1)) % 132];
}

static void chat_line(const char *text) {
    char name[64], team[8], cls[8], line[128];
    apps_driver(name, sizeof(name), team, sizeof(team), cls, sizeof(cls));
    /* "<name>: " then the text ("%s: "), the name at most 63 characters and the line 127. */
    name[63] = 0;
    snprintf(line, sizeof(line), "%s: %s", name, text);
    /* The session's chat boxes: the line in its colour, the box's sound. */
    apps_chat_add(line, chat_color(line));
    sound_chat_in(1.0f);
    hud_message(line, 0);
    replay_message(g_clock, 0, line, 0);
    results_stream("Chat", g_clock, line);
    {
        int n = snprintf(g_msg_notes + g_msg_notes_len, sizeof(g_msg_notes) - (size_t)g_msg_notes_len, "msg: %s (t %.2f s)\n", line, g_clock);
        if (n > 0 && g_msg_notes_len + n < (int)sizeof(g_msg_notes)) g_msg_notes_len += n;
        else g_msg_notes[g_msg_notes_len] = 0;
    }
    ai_chat(line);
}

/* (test log) The field's cars that read a learned <scene>.ini at their start (Autocalibrate AI Mode). */
static void learn_read_note(void) {
    char path[PATH_CAP];
    int k = ai_learn_read_take(path, sizeof(path)), n;
    if (k <= 0) return;
    n = snprintf(g_msg_notes + g_msg_notes_len, sizeof(g_msg_notes) - (size_t)g_msg_notes_len, "learn: %d car(s) read %s (t %.2f s)\n", k,
                 path, g_clock);
    if (n > 0 && g_msg_notes_len + n < (int)sizeof(g_msg_notes)) g_msg_notes_len += n;
    else g_msg_notes[g_msg_notes_len] = 0;
}

/* A line typed in the chat's box: outside a network it is sent only while the AI learns. 1 when sent. */
int race_chat_typed(const char *text) {
    if (text && text[0] && net_active()) return net_chat_send(text);
    if (!g_active || !text || !text[0] || !ai_learning()) return 0;
    chat_line(text);
    return 1;
}

/* What Autocalibrate AI Mode says (ai.c's hook). The centre's messages and the chat's first line go through the
   dictionary; the AI's four other lines ("I can do better...", "Track Learning successful...", "I am currently hoping
   for...", "next lap will be my last") are printed with the exe's English format and posted through the chat, which
   looks nothing up: English in every language. */
void learn_event(int what, float value) {
    char text[160];
    switch (what) {
    case 1:
        chat_line(lang_tr("Track learning started.  Stay out of my way, human."));
        say(lang_tr("Learning mode Activated"));
        break;
    case 2:
        snprintf(text, sizeof(text), "I can do better. Off by %0.2f meters", (double)value);
        chat_line(text);
        break;
    case 3:
        say(lang_tr("Learning mode Deactivated"));
        break;
    case 8: {
        /* (test log) the learning car's lap: its error, the tolerance, the steps and their cost */
        unsigned steps;
        double us;
        float tol, err;
        int n;
        ai_learn_stats(&steps, &us, &tol, &err);
        n = snprintf(g_msg_notes + g_msg_notes_len, sizeof(g_msg_notes) - (size_t)g_msg_notes_len,
                     "learn: lap error %.2f m, tolerance %.2f m, %u steps, %.1f us each (t %.2f s)\n", (double)err, (double)tol, steps, us, g_clock);
        if (n > 0 && g_msg_notes_len + n < (int)sizeof(g_msg_notes)) g_msg_notes_len += n;
        else g_msg_notes[g_msg_notes_len] = 0;
        break;
    }
    case 7: {
        /* (test log) the file just written */
        int n = snprintf(g_msg_notes + g_msg_notes_len, sizeof(g_msg_notes) - (size_t)g_msg_notes_len, "learn: wrote %s (t %.2f s)\n",
                         ai_learn_file(), g_clock);
        if (n > 0 && g_msg_notes_len + n < (int)sizeof(g_msg_notes)) g_msg_notes_len += n;
        else g_msg_notes[g_msg_notes_len] = 0;
        break;
    }
    case 4:
        snprintf(text, sizeof(text), "Track Learning successful at %0.2f meters", (double)value);
        chat_line(text);
        break;
    case 5:
        /* The replies to the chat's "status" and "finish". */
        snprintf(text, sizeof(text), "I am currently hoping for %0.2f meters", (double)value);
        chat_line(text);
        break;
    case 6:
        chat_line("next lap will be my last");
        break;
    default:
        break;
    }
}

/* ---------- Toggle AI Control (spec_controle_ia) ---------- The command asks for a switch: to the AI at the next step,
   back to the player after the PLR's Driver Hotswap Delay with the countdown "AI Control: n second(s)" / "Player
   Control: n second(s)"; no new request while one waits. The AI drives the car with ai_player.c's controller and the AI
   physics (ai_player_take); the full model is frozen until the car is given back, posed in motion (ai_player_give).
   g_ai_due is the switch's clock (-1 none). The lap's control and aids word (spec 3.4): bit 0 the AI drove, bit 1 the
   player drove, then each aid's highest level (2 bits each: TC 2, ABS 4, Stability 6, AutoShift 8, Steering 10, Braking
   12; Clutch 14, Invulnerable 15, Opposite 16, SpinRecovery 17, AutoPit 18, AutoLift 19, AutoBlip 20), set once a
   second and at each switch, kept with the lap at the line (results). */
float g_ai_due = -1.0f;
unsigned g_ctl_word;
float g_ctl_next;
int g_ai_stops;
char g_ai_shown[48];
char g_ai_notes[1024];
int g_ai_notes_len;
float g_ai_log_next;

int g_pit_ai_stop; /* the brakes held for the rest of the AI's stop (counted by the AI): no second pit stop */
/* No AI Control 0 (spec_controle_ia 2.6): the player finished or disqualified, the black bars close in 0.5 s and the
   game goes back to the monitor 5 s later. The clock it began at (-1 none). */
float g_mon_t0 = -1.0f;

int pl_ai(void) {
    return ai_player_driven();
}

float pl_throttle(void) {
    return pl_ai() ? ai_player_throttle() : phys_throttle_input();
}

float pl_brake(void) {
    return pl_ai() ? ai_player_brake() : phys_brake_input();
}
static float g_test_minutes; /* test word "sesmins=N" (race_test_session_minutes): every session but the race N minutes */

void race_test_session_minutes(float minutes) {
    g_test_minutes = minutes > 0 ? minutes : 0;
}

/* A multiplayer client's weekend: the server's sessions (race_net_sessions), 0 none. */
int g_ns_n, g_ns_kind[8], g_ns_laps[8];
float g_ns_secs[8];

void build_sessions(const RaceWeekend *w) {
    static const char *const gdb_names[6] = {"Practice1", "Practice2", "Practice3", "Practice4", "Qualify", "Warmup"};
    static const float defaults[6] = {60.0f, 60.0f, 45.0f, 45.0f, 60.0f, 30.0f};
    int i;
    g_session_count = 0;
    if (g_ns_n > 0) {
        /* The server's weekend (spec_multijoueur 8.1, 9.3): its sessions, their lengths and lap limits as its race.c
           made them. */
        for (i = 0; i < g_ns_n; i++) {
            g_sessions[g_session_count].kind = g_ns_kind[i];
            g_sessions[g_session_count].seconds = g_ns_secs[i];
            g_sessions[g_session_count++].laps = g_ns_laps[i];
        }
        return;
    }
    if (w->test_day) {
        g_sessions[g_session_count].kind = SES_TEST;
        g_sessions[g_session_count].seconds = 0;
        g_sessions[g_session_count++].laps = 0;
        return;
    }
    for (i = 0; i < 6; i++) {
        char key[32];
        if (w->first_kind > 0) {
            /* A championship: Practice 1, Practice 2 to 4 as ticked (and the season's session), the qualifying and the
               warm-up always (Run Practice1 and Run Warmup not read); the weekend starts at the season's session
               (race_load), and Restart Weekend goes back to Practice 1 as the game's does. */
            int kind = SES_P1 + i;
            if (kind != w->first_kind && kind >= SES_P2 && kind <= SES_P4 && !w->run[i]) continue;
        } else if (!w->run[i]) {
            continue;
        }
        g_sessions[g_session_count].kind = SES_P1 + i;
        snprintf(key, sizeof(key), "%sDuration", gdb_names[i]);
        g_sessions[g_session_count].seconds =
            (g_test_minutes > 0 ? g_test_minutes : w->mp_minutes[i] > 0 ? w->mp_minutes[i] : scoring(key, defaults[i])) * 60.0f;
        snprintf(key, sizeof(key), "%sLaps", gdb_names[i]);
        g_sessions[g_session_count++].laps = i == 4 && w->mp_qual_laps > 0 ? w->mp_qual_laps : (int)scoring(key, i == 4 ? 12.0f : 0.0f);
    }
    g_sessions[g_session_count].kind = SES_RACE;
    g_sessions[g_session_count].laps = w->race_laps;
    g_sessions[g_session_count++].seconds = w->race_minutes > 0 ? w->race_minutes * 60.0f : 0;
}

const Session *session(void) {
    return &g_sessions[g_session < g_session_count ? g_session : 0];
}

int race_session_is_race(void) {
    return g_session_count > 0 && session()->kind == SES_RACE;
}

void refresh_pose(void) {
    /* While the AI drives, the car between its 40 Hz passes, as every AI car is drawn. */
    if (ai_player_driven()) ai_player_pose(g_pos, g_rot);
    else phys_pose(g_pos, g_rot);
}

/* The player's car's place at a pose of the model (world): its vehicle's 40 Hz object's position (+0x2898), which the
   full model's step writes at every step: the body's CG + R o, the whole car's CG aimed at by the placement
   (spec_controle_ia 16; under the AI the object's own position, its CG). The game's readers of a car's place take it:
   the lap distances and the order, the flags and the blue flag, the steward's cut track, the incidents, Vehicle
   Removal. */
void place_of(const float pos[3], const float rot[9], float x[3]) {
    float l[3];
    int k;
    if (ai_player_driven()) {
        ai_point(-1, x);
        return;
    }
    phys_place_offset(l);
    for (k = 0; k < 3; k++) x[k] = pos[k] + rot[k] * l[0] + rot[3 + k] * l[1] + rot[6 + k] * l[2];
}

void player_place(float x[3]) {
    place_of(g_pos, g_rot, x);
}

/* The player's scoring at the car's place. */
int player_score(AiScore *o) {
    float x[3];
    player_place(x);
    return ai_player_score(x, o);
}

/* CrashRecovery (PLR QUICK / MULTI CrashRecovery, default 3) for the player's car as for the AI (spec_replacements 2),
   every 0.125 s while it runs. Bit 2: upside down (up axis under 0.5) and under 5 m/s for more than 4 s, it is stopped
   and set back on its wheels where it is (heading kept, turned about its placement point). Bit 1: the pose (origin and
   the game's angles) is recorded each metre while every wheel has a ground triangle under it, at least three wheels on
   the car, under 45 degrees of lean, over 1 m/s and no failed check; every wheel without a triangle two checks running
   (a car beyond the map's edge or under it), or two or more of them for more than 24 checks (3 s), send it back to that
   pose, stopped, exactly there. A wheel off the ground keeps its triangle: a car lifted in a crash is not moved. A
   placement (garage, grid) clears the state; the first check then records the pose. Each check is followed by Vehicle
   Removal (player_removal). Returns 1 when the check ran. */
PlayerCrashRecovery g_crash;

void crash_reset(void) {
    memset(&g_crash, 0, sizeof(g_crash));
}

static int player_crash_recovery(float dt) {
    int bits = (int)settings_value("CrashRecovery", 3.0f), r, s;
    float uy, v;
    g_crash.t += dt;
    if (g_crash.t < 0.125f) return 0;
    g_crash.t -= 0.125f;
    if (g_crash.t > 0.125f) g_crash.t = 0;
    refresh_pose();
    uy = g_rot[4];
    v = phys_speed();
    if (bits & 2) {
        if (uy >= 0.5f || v >= 5.0f) {
            g_crash.flip_t = 0;
        } else {
            g_crash.flip_t += 0.125f;
            if (g_crash.flip_t > 4.0f) {
                float from[3];
                char why[64];
                memcpy(from, g_pos, sizeof(from));
                snprintf(why, sizeof(why), "up %.2f v %.1f", uy, v);
                g_crash.flip_t = 0;
                phys_recover_upright(spin_front_z(0));
                refresh_pose();
                g_eye_valid = 0;
                ai_reloc_note(-1, "crash-flip", from, g_pos, why);
            }
        }
    }
    if (bits & 1) {
        phys_wheel_surface(&r, &s);
        if (!g_crash.safe_ok || (s == 0 && r >= 3 && uy > 0.7071f && v > 1.0f && g_crash.fail_n == 0)) {
            float dx = g_pos[0] - g_crash.safe_pos[0], dy = g_pos[1] - g_crash.safe_pos[1], dz = g_pos[2] - g_crash.safe_pos[2];
            if (!g_crash.safe_ok || dx * dx + dy * dy + dz * dz > 1.0f) {
                memcpy(g_crash.safe_pos, g_pos, sizeof(g_crash.safe_pos));
                phys_pose_angles(g_crash.safe_ang);
                g_crash.safe_ok = 1;
            }
        } else if ((s == r && g_crash.fail_n > 0) || g_crash.fail_n > 24) {
            float from[3];
            char why[96];
            memcpy(from, g_pos, sizeof(from));
            snprintf(why, sizeof(why), "wheels %d without ground %d checks %d up %.2f v %.1f", r, s, g_crash.fail_n, uy, v);
            phys_recover(g_crash.safe_pos, g_crash.safe_ang);
            refresh_pose();
            g_eye_valid = 0;
            ai_reloc_note(-1, "crash-track", from, g_pos, why);
        }
        g_crash.fail_n = s <= 1 ? 0 : (g_crash.fail_n < 255 ? g_crash.fail_n + 1 : 255);
    }
    return 1;
}
int g_rp_player_slot;
int g_rp_ai_slot[RP_CARS];
int g_rp_mapped;          /* the mapping of a file is set */
/* Effects in a replay (spec_effets 15.2): the 40 Hz clock of the replayed passes, each car's compact state. */
double g_fx_rp_t = -1.0e30;
unsigned char g_fx_rp_state[RP_CARS + 1][VFX_STATE], g_fx_rp_on[RP_CARS + 1];
/* The remote cars' effects (protocol 15, race_fx_remote): each one's last compact state from its machine, its 40 Hz
   passes' clock. */
double g_fx_net_t = -1.0e30;
unsigned char g_fx_net_state[VFX_CARS][VFX_STATE], g_fx_net_on[VFX_CARS];
int g_rp_said;            /* "Instant Replay: <key>" said in this session */
int g_rp_instant;         /* an instant replay is running in this session */
int g_rp_saved_cam[6];
/* In the car, the watched car and the free view as the instant replay found them (the game keeps the focused vehicle
   and the free view's switch at its start and gives them back at its end when the player is in the car). */
int g_rp_saved_watch = -1, g_rp_saved_free;
/* The drone camera flying as the instant replay began (port choice ~Drone Camera): back with the camera at its end. */
int g_rp_saved_drone;
int g_rp_replay_mode;     /* a .Vcr is being played: the session is only its stage */
float g_rp_impact;        /* closing speed of a replayed impact on the followed car, for its sound */
double g_rp_obj_t = -1.0e30; /* replay time the track's free objects have been run to */
double g_rp_live;         /* session time an instant replay began at */
int g_rp_monitor_req;     /* Auto Monitor Replay: an instant replay asked at the return to the monitor */

/* The track's free objects (spec_circuits 4), below. */
float g_obj_acc;            /* session time the objects' 40 Hz pass has not run yet */
float g_ai_mass[RP_CARS];   /* AI cars' masses for their contacts with the objects (0: not read yet) */

/* The player's impacts of the step (race_update): each one's incident, the replay's message and the strongest
   for the hit sound; then the parts it lost. */
static void take_player_impacts(void) {
    PhysImpact im;
    int bits;
    float heard[10];
    memset(heard, 0, sizeof(heard));
    while (phys_take_impact(&im)) {
        float v = im.impulse / g_mass;
        netreplay_contact(im.rec_kind);
        incident(&im, heard);
        if (g_lf_contacts && im.rec_kind == PHYS_REC_CAR) {
            /* Test word "lanefollow": every record of the player's pass with a car, whatever its impulse. */
            int k = snprintf(g_msg_notes + g_msg_notes_len, sizeof(g_msg_notes) - (size_t)g_msg_notes_len,
                             "lanefollow: contact t %.3f J %.0f with ai%d\n", g_clock, im.impulse, im.rec_id);
            if (k > 0 && g_msg_notes_len + k < (int)sizeof(g_msg_notes)) g_msg_notes_len += k;
            else g_msg_notes[g_msg_notes_len] = 0;
        }
        /* Its dent (the HUD's place, the replay's message, the body) comes as every car's: dents_take. */
        if (v > 1.0f) replay_impact(g_clock, 0, im.point, v);
        {
            float js = hit_sound_j(&im);
            if (js > g_hit_j) {
                g_hit_j = js;
                g_hit_kind = hit_kind_of(im.surface);
                memcpy(g_hit_pt, im.point, sizeof(g_hit_pt));
            }
        }
    }
    bits = phys_take_detached();
    if (bits & PHYS_PART_FWING) g_wing_gone[0] = 1;
    if (bits & PHYS_PART_RWING) g_wing_gone[1] = 1;
    /* The pieces themselves are objects now (objects.c), and the car is drawn without them (spin_set_parts_gone). */
    if (bits & (PHYS_PART_WHEEL * 15)) g_wheel_lost = 1;
}

/* The cars the player's pass meets (race_update): the safety car when it is solid, then every AI car with its
   box. */
static void set_player_rivals(void) {
    int n = 0, ri, rc = ai_count();
    PhysRival rivals[rc + 1];
    memset(rivals, 0, sizeof(rivals));
    /* The safety car, solid with Safety Car Collidable: immovable, it takes nothing back. */
    if (ai_sc_rival(&rivals[n])) n++;
    for (ri = 0; ri < rc; ri++) {
        if (ai_rival(ri, rivals[n].pos, rivals[n].rot, rivals[n].vel)) {
            rivals[n].id = ri;
            rivals[n].grid = AI_GRID_FIELD + ri;
            /* A remote car: its impulse fades with its state's age (spec_contact 6.2); its share goes to the network's
               prediction of it (ai_push_impulse). 0 for every other car. */
            rivals[n].fade_cut = ai_rival_fade_cut(ri);
            rivals[n].box = ai_rival_box(ri, rivals[n].lo, rivals[n].hi, rivals[n].cg);
            n++;
        }
    }
    phys_set_rivals(rivals, n);
}

void race_update(const RaceInput *in, float dt) {
    PhysInput p;
    float limit_kph = race_pit_limit_kph();
    if (!g_active || !g_driving) {
        return;
    }
    if (g_rp_instant) {
        /* Instant replay in a single-player session: the session is paused (no physics, clock or field), only the
           replay time moves. */
        rp_instant_step(in, dt);
        return;
    }
    /* Vehicle Removal (spec_replacements 8) and the stop at a stall of a closed lane: back to the monitor at once. (The
       5 s way back of a finished or disqualified player is race_auto_monitor's.) */
    if (g_monitor_at >= 0 && g_clock >= g_monitor_at) {
        g_monitor_at = -1.0f;
        race_stop_drive();
        return;
    }
    /* The keyboard's Space in a race (the steward's +228, kept until the session starts again). */
    if (in->space && race_session_is_race() && !g_rp_replay_mode) g_space = 1;
    if (in->reset && race_session_is_race() && !g_rp_replay_mode &&
        (g_green || (g_race_started && g_start_mode != START_STANDING && g_lights_t0 < 0))) {
        /* The Restart Race command (spec_commandes 11.4): only in a race, in the formation (the game's phase 3) or from
           the green to the end (5 to 8), as the exit menu's choice; before the formation, under the start lights and in
           any other session, nothing. */
        snprintf(g_restart_note, sizeof(g_restart_note), "Restart Race command at %.1f s", g_clock);
        restart_race();
        return;
    }
    /* The five camera commands (spec_cameras 1); a held rear look blocks Driving Cameras. */
    g_rear_look = in->look_yaw > 3.0f;
    if (in->driving_cameras && !camera_director_armed()) press_driving();
    if (in->onboard_cameras && !camera_director_armed()) press_onboard();
    if (in->swingman_camera && !camera_director_armed()) press_swingman();
    if (in->spectator_cameras && !camera_director_armed()) press_spectator();
    if (in->tracking_cameras && !camera_director_armed()) press_tracking();
    if (in->headlights) headlights_command();
    if (in->cmd_on[CTL_TOGGLE_MIRROR]) toggle_mirror();
    car_commands(in, dt);
    /* Horn (spec_commandes 7.2): the car's horn flag while held, the sound 57 kept up meanwhile (car_sound). Only the
       full model's case (type 0) writes the flag: driven by the AI the car keeps the one it had when the AI took it. */
    if (!pl_ai()) g_horn = in->cmd_on[CTL_HORN] != 0;
    g_look_yaw = in->look_yaw + in->look_x * 2.6f;
    looks_of(in);
    g_look_pitch = in->look_y * 0.6f;
    /* The player's commands of each step of 1/360 s come from the input layer (stepin.h, race_pass_input); the
       requests of the port's test words go with the call's first. */
    memset(&p, 0, sizeof(p));
    p.shift = in->shift;
    p.select_gear = in->select_gear;
    p.pass = race_pass_input;
    {
        const char *m = phys_take_message();
        /* The physics' messages are the game's English keys: through the dictionary here, on the main thread (the game
           translates them as it posts them). */
        if (m) say(lang_tr(m));
    }
    if (pl_ai()) {
        ai_steps(dt);
        return;
    }
    /* The limiter's switch at each step: limiter_autopit. Then the hint, once in the run while no Speed Limiter key was
       pressed: the switch on, a gear engaged, out of the pit lane: "Turn off speed limiter: <its key>" or, the command
       unbound, "Your speed limiter is on but you haven't assigned a control to turn it off" (level 3, through the
       dictionary, the key's name too). */
    limiter_autopit();
    if (g_limiter_hint && g_limiter && phys_gear() != 0 && !g_in_pits) {
        char key[64], text[192];
        g_limiter_hint = 0;
        key[0] = 0;
        if (controls_assigned(CTL_SPEED_LIMITER)) controls_binding_text(CTL_SPEED_LIMITER, key, sizeof(key));
        if (!key[0] || strcasecmp(key, "-EMPTY-") == 0) snprintf(text, sizeof(text), "%s", lang_tr("Your speed limiter is on but you haven't assigned a control to turn it off"));
        else snprintf(text, sizeof(text), "%s %s", lang_tr("Turn off speed limiter:"), lang_tr(key));
        say(text);
    }
    /* The pit limiter: the car's own SpeedLimiter caps the throttle on the series' pit speed, every step
       (spec_freins_moteur 4.5), on the game's float Vp (pit_vp); a car without one ignores the switch unless Autopit
       forced it. */
    phys_speed_limiter(g_limiter, limit_kph > 0 ? race_pit_vp() : 0);
    pit_update(in, dt);
    crew_step(dt);
    aid_context();
    set_player_rivals();
    {
        uint64_t t0 = prof_now();
        /* The objects the player's pass wakes take the session's clock; its passes are the player's car's in the grid. */
        objects_set_clock(g_clock);
        g_obj_call_t0 = g_clock;
        phys_set_pass_grid(AI_GRID_PLAYER);
        phys_set_pass_front(spin_front_z(0));
        phys_dent_clock(g_clock);
        /* The re-simulation's recorder (netreplay.h): the call's environment and the car before it, then after it. */
        netreplay_call_begin(g_clock);
        phys_step(&p, dt);
        netreplay_call_end(&p, dt);
        prof_add(PROF_PLAYER, prof_now() - t0);
        /* ~Standing Water: the player's wheels of this step (applied at its end, step_field) */
        water_car_wheels_add(0, dt);
        g_steer_input = stepin_steer();
        /* The launch control's sounds of the call (VS_LAUNCH_CONTROL_TOGGLE at the arming and the launch). */
        {
            int n = phys_take_launch_sounds();
            while (n-- > 0) sound_event(SOUND_EV_LAUNCH);
        }
    }
    fx_player(dt);
    /* Autopit missed the stall (spec_aides 7.3): the stop is called off, as after a service. */
    if (phys_take_stall_missed() && g_pit_state == PIT_APPROACH) g_pit_state = PIT_LEAVING;
    {
        /* The car the player struck takes the opposite impulse at its next step. */
        PhysReaction react[ai_count() + 1];
        int nr = phys_take_reactions(react, ai_count() + 1), k;
        for (k = 0; k < nr; k++) ai_push_impulse(react[k].id, react[k].impulse, react[k].point);
    }
    if (player_crash_recovery(dt)) player_removal();
    refresh_pose();
    follow_set(0);
    cameras_pending(dt);
    session_clock(dt);
    netreplay_call_after(g_clock);
    weather_step(dt);
    start_update();
    timing();
    steward_update(dt);
    step_field(dt);
    fx_record();
    objects_step(dt);
    track_animate(dt);
    take_player_impacts();
    car_sound(dt);
    ctl_second();
    /* Test word "mprpself": this machine's own windows replayed now and then (netreplay.h). */
    netreplay_self_frame(g_clock);
}

/* The camera of the view being drawn (race_offscreen_execute, race_draw_execute): each car's LOD and culling. */
const float *g_x_eye, *g_x_target;

/* ---------- the frame's steps (main.c, simthread.c) ---------- */

/* Test word "simlog=N" (autotest.txt, main.c): the race's debug line (Y=) and every AI car's (aiN), every N steps of
   1/60 s counted from getting in, kept by the steps whatever thread runs them and written to log.txt by the main thread
   (race_simlog_take). Without the per-line times (us) they depend on the steps alone: the proof that the steps give the
   same on one core or two ("Simulation on several cores" in PORTING.md). */
void race_simlog(int every) {
    g_simlog_every = every;
}

static void simlog_add(const char *line) {
    char head[24];
    size_t a = (size_t)snprintf(head, sizeof(head), "sim %u ", g_simlog_step), b = strlen(line);
    if (g_simlog_len + a + b + 2 > g_simlog_cap) {
        size_t cap = (g_simlog_cap ? 2 * g_simlog_cap : 16384) + a + b + 2;
        char *p = realloc(g_simlog_buf, cap);
        if (!p) return;
        g_simlog_buf = p;
        g_simlog_cap = cap;
    }
    memcpy(g_simlog_buf + g_simlog_len, head, a);
    memcpy(g_simlog_buf + g_simlog_len + a, line, b);
    g_simlog_len += a + b;
    g_simlog_buf[g_simlog_len++] = '\n';
    g_simlog_buf[g_simlog_len] = 0;
}

static void simlog_step(void) {
    static char line[1600 + 24 * GAME_FIELD_MAX];
    int k, n;
    if (g_simlog_every <= 0 || !g_active || !g_driving) return;
    if (++g_simlog_step % (unsigned)g_simlog_every) return;
    g_dbg_no_time = 1;
    if (race_flag_debug(line, sizeof(line))) simlog_add(line);
    g_dbg_no_time = 0;
    n = ai_count();
    for (k = 0; k < n; k++) {
        if (ai_debug_line(k, line, sizeof(line))) simlog_add(line);
    }
}

void race_simlog_take(void (*emit)(const char *line)) {
    char *p = g_simlog_buf, *e;
    /* The relocations' journal (ai_reloc_note), whatever simlog. */
    ai_reloc_take(emit);
    /* Toggle AI Control's switches and state (test log). */
    if (g_ai_notes_len) {
        char *q = g_ai_notes, *f;
        while ((f = strchr(q, '\n')) != 0) {
            *f = 0;
            emit(q);
            q = f + 1;
        }
        g_ai_notes_len = 0;
        g_ai_notes[0] = 0;
    }
    /* The steward's night check (spec_phares 4). */
    if (g_light_notes_len) {
        char *q = g_light_notes, *f;
        while ((f = strchr(q, '\n')) != 0) {
            *f = 0;
            emit(q);
            q = f + 1;
        }
        g_light_notes_len = 0;
        g_light_notes[0] = 0;
    }
    /* The session's messages. */
    if (g_msg_notes_len) {
        char *q = g_msg_notes, *f;
        while ((f = strchr(q, '\n')) != 0) {
            *f = 0;
            emit(q);
            q = f + 1;
        }
        g_msg_notes_len = 0;
        g_msg_notes[0] = 0;
    }
    if (!g_simlog_len || !p) return;
    while (*p && (e = strchr(p, '\n')) != 0) {
        *e = 0;
        emit(p);
        p = e + 1;
    }
    g_simlog_len = 0;
    g_simlog_buf[0] = 0;
}

/* The frame's steps of 1/60 s; button presses act on the first one only. The same code on the main thread (a serial
   frame) and on the simulation thread (simthread.c). */
static int g_test_slow_us;

/* Test word "simslow=N" (main.c): each step sleeps N microseconds, on the thread that runs it. */
void race_test_slow(int us) {
    g_test_slow_us = us;
}

void race_run_steps(const RaceInput *first, int steps) {
    RaceInput in = *first;
    int k;
    if (g_active && g_driving && g_rp_instant) {
        /* An instant replay moves once a frame, by the frame's time (rp_frame_time); the session waits. */
        float dt = rp_frame_time(steps);
        if (dt > 0) race_update(&in, dt);
        if (g_rp_instant) {
            if (steps > 0) rp_pass();
            stepin_frame_end();
            return;
        }
        /* Over in this frame: the session goes on with the frame's steps, the presses taken. */
        in.driving_cameras = in.swingman_camera = in.onboard_cameras = in.tracking_cameras = in.spectator_cameras = 0;
    }
    for (k = 0; k < steps; k++) {
        /* The game time of the step's passes (their commands, stepin.h). */
        stepin_step(k);
        race_update(&in, 1.0f / 60.0f);
        if (g_active && !g_rp_replay_mode) {
            /* The player car's driving time above 1 m/s: its own control, else another's. */
            float v = phys_speed();
            if (v * v > 1.0f) {
                if (g_driving) g_drive_own += 1.0f / 60.0f;
                else g_drive_other += 1.0f / 60.0f;
            }
            /* The distance the car went in the weekend (+15568, the career's MetersDriven). */
            g_weekend_m += fabsf(v) / 60.0f;
        }
        if (g_test_slow_us > 0) thread_sleep_us((unsigned)g_test_slow_us);
        simlog_step();
        in.driving_cameras = in.swingman_camera = in.onboard_cameras = in.tracking_cameras = in.spectator_cameras = 0;
        in.headlights = in.speed_limiter = in.reset = in.shift = 0;
        in.pit_request = in.starter = in.ignition = 0;
        in.select_gear = PHYS_NO_GEAR;
        if (k == 0) {
            /* The commands read once a frame (modes PRESS and REPEAT) act on the first step; the held ones stay. */
            int c;
            for (c = 0; c < RACE_COMMANDS; c++) {
                if (controls_mode(c) != CTL_MODE_HOLD) in.cmd_on[c] = 0;
            }
        }
    }
    /* The effects of the frame after its steps (spec_effets 8.1: the skids at every frame; an instant replay runs its
       own). */
    if (steps > 0 && g_active && g_driving && !g_rp_instant && !g_rp_replay_mode) fx_frame((float)steps / 60.0f, g_clock);
    /* The replay's pass of the frame. */
    if (steps > 0) rp_pass();
    /* The end of the frame's world loop: the lead of the next frame's aimed instants (stepin.h). */
    stepin_frame_end();
}

/* A frame may run its steps beside the drawing (simthread.h): the race is driven, no replay plays, no Restart Race
   command waits (it reloads the session), and the last frame drew this state (the views' preparation reads the state
   the drawing of the last frame read, at the same clock). */
int race_parallel_ok(const RaceInput *in) {
    return g_active && g_driving && !g_rp_instant && !g_rp_replay_mode && !rp_on() && !in->reset && !g_exit_menu;
}

/* ---------- Pause and Time Acceleration (spec_commandes 11.2, 11.3; read by the main loop, main.c) ---------- */

/* Pause: the session paused or going on, its sounds with it; at the end "PAUSED" goes (exactly). A multiplayer event
   cannot be paused ("A multiplayer event can not be paused"): the port has none. A file played back is a stage, frozen
   already: nothing to pause. */
void race_pause_command(void) {
    if (!g_active || g_rp_replay_mode) return;
    /* A multiplayer session (spec_multijoueur 8.7): "A multiplayer event can not be paused". */
    if (net_active() && !g_paused) {
        hud_message(lang_tr("A multiplayer event can not be paused"), 0);
        return;
    }
    g_paused = !g_paused;
    sound_pause_car(g_paused);
    if (!g_paused) hud_message_remove(lang_tr("PAUSED"));
}

int race_paused(void) {
    return g_active && g_paused;
}

/* Step 5: the dedicated server's pause while no human is in the session (Pause While Zero Players, spec_multijoueur
   8.6): the session's clock stops as by the Pause command, which a multiplayer event refuses to a player. */
void race_server_pause(int on) {
    if (!g_active || g_rp_replay_mode || (on != 0) == (g_paused != 0)) return;
    g_paused = on != 0;
    sound_pause_car(g_paused);
}

/* The session's end on its clock outside a race (its green at 30 s, its end 30 s + its length: session_clock), 0 none
   (a race, a test day, a session without a length); the race's time since its green (0 before it). */
double race_session_end(void) {
    const Session *s;
    if (!g_active || !g_session_count) return 0;
    s = session();
    return s->kind != SES_RACE && s->kind != SES_TEST && s->seconds > 0 ? GREEN_DELAY + s->seconds : 0;
}

double race_since_green(void) {
    return g_active && g_green && race_session_is_race() ? g_clock - g_green_time : 0;
}

/* The Pause command's own condition (spec_commandes 11.2): at the monitor a race cannot be paused from its green to its
   end (the toggle needs a session that is not a race, a phase before the green's 5, or the player in the car); the loss
   of the focus pauses through race_pause_command without it. */
int race_pause_command_ok(void) {
    return g_active && !(!g_driving && race_session_is_race() && game_phase() >= 5);
}

double race_clock(void) {
    return g_active ? g_clock : 0;
}

/* Every frame in the car while paused, the menu of Escape closed: "PAUSED" posted again, so it stays shown. */
void race_pause_frame(void) {
    if (g_active && g_paused && !g_exit_menu) hud_message(lang_tr("PAUSED"), 3);
}

/* A paused frame runs no step; the rendering and the cameras go on: the five camera commands and the looks of the frame
   are taken here, on the main thread, before the views are prepared (what the first step would have done). */
void race_paused_input(const RaceInput *in) {
    if (!g_active || !g_driving || g_rp_instant) return;
    g_rear_look = in->look_yaw > 3.0f;
    if (in->driving_cameras && !camera_director_armed()) press_driving();
    if (in->onboard_cameras && !camera_director_armed()) press_onboard();
    if (in->swingman_camera && !camera_director_armed()) press_swingman();
    if (in->spectator_cameras && !camera_director_armed()) press_spectator();
    if (in->tracking_cameras && !camera_director_armed()) press_tracking();
    g_look_yaw = in->look_yaw + in->look_x * 2.6f;
    looks_of(in);
    g_look_pitch = in->look_y * 0.6f;
}

/* The monitor's frame (spec_cameras 1.4, 4.1): the rear look of the watched car's cameras, the player out of the car
   (the vehicle cameras' update reads the looks whatever the page). */
void race_monitor_look(int rear) {
    if (!g_active || g_driving) return;
    g_rear_look = rear != 0;
    g_look_yaw = rear ? 3.14159f : 0.0f;
}

/* Ctrl+G, a fixed key of the game's main loop: 0.12 from 1, 1 from anything else. */
void race_time_slow_command(void) {
    /* None in a multiplayer session (spec_multijoueur 8.7: the scale set back to 1). */
    if (net_active()) {
        g_time_acc = 1.0f;
        return;
    }
    g_time_acc = g_time_acc == 1.0f ? 0.12f : 1.0f;
}

/* Time Acceleration: 30 from 1, 1 from anything else. No message. */
void race_time_acc_command(void) {
    /* None in a multiplayer session (spec_multijoueur 8.7, spec_commandes 11.3: the scale set back to 1 at every frame). */
    if (net_active()) {
        g_time_acc = 1.0f;
        return;
    }
    g_time_acc = g_time_acc == 1.0f ? 30.0f : 1.0f;
}

float race_time_acc(void) {
    return g_time_acc;
}

/* The scale of this frame's game time (spec_perf 2.2: game time = real time x scale, at most 0.5 s): the playback mode,
   a file played back or an instant replay, sets the scale back to 1 at every frame (as a network event would;
   spec_commandes 22.5), so that Time Acceleration pressed there does nothing and the session goes on at x1 after an
   instant replay; an instant replay plays on real time, the session it paused staying still; a paused session takes
   none. */
float race_frame_scale(void) {
    if (g_active && (g_rp_replay_mode || g_rp_instant)) g_time_acc = 1.0f;
    if (g_active && g_rp_instant) return 1.0f;
    if (g_active && g_paused) return 0;
    return g_time_acc;
}

static int exit_items(int *ids) {
    int n = 0, ph = game_phase();
    ids[n++] = EXIT_TO_MONITOR;
    /* Restart Race: a race in its phase 3 (the formation) or 5 to 8 (from the green to its end), as the command's
       (spec_commandes 11.4); not before the formation nor under the start's lights (phase 4). */
    if (race_session_is_race() && (ph == 3 || (ph >= 5 && ph <= 8))) ids[n++] = EXIT_RESTART;
    /* Instant Replay: while the session records. */
    if (replay_recording()) ids[n++] = EXIT_REPLAY;
    ids[n++] = EXIT_CANCEL;
    return n;
}

int race_exit_request(void) {
    int conf = (int)settings_value("Exit Confirmation", 1);
    int ask = conf >= 2 || (conf == 1 && race_session_is_race() && g_finish_status == 0);
    if (!g_active || !g_driving) return 0;
    if (g_net_mode && g_net_must_stop && !pl_ai()) {
        /* Must Be Stopped: in multiplayer a car the player drives goes back to the monitor only below 2.5 m/s (its
           speed squared at most 6.25), or falling faster than 20 m/s. */
        float pos[3], rot[9], vel[3];
        phys_body(pos, rot, vel);
        if (vel[0] * vel[0] + vel[1] * vel[1] + vel[2] * vel[2] > 6.25f && vel[1] > -20.0f) {
            say(lang_tr("Vehicle must be stopped before exiting in multiplayer"));
            return 0;
        }
    }
    if (!ask) {
        race_stop_drive();
        return 0;
    }
    g_exit_menu = 1;
    g_exit_sel = 0;
    /* The menu opened (its state 0 -> 1, single player): the session's pause flag kept; a session going on is paused
       and so is every voice and stream of the sound (the sound system's method +20, each voice of the pool and each
       stream paused where it is). */
    g_exit_was_paused = g_paused;
    /* Off the network only (the game's pause and the sound's pause when there is no network): in multiplayer the
       session goes on under the box (main.c runs its frame and draws the box over it). */
    if (!g_paused && !g_net_mode) {
        g_paused = 1;
        sound_pause_car(1);
    }
    return 1;
}

/* The menu closed (its state 1): a pause the menu made is ended unless Instant Replay was chosen (the replay begins on
   the paused session, the game restores that flag at its end); Cancel gives the sounds back where they were when the
   session goes on (the method +24); every other choice stops every voice and stream (the method +16, as the return to
   the monitor does), and what the cars still ask sounds again from nothing. */
static void exit_menu_close(int id) {
    g_exit_menu = 0;
    if (g_paused && !g_exit_was_paused && id != EXIT_REPLAY) {
        g_paused = 0;
        hud_message_remove(lang_tr("PAUSED"));
    }
    if (id == EXIT_CANCEL) {
        if (!g_paused) sound_pause_car(0);
        return;
    }
    sound_pause_car(0);
    sound_stop_all();
}

int race_exit_menu(const char **labels, int cap, int *sel) {
    static const char *const names[4] = {"Exit To Monitor", "Restart Race", "Instant Replay", "Cancel"};
    int ids[4], n, i;
    if (!g_exit_menu) return 0;
    if (g_net_mode && g_net_must_stop && !pl_ai()) {
        /* Online, Must Be Stopped: the box opened with the car stopped closes as Cancel once the car goes faster than 4
           m/s (its speed squared above 16) without falling faster than 20 m/s (state 1). */
        float pos[3], rot[9], vel[3];
        phys_body(pos, rot, vel);
        if (vel[0] * vel[0] + vel[1] * vel[1] + vel[2] * vel[2] > 16.0f && vel[1] > -20.0f) {
            exit_menu_close(EXIT_CANCEL);
            return 0;
        }
    }
    n = exit_items(ids);
    /* The lines as the real game shows them: in English, even with FRENCH.DIC (whose "Cancel" and "Instant Replay" have
       their translations): the user's picture, a French game whose monitor reads "MONITEUR" and whose box reads "Exit
       To Monitor, Instant Replay, Cancel". The study of the game found a lookup in the dictionary; the observation wins
       (AGENTS.md), what makes the game's lookup miss is not found. */
    for (i = 0; i < n && i < cap; i++) labels[i] = names[ids[i]];
    if (g_exit_sel >= n) g_exit_sel = n - 1;
    if (sel) *sel = g_exit_sel;
    return n < cap ? n : cap;
}

void race_exit_select(int line) {
    int ids[4];
    if (g_exit_menu && line >= 0 && line < exit_items(ids)) g_exit_sel = line;
}

void race_exit_key(int up, int down, int ok, int cancel) {
    int ids[4], n;
    if (!g_exit_menu) return;
    n = exit_items(ids);
    if (cancel) {
        exit_menu_close(EXIT_CANCEL);
        return;
    }
    if (up) g_exit_sel = (g_exit_sel + n - 1) % n;
    if (down) g_exit_sel = (g_exit_sel + 1) % n;
    if (g_exit_sel >= n) g_exit_sel = n - 1;
    if (ok) {
        int id = ids[g_exit_sel];
        exit_menu_close(id);
        if (id == EXIT_TO_MONITOR) race_stop_drive();
        else if (id == EXIT_RESTART) {
            snprintf(g_restart_note, sizeof(g_restart_note), "menu of Escape at %.1f s", g_clock);
            restart_race();
        }
        else if (id == EXIT_REPLAY) race_instant_replay();
    }
}

const char *race_results_file(void) {
    return results_last_file();
}

const char *race_restart_note(void) {
    return g_restart_note;
}

int race_green(void) {
    return g_active && g_green;
}

void race_watch_row(int row) {
    RaceStanding s[race_field_n()];
    int n = race_standings(s, race_field_n());
    if (row < 0 || row >= n) {
        g_watch = -1;
        return;
    }
    g_watch = s[row].ai;
}

int race_watched_ai(void) {
    return g_watch;
}

/* The car the cameras follow, which the HUD and the instruments show: -1 ours. */
int race_follow_ai(void) {
    return g_follow_ai;
}

/* The player's lap distance cut on the line (the Automap's place of the player's car). */
float race_player_lap_dist(void) {
    AiScore me;
    if (!g_active) return 0;
    player_score(&me);
    return me.dist;
}

int race_map_lane(int ai) {
    /* The Automap's offset of a car: in the pit lane (+10152) on a waypoint (+13140) of a branch, up when the point's
       pit side is set, else down; the car's waypoint is the steward's (the AIW point nearest its place, ai_track_here),
       looked for only while the car is in the lane. */
    AiTrackHere th;
    float pos[3], rot[9], vel[3];
    if (!g_active) return 0;
    if (ai == -2) {
        /* The safety car while it is shown: its lane flag is not kept by the port; its point of a branch stands for it. */
        float roll, steer;
        int body;
        if (!ai_safety_car(pos, rot, &roll, &steer, &body, 0, 0, 0, 0)) return 0;
    } else if (ai < 0) {
        if (!g_in_pits) return 0;
        player_place(pos);
    } else if (!ai_in_lane(ai) || !car_ai_rival(ai, pos, rot, vel)) {
        return 0;
    } else {
        ai_point(ai, pos);
    }
    if (!ai_track_here(pos, 0, &th) || th.wp < 0 || th.branch == 0) return 0;
    return track_pit_side(th.wp) ? -1 : 1;
}

int race_place(void) {
    RaceStanding s[race_field_n()];
    int n = race_standings(s, race_field_n()), i;
    for (i = 0; i < n; i++) {
        if (s[i].player) return i + 1;
    }
    return 1;
}

int race_in_pits(void) {
    return g_in_pits;
}

int race_limiter(void) {
    return g_limiter;
}

int race_start_lights(int *count, int *lit) {
    int n = lights_count(), k;
    *count = n;
    *lit = 0;
    if (!race_session_is_race()) return 0;
    if (g_green) return CLK24(g_clock - g_green_time) < 10.0f ? 2 : 0;
    if (g_recon == 2) {
        /* The reconnaissance laps (phase 1): the start lights count the minutes left, 1 + whole minutes past one, at
           most 5 and at most their number. */
        float left = g_recon_end - g_clock;
        int m = left >= 240.0f ? 5 : left >= 180.0f ? 4 : left >= 120.0f ? 3 : left >= 60.0f ? 2 : 1;
        *lit = m < n ? m : n;
        return 1;
    }
    if (g_lights_t0 < 0) return 0;
    for (k = 1; k <= n; k++) {
        if (g_clock >= g_lights_t0 + 4.0f - (float)(n - k)) (*lit)++;
    }
    return 1;
}

const char *race_message(void) {
    return g_message_time > 0 ? g_message : "";
}

/* ---------- What the HUD reads (spec_hud 5 to 7) ---------- */

void race_best_splits(int ai, float out[3]) {
    if (ai >= 0) {
        ai_best_splits(ai, out);
        return;
    }
    memcpy(out, g_best_split, sizeof(g_best_split));
}

static int hud_yellow(float dist, int status);

/* The session's fields of race_hud, with the timing of the watched AI car when ai >= 0 (spec_lcd_tableau 4.1: the LCD
   shows the watched car's data). */
void race_hud_car(int ai, RaceHud *h) {
    AiDash ad;
    AiScore sc;
    float now[2], prev = 0;
    memset(&sc, 0, sizeof(sc));
    race_hud(h);
    if (ai < 0 || !ai_dash(ai, &ad)) return;
    h->laps = ad.laps;
    h->sector = ai_score(ai, &sc) ? sc.tsec : 0;
    h->lap_dist = sc.dist;
    h->timed = ad.lap_start >= 0;
    h->lap_time = ad.lap_start >= 0 ? g_clock - ad.lap_start : 0;
    h->since_line = ad.lap_start >= 0 ? g_clock - ad.lap_start : 1e9f;
    h->last_lap = ad.last_lap;
    ai_best_splits(ai, h->best_split);
    ai_lap_splits(ai, now, &prev);
    h->split_now[0] = ad.last_lap;
    h->split_now[1] = now[0];
    h->split_now[2] = now[1];
    h->prev_best = prev;
    h->finish_status = race_session_is_race() ? ai_finish_status(ai) : 0;
    /* Its own instruments; the overheating and the engine of the damage picture stay the player's (the game asks the
       watched car to be the player's and reads the player's engine). */
    h->watched_ai = ai;
    h->control = 1;
    h->rpm = ad.rpm;
    h->speed = ad.speed;
    h->gear = ad.gear;
    h->up_rpm = ad.up_rpm;
    h->full_rpm = ad.rev_limit;
    h->fuel_frac = ad.fuel;
    h->overheat = 0;
    {
        float mult = (float)(int)settings_value("Fuel Consumption Multiplier", 1.0f);
        h->fuel_low = mult > 0 && 0.05f * mult > h->fuel_frac;
    }
    h->yellow_lit = hud_yellow(sc.dist, ai_caution_status(ai));
    h->penalty = 0;
    h->pit_state = ad.pit ? 1 : 0;
    h->follow = -1;
    h->in_pits = 0;
    memset(h->dent, 0, sizeof(h->dent));
    h->wing_gone[0] = h->wing_gone[1] = 0;
}

void race_hud(RaceHud *h) {
    const Session *s;
    AiYellowInfo yi;
    memset(h, 0, sizeof(*h));
    if (!g_active || !g_session_count) return;
    s = session();
    h->session = s->kind;
    h->green = g_green;
    h->laps = g_lap;
    h->laps_total = s->kind == SES_RACE ? laps_total() : s->laps > 0 ? s->laps : 0;
    h->sector = g_cur_sector;
    h->timed = g_lap_start >= 0 && !g_done;
    h->lap_time = g_lap_start >= 0 ? g_clock - g_lap_start : 0;
    h->since_line = g_line_clock >= 0 ? g_clock - g_line_clock : 1e9f;
    h->last_lap = g_last_lap;
    memcpy(h->split_now, g_split_now, sizeof(h->split_now));
    memcpy(h->best_split, g_best_split, sizeof(h->best_split));
    h->prev_best = g_prev_best;
    /* Time of day: the weather's (the session's start plus its clock x the weather's scale). */
    h->tod = (float)weather_day_seconds();
    /* Page 6: time left in a timed session, the time since the green otherwise (test day, lap race). */
    h->time_shown = -1.0f;
    if (g_green) {
        float start = s->kind == SES_RACE ? g_green_time : GREEN_DELAY;
        if (s->kind != SES_TEST && !(s->kind == SES_RACE && s->seconds <= 0) && s->seconds > 0) {
            h->time_kind = 1;
            h->time_shown = sim_fmaxf(0.0f, start + s->seconds - g_clock);
        } else {
            h->time_kind = s->kind == SES_TEST ? 0 : 2;
            h->time_shown = sim_fmaxf(0.0f, g_clock - start);
        }
    } else {
        h->time_kind = s->kind == SES_TEST ? 0 : (s->kind == SES_RACE && s->seconds <= 0) ? 2 : 1;
    }
    h->pit_state = g_pit_state == PIT_REQUESTED ? 1 : g_pit_state == PIT_APPROACH ? 2 : g_pit_state == PIT_SERVICE ? 3 :
                   g_pit_state == PIT_LEAVING ? 4 : 0;
    h->penalty = g_pen_n <= 0 ? 0 : g_pen[0].type == PEN_STOP_GO ? 2 : g_pen[0].type == PEN_DRIVE_THROUGH ? 1 : 0;
    h->finish_status = race_session_is_race() ? g_finish_status : 0;
    h->pits_closed = race_session_is_race() && (pits_closed_now() || (g_yel == YEL_LEAD && g_lap < leader_laps()));
    ai_yellow_info_peek(&yi);
    h->queued = race_session_is_race() && g_yel != YEL_NONE && yi.player_status == 10;
    h->next_pit_lap = next_pit_lap();
    h->fuel_k = ai_player_fuel_k();
    {
        /* The lap distance cut on the line, as the white and chequered icons read it. */
        AiScore me;
        player_score(&me);
        h->lap_dist = me.dist;
    }
    h->in_pits = g_in_pits;
    memcpy(h->dent, g_zone_dent, sizeof(h->dent));
    h->wing_gone[0] = g_wing_gone[0];
    h->wing_gone[1] = g_wing_gone[1];
    {
        /* The watched car's instruments for the HUD. */
        PhysProbe pr;
        PhysFx fx;
        const PhysSetting *rl = phys_setting_factory("ENGINE.RevLimit");
        float cap = phys_fuel_capacity(), mult = (float)(int)settings_value("Fuel Consumption Multiplier", 1.0f);
        int hot;
        phys_probe(&pr);
        phys_fx(&fx);
        h->watched_ai = -1;
        h->control = pl_ai() ? 1 : 0;
        h->ignition = phys_ignition();
        h->rpm = pr.rpm;
        h->speed = phys_speed();
        h->gear = phys_gear_shown();
        h->up_rpm = phys_upshift_rpm();
        h->full_rpm = rl ? rl->base + rl->step * (float)rl->setting : phys_rev_limit();
        h->fuel_frac = cap > 0 ? phys_fuel() / cap : 0;
        hot = fx.oil_warn > 0 && fx.oil > fx.oil_warn;
        h->overheat = hot && (int)settings_value("Failure Rate", settings_value("QUICK Failure Rate", 2)) != 0;
        h->fuel_low = mult > 0 && 0.05f * mult > h->fuel_frac;
        h->engine_state = phys_engine_dead() ? (fx.p[0] == 0 && fx.p[1] == 0 && fx.p[2] == 0 ? 3 : 2) : hot ? 1 : 0;
        h->yellow_lit = hud_yellow(h->lap_dist, yi.player_status);
        h->follow = -1;
        if (yi.player_status == 10 || (game_phase() == 3 && (g_start_mode == START_ROLLING || g_start_mode == START_FAST_ROLLING))) {
            AiQueueView qv;
            if (ai_queue_view(-9, &qv)) h->follow = qv.follow >= 0 ? qv.follow : qv.sc_on ? -2 : -1;
        }
    }
}

/* The yellow icon and LEDFY of a car: a local yellow where it is; under a caution (phase 6) lit the first half of each
   second, or, for a car in the queue (status 10), lit while the caution is pending or the safety car is out. */
static int hud_yellow(float dist, int status) {
    if (g_green && local_yellow_at(dist)) return 1;
    if (!race_session_is_race() || game_phase() != 6) return 0;
    if (status != 10) return fmodf(g_clock, 1.0f) < 0.5f;
    {
        AiQueueView qv;
        return g_yel == YEL_PENDING || (ai_queue_view(-9, &qv) && qv.sc_on);
    }
}

int race_camera_kind(void) {
    switch (view_cam()) {
    case CAM_COCKPIT: return 0;
    case CAM_NOSE: return 1;
    case CAM_TV_COCKPIT: return 2;
    case CAM_ONBOARD: return 3;
    case CAM_SWINGMAN: return 4;
    default: return 5;
    }
}

/* The 11 aids' commands (spec_commandes 13, spec_aides 1.3), at every frame of the session in real time: the player
   file's key goes one level up, back to 0 past the smaller of its range's top and the session's cap (single player: the
   Multiplayer.ini "Allowed ..." tops, the same as the keys'); an aid the session forbids (cap 0) says "<aid>:
   Disallowed" without emptying the centre; otherwise the message centre is emptied and "<aid>: <state>" said: Off,
   Upshifts / Downshifts / On for the box, else On or Low for 1 (On when the key's range is 0..1), High or Medium for 2
   (High when it is 0..2), High for 3. The message is the label, one space, then the state or "Disallowed", the label
   and the state each through the dictionary, in that order (a buffer of 128 bytes): with FRENCH.DIC "Antipatinage:
   Faible". The car takes the new level at its next call (aids_read). */
static void aid_commands(const unsigned char *on) {
    static const struct {
        int cmd;
        const char *key, *label;
        float def;
        int top;
    } k_aid[11] = {
        {CTL_STEERING_HELP, "Steering Help", "Steering Help:", 1, 3},     {CTL_OPPOSITE_LOCK, "Opposite Lock", "Opposite Lock:", 1, 1},
        {CTL_BRAKING_HELP, "Brake Help", "Braking Help:", 1, 2},          {CTL_STABILITY_CONTROL, "Stability Control", "Stability Control:", 1, 2},
        {CTL_SPIN_RECOVERY, "Spin Recovery", "Spin Recovery:", 1, 1},     {CTL_INVULNERABILITY, "Invulnerability", "Invulnerability:", 1, 1},
        {CTL_AUTO_SHIFTING, "Shift Mode", "Auto Shifting:", 3, 3},        {CTL_TRACTION_CONTROL, "Throttle Control", "Traction Control:", 1, 3},
        {CTL_ANTILOCK_BRAKES, "Antilock Brakes", "Anti-lock Brakes:", 1, 2}, {CTL_AUTO_PIT_LANE, "Autopit", "Auto Pit Lane:", 1, 1},
        {CTL_AUTO_CLUTCH, "Auto Clutch", "Auto Clutch:", 1, 1},
    };
    int a;
    for (a = 0; a < 11; a++) {
        char text[128];
        const char *state;
        int v, cap = k_aid[a].top;
        if (!on[k_aid[a].cmd]) continue;
        if (cap <= 0) {
            snprintf(text, sizeof(text), "%s %s", lang_tr(k_aid[a].label), lang_tr("Disallowed"));
            say(text);
            continue;
        }
        /* The PLR's Difficulty goes to 0, Custom, before the level steps, as an aid changed in the options does (the
           game's first write, for the APP_SPINBOX_DRIVINGAIDS_* spinners too; spec_aides 1.3). */
        settings_put("Difficulty", 0.0f);
        v = (int)settings_value(k_aid[a].key, k_aid[a].def) + 1;
        if (v > (k_aid[a].top < cap ? k_aid[a].top : cap)) v = 0;
        settings_put(k_aid[a].key, (float)v);
        if (v == 0) state = "Off";
        else if (k_aid[a].cmd == CTL_AUTO_SHIFTING) state = v == 1 ? "Upshifts" : v == 2 ? "Downshifts" : "On";
        else if (v == 1) state = k_aid[a].top == 1 ? "On" : "Low";
        else if (v == 2) state = k_aid[a].top == 2 ? "High" : "Medium";
        else state = "High";
        hud_clear_messages();
        snprintf(text, sizeof(text), "%s %s", lang_tr(k_aid[a].label), lang_tr(state));
        say(text);
    }
}

/* The commands race_commands_frame takes at every frame (the aids, the camera manager's presses): the main loop does
   not keep them for the next frame that runs steps (main_cmdtest.c step_commands), or a press read on a frame without a
   step would act twice (at a PC's frame rate: an aid would go two levels up, Toggle Free Move would do nothing, View
   Next would skip a car). */
int race_frame_command(int cmd) {
    return (cmd >= CTL_STEERING_HELP && cmd <= CTL_AUTO_CLUTCH) || cmd == CTL_CAMERA_CHANGE || cmd == CTL_VIEW_NEXT || cmd == CTL_VIEW_PREVIOUS ||
           cmd == CTL_VIEW_ORIGINAL || cmd == CTL_TOGGLE_FREE_MOVE;
}

/* A paused session in the car (spec_commandes 1.4, 11.2): the game's world loop still runs at every frame, its time 0
   (its car commands are skipped only at the monitor and in a replay), so they act there as when it goes on: Reset Force
   Feedback, Pit Request, Speed Limiter, the brake bias and its repeat, the boost, Ignition, Starter, the seat and the
   mirror (on the frame's real time), Toggle AI Control, Driver Hot Swap and the hardware plugins (every frame of the
   session); Toggle Mirror is the camera manager's, which runs too. No step runs: they are taken here, on the main
   thread, before the views are prepared. Headlights and Horn are read by the player's vehicle's pass of the frame (type
   0, in the car), which the session's loop runs at every frame, pause and the box of Escape included: the switch turns
   over in the pause, and the horn's flag goes up while it is held, its request (sound 57) on a voice pool paused with
   the session: it does not sound. The real game (the user's check): in the pause the headlights switch, the horn is
   silent. The port's horn flag waits for the next step (race_update), its sound paused meanwhile alike. */
static void paused_car_commands(const RaceInput *in, float dt) {
    if (in->pit_request) pit_request_command();
    if (in->cmd_on[CTL_TOGGLE_MIRROR]) toggle_mirror();
    if (in->headlights) headlights_command();
    car_commands(in, dt);
}

/* The camera manager's commands read at every frame (spec_commandes 10): Push To change camera view, View Next /
   Previous / Original Vehicle on the given watched car, Toggle / Zero Free Move and the free view, the swingman's
   adjustments, Cam Move with the free view off. */
static void camera_manager_commands(const RaceInput *in, float dt, int *watch) {
    const unsigned char *on = in->cmd_on;
    const float *v = in->cmd_value;
    /* Push To change camera view, once a press. */
    if (!on[CTL_CAMERA_CHANGE]) g_cc_armed = 1;
    else if (g_cc_armed) {
        g_cc_armed = 0;
        camera_change();
    }
    if (on[CTL_VIEW_NEXT]) view_vehicle(-1, watch);
    if (on[CTL_VIEW_PREVIOUS]) view_vehicle(1, watch);
    if (on[CTL_VIEW_ORIGINAL]) view_vehicle(0, watch);
    if (*watch >= ai_count() || (*watch >= 0 && !ai_present(*watch))) *watch = -1;
    /* Toggle Free Move: on while the session runs and it is off, else off. Zero Free Move held: all back to zero. */
    if (on[CTL_TOGGLE_FREE_MOVE]) free_view_set(!g_free);
    if (on[CTL_ZERO_FREE_MOVE]) {
        memset(g_free_ang, 0, sizeof(g_free_ang));
        memset(g_free_spd, 0, sizeof(g_free_spd));
        memset(g_free_off, 0, sizeof(g_free_off));
        g_free_zoom = 1.0f;
    } else if (g_free) {
        free_view_frame(in, dt);
    }
    if (view_cam() == CAM_SWINGMAN) swingman_adjust(on, dt);
    /* The free view off: Cam Move moves the drawn view for this frame only, by its value x the controller file's HMD
       Left/Right, Up/Down and Fore/Aft Range. */
    if (!g_free) {
        g_cam_move[0] = (v[CTL_CAM_MOVE_RIGHT] - v[CTL_CAM_MOVE_LEFT]) * settings_value("HMD Left/Right Range", 0.15f);
        g_cam_move[1] = (v[CTL_CAM_MOVE_DOWN] - v[CTL_CAM_MOVE_UP]) * settings_value("HMD Up/Down Range", 0.15f);
        g_cam_move[2] = (v[CTL_CAM_MOVE_FORWARD] - v[CTL_CAM_MOVE_BACKWARD]) * settings_value("HMD Fore/Aft Range", 0.15f);
    } else {
        memset(g_cam_move, 0, sizeof(g_cam_move));
    }
}

void race_commands_frame(const RaceInput *in, float dt) {
    if (!g_active) return;
    /* The aids act in the pause too (the game's car commands run at every frame of the session in the car). */
    if (g_driving && !g_rp_instant && !g_rp_replay_mode) aid_commands(in->cmd_on);
    /* The box of Escape included: it pauses the session and the world loop still runs under it (at every frame): the
       real game changes the aids and switches the headlights there too (the user's check). */
    if (g_driving && g_paused && !g_rp_instant && !g_rp_replay_mode) paused_car_commands(in, dt);
    /* The camera manager's commands of the frame run in an instant replay too: only the Replay Studio locks them. */
    if (g_driving && !g_rp_replay_mode && !camera_director_armed()) camera_manager_commands(in, dt, &g_drive_watch);
    /* The Quick Chat commands of a multiplayer session (spec_multijoueur 4.2, spec_commandes 15): the player file's
       Quick Chat #n sent as a chat line (net.c paces them, one every 0.667 s). */
    if (net_active()) {
        int k;
        for (k = 0; k < 12; k++) {
            char key[24], text[160];
            if (!in->cmd_on[CTL_QUICK_CHAT_1 + k]) continue;
            snprintf(key, sizeof(key), "Quick Chat #%d", k + 1);
            if (profile_get(key, text, sizeof(text))) net_quick_chat(text);
        }
    }
    commands_save();
}

/* The monitor (spec_commandes 1.4): the game's session loop runs its camera manager there as in the car (the session's
   frame calls it whether the interface is shown or not), on the monitor's watched car; the car's own commands return at
   the monitor, the HUD's and Restart Race are read in the car only. The five camera commands as the monitor's own
   camera button presses them (race_camera_press); Toggle use of hardware plugins every frame of the session. A file
   played back keeps its own commands (the replay's page). */
void race_monitor_commands(const RaceInput *in, float dt) {
    /* The studio of a replay reads no camera command, but the drone camera's (port choice ~Drone Camera). */
    if (g_active && g_rp_replay_mode && in->spectator_cameras && port_on(PORT_DRONE_CAMERA)) press_drone();
    if (!g_active || g_driving || g_rp_replay_mode) return;
    /* The automatic director armed (run in place of the commands) reads none of them. */
    if (!camera_director_armed()) {
        if (in->driving_cameras) press_driving();
        if (in->onboard_cameras) press_onboard();
        if (in->swingman_camera) press_swingman();
        if (in->spectator_cameras) press_spectator();
        if (in->tracking_cameras) press_tracking();
        camera_manager_commands(in, dt, &g_watch);
    }
    /* Passenger Select: in multiplayer, a machine without a car of its own rides the car it watches. */
    if (g_net_mode && in->cmd_on[CTL_PASSENGER_SELECT]) net_passenger_select(g_watch);
    looks_of(in);
    hw_plugins_command(in->cmd_on);
}

/* Port tool (the "cmd state:" lines of the test word cmd=): the car watched, the free view, the swingman's adjustments. */
void race_camera_note(char *out, size_t cap) {
    snprintf(out, cap, "watched %s%d, free view %d (pitch %.3f heading %.3f bank %.3f, offset %.2f %.2f %.2f, zoom %.3f), swingman %s (%.3f, %.3f, r %.2f)",
             g_follow_ai >= 0 ? "ai" : "own ", g_follow_ai, g_free, g_free_ang[0], g_free_ang[1], g_free_ang[2], g_free_off[0], g_free_off[1],
             g_free_off[2], g_free_zoom, g_swing_set ? "set" : "file", g_swing_ori[0], g_swing_ori[1], g_swing_r);
}

/* Display Vehicle Labels (spec_commandes 12.1): see race.h. Main thread, after the view is prepared. */
int label_project(const float p[3], float w, float h, float *sx, float *sy) {
    float f[3], u[3], r[3], d[3], len, z, t;
    static const float up0[3] = {0, 1.0f, 0};
    int k;
    for (k = 0; k < 3; k++) f[k] = g_dp.target[k] - g_dp.eye[k];
    len = sqrtf(v3_dot(f, f));
    if (len < 1e-6f || g_dp.lens[0] <= 0 || w <= 0 || h <= 0) return 0;
    for (k = 0; k < 3; k++) f[k] /= len;
    memcpy(u, g_dp.have_up ? g_dp.up : up0, sizeof(u));
    v3_cross(r, u, f);
    len = sqrtf(v3_dot(r, r));
    if (len < 1e-6f) return 0;
    for (k = 0; k < 3; k++) r[k] /= len;
    v3_cross(u, f, r);
    for (k = 0; k < 3; k++) d[k] = p[k] - g_dp.eye[k];
    z = v3_dot(d, f);
    if (z < 0.1f) return 0;
    t = sim_tanf(g_dp.lens[0] * 3.14159265f / 360.0f);
    *sx = 0.5f * w * (1.0f + v3_dot(d, r) / z / t / (w / h));
    *sy = 0.5f * h * (1.0f - v3_dot(d, u) / z / t);
    /* Inside the picture's margins (5 % at the sides, 1 % at the top and bottom). */
    return *sx >= 0.05f * w && *sx <= 0.95f * w && *sy >= 0.01f * h && *sy <= 0.99f * h;
}

int race_follow_mark(float w, float h, float *x, float *y, float *size) {
    AiQueueView qv;
    float pos[3], rot[9], lo[3], hi[3], cg[3], p[3], dv[3], dist;
    int k;
    if (!g_active || !port_on(PORT_FORMATION_GUIDE) || !race_session_is_race()) return 0;
    if (!g_driving || g_rp_replay_mode || pl_ai()) return 0;
    if (!((g_race_started && !g_green) || g_yel != YEL_NONE)) return 0;
    /* On a client the queue is the server's: the car its race control names (protocol 24); the client's own queue holds
       its car alone. */
    if (g_net_mode == 2 ? !race_net_queue_view(&qv) : (!ai_queue_view(-9, &qv) || !qv.in || !qv.have_f)) return 0;
    if (qv.follow >= 0) {
        if (!ai_present(qv.follow)) return 0;
        car_ai_pose(qv.follow, pos, rot);
        if (!ai_rival_box(qv.follow, lo, hi, cg)) hi[1] = 1.2f;
    } else if (!qv.sc_on || !ai_sc_label(pos, rot, &hi[1])) {
        return 0;
    }
    for (k = 0; k < 3; k++) {
        p[k] = pos[k] + rot[3 + k] * (hi[1] + 0.25f);
        dv[k] = p[k] - g_dp.eye[k];
    }
    dist = sqrtf(v3_dot(dv, dv));
    if (dist <= 3.0f || dist >= 400.0f || !label_project(p, w, h, x, y)) return 0;
    *size = 0.55f - 0.275f * dist / 400.0f;
    return 1;
}

int race_labels(RaceLabel *out, int cap, float w, float h, int only_laggy) {
    int n = 0, i, k, ahead = -2;
    float range = g_camera == CAM_TRACKSIDE ? 400.0f : 175.0f;
    if (!g_active || cap <= 0) return 0;
    /* In a formation or behind the safety car, the car to follow (the one placed ahead of the player) comes first. */
    if (race_session_is_race() && ((g_race_started && !g_green) || g_yel != YEL_NONE)) {
        int fn = race_field_n(), sn, me = -1;
        RaceStanding st[fn > 0 ? fn : 1];
        sn = race_standings(st, fn);
        for (i = 0; i < sn; i++) {
            if (st[i].player) me = i;
        }
        if (me > 0) ahead = st[me - 1].ai;
    }
    for (i = -1; i < ai_count(); i++) {
        float pos[3], rot[9], lo[3], hi[3], cg[3], p[3], dv[3], dist, sx, sy;
        RaceLabel lab;
        lab.laggy = 0;
        if (i < 0) {
            /* The safety car while it is shown, collidable or not (a client's: the server's, Safety Car Collidable its). */
            if (only_laggy || !ai_sc_label(pos, rot, &hi[1])) continue;
            str_copy(lab.text, sizeof(lab.text), lang_tr("Safety Car"));
        } else {
            char team[8], cls[8];
            float lat = 0;
            int remote, laggy = 0;
            if (!ai_present(i) || (ai_in_garage(i) && i != g_follow_ai)) continue;
            /* Labels off, Display Laggy Labels on: only a remote car whose node lags past Collision Fade Thresh. */
            remote = net_car_latency(i, &lat, &laggy);
            if (only_laggy && !laggy) continue;
            car_ai_pose(i, pos, rot);
            if (!ai_rival_box(i, lo, hi, cg)) hi[1] = 1.2f;
            ai_driver(i, lab.text, sizeof(lab.text), team, sizeof(team), cls, sizeof(cls));
            if (remote) {
                /* A remote car's label ends with its latency, " [n]" ms. */
                size_t m = strlen(lab.text);
                snprintf(lab.text + m, sizeof(lab.text) - m, " [%d]", (int)(fabsf(lat) * 1000.0f + 0.5f));
            }
            lab.laggy = laggy;
        }
        for (k = 0; k < 3; k++) {
            p[k] = pos[k] + rot[3 + k] * (hi[1] + 0.25f);
            dv[k] = p[k] - g_dp.eye[k];
        }
        dist = sqrtf(v3_dot(dv, dv));
        if (dist <= 3.0f || dist >= range || !label_project(p, w, h, &sx, &sy)) continue;
        lab.x = sx;
        lab.y = sy;
        lab.dist = dist;
        lab.size = 0.55f - 0.275f * dist / range;
        /* Sorted by distance, the car to follow first; the farthest left out past cap. */
        {
            int at = n, first = i == ahead && i >= 0;
            while (at > 0 && (first || (!(out[at - 1].dist < 0) && out[at - 1].dist > dist))) at--;
            if (first) lab.dist = -1.0f;
            if (at >= cap) continue;
            if (n < cap) n++;
            memmove(&out[at + 1], &out[at], (size_t)(n - 1 - at) * sizeof(*out));
            out[at] = lab;
        }
    }
    for (i = 0; i < n; i++) {
        if (out[i].dist < 0) out[i].dist = 0;
    }
    return n;
}

/* SPDX-License-Identifier: MPL-2.0 */
/* Copyright (c) 2026 retromodding90 and the Open-rFactor contributors */
/* The test words' sequences (autotest.txt): the menu pictures, lcdtest, the cameras, the tyres, the pits, the AI,
   the parts, the replays, the wings' pictures, the test's log and the memory's notes. */

#include "ai.h"

#include "apps.h"
#include "cockpit.h"
#include "common.h"
#include "garage.h"
#include "glview.h"
#include "hud.h"
#include "main_internal.h"
#include "nav.h"
#include "net.h"
#include "occl.h"
#include "particles.h"
#include "physics.h"
#include "plat.h"
#include "race.h"
#include "replay.h"
#include "settings.h"
#include "spin.h"
#include "studio.h"
#include "textinput.h"
#include "track.h"
#include "weather_fx.h"

#include <math.h>

/* Test mode for the PC emulator. ux0:data/rfvita/autotest.txt, a file that exists only in the emulator's
   copy of the data, loads the selected track at boot, can move on to the race and put the player in the
   car, and logs the AI every second ("fine": the first four every 0.1 s). Words: "race", "drive", "log",
   "fine", "form1" / "form2" (formation then standing start / rolling start), "yellow" (one full-course caution
   forced 120 s after the green), "cautions" (the steward calls them; without either the test has none), "laps=N"
   (race length in place of the player file's, to see the AI stop for fuel), "camtest" (30 s after getting in, leave
   the car for the monitor and press its camera buttons in turn, 8 s each, logging the view; "camhold": watch the
   leader from its cockpit and log its steering every second), "hudtest" (the MFD pages in turn, see hudtest_step),
   "pittest" (20 s after the green the player's car, 5 L of fuel and tyres worn to 0.9 / 0.75 / 0.6 / 0.45, is put on
   its pit box with its stop requested, as if it came down the lane; the stop is logged every second for 120 s; with
   "pitcall" the stop is asked at 12 s and the car waits on its box out of the lane until 20 s, so that the port's
   animated crew, crew.h, has come out when the car stops (and the cameras that follow the car show it come out);
   "pitstopgo" the same with a stop/go penalty of 10 s given first; "crewmirror" the animated crew mirrored),
   "seasontest" (at boot: logs the championship options read from the career file, sets FUEL USAGE X3 and TIRE WEAR
   X2 on the championship page and creates the first season of the rFm: the career file gets its season block),
   "aiwear" / "aihit" (20 s after the green, worn AI tyres / a hit on AI car 0: see autotest_ai), "replaytest" (instant
   replays, then the session's .Vcr played in the studio page: see replaytest_step), "replaycost" (the recorder's line
   every 5 s only), "weather=N" (the sessions' Weather option, 0 Sunny .. 3 Monsoon, 4 the random file, 5 the GDB's block, in
   place of the player file's; 9, test only, a frozen drying track: no rain, w_on 0.05, w_off 0.40), "veh=FILE.veh" (the
   player's car for the run, among the series' cars; the profile and the career keep their own); with "camhold":
   "camwait=S" (seconds in the car before the monitor, 30 without; the race only starts while the player sits in it),
   "camrow=K" (the standings' row watched), "camview=cockpit|tv|nose|swing|track", "camcycle=S" (those views in turn);
   "camdrive=S" (the player stays in the car, its own cameras in turn: the views at the screen's size); "camfix=tv|nose|
   swing|track" (that camera of the player's once in the car, kept: pictures; with "slowtime" the game's time at 0.12, as
   Ctrl+G); "occl=N" (the
   port's occlusion culling, occl.h: 0 off, else on with the tests of sum N).
   Without the file nothing changes. */
int g_navtest; /* the script of k_scripts run, 0 none: see navtest_frame */
char g_proftest_name[48]; /* "proftest=NAME" */
char g_champ_season[64];  /* "champtest season=NAME" */
int g_sessiontest; /* "sessiontest": see sessiontest_frame */
/* "uizone": the zone, the menus' scales and the mouse's mapping for a list of sizes, compared to the spec (display.h);
   "zonemenus": the menus laid out as the game lays them, in the zone (port choice ~Menus 4:3 off for the run). */
int g_uizone;
int g_feeltest;    /* "feeltest": the collision feelers of every accepted car (apps_feeler_test), before the menu */
char g_feeltest_only[48]; /* "feeltest=PART": only the VEH whose path holds PART */
/* "matsurvey" (port tool, apps_material_survey): every car of the series loaded as the showroom loads it, one a frame of
   the menus held by the test, what became of its materials in <port dir>/matsurvey.txt, then the run ends;
   "matsurvey=PART" only the VEH whose path holds PART; with "matrace" each car's race model too (its meshes' poses, its
   steering wheel in the cockpit's view); with "matrain" its race model's rain on the cars too (spin_rain.c
   spin_rain_report: how each material takes the rain, the parts its exposure leaves dry, the cabin's glass and the
   windscreen's water); "matrainonly" that alone (the showroom's model not loaded). */
int g_matsurvey;
char g_matsurvey_only[64];
/* "partsurvey" ("partsurvey=PART"; apps_part_survey): each distinct GEN of the series' cars loaded as the showroom loads
   it, what became of its meshes in <port dir>/partsurvey.txt, one a frame of the menus held by the test, then the run
   ends. */
int g_partsurvey;
char g_partsurvey_only[64];
int g_parttest;    /* "parttest" ("parttest=PART"): feeltest with a line on each piece the car can lose */
int g_carsurvey;   /* "carsurvey" ("carsurvey=PART"): every accepted car's files, lamps, sounds (apps_car_survey) */
int g_soundsurvey; /* "soundsurvey" ("soundsurvey=PART"; "soundall": the current series' cars): their sounds (apps_sound_survey) */
char g_soundsurvey_only[48];
int g_upsurvey;    /* "upsurvey" ("upsurvey=PART"): every accepted car's HDV merged with its upgrade levels (apps_upgrade_survey) */
char g_upsurvey_only[48];
int g_tracksurvey; /* "tracksurvey" ("tracksurvey=PART+PART2+-PART3"): every track of the catalogue loaded and surveyed (apps_track_survey) */
char g_tracksurvey_only[256];
char g_upbuy_veh[96], g_upbuy_type[3][64]; /* "upbuytest": its car and its three levels (k_upbuytest) */
int g_upbuy_level[3];
int g_modcheck;    /* "modcheck": the names both the archives and the game's folder have, read now (modfs_check) */
char g_carsurvey_only[48];
int g_st_laps;     /* "leadlap=N" (not "laps=", another word): the race leader has N laps before the player leaves the car */
AutotestState g_auto;

MenuSequence g_seq;

/* "seqmenu=F": the menu's screen before the next load (seqmenu_NN.tga). */
void seq_menu_shot(void) {
    char path[PATH_CAP], line[PATH_CAP + 64];
    snprintf(path, sizeof(path), "%s/seqmenu_%02d.tga", plat_port_dir(), g_seq.shots);
    if (!g_shot_log_only) glview_shot(path);
    snprintf(line, sizeof(line), "seqmenu: the menu's picture %d: %s", g_seq.shots, path);
    log_line(line);
    g_seq.shots++;
}

/* The options before the next car, then the car: 1 when a load is to be asked for, 2 when the menus are held again
   first (a change of series with "seqmenu="), 0 at the end of the list. */
int seq_next(void) {
    char line[160];
    while (g_seq.at < g_seq.n) {
        char *item = g_seq.items[g_seq.at++];
        char *eq = strchr(item, '=');
        if (eq) {
            char key[48];
            int k;
            *eq = 0;
            if (strcmp(item, "series") == 0) {
                snprintf(line, sizeof(line), "seq: series %s: %s", eq + 1, apps_test_series(eq + 1) ? apps_status() : "not found");
                log_line(line);
                *eq = '=';
                /* The help band's line of the start, the new series' as a start on it shows it. */
                if (g_seq.status) str_copy(g_seq.status, g_seq.status_cap, apps_status());
                if (g_seq.hold) return 2;
                continue;
            }
            if (strcmp(item, "open") == 0) {
                /* "open=NAME": that page opened, as a button opens it ('+' for a space). */
                char name[MENU_NAME];
                str_copy(name, sizeof(name), eq + 1);
                for (k = 0; name[k]; k++) {
                    if (name[k] == '+') name[k] = ' ';
                }
                snprintf(line, sizeof(line), "seq: page %s: %s", name, nav_open(name) ? "open" : "not found");
                log_line(line);
                *eq = '=';
                continue;
            }
            if (strcmp(item, "track") == 0) {
                /* "track=NAME": the circuit of the loads that follow, picked as track= picks the first one. */
                snprintf(line, sizeof(line), "seq: track %s for the loads that follow: %s", eq + 1, apps_pick_track(eq + 1) ? "picked" : "not found");
                log_line(line);
                *eq = '=';
                continue;
            }
            if (strcmp(item, "filter") == 0) {
                apps_test_filter(eq + 1);
                snprintf(line, sizeof(line), "seq: opponents' filter %s for the loads that follow (this run only)", eq + 1);
                log_line(line);
                *eq = '=';
                continue;
            }
            str_copy(key, sizeof(key), item);
            for (k = 0; key[k]; k++) {
                if (key[k] == '_') key[k] = ' ';
            }
            settings_test_value(key, (float)atof(eq + 1));
            snprintf(line, sizeof(line), "seq: %s = %s for the loads that follow (this run only)", key, eq + 1);
            log_line(line);
            *eq = '=';
            continue;
        }
        snprintf(line, sizeof(line), "seq: item %d of the run, %s%s", g_seq.at, item, apps_test_vehicle(item) ? "" : " (not found in the series)");
        log_line(line);
        return 1;
    }
    log_line("seq: done");
    return 0;
}

/* Emulator test word "lcdtest" (autotest.txt), with "drive" and a car with a LCD (rfm=OWChallenge06.rfm: the rTrainer).
   In the car, each MFD page is shown 8 s in turn, changed by Display Mode as in the game (the HUD's MFD hidden from the
   fifth page on); 6 s into each, "lcdtest shot <name>" goes to the log with the LCD's texts and their pixels, and the
   LCD's picture to ux0:data/rfvita/lcd_<name>.tga (CPU faces only). Then an instant replay (the LCD stays empty), then
   the car is left for the monitor, an AI car watched from its cockpit and its seven pages taken the same way ("... N/A"
   for pages 2 to 5); "lcdtest done" at the end. Without the word nothing changes. */
int g_lcdtest;
static int g_lcd_step, g_lcd_sub, g_lcd_n, g_lcd_shots, g_lcd_seen_page = -1, g_lcd_pressed;
static uint64_t g_lcd_next;

/* Every change of page and of view in the log, with the test's own press (another one comes from the controller). */
static void lcdtest_watch(void) {
    static char view[32];
    char line[160];
    if (hud_page() != g_lcd_seen_page) {
        snprintf(line, sizeof(line), "lcdtest page %d -> %d (%s)", g_lcd_seen_page, hud_page(), g_lcd_pressed ? "test" : "other");
        log_line(line);
        g_lcd_seen_page = hud_page();
    }
    g_lcd_pressed = 0;
    if (strcmp(view, race_camera_name()) != 0) {
        str_copy(view, sizeof(view), race_camera_name());
        snprintf(line, sizeof(line), "lcdtest view %s", view);
        log_line(line);
    }
}

static void lcdtest_shot(const char *what) {
    char line[1800], name[24], path[PATH_CAP];
    snprintf(name, sizeof(name), "%02d_%s%d", g_lcd_shots++, what, hud_page());
    snprintf(path, sizeof(path), "%s/lcd_%s.tga", plat_port_dir(), name);
    snprintf(line, sizeof(line), "lcdtest shot %s page %d view %s watched %d ignition %d picture %d", name, hud_page(), race_camera_name(),
             race_watched_ai(), phys_ignition(), cockpit_lcd_dump(path));
    log_line(line);
    if (cockpit_lcd_trace(line, sizeof(line))) log_line(line);
}

/* In the car (drive_frame, which hands the HUD's commands). */
void lcdtest_drive(HudInput *hi) {
    uint64_t now = thread_now_us();
    char line[1200];
    if (!g_lcdtest || g_lcd_step >= 10) return;
    lcdtest_watch();
    if (!g_lcd_next) {
        cockpit_report(line, sizeof(line));
        log_line(line);
        cockpit_lcd_trace(line, 4); /* from now on the LCD keeps its texts for the log */
        g_lcd_next = now + 6000000ull;
        return;
    }
    if (now < g_lcd_next) return;
    if (g_lcd_step < 7) {
        if (g_lcd_sub == 0) {
            lcdtest_shot("car");
            g_lcd_sub = 1;
            g_lcd_next = now + 2000000ull;
        } else {
            if (g_lcd_step == 4) hi->toggle_mfd = 1;
            hi->display_mode = 1;
            g_lcd_pressed = 1;
            g_lcd_step++;
            g_lcd_sub = 0;
            g_lcd_next = now + 6000000ull;
        }
    } else if (g_lcd_step == 7) {
        log_line(race_instant_replay() ? "lcdtest replay" : "lcdtest replay refused");
        g_lcd_step = 8;
        g_lcd_next = now + 5000000ull;
    } else if (g_lcd_step == 8) {
        lcdtest_shot("replay");
        if (race_instant_active()) race_instant_replay_stop();
        g_lcd_step = 9;
        g_lcd_next = now + 3000000ull;
    } else {
        race_stop_drive();
        g_auto.to_monitor = 1;
        g_lcd_step = 10;
        log_line("lcdtest: monitor");
    }
}

/* At the monitor (autotest_log): an AI car in its cockpit, its pages in turn. */
static void lcdtest_monitor(void) {
    uint64_t now = thread_now_us();
    if (!g_lcdtest || g_lcd_step < 10 || g_lcd_step >= 12 || !race_active() || race_driving()) return;
    lcdtest_watch();
    if (g_lcd_step == 10) {
        RaceStanding st[race_field_n()];
        int n = race_standings(st, race_field_n()), r, k;
        for (r = 0; r < n && st[r].ai < 0; r++) {
        }
        race_watch_row(r < n ? r : 0);
        for (k = 0; k < 4 && strcmp(race_camera_name(), "Cockpit") != 0; k++) race_camera_press(RACE_CAMS_DRIVING);
        g_lcd_step = 11;
        g_lcd_sub = 0;
        g_lcd_n = 0;
        g_lcd_next = now + 6000000ull;
        return;
    }
    if (now < g_lcd_next) return;
    if (g_lcd_sub == 0) {
        lcdtest_shot("ai");
        g_lcd_sub = 1;
        g_lcd_next = now + 2000000ull;
    } else {
        hud_display_mode();
        g_lcd_pressed = 1;
        lcdtest_watch();
        g_lcd_sub = 0;
        g_lcd_next = now + 6000000ull;
        if (++g_lcd_n >= 7) {
            log_line("lcdtest done");
            g_lcd_step = 12;
        }
    }
}

/* camtest: the monitor's camera buttons in turn. -1 watches the first row (an AI once we retired), -2 the second,
   -3 the player's row (the last). */
static void autotest_cams(void) {
    static const int seq[] = {-1, RACE_CAMS_DRIVING, RACE_CAMS_DRIVING, RACE_CAMS_DRIVING, RACE_CAMS_ONBOARD, RACE_CAMS_ONBOARD,
                              RACE_CAMS_ONBOARD, RACE_CAMS_ONBOARD, RACE_CAMS_SWINGMAN, RACE_CAMS_TRACKING, RACE_CAMS_TRACKING,
                              RACE_CAMS_SPECTATOR, RACE_CAMS_SPECTATOR, RACE_CAMS_SPECTATOR, RACE_CAMS_TRACKING, -2,
                              RACE_CAMS_DRIVING, -3, RACE_CAMS_TRACKING};
    uint64_t now = thread_now_us();
    char line[160];
    if (!g_auto.on || !g_auto.camtest || g_auto.stage != 2 || !race_active()) return;
    if (!g_auto.cam_t0) g_auto.cam_t0 = now;
    if (race_driving() && g_auto.cam_fix > 0) {
        /* "camfix=NAME" (port tool, pictures): that camera once, then kept. */
        static const char *const k_fix[3] = {"Cockpit", "TV Cockpit", "Nose"};
        int k;
        if (g_auto.cam_fixed) return;
        g_auto.cam_fixed = 1;
        if (g_auto.cam_fix == 3) race_camera_press(RACE_CAMS_SWINGMAN);
        else if (g_auto.cam_fix == 4) race_camera_press(RACE_CAMS_TRACKING);
        else
            for (k = 0; k < 4 && strcmp(race_camera_name(), k_fix[g_auto.cam_fix]) != 0; k++) race_camera_press(RACE_CAMS_DRIVING);
        if (g_auto.slow_time) race_time_slow_command();
        snprintf(line, sizeof(line), "camtest view %s (camfix)", race_camera_name());
        log_line(line);
        return;
    }
    if (race_driving() && g_auto.cam_drive > 0) {
        /* "camdrive=S": the player stays in the car and its own cameras change every S seconds: cockpit, TV cockpit,
           nosecam, swingman, a trackside camera (the views at the screen's size, which the monitor's window does not
           give). */
        static const char *const k_name[3] = {"Cockpit", "TV Cockpit", "Nose"};
        static const int k_next[5] = {1, 2, 3, 4, 0};
        if (now - g_auto.cam_t0 > (uint64_t)g_auto.cam_drive * 1000000ull) {
            int k, v = g_auto.cam_view = k_next[g_auto.cam_view];
            g_auto.cam_t0 = now;
            if (v == 3) race_camera_press(RACE_CAMS_SWINGMAN);
            else if (v == 4) race_camera_press(RACE_CAMS_TRACKING);
            else
                for (k = 0; k < 4 && strcmp(race_camera_name(), k_name[v]) != 0; k++) race_camera_press(RACE_CAMS_DRIVING);
            snprintf(line, sizeof(line), "camtest view %s (driving)", race_camera_name());
            log_line(line);
        }
        return;
    }
    if (race_driving()) {
        if (now - g_auto.cam_t0 > (uint64_t)g_auto.cam_wait * 1000000ull) {
            race_stop_drive();
            g_auto.cam_t0 = now;
            g_auto.cam_step = 0;
            g_auto.to_monitor = 1;
            log_line("camtest: monitor");
        }
        return;
    }
    {
        /* Each change of view (a trackside switch included) with the session clock. */
        static char last[32];
        if (strcmp(last, race_camera_name()) != 0) {
            char clock[32];
            str_copy(last, sizeof(last), race_camera_name());
            race_session_clock(clock, sizeof(clock));
            snprintf(line, sizeof(line), "camtest view %s at %s", last, clock);
            log_line(line);
        }
    }
    if (g_auto.cam_hold) {
        static uint64_t last;
        if (g_auto.cam_step == 0) {
            /* "camrow=K": the car of row K of the standings (0, the leader, without it); "camview=cockpit|tv|nose|swing|
               track": its camera (the cockpit without it). */
            static const char *const k_name[3] = {"Cockpit", "TV Cockpit", "Nose"};
            int k, v = g_auto.cam_view;
            race_watch_row(g_auto.cam_row);
            if (v == 3) race_camera_press(RACE_CAMS_SWINGMAN);
            else if (v == 4) race_camera_press(RACE_CAMS_TRACKING);
            else
                for (k = 0; k < 4 && strcmp(race_camera_name(), k_name[v]) != 0; k++) race_camera_press(RACE_CAMS_DRIVING);
            g_auto.cam_step = 1;
            g_auto.cam_t0 = now;
        }
        if (g_auto.cam_cycle > 0 && now - g_auto.cam_t0 > (uint64_t)g_auto.cam_cycle * 1000000ull) {
            /* "camcycle=S": every S seconds the next of cockpit, TV cockpit, swingman, trackside. */
            static const int k_next[5] = {1, 3, 0, 4, 0};
            g_auto.cam_view = k_next[g_auto.cam_view];
            g_auto.cam_step = 0;
        }
        if (now - last >= 500000ull) {
            last = now;
            snprintf(line, sizeof(line), "camhold %s ai %d steer %.3f", race_camera_name(), race_watched_ai(), ai_steer_input(race_watched_ai()));
            log_line(line);
        }
        {
            /* The drawing's counts every 5 s, as while driving ("prof gpu:"): the watched car's views along its lap. */
            static uint64_t last5;
            static int frames;
            frames++;
            if (!last5) last5 = now;
            if (now - last5 >= 5000000ull) {
                char big[1200];
                glview_stats_line(big, sizeof(big), frames);
                log_line(big);
                occl_stats_line(big, sizeof(big), frames);
                log_line(big);
                last5 = now;
                frames = 0;
            }
        }
        return;
    }
    if (g_auto.cam_step >= (int)(sizeof(seq) / sizeof(seq[0])) || now - g_auto.cam_t0 < 8000000ull) return;
    g_auto.cam_t0 = now;
    {
        int code = seq[g_auto.cam_step++];
        if (code == -1) race_watch_row(0);
        else if (code == -2) race_watch_row(1);
        else if (code == -3) {
            RaceStanding st[race_field_n()];
            race_watch_row(race_standings(st, race_field_n()) - 1);
        } else {
            race_camera_press(code);
        }
        snprintf(line, sizeof(line), "camtest %d: code %d -> group %d view %s watched %d", g_auto.cam_step, code, race_camera_group(),
                 race_camera_name(), race_watched_ai());
        log_line(line);
    }
}

/* "tyrelist": once, 3 s after the green, the compounds of the player's car as the garage's spinner and the pit menu's
   tyre line write them (a car's TBC from a mod archive, the launcher's rain tyres: the names the player sees). */
static void autotest_tyrelist(void) {
    static uint64_t t0;
    static int done;
    char a[600], b[600], line[1300];
    if (!g_auto.on || !g_auto.tyrelist || done || g_auto.stage != 2 || !race_active() || !race_green()) return;
    if (!t0) t0 = thread_now_us();
    if (thread_now_us() - t0 < 3000000ull) return;
    done = 1;
    if (!garage_test_compounds(a, sizeof(a))) snprintf(a, sizeof(a), "none");
    if (!race_test_pit_tyres(b, sizeof(b))) snprintf(b, sizeof(b), "none");
    snprintf(line, sizeof(line), "tyrelist: the player's compounds: garage (front) %s; pit menu (tyres) %s", a, b);
    log_line(line);
}

/* Called every frame once the session is up, in the menus and while driving. */
static void autotest_pit(void) {
    uint64_t now = thread_now_us();
    char line[400];
    if (!g_auto.on || !g_auto.pittest || g_auto.stage != 2 || !race_active() || !race_green()) return;
    static const float wear[4] = {0.9f, 0.75f, 0.6f, 0.45f};
    if (!g_auto.pit_t0) g_auto.pit_t0 = now;
    if (g_auto.pittest == 1 && !g_pittest_page && now - g_auto.pit_t0 > 12000000ull) {
        /* The worn tyres first, on the vehicle status page of the MFD for 8 s. */
        int k;
        phys_set_fuel(5.0f);
        for (k = 0; k < 4; k++) phys_set_tyre_wear(k, wear[k]);
        g_pittest_page = 1;
        log_line("pittest: tyres worn, vehicle status page");
        /* "pitcall": the stop asked now, 8 s before the car is on its box (the crew comes out first, crew.h). */
        if (g_auto.pitcall) {
            race_test_pit_request(g_auto.pitcall == 2);
            log_line(g_auto.pitcall == 2 ? "pittest: stop/go given, stop asked (pitstopgo)" : "pittest: stop asked (pitcall)");
        }
    }
    if (g_auto.pittest == 1 && now - g_auto.pit_t0 > 20000000ull) {
        race_test_pitstop(5.0f, wear);
        g_auto.pittest = 2;
        g_auto.pit_t0 = now;
        log_line("pittest: on the pit box");
    }
    if (g_auto.pittest >= 2 && g_auto.pittest < 122 && now - g_auto.pit_t0 > (uint64_t)(g_auto.pittest - 2) * 1000000ull) {
        g_auto.pittest++;
        if (race_test_pit_line(line, sizeof(line))) log_line(line);
    }
}

/* "aiwear": 20 s after the green every AI car's tyres are worn to tread 0.15 (the AE86's rear wear grip, 0.79, is then
   under its AIPitThreshold of 0.85: the cars pit for tyres at their next line); "aihit": AI car 0 takes an
   aerodynamic hit of 0.8 at the same moment (drag excess 0.18 > 0.15: it pits for repairs). */
void autotest_ai(void) {
    if (!g_auto.on || (!g_auto.aiwear && !g_auto.aihit && !g_auto.aipart && !g_auto.aipit) || g_auto.ai_done ||
        (g_auto.stage != 2 && !net_dedicated()) || !race_active() || !race_green())
        return;
    /* 1 200 frames after the green (20 s at 60 frames a second): counted in frames, so that a headless run (no frame wait)
       and runs with any number of simulation workers meet the same moment. "aiat=S" (a dedicated server too, whose loop
       turns at its own rate): at S s of the session's clock, AI car 0 running on the track (out of its garage and the
       lane). */
    if (g_auto.ai_at > 0) {
        if (race_clock() < g_auto.ai_at || ai_in_garage(0) || ai_in_lane(0)) return;
    } else if (++g_auto.ai_t0 < 1200)
        return;
    g_auto.ai_done = 1;
    if (g_auto.aiwear) {
        ai_test_tyres(0.15f);
        log_line("aiwear: AI tyres worn to tread 0.15");
    }
    if (g_auto.aihit) {
        ai_test_hit(0, 0.8f);
        log_line("aihit: AI 0 hit (aero 0.8)");
    }
    if (g_auto.aipit) {
        /* "aipit" (port tool, the animated crews, crew.h): every AI car on the track asks for a stop */
        ai_test_pit();
        log_line("aipit: every AI car asks for a stop");
    }
    if (g_auto.aipart) {
        /* "aipart" (PORTING "Detached parts and objects (the game's rule)"): AI car 0 takes the damage of a 20 000 N s
           hit at its nose (its front wing, and what else lies within the radius, may come off and become objects);
           "aipart=X,Y,Z,J" at that car-space point with that impulse. */
        char line[160];
        ai_test_part(0, g_auto.aipart_given ? g_auto.aipart_at[3] : 20000.0f, g_auto.aipart_given ? g_auto.aipart_at : 0,
                     g_auto.aipart_dir ? g_auto.aipart_at + 4 : 0);
        if (g_auto.aipart_given)
            snprintf(line, sizeof(line), "aipart: AI 0 hit at (%.2f %.2f %.2f) (%.0f N s)", g_auto.aipart_at[0], g_auto.aipart_at[1],
                     g_auto.aipart_at[2], g_auto.aipart_at[3]);
        else
            snprintf(line, sizeof(line), "aipart: AI 0 hit at its nose (20000 N s)");
        log_line(line);
    }
}

/* "plpart=X,Y,Z,J,T" (PORTING "Detached parts: what can come off, and the pieces' centring (the game's rule)"): T
   seconds after the green (in frames), the player's car takes the damage of a hit of J N s at the car-space point (X, Y,
   Z), without its push; its bent wheels go to the log then. */
static void autotest_plpart(void) {
    char line[1400];
    float toe[4], camber[4];
    if (g_auto.on && g_auto.piecelog && race_active() && race_green() && race_driving()) {
        static int frame;
        if (frame++ % 30 == 0) {
            size_t n = (size_t)snprintf(line, sizeof(line), "piecelog: t %.2f", (double)race_clock());
            int i;
            for (i = 0; i < PHYS_PARTS && n < sizeof(line); i++) {
                float hurt[3], air[4];
                int semi, cut, off;
                if (!phys_test_piece(i, hurt, &semi, &cut, &off, air) || (!semi && !cut && !off && hurt[0] == 0 && hurt[1] == 0 && hurt[2] == 0)) continue;
                n += (size_t)snprintf(line + n, sizeof(line) - n, "; piece %d hanging %d cut %d off %d hurt %.2f %.2f %.2f", i, semi, cut, off, hurt[0], hurt[1], hurt[2]);
                if (semi && n < sizeof(line))
                    n += (size_t)snprintf(line + n, sizeof(line) - n, " (half %.3f m2, crease %.0f N, mounts %.0f N, pull %.0f N)", air[0], air[1], air[2], air[3]);
            }
            log_line(line);
        }
    }
    if (g_auto.on && g_auto.plpart2 > 0 && race_active() && race_green() && race_driving() &&
        ++g_auto.plpart2_t0 >= (int)(g_auto.plpart2_at[4] * 60.0f + 0.5f)) {
        g_auto.plpart2 = -1;
        phys_test_damage(g_auto.plpart2_at[3], g_auto.plpart2_at, (const float[3]){0.0f, 0.0f, 1.0f});
        snprintf(line, sizeof(line), "plpart2: player hit at (%.2f %.2f %.2f) (%.0f N s); parts gone %#x", g_auto.plpart2_at[0], g_auto.plpart2_at[1],
                 g_auto.plpart2_at[2], g_auto.plpart2_at[3], phys_parts_gone());
        log_line(line);
    }
    if (!g_auto.on || !g_auto.plpart || g_auto.plpart < 0 || !race_active() || !race_green() || !race_driving()) return;
    if (++g_auto.plpart_t0 < (int)(g_auto.plpart_at[4] * 60.0f + 0.5f)) return;
    g_auto.plpart = -1;
    {
        int n = g_auto.plpart_dir > 1 ? g_auto.plpart_dir : 1, k;
        for (k = 0; k < n; k++)
            phys_test_damage(g_auto.plpart_at[3], g_auto.plpart_at, g_auto.plpart_dir ? g_auto.plpart_at + 5 : (const float[3]){0.0f, 0.0f, 1.0f});
    }
    phys_test_bends(toe, camber);
    snprintf(line, sizeof(line),
             "plpart: player hit at (%.2f %.2f %.2f) (%.0f N s); bends toe %.4f %.4f %.4f %.4f camber %.4f %.4f %.4f %.4f rad; parts gone %#x",
             g_auto.plpart_at[0], g_auto.plpart_at[1], g_auto.plpart_at[2], g_auto.plpart_at[3], toe[0], toe[1], toe[2], toe[3], camber[0],
             camber[1], camber[2], camber[3], phys_parts_gone());
    log_line(line);
    {
        /* ~Hub Damage: the hubs the hit moved (the loaded car's, before the steps hand them to the drawing). */
        PhysHub hb;
        float drag[4];
        int w;
        size_t n;
        phys_test_hubs(&hb, drag);
        n = (size_t)snprintf(line, sizeof(line), "plpart: hubs");
        for (w = 0; w < 4 && n < sizeof(line); w++)
            n += (size_t)snprintf(line + n, sizeof(line) - n, " %d: shift (%+.3f %+.3f) toe %+.2f camber %+.2f deg set %.2f rub %.0f N m;", w, hb.shift[w][0],
                                  hb.shift[w][2], hb.turn[w][0] * 57.29578f, hb.turn[w][1] * 57.29578f, hb.set[w], drag[w]);
        log_line(line);
    }
}

/* "replayscan" (with "replaytest", port tool; PORTING "AI: rain tyres at a stop (the port's choice ~AI Weather Tyre
   Stops)"): at each second of the session's clock, then of the file's playback (played at x4 from its start instead of
   the studio's buttons), the weather (rain, wetness on and off the path) and the slots of the cars in the pits (the
   player's 0, AI car i at i + 1, as the recording numbers them): the two lists say whether the replay shows the
   session's weather and stops. */
int g_replayscan;

static void replayscan_line(const char *what, int t, int replayed) {
    char line[700];
    size_t n;
    int i;
    n = (size_t)snprintf(line, sizeof(line), "%s: t=%d wx %.3f %.3f %.3f pits", what, t, weather_rain(), weather_wet_on(), weather_wet_off());
    for (i = 0; i < ai_count() && n + 8 < sizeof(line); i++) {
        int in = 0;
        if (replayed) {
            ReplayView v;
            in = replay_view(i + 1, &v) && v.in_pits;
        } else {
            AiIncident inc;
            in = ai_incident(i, &inc) && inc.where == 2;
        }
        if (in) n += (size_t)snprintf(line + n, sizeof(line) - n, " %d", i + 1);
    }
    log_line(line);
}

static void replayscan_session(void) {
    static int last = -1;
    int t;
    if (!g_replayscan || g_auto.stage != 2 || !race_active() || race_replay_mode_on()) return;
    t = (int)floorf(race_clock());
    if (t == last) return;
    last = t;
    replayscan_line("scan", t, 0);
}

/* replaytest, after the drive: the session closed (the .Vcr written), the REPLAY page, its first file played in the
   studio page, then left (the file written again with its timeline). */
static void autotest_replay(void) {
    static int stage, mark = -1;
    uint64_t now = thread_now_us();
    int sec;
    char line[300];
    if (!g_replaytest || !g_rt_t0 || g_auto.stage != 2) return;
    sec = (int)((now - g_rt_t0) / 1000000ull);
    if (stage == 0 && sec >= 150) {
        if (race_driving()) race_stop_drive();
        if (race_active()) race_unload();
        if (replay_debug_line(line, sizeof(line))) log_line(line);
        g_auto.to_replay = 1;
        stage = 1;
        mark = sec;
    } else if (stage == 1 && sec >= mark + 3) {
        int n = apps_replay_pick(0);
        snprintf(line, sizeof(line), "replaytest: %d replay files", n);
        log_line(line);
        if (apps_replay_describe(line, sizeof(line))) log_line(line);
        apps_button("APP_BUTTON_PLAYREPLAY");
        stage = 2;
        mark = sec;
    } else if (stage == 2 && race_replay_mode_on()) {
        replay_command(g_replayscan ? REPLAY_FAST_FORWARD : REPLAY_PLAY);
        log_line("replaytest: file loaded, play");
        stage = 3;
        mark = sec;
    } else if (stage == 2 && sec > mark + 60) {
        log_line("replaytest: file not loaded");
        stage = 9;
    } else if (stage == 3 && g_replayscan) {
        /* replayscan: the file at x4 to its end, a line at each second of its time. */
        static int last_t = -1;
        double t0 = 0, t1 = 0;
        int t = (int)floor(replay_time());
        replay_range(&t0, &t1);
        if (t != last_t) {
            last_t = t;
            replayscan_line("replayscan", t, 1);
        }
        if (replay_time() >= t1 - 0.5 || sec > mark + 900) {
            log_line("replaytest done");
            stage = 9;
        }
    } else if (stage == 3) {
        static int last = -1;
        int now_k = sec - mark, k;
        if (now_k == last) return;
        /* The studio's buttons as the page presses them (spec_replay 9.7): the next car (its camera into the clip), Split,
           Copy, a bookmark, Move Right, undo, Save As, then near the end; a second skipped by a long frame still has its
           step, in order. */
        for (k = last + 1; k <= now_k && stage == 3; k++) {
            if (k == 10) apps_button("APP_BUTTON_RF_FF");
            if (k == 14) apps_button("APP_BUTTON_RF_PLAY");
            if (k == 16) apps_button("APP_BUTTON_REPLAYCHANGEVEHICLE");
            if (k == 18) apps_button("APP_BUTTON_RF_CUT");
            if (k == 20) apps_button("APP_BUTTON_RF_COPY");
            if (k == 22) {
                race_camera_press(RACE_CAMS_TRACKING);
                apps_button("APP_BUTTON_RF_ADDBOOKMARK");
            }
            if (k == 24) apps_button("APP_BUTTON_RF_MOVEFORWARD");
            if (k == 26) studio_undo();
            if (k == 28) race_camera_press(RACE_CAMS_DRIVING);
            if (k == 30) {
                textinput_set("APP_RF_SAVEAS_TEXT", "replaytest_saved");
                apps_button("APP_RF_SAVEAS_BUTTON");
            }
            if (k == 34) apps_button("APP_BUTTON_RF_PAUSE");
            if (k == 37) {
                apps_button("APP_BUTTON_RF_TOEND");
                apps_button("APP_BUTTON_RF_PREV");
                apps_button("APP_BUTTON_RF_PLAY");
            }
            if (k == 41) {
                /* The replay left: its file written again with its timeline. */
                race_unload();
                log_line("replaytest: replay left");
            }
            if (k == 45) {
                log_line("replaytest done");
                stage = 9;
            }
        }
        last = now_k;
        replaytest_log("file");
        if (now_k % 10 == 0) {
            /* The playback's memory in the studio (the drive's block of measures does not run here). */
            replay_prof_line(line, sizeof(line), 1);
            log_line(line);
        }
    }
}

float g_wshot_t[WSHOT_MAX];
int g_wshot_n, g_wshot_done[WSHOT_PLACES], g_wshot_end, g_wshot_full, g_wshot_mon_frames;
float g_wstudio_at = -1.0f;
static int g_wstudio_stage;
static uint64_t g_wstudio_us;

static void wingshots_frame(void) {
    static const char *const place[WSHOT_PLACES] = {"live", "mon", "inst", "monrp", "file"};
    char path[PATH_CAP], line[PATH_CAP + 128];
    double t;
    int p, shot = -1;
    if (!g_wshot_n) return;
    if (g_wshot_end && ++g_wshot_end > 30) {
        log_line("wingshots: the last picture taken, the test ends");
        plat_exit();
        return;
    }
    if (g_wstudio_at >= 0.0f) {
        /* The session left for the studio, its first file played from before the first moment. */
        if (g_wstudio_stage == 0 && race_active() && !race_replay_mode_on() && race_clock() >= g_wstudio_at) {
            snprintf(line, sizeof(line), "wingstudio: the session left at %.2f s", (double)race_clock());
            log_line(line);
            if (race_driving()) race_stop_drive();
            race_unload();
            if (replay_debug_line(line, sizeof(line))) log_line(line);
            g_auto.to_replay = 1;
            g_wstudio_stage = 1;
            g_wstudio_us = thread_now_us();
            return;
        }
        if (g_wstudio_stage == 1 && thread_now_us() - g_wstudio_us > 3000000u) {
            snprintf(line, sizeof(line), "wingstudio: %d replay files", apps_replay_pick(0));
            log_line(line);
            apps_button("APP_BUTTON_PLAYREPLAY");
            g_wstudio_stage = 2;
            return;
        }
        if (g_wstudio_stage == 2 && race_replay_mode_on() && replay_file_active()) {
            /* The studio's maximized page, shown bare (as Enter shows it): the replay over the whole screen. */
            nav_open("REPLAY STUDIO MAXIMIZED");
            g_wstudio_stage = 3;
            return;
        }
        if (g_wstudio_stage == 3) {
            g_bare_page = nav_page();
            /* An outside camera for the clip (the car drawn whole, as with "camfix=swing" in the car): the studio shows its
               clip's camera at each frame (REPLAYCHANGEVEHICLE's way to give it the active one). */
            race_camera_press(RACE_CAMS_SWINGMAN);
            race_studio_camera_to_clip();
            replay_seek(g_wshot_t[0] - 1.0f);
            replay_command(REPLAY_PLAY);
            snprintf(line, sizeof(line), "wingstudio: the file played from %.2f s", (double)g_wshot_t[0] - 1.0);
            log_line(line);
            g_wstudio_stage = 4;
            return;
        }
    }
    if (!race_active()) return;
    if (race_replay_mode_on()) {
        if (g_wstudio_stage < 4 || !replay_file_active()) return;
        p = 4;
        t = replay_time();
    } else if (race_instant_active()) {
        p = race_driving() ? 2 : 3;
        t = replay_time();
    } else {
        p = race_driving() ? 0 : 1;
        t = race_clock();
    }
    if ((p == 1 || p == 3) && !g_wshot_full && ++g_wshot_mon_frames >= 5) {
        /* At the monitor (its page open), its picture over the whole screen (the monitor's picture's MIN:
           REPLAY_FULLSCREEN). */
        g_wshot_full = nav_open("REPLAY_FULLSCREEN") ? 1 : -1;
        race_camera_press(RACE_CAMS_SWINGMAN);
        log_line(g_wshot_full > 0 ? "wingshots: the monitor's picture over the screen" : "wingshots: no REPLAY_FULLSCREEN page");
    }
    while (g_wshot_done[p] < g_wshot_n && t >= g_wshot_t[g_wshot_done[p]]) {
        if (t < g_wshot_t[g_wshot_done[p]] + 0.5f) shot = g_wshot_done[p];
        g_wshot_done[p]++;
    }
    /* At the monitor the player's car watched (whatever row the monitor's list has). */
    if ((p == 1 || p == 3) && g_wshot_full) race_watch_row(-1);
    if (shot >= 0) {
        snprintf(path, sizeof(path), "%s/ws_%s_%02d.tga", plat_port_dir(), place[p], shot);
        glview_shot(path);
        snprintf(line, sizeof(line), "wingshots: %s %d at %.3f s (moment %.3f s): %s, view %s", place[p], shot, t, (double)g_wshot_t[shot], path,
                 race_camera_name());
        log_line(line);
        if (g_hublog) {
            char hl[700];
            if (race_test_hub_line(0, hl, sizeof(hl))) log_line(hl);
        }
        {
            /* The player's soft pieces as drawn (a replay's against the live drawing's at the same moment). */
            char sd[1400], full[1500];
            spin_use_body(0);
            spin_soft_digest(0, sd, sizeof(sd));
            snprintf(full, sizeof(full), "wingshots: %s %d soft: %s", place[p], shot, sd);
            log_line(full);
        }
    }
    /* The end: the studio's last moment, or without the studio the monitor's. */
    if (!g_wshot_end && g_wshot_done[g_wstudio_at >= 0.0f ? 4 : 1] >= g_wshot_n) g_wshot_end = 1;
}

void autotest_log(void) {
    autotest_replay();
    wingshots_frame();
    replayscan_session();
    autotest_cams();
    lcdtest_monitor();
    autotest_pit();
    autotest_tyrelist();
    autotest_ai();
    autotest_plpart();
    hublog_step();
    char clock[32], line[768];
    int k, n, lights_n = 0, lights_lit = 0, lights;
    if (!g_auto.on || g_auto.stage != 2 || !g_auto.log || !race_active()) return;
    if (++g_auto.frame % (g_auto.fine ? 6 : 60)) return;
    race_session_clock(clock, sizeof(clock));
    lights = race_start_lights(&lights_n, &lights_lit);
    snprintf(line, sizeof(line), "t %s lights %d lit %d", clock, lights, lights_lit);
    log_line(line);
    if (race_flag_debug(line, sizeof(line))) log_line(line);
    n = ai_count();
    if (g_auto.fine && n > 4) n = 4;
    for (k = 0; k < n; k++) {
        if (ai_debug_line(k, line, sizeof(line))) log_line(line);
    }
    /* At the second line and every 30, the weather outside the physics (spec_meteo): the fog of the frame, the track's
       weather keys and effects, the AI's wet line and compounds, storms, sounds, the monitor's conditions. */
    if (g_auto.grid % 30 == 1) {
        static char big[1400];
        float fog[3];
        char a[32] = "", b[32] = "", c[32] = "", d[32] = "";
        track_fog_planes(fog);
        wfx_monitor_text("APP_TEXTVALUE_WEATHERAMBIENTTEMP", 0, a, sizeof(a));
        wfx_monitor_text("APP_TEXTVALUE_WEATHERTRACKTEMP", 0, b, sizeof(b));
        wfx_monitor_text("APP_TEXTVALUE_WEATHERCURRENT", 0, c, sizeof(c));
        wfx_monitor_text("APP_TEXTVALUE_WEATHERPROJECTED", 0, d, sizeof(d));
        snprintf(big, sizeof(big), "weather: mode %d conditions %.3f at %.2f h, fog %.1f/%.1f/%.4f, brightness %.3f, rain %.2f w %.2f/%.2f smoothed clouds %.3f, particles %d; monitor air \"%s\" track \"%s\" current %s projected %s; %s",
                 weather_mode(), weather_cond_now(), weather_day_hours(), fog[0], fog[1], fog[2], track_brightness(), weather_rain(), weather_wet_on(),
                 weather_wet_off(), weather_clouds_smooth(), particles_live(), a, b, c, d, wfx_status());
        log_line(big);
        {
            /* The player's wheels as drawn on the full physics: each axle's tilt (the camber seen) and its carrier's up
               in x. */
            float ax[4][3], up[4][3];
            if (phys_wheel_axes(ax, up)) {
                snprintf(line, sizeof(line), "wheels drawn: axle tilt %.2f %.2f %.2f %.2f deg, carrier up x %.4f %.4f %.4f %.4f",
                         asinf(fmaxf(-1.0f, fminf(1.0f, ax[0][1]))) * 57.29578f, asinf(fmaxf(-1.0f, fminf(1.0f, ax[1][1]))) * 57.29578f,
                         asinf(fmaxf(-1.0f, fminf(1.0f, ax[2][1]))) * 57.29578f, asinf(fmaxf(-1.0f, fminf(1.0f, ax[3][1]))) * 57.29578f,
                         up[0][0], up[1][0], up[2][0], up[3][0]);
                log_line(line);
            }
        }
        if (track_weather_summary(big, sizeof(big))) log_line(big);
        if (ai_weather_line(line, sizeof(line))) log_line(line);
    }
    /* Every 30 lines, the monitor's grid as it is shown, and the vehicles of the field. */
    if (++g_auto.grid % 30 == 0) {
        for (k = 0; k < PHYS_DEF_MAX; k++) {
            if (ai_vehicle_line(k, line, sizeof(line))) log_line(line);
        }
        /* ~AI Player Physics: the cars on the player's model and their models (nothing with the choice off). */
        if (phys_full_note(line, sizeof(line))) log_line(line);
        for (k = 0; k < race_field_n(); k++) {
            char row[200];
            if (!apps_monitor_line(k, row, sizeof(row))) break;
            snprintf(line, sizeof(line), "grid %s", row);
            log_line(line);
        }
    }
}

void mem_note(const char *what, size_t bytes, int kind) {
    static unsigned said;
    char line[260];
    PlatHeap mi;
    PlatLarge lg;
    if (kind == 0 && ++said > 48) return;
    plat_heap_info(&mi);
    plat_large_info(&lg);
    snprintf(line, sizeof(line), "heap: %s %u KiB, %s; heap in use %u KiB of %u (large blocks %u of %u KiB), top %u KiB",
             kind == 2 ? "OUT OF MEMORY, the game stops: no room for" : kind == 1 ? "the emergency reserve goes back to the heap for" : "no room for",
             (unsigned)((bytes + 1023u) / 1024u), what ? what : "?", (unsigned)(mem_heap_used() / 1024u), (unsigned)(mi.size / 1024u),
             (unsigned)(lg.used / 1024u), (unsigned)(lg.size / 1024u), (unsigned)(mi.top / 1024));
    log_line(line);
}

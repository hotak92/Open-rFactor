/* SPDX-License-Identifier: MPL-2.0 */
/* Copyright (c) 2026 retromodding90 and the Open-rFactor contributors */
/* The test words read from autotest.txt (the PC's smoke and the port's tools): each word sets its state. */

#include "ai.h"

#include "apps.h"
#include "common.h"
#include "crew.h"
#include "drone.h"
#include "ffb.h"
#include "fsutil.h"
#include "glview.h"
#include "inputtest.h"
#include "intro.h"
#include "lang.h"
#include "loadbar.h"
#include "main_internal.h"
#include "movie.h"
#include "net.h"
#include "netgate.h"
#include "physics.h"
#include "plat.h"
#include "race.h"
#include "replay.h"
#include "settings.h"
#include "shaders.h"
#include "sky.h"
#include "sound.h"
#include "spin.h"
#include "spotter.h"
#include "texcache.h"
#include "textinput.h"
#include "theme.h"
#include "track.h"

/* Test word "simslow=N" (autotest.txt, the emulator): every step of 1/60 s costs N microseconds more, to see the
   catch-up limit at work on a machine that runs the simulation faster than the console. */
static int g_sim_slow_us;

/* A test run (autotest.txt) seeds the game's generator alike every time it loads a mod, before the menus load the
   profile's (apps.c open_mod; the clock otherwise, as the game): 1, the run-time's first word, or "seed=N". */
void autotest_seed(void) {
    char text[2048];
    const char *t;
    int fd, n;
    port_dir_path(text, sizeof(text), "autotest.txt");
    fd = plat_open(text, PLAT_O_READ);
    if (fd < 0) return;
    n = plat_read(fd, text, sizeof(text) - 1);
    plat_close(fd);
    text[n > 0 ? n : 0] = 0;
    t = strstr(text, "seed=");
    apps_test_seed(t ? (unsigned)strtoul(t + 5, 0, 10) : 1u);
}

/* A file named by a test word (rfm=, veh=, track=): '?' a space of the name (cartool_words). */
void test_word_name(char *s) {
    for (; *s; s++) {
        if (*s == '?') *s = ' ';
    }
}

/* The test words of the session and the cameras: race, drive, log, fine, camtest and the cameras' rows, cycles,
   views and waits, the occlusion culling. */
static void autotest_read_session_words(const char *text) {
    g_auto.race = strstr(text, "race") != 0;
    g_auto.drive = strstr(text, "drive") != 0;
    g_auto.log = strstr(text, "log") != 0;
    g_auto.fine = strstr(text, "fine") != 0;
    g_auto.camtest = strstr(text, "camtest") != 0 || strstr(text, "camhold") != 0;
    g_auto.cam_hold = strstr(text, "camhold") != 0;
    {
        const char *t = strstr(text, "camrow=");
        g_auto.cam_row = t ? atoi(t + 7) : 0;
        t = strstr(text, "camcycle=");
        g_auto.cam_cycle = t ? atoi(t + 9) : 0;
        t = strstr(text, "camdrive=");
        g_auto.cam_drive = t ? atoi(t + 9) : 0;
        if (g_auto.cam_drive > 0) g_auto.camtest = 1;
        t = strstr(text, "camfix=");
        g_auto.cam_fix = !t ? 0 : !strncmp(t + 7, "tv", 2) ? 1 : !strncmp(t + 7, "nose", 4) ? 2 : !strncmp(t + 7, "swing", 5) ? 3 :
                         !strncmp(t + 7, "track", 5) ? 4 : 0;
        if (g_auto.cam_fix > 0) g_auto.camtest = 1;
        g_auto.slow_time = strstr(text, "slowtime") != 0;
        t = strstr(text, "camwait=");
        g_auto.cam_wait = t ? atoi(t + 8) : 30;
        t = strstr(text, "camview=");
        g_auto.cam_view = !t ? 0 : !strncmp(t + 8, "tv", 2) ? 1 : !strncmp(t + 8, "nose", 4) ? 2 : !strncmp(t + 8, "swing", 5) ? 3 :
                          !strncmp(t + 8, "track", 5) ? 4 : 0;
        /* "occl=0": the port's occlusion culling off for the run (~Occlusion Culling, occl.h); "occl=N": on (it is off
           by default in the emulator), with the tests whose values add up to N (~Occlusion Parts: 1 the view, 2 backs,
           4 no pixel centre; 7 all). */
        t = strstr(text, "occl=");
        if (t && atoi(t + 5) == 0) settings_test_value("~Occlusion Culling", 0);
        else if (t) {
            settings_test_value("~Occlusion Culling", 1);
            settings_test_value("~Occlusion Parts", (float)atoi(t + 5));
        }
    }
}

/* The test words of the pits, the crew, the season and the AI: pittest, pitcall, the crew's tests, actorlivery,
   seasontest, the AI's wear, pits, hits and parts. */
static void autotest_read_pit_crew_ai_words(const char *text) {
    g_auto.pittest = strstr(text, "pittest") != 0;
    g_auto.tyrelist = strstr(text, "tyrelist") != 0;
    g_auto.pitcall = strstr(text, "pitstopgo") ? 2 : strstr(text, "pitcall") != 0;
    /* "crewmirror": the port's animated crew mirrored whatever the garage's side (crew.h, a test of the mirrored
       crew on a track whose garages are on the car's right). */
    crew_test_mirror(strstr(text, "crewmirror") != 0);
    crew_test_journal(strstr(text, "crewposeall") ? 2 : strstr(text, "crewlogall") != 0);
    crew_test_ground(strstr(text, "crewground") != 0);
    crew_test_lift(strstr(text, "crewlift") != 0);
    crew_test_poses(strstr(text, "crewposes") != 0);
    {
        /* "actorlivery=NAME,SLOT" (port tool): the game's crew's or lane worker's material NAME taken as the generic one of
           SLOT (pitbody, pithelmet, lollipop, refueler...): no installed STARTBOX.GMT has a generic material, so that the
           car's livery on the game's crew can be seen (spec_modeles_voiture 6.7). */
        const char *t = strstr(text, "actorlivery=");
        char mat[48] = "", slot[24] = "";
        if (t) sscanf(t + 12, "%47[^, \r\n],%23[^ \r\n]", mat, slot);
        track_test_actor_livery(mat, slot);
    }
    g_auto.seasontest = strstr(text, "seasontest") != 0;
    g_auto.cchsave = strstr(text, "cchsave") != 0;
    g_auto.gaintest = strstr(text, "gaintest") != 0;
    /* (crashtest=render is the PC renderer's own, at its start: vk_core.c) */
    g_auto.crashtest = strstr(text, "crashtest=stack")    ? 2
                       : strstr(text, "crashtest=render") ? 0
                       : strstr(text, "crashtest")        ? 1
                                                          : 0;
    {
        const char *t = strstr(text, "startwait=");
        g_auto.startwait = t ? atoi(t + 10) : 0;
    }
    g_auto.aiwear = strstr(text, "aiwear") != 0;
    g_auto.aipit = strstr(text, "aipit") != 0;
    g_auto.aihit = strstr(text, "aihit") != 0;
    g_auto.aipart = strstr(text, "aipart") != 0;
    {
        const char *t = strstr(text, "aiat=");
        g_auto.ai_at = t ? (float)atof(t + 5) : 0.0f;
    }
    {
        const char *t = strstr(text, "aipart=");
        int n = t ? sscanf(t + 7, "%f,%f,%f,%f,%f,%f,%f", &g_auto.aipart_at[0], &g_auto.aipart_at[1], &g_auto.aipart_at[2], &g_auto.aipart_at[3],
                           &g_auto.aipart_at[4], &g_auto.aipart_at[5], &g_auto.aipart_at[6]) : 0;
        g_auto.aipart_given = n >= 4;
        g_auto.aipart_dir = n == 7;
        t = strstr(text, "plpart=");
        n = t ? sscanf(t + 7, "%f,%f,%f,%f,%f,%f,%f,%f,%f", &g_auto.plpart_at[0], &g_auto.plpart_at[1], &g_auto.plpart_at[2], &g_auto.plpart_at[3],
                       &g_auto.plpart_at[4], &g_auto.plpart_at[5], &g_auto.plpart_at[6], &g_auto.plpart_at[7], &g_auto.plpart_at[8]) : 0;
        g_auto.plpart = n >= 5;
        t = strstr(text, "plpart2=");
        g_auto.plpart2 = t && sscanf(t + 8, "%f,%f,%f,%f,%f", &g_auto.plpart2_at[0], &g_auto.plpart2_at[1], &g_auto.plpart2_at[2], &g_auto.plpart2_at[3],
                                     &g_auto.plpart2_at[4]) == 5;
        g_auto.piecelog = strstr(text, "piecelog") != 0;
        g_piecelog = g_auto.piecelog;
        spin_soft_measure(g_piecelog);
        t = strstr(text, "softreplay=");
        if (t) {
            int got = sscanf(t + 11, "%f,%f,%d,%d,%d", &g_srp_at, &g_srp_from, &g_srp_n, &g_srp_cmd, &g_srp_pause_n);
            if (got < 3) g_srp_at = -1.0f;
            if (got < 4 || g_srp_cmd < REPLAY_FAST_REWIND || g_srp_cmd > REPLAY_FAST_FORWARD) g_srp_cmd = -1;
            if (got < 5) g_srp_pause_n = 0;
        }
        t = strstr(text, "softrate=");
        if (t) replay_test_rate((float)atof(t + 9));
        t = strstr(text, "wingshots=");
        if (t) {
            const char *p = t + 10;
            while (*p > ' ' && g_wshot_n < WSHOT_MAX) {
                char *end;
                float v = (float)strtod(p, &end);
                if (end == p) break;
                g_wshot_t[g_wshot_n++] = v;
                p = *end == ',' ? end + 1 : end;
            }
        }
        t = strstr(text, "wingstudio=");
        if (t && sscanf(t + 11, "%f", &g_wstudio_at) != 1) g_wstudio_at = -1.0f;
        race_test_soft_rerun(strstr(text, "softrerun") != 0);
        /* plpart_dir: 0 the push backward, 1 the given one, N > 1 the given one N times */
        g_auto.plpart_dir = n == 9 && g_auto.plpart_at[8] >= 2.0f ? (int)g_auto.plpart_at[8] : n >= 8;
    }
}

/* The test words of the catalogue and the menus: catalog, navtest, proftest, the career's, the multiplayer pages',
   the upgrades' and the championship's tests. */
static void autotest_read_menu_test_words(const char *text) {
    g_auto.catalog = strstr(text, "catalog") != 0;
    g_navtest = strstr(text, "navtest") ? 1 : strstr(text, "ctltest") ? 2 : strstr(text, "gartest") ? 3 : strstr(text, "rptest") ? 4 : 0;
    {
        /* "proftest=NAME": the profile pages' creation, list and deletion on a test profile (k_proftest). */
        const char *t = strstr(text, "proftest=");
        if (t) {
            int k = 0;
            t += 9;
            while (*t > ' ' && k < (int)sizeof(g_proftest_name) - 1) g_proftest_name[k++] = *t++;
            g_proftest_name[k] = 0;
            if (g_proftest_name[0]) g_navtest = 5;
        }
    }
    if (strstr(text, "careertest")) g_navtest = 6;
    if (strstr(text, "basictest")) g_navtest = 8;
    if (strstr(text, "mpcreatetest")) g_navtest = 10;
    /* "mprules" (with "mpcreatetest"): the rules page's server options stepped (mp_rules); "mpeditgrid=T": the host's
       Edit Grid page in the warm-up at its clock T (mp_editgrid_frame). */
    if (strstr(text, "mprules")) g_mp_rules = 1;
    {
        const char *t = strstr(text, "mpeditgrid=");
        if (t) g_mp_editgrid = (float)atof(t + 11);
    }
    if (strstr(text, "mpjointest")) g_navtest = 11;
    {
        /* "mpleavetrack=T" and "mpthenlist" (mpleavetrack_frame) */
        const char *t = strstr(text, "mpleavetrack=");
        g_mpleavetrack = t ? (float)atof(t + 13) : -1.0f;
        g_mpleave_gap = g_mpleavetrack;
        g_mpthenlist = strstr(text, "mpthenlist") != 0;
        t = strstr(text, "mpreturns=");
        g_mpreturns = t ? atoi(t + 10) : 0;
        if (t && strchr(t, ',') && strchr(t, ',') < t + 14) g_mpleave_gap = (float)atof(strchr(t, ',') + 1);
        if (g_mpreturns) g_mpleavetrack = -1.0f, g_mpthenlist = 1; /* (each leave G s after an arrival, the first too) */
        t = strstr(text, "mpownlist=");
        g_mpownlist = t ? (float)atof(t + 10) : -1.0f;
        g_mpu.on = strstr(text, "mpusedtest") != 0;
        {
            static const char *const word[2] = {"mpusedveh=", "mpusedfree="};
            int w;
            for (w = 0; w < 2; w++) {
                char *dst = w ? g_mpu.free : g_mpu.veh;
                size_t k = 0;
                const char *v = strstr(text, word[w]);
                if (v) {
                    for (v += strlen(word[w]); *v > ' ' && k + 1 < sizeof(g_mpu.veh); v++) dst[k++] = *v;
                }
                dst[k] = 0;
                test_word_name(dst);
            }
        }
        t = strstr(text, "mpusedhold=");
        g_mpu.hold = t ? (float)atof(t + 11) : 0.0f;
        if (strstr(text, "mpusedskip")) apps_mp_used_skip(1);
        g_mpboxtest = strstr(text, "mpboxtest") != 0;
    }
    if (strstr(text, "upbuytest")) {
        static const char *const word[4] = {"upbuyveh=", "upbuy=", "upbuy2=", "upbuy3="};
        int w;
        g_navtest = 9;
        for (w = 0; w < 4; w++) {
            const char *t = strstr(text, word[w]);
            char *dst = w ? g_upbuy_type[w - 1] : g_upbuy_veh;
            size_t cap = w ? sizeof(g_upbuy_type[0]) : sizeof(g_upbuy_veh), k = 0;
            dst[0] = 0;
            if (!t) continue;
            t += strlen(word[w]);
            while (*t > ' ' && (w == 0 || *t != ':') && k + 1 < cap) dst[k++] = *t++;
            dst[k] = 0;
            if (w && *t == ':') g_upbuy_level[w - 1] = atoi(t + 1);
        }
    }
    if (strstr(text, "champtest")) {
        const char *t = strstr(text, "season=");
        int k = 0;
        g_navtest = 7;
        if (t) {
            t += 7;
            while (*t > ' ' && k < (int)sizeof(g_champ_season) - 1) {
                g_champ_season[k++] = *t == '_' ? ' ' : *t;
                t++;
            }
        }
        g_champ_season[k] = 0;
    }
}

/* The test words of the menus' pictures and the catalogue's surveys: sessiontest, the zones, the pictures,
   coreasmod, presettest, the parts, carsurvey, soundsurvey, tracksurvey, upsurvey, feeltest, matsurvey and
   partsurvey. */
static void autotest_read_survey_words(const char *text) {
    g_sessiontest = strstr(text, "sessiontest") != 0;
    g_uizone = strstr(text, "uizone") != 0;
    intro_test(strstr(text, "introshots") != 0);
    loadbar_test(strstr(text, "loadshots") != 0);
    {
        /* "coreasmod" or "coreasmod=WORD" (only the core shaders whose name has WORD). */
        const char *c = strstr(text, "coreasmod");
        char word[48];
        size_t n = 0;
        if (c && c[9] == '=') {
            for (c += 10; *c && *c != ' ' && *c != '\r' && *c != '\n' && n + 1 < sizeof(word); c++) word[n++] = *c;
        }
        word[n] = 0;
        shaders_test_core_as_mod(c ? word : 0);
    }
    if (strstr(text, "presettest")) settings_display_preset_test(log_line);
    movie_test_words(text);
    lang_test_words(text, apps_root(), log_line);
    theme_test_words(text);
    if (strstr(text, "zonemenus")) settings_test_value("~Menus 4:3", 0.0f);
    g_parttest = strstr(text, "parttest") != 0;
    g_modcheck = strstr(text, "modcheck") != 0;
    {
        const char *t = strstr(text, "carsurvey");
        int k = 0;
        g_carsurvey = t != 0;
        if (t && t[9] == '=') {
            t += 10;
            while (*t > ' ' && k < (int)sizeof(g_carsurvey_only) - 1) g_carsurvey_only[k++] = *t++;
        }
        g_carsurvey_only[k] = 0;
    }
    {
        const char *t = strstr(text, "soundsurvey");
        int k = 0;
        g_soundsurvey = t != 0 ? 1 + (strstr(text, "soundall") != 0) : 0;
        if (t && t[11] == '=') {
            t += 12;
            while (*t > ' ' && k < (int)sizeof(g_soundsurvey_only) - 1) g_soundsurvey_only[k++] = *t++;
        }
        g_soundsurvey_only[k] = 0;
    }
    {
        const char *t = strstr(text, "tracksurvey");
        int k = 0;
        g_tracksurvey = t != 0;
        if (t && t[11] == '=') {
            t += 12;
            while (*t > ' ' && k < (int)sizeof(g_tracksurvey_only) - 1) g_tracksurvey_only[k++] = *t++;
        }
        g_tracksurvey_only[k] = 0;
    }
    {
        const char *t = strstr(text, "upsurvey");
        int k = 0;
        g_upsurvey = t != 0;
        if (t && t[8] == '=') {
            t += 9;
            while (*t > ' ' && k < (int)sizeof(g_upsurvey_only) - 1) g_upsurvey_only[k++] = *t++;
        }
        g_upsurvey_only[k] = 0;
    }
    /* "denttest": parttest with a line per model on what the deformation does with each instance (spin.c). */
    if (strstr(text, "denttest")) {
        g_parttest = 1;
        spin_dent_census(1);
    }
    g_feeltest = strstr(text, "feeltest") != 0 || g_parttest;
    {
        const char *t = strstr(text, "feeltest=");
        int k = 0;
        if (!t) t = strstr(text, "parttest=");
        if (t) {
            t += 9;
            while (*t > ' ' && k < (int)sizeof(g_feeltest_only) - 1) g_feeltest_only[k++] = *t++;
        }
        g_feeltest_only[k] = 0;
    }
    g_matsurvey = strstr(text, "matsurvey") != 0;
    g_partsurvey = strstr(text, "partsurvey") != 0;
    {
        const char *t = strstr(text, "partsurvey=");
        int k = 0;
        if (t) {
            t += 11;
            while (*t > ' ' && k < (int)sizeof(g_partsurvey_only) - 1) g_partsurvey_only[k++] = *t++;
        }
        g_partsurvey_only[k] = 0;
    }
    apps_material_survey_race(strstr(text, "matrace") != 0 || strstr(text, "matrain") != 0);
    apps_material_survey_rain(strstr(text, "matrainonly") ? 2 : strstr(text, "matrain") != 0);
    {
        const char *t = strstr(text, "matfrom=");
        apps_material_survey_from(t ? atoi(t + 8) : 0);
    }
    {
        const char *t = strstr(text, "matsurvey=");
        int k = 0;
        if (t) {
            t += 10;
            while (*t > ' ' && k < (int)sizeof(g_matsurvey_only) - 1) g_matsurvey_only[k++] = *t++;
        }
        g_matsurvey_only[k] = 0;
    }
}

/* The test words that drive: walldrive, geardrive, mppilot, ffbdrive, wallthrottle, pitdrive, conehit, the hubs,
   camfix, gearlog, the mirrors, leadlap, the HUD's and the replays' tests, and the simulation's workers. */
static void autotest_read_drive_test_words(const char *text) {
    g_walldrive = strstr(text, "walldrive") != 0;
    g_geardrive = strstr(text, "geardrive") != 0;
    {
        const char *t = strstr(text, "mppilot=");
        g_mppilot = t ? (float)atof(t + 8) : 0;
        g_mppitswap_t = strstr(text, "mppitswap=") ? (float)atof(strstr(text, "mppitswap=") + 10) : -1.0f;
        g_mppitswap_on = 0;
        g_mppilot_slot = 0;
        if (t && strchr(t, ',') && strchr(t, ',') < t + 16) g_mppilot_slot = atoi(strchr(t, ',') + 1);
        race_test_pilot_gap(strstr(text, "pilotgap=") ? (float)atof(strstr(text, "pilotgap=") + 9) : 0);
    }
    {
        const char *t = strstr(text, "ffbdrive=");
        g_ffbdrive = t ? (strncmp(t + 9, "park", 4) == 0 ? 1 : strncmp(t + 9, "corner", 6) == 0 ? 2 : 0) : 0;
    }
    {
        const char *t = strstr(text, "wallthrottle=");
        if (t) g_wallthrottle = (float)atof(t + 13);
    }
    {
        const char *t = strstr(text, "pitdrive=");
        if (t) sscanf(t + 9, "%f,%f,%f", &g_pitdrive_back, &g_pitdrive_side, &g_pitdrive_goal);
        g_pitdrive_stopgo = t && strstr(text, "pitstopgo");
        t = strstr(text, "fuelat=");
        if (t) sscanf(t + 7, "%f,%f", &g_fuelat_t, &g_fuelat_l);
        t = strstr(text, "lanefollow=");
        if (t) sscanf(t + 11, "%f,%f,%f", &g_lf_back, &g_lf_gap, &g_lf_entry);
        t = strstr(text, "putwp=");
        if (t) sscanf(t + 6, "%d,%f", &g_putwp, &g_putwp_t);
    }
    g_conehit = strstr(text, "conehit") != 0;
    g_partlog = strstr(text, "partlog") != 0;
    g_hublog = strstr(text, "hublog") != 0;
    g_hubwatch = strstr(text, "hubwatch") != 0;
    {
        const char *t = strstr(text, "camfix=");
        g_camfix = t ? atoi(t + 7) : -1;
        g_camfix_now = strstr(text, "camfixnow") != 0;
        t = strstr(text, "camseq=");
        g_camseq.n = g_camseq.done = 0;
        if (t) {
            float at;
            int v, used;
            t += 7;
            while (g_camseq.n < CAMSEQ_MAX && sscanf(t, "%f:%d%n", &at, &v, &used) == 2) {
                g_camseq.t[g_camseq.n] = at;
                g_camseq.v[g_camseq.n++] = v;
                t += used;
                if (*t != ',') break;
                t++;
            }
        }
        /* "perfspan=T0,T1,..." (perf_span_take) and "perfquit" (the program ends at the last span's end); "sunread=0"
           (track.h track_test_sun_read). */
        t = strstr(text, "perfspan=");
        g_pspan.n = 0;
        if (t) {
            float at;
            int used;
            t += 9;
            while (g_pspan.n < PSPAN_MAX && sscanf(t, "%f%n", &at, &used) == 1) {
                g_pspan.t[g_pspan.n++] = at;
                t += used;
                if (*t != ',') break;
                t++;
            }
            g_pspan.quit = strstr(text, "perfquit") != 0;
        }
        track_test_sun_read(strstr(text, "sunread=0") == 0);
    }
    g_gearlog = strstr(text, "gearlog") != 0;
    g_mirroradj = strstr(text, "mirroradj") != 0;
    {
        const char *t = strstr(text, "leadlap=");
        g_st_laps = t ? atoi(t + 8) : 0;
    }
    if (strstr(text, "noime")) textinput_port_keyboard(1);
    {
        const char *tf = strstr(text, "tooltipfont=");
        if (tf) sscanf(tf + 12, "%47s", g_tip_font);
    }
    g_hudtest = strstr(text, "hudtest") != 0;
    g_lcdtest = strstr(text, "lcdtest") != 0;
    g_replaytest = strstr(text, "replaytest") != 0;
    g_replayscan = strstr(text, "replayscan") != 0;
    g_replaycost = strstr(text, "replaycost") != 0;
    g_studiotest = strstr(text, "studiotest") != 0;
    /* The steps beside the drawing or not (simthread.h), their test lines, a fixed step count, no pad. */
    if (strstr(text, "serial")) g_par_mode = 0;
    if (strstr(text, "parallel")) g_par_mode = 1;
    {
        /* "workers=N": the steps' workers for the run (~Simulation Workers, stage E): 0 none, "workers=max" all the
           useful cores. */
        const char *t = strstr(text, "workers=");
        if (t) settings_test_value("~Simulation Workers", !strncmp(t + 8, "max", 3) ? -1.0f : (float)atoi(t + 8));
        /* "tyres=N": the player's tyres on the steps' workers (~Player Tyre Threads): 0 one thread, 1 two, -1 the faster
           as measured. */
        t = strstr(text, "tyres=");
        if (t) settings_test_value("~Player Tyre Threads", (float)atoi(t + 6));
        /* "texenc=N": the threads of Compressed Textures' encoding (~Texture Encode Workers): 0 the loading thread
           alone (with "updig", each encoded map's bytes are written to the log: the same whatever N). */
        t = strstr(text, "texenc=");
        if (t) settings_test_value("~Texture Encode Workers", (float)atoi(t + 7));
        /* "walks=N": the AI's braking walks ahead on the workers (~AI Walk Ahead): 0 none. */
        t = strstr(text, "walks=");
        if (t) settings_test_value("~AI Walk Ahead", (float)atoi(t + 6));
        /* "aiphysics=N": ~AI Player Physics for the run (docs/AI_PLAYER_PHYSICS.md): 1 the AI cars on the player's
           physics, 0 the game's. */
        t = strstr(text, "aiphysics=");
        if (t) settings_test_value("~AI Player Physics", (float)atoi(t + 10));
        /* "opponents=N": the AI cars of the run's race weekend (QUICK Opponents, set before the track loads), held to the
           series' Max Opponents and the field's capacity (ai_opponents_max: the game's 103, the console's ~Max
           Opponents) as the menus' count is. */
        t = strstr(text, "opponents=");
        g_auto.opponents = t ? atoi(t + 10) : -1;
        /* "session=N": the run starts N sessions into the weekend (1 the second: the qualifying with Practice 2 to 4 off),
           as the monitor's Next Session would take it there. */
        t = strstr(text, "session=");
        g_auto.session = t ? atoi(t + 8) : 0;
    }
}

/* The test words of the test day, the logs and the pictures: testday, simlog, soundlog, nopad, porttexts, the pad's
   log, clocktest, tomonitor, shotevery and the rain maps. */
static void autotest_read_log_words(const char *text) {
    {
        const char *t;
        g_auto.testday = strstr(text, "testday") != 0;
        g_testpriv = strstr(text, "testpriv") != 0;
        g_auto.autocal = strstr(text, "autocal") != 0;
        g_auto.kiosk = strstr(text, "kiosk") != 0;
        t = strstr(text, "kioskkey=");
        g_auto.kiosk_key = t ? (float)atof(t + 9) : 0;
        t = strstr(text, "chat=");
        g_auto.chat[0] = 0;
        g_auto.chat_at = 0;
        if (t) {
            size_t k = 0;
            for (t += 5; *t && *t != '@' && *t != ' ' && *t != '\r' && *t != '\n' && k + 1 < sizeof(g_auto.chat); t++)
                g_auto.chat[k++] = *t == '_' ? ' ' : *t == '~' ? '_' : *t;
            g_auto.chat[k] = 0;
            if (*t == '@') g_auto.chat_at = (float)atof(t + 1);
        }
    }
    {
        const char *t = strstr(text, "simlog");
        if (t) race_simlog(t[6] == '=' ? atoi(t + 7) : 60);
        t = strstr(text, "steps=");
        if (t) g_fixed_steps = atoi(t + 6);
        /* The cameras' real frame time with it: the frames' own N/60 s, as the cameras' manager takes them in the car. */
        race_test_camera_frame(g_fixed_steps > 0 ? (float)g_fixed_steps / 60.0f : 0.0f);
        sky_post_test_frame(g_fixed_steps > 0 ? (float)g_fixed_steps / 60.0f : 0.0f);
    }
    {
        /* "soundlog[=N]": the sounds of the car heard, a line every N updates (sound.c). */
        const char *t = strstr(text, "soundlog");
        if (t) sound_test_log(t[8] == '=' ? atoi(t + 9) : 30);
        /* "spotlog": a line for each phrase the spotter asks and each event it plays (spotter.c). */
        spotter_test_log(strstr(text, "spotlog") != 0);
        /* "soundrec=S": S seconds of the sound's output, from the first frame in the car, to soundrec.wav in the port's
           folder (the output itself stays at the test's volume). */
        t = strstr(text, "soundrec=");
        g_soundrec_s = t ? (float)atof(t + 9) : 0.0f;
        /* "rec=NAME,T0,T1" and "recquit" (port tool, the trailer's pictures; rec_frame). "campath=FILE" (the trailer's
           moving cameras, race_test_campath): the keys of FILE in the port's folder. "wsteps=C0,T:C,..." (the
           trailer's weather): the sessions' weather a block of steps (race_test_weather_steps). */
        t = strstr(text, "rec=");
        while (t && t != text && t[-1] > ' ') t = strstr(t + 4, "rec=");
        if (t) {
            const char *c = t + 4;
            size_t n = 0;
            while (c[n] > ' ' && c[n] != ',' && n + 1 < sizeof(g_rec_name)) n++;
            memcpy(g_rec_name, c, n);
            g_rec_name[n] = 0;
            g_rec_t0 = 0;
            g_rec_t1 = 1e9f;
            if (c[n] == ',') sscanf(c + n + 1, "%f,%f", &g_rec_t0, &g_rec_t1);
        }
        g_rec_quit = strstr(text, "recquit") != 0;
        t = strstr(text, "recchunk=");
        g_rec_chunk = t && atoi(t + 9) > 0 ? atoi(t + 9) : 300;
        t = strstr(text, "recstep=");
        g_rec_step = t && atoi(t + 8) > 0 ? atoi(t + 8) : 1;
        t = strstr(text, "campath=");
        if (t) {
            char name[96], path[PATH_CAP], line[PATH_CAP + 64];
            size_t n = 0;
            while (t[8 + n] > ' ' && n + 1 < sizeof(name)) {
                name[n] = t[8 + n];
                n++;
            }
            name[n] = 0;
            snprintf(path, sizeof(path), "%s/%s", plat_port_dir(), name);
            snprintf(line, sizeof(line), "campath: %d keys from %s", race_test_campath(path), path);
            log_line(line);
        }
        t = strstr(text, "wsteps=");
        if (t) race_test_weather_steps(t + 7);
        t = strstr(text, "watchcar=");
        race_test_watch(!t ? -1 : !strncmp(t + 9, "hub", 3) ? -2 : !strncmp(t + 9, "sc", 2) ? -3 : atoi(t + 9));
        race_test_carlog(strstr(text, "carlog") != 0);
        race_test_wheelgap(strstr(text, "wheelgap") != 0);
        /* "formwatch": the queue of the formation and of the caution watched, its passes and speeds (ai_formwatch.c). */
        ai_set_formwatch(strstr(text, "formwatch") ? log_line : 0);
    }
    g_nopad = strstr(text, "nopad") != 0;
    g_porttexts = strstr(text, "porttexts") != 0;
    g_probe.on = strstr(text, "mpdlprobe") != 0;
    drone_test(strstr(text, "dronefly") != 0, strstr(text, "dronelog") != 0);
    /* The multiplayer's test words (net.h): every socket of a test run on the loopback only. */
    net_test_read(text);
    net_loopback_only(1);
    netgate_loopback_only(1);
    {
        const char *t = strstr(text, "padlog");
        g_padlog = t ? (t[6] == '=' ? atoi(t + 7) : 30) : 0;
        if (t && g_padlog < 1) g_padlog = 1;
    }
    g_clocktest = strstr(text, "clocktest") != 0;
    {
        const char *t = strstr(text, "tomonitor=");
        g_auto.to_monitor_at = t ? (float)atof(t + 10) : 0;
        t = strstr(text, "redrive=");
        g_auto.redrive_at = t ? (float)atof(t + 8) : 0;
        t = strstr(text, "redrivereal=");
        g_auto.redrive_real = t ? (float)atof(t + 12) : 0;
        t = strstr(text, "crewescape=");
        g_auto.crew_escape = t ? (float)atof(t + 11) : 0;
        t = strstr(text, "crewdrive=");
        g_auto.crew_drive = t ? (float)atof(t + 10) : 0;
        t = strstr(text, "crewnext=");
        g_auto.crew_next = t ? (float)atof(t + 9) : 0;
        t = strstr(text, "nextat=");
        g_auto.next_at = t ? (float)atof(t + 7) : 0;
        t = strstr(text, "moncam=");
        g_auto.mon_cam = t ? atoi(t + 7) : -1;
        t = strstr(text, "escmenu=");
        g_auto.esc_at = 0;
        g_auto.esc_hold = 3.0f;
        g_auto.esc_choice = 0;
        if (t) sscanf(t + 8, "%f,%f,%d", &g_auto.esc_at, &g_auto.esc_hold, &g_auto.esc_choice);
        g_auto.mon_cam_at = 0;
    }
    {
        const char *t = strstr(text, "shotevery=");
        g_shot_every = t ? (float)atof(t + 10) : 0;
        t = strstr(text, "shotat=");
        g_shot_at_n = 0;
        if (t) {
            const char *p = t + 7;
            while (*p > ' ' && g_shot_at_n < SHOT_AT_MAX) {
                char *end;
                float v = (float)strtod(p, &end);
                if (end == p) break;
                g_shot_at[g_shot_at_n++] = v;
                p = *end == ',' ? end + 1 : end;
            }
        }
    }
    /* "rmapshow": the reflection mappers' maps over the HUD (track_rmap_show). */
    track_rmap_show(strstr(text, "rmapshow") != 0);
    /* "rmaptest": a test reflection mapper on a scene without one (track_rmap_test). */
    track_rmap_test(strstr(text, "rmaptest") != 0);
    /* "nopad": the force feedback reaches no device either (a wheel plugged in feels nothing of the test). */
    ffb_test_mute(g_nopad);
    /* The commands pressed by the test ("cmd=", "pausetest", "timeacc", "cmdtest"). */
    cmdt_read(text);
    /* The game's input codes, the controls page's wait and the force feedback ("padcodes", "capturetest", "ffblog"). */
    inputtest_words(text, log_line);
}

/* The test words of the limits and the checks: texmax, gputest, heaphog, the simulation's and the drawing's checks
   and logs, simslow, the rules, the formation and the director. */
static void autotest_read_check_words(const char *text) {
    {
        const char *t = strstr(text, "texmax=");
        if (t) settings_test_value("~Texture Max Size", (float)atoi(t + 7));
        t = strstr(text, "texcache=");
        if (t) settings_test_value("~Texture Cache", (float)atoi(t + 9));
        t = strstr(text, "texstop=");
        g_tc_stop = t ? atoi(t + 8) : 0;
        t = strstr(text, "texkill=");
        g_tc_kill = t ? atoi(t + 8) : 0;
        t = strstr(text, "texfree=");
        if (t) texcache_test_free((uint64_t)atoi(t + 8) << 20);
        t = strstr(text, "texverify");
        g_tc_verify = !t ? 0 : t[9] == '=' ? atoi(t + 10) : 1;
        if (strstr(text, "updig")) glview_upload_digest(1);
    }
    {
        /* "gputest=N": ~GPU Test for the run (track.c). */
        const char *t = strstr(text, "gputest=");
        if (t) settings_test_value("~GPU Test", (float)atoi(t + 8));
    }
    {
        /* "heaphog=N": N KiB of the newlib heap taken at start and kept, to see a load meet a full heap (the refusals
           of PORTING "The newlib heap, decoding and raising the textures"). */
        const char *t = strstr(text, "heaphog=");
        int kib = t ? atoi(t + 8) : 0;
        while (kib > 0) {
            int part = kib > 4096 ? 4096 : kib;
            void *hog = malloc((size_t)part * 1024u);
            if (!hog) break;
            memset(hog, 1, 64);
            kib -= part;
        }
        if (t) glview_mem_log("heaphog");
    }
    g_catch_off = strstr(text, "nocatchlimit") != 0;
    /* "statecheck": every car state the AI's tick uses in place is checked (physics.h, phys_state_use; the "prof ai:"
       line). */
    phys_state_check(strstr(text, "statecheck") != 0);
    race_test_showlog(strstr(text, "showlog") != 0);
    race_test_camlog(strstr(text, "camlog") != 0);
    ai_test_walkcheck(strstr(text, "walkcheck") != 0);
    ai_test_telem(strstr(text, "telem") != 0);
    /* "lanelog": the pit lane's entry of the AI cars and their contacts in the lane ("lane:" lines, ai.h). */
    ai_test_lanelog(strstr(text, "lanelog") != 0);
    /* "exitpush=D": a car waiting in its garage leaves it when a car coming down the lane is D m behind (ai.h). */
    {
        const char *t = strstr(text, "exitpush=");
        ai_test_exitpush(t ? (float)atof(t + 9) : 0.0f);
    }
    /* "drylog" (~Dry Line): the wetness each wheel of the first AI cars reads, once a second ("dry:" lines, ai.h). */
    ai_test_drylog(strstr(text, "drylog") != 0);
    race_test_drylog(strstr(text, "drylog") != 0);
    /* "aifuelat=T,L[,mates]": the AI cars' tanks set at T (ai.h; two cars of one stall). */
    ai_test_fuel_at(text);
    /* "mechlog": each change of an AI car's mechanical state with its cause ("mech:" lines, ai.h). */
    ai_test_mechlog(strstr(text, "mechlog") != 0);
    /* "nopieces" (tests, any machine): the track's batches drawn whole, as with the word of vita3k.txt (the captures of
       a run with and without the pieces, PORTING "Cockpit view, mirror, GPU…", point 5). */
    if (strstr(text, "nopieces")) glview_compat_add("nopieces");
    /* "glcheck" (the Vita's vitaGL backend): the GL error of each entry, charged to the entry before ("glcheck:" lines,
       PORTING "Triangle explosion in Vita3K", GL error 0x500). */
    if (strstr(text, "glcheck")) glview_compat_add("glcheck");
    /* "rtprobe" (emulator): a render target asked after each frame, to see when the emulator's renderer has an OpenGL
       error waiting (gfx_vitagl.c rt_probe; PORTING "Second loading of a track in Vita3K"). */
    if (strstr(text, "rtprobe")) glview_compat_add("rtprobe");
    {
        const char *slow = strstr(text, "simslow=");
        g_sim_slow_us = slow ? atoi(slow + 8) : 0;
        race_test_slow(g_sim_slow_us);
        slow = strstr(text, "drawslow=");
        g_draw_slow_us = slow ? atoi(slow + 9) : 0;
        slow = strstr(text, "swapslow=");
        g_swap_slow_us = slow ? atoi(slow + 9) : 0;
        g_swap_serial = strstr(text, "oldswap") != 0;
    }
    /* No full-course caution in a test unless "yellow" (one, forced 120 s in) or "cautions" (the steward calls
       them, as in a real race). */
    race_test_yellow(strstr(text, "cautions") ? 2 : strstr(text, "yellow") ? 1 : 0);
    /* "ruletest": the steward's rules run on the player's car in a race (race.c, "rules:" lines). */
    race_test_rules(strstr(text, "ruletest") != 0);
    {
        /* "sesmins=N": the practices, the qualifying and the warm-up last N minutes (a session's end within a short run). */
        const char *t = strstr(text, "sesmins=");
        race_test_session_minutes(t ? (float)atof(t + 8) : 0);
    }
    /* "form0", "form1", "form2", "form4": the start type forced (0 standing: a series with a rolling start driven
       from the grid, the pit crew's tests at its track) */
    if (strstr(text, "form0")) race_test_start(0);
    if (strstr(text, "form1")) race_test_start(1);
    {
        const char *t = strstr(text, "track=");
        if (t) {
            int k = 0;
            t += 6;
            while (*t > ' ' && k < (int)sizeof(g_auto.track) - 1) g_auto.track[k++] = *t++;
            g_auto.track[k] = 0;
            test_word_name(g_auto.track);
        }
    }
    if (strstr(text, "form2")) race_test_start(2);
    if (strstr(text, "form4")) race_test_start(4);
    /* "skipform": the formation's Space pressed 2 s into it (spec_formation 3.8), "skipform=S" S s into it; "recon": the
       race with reconnaissance laps, their pit exit open 30 s and closed 30 s (spec_formation 3.2); "recon=S": open S s
       and closed S s. */
    {
        const char *t = strstr(text, "skipform");
        race_test_skip_formation(!t ? -1.0f : t[8] == '=' ? (float)atof(t + 9) : 2.0f);
    }
    race_test_director(strstr(text, "director") != 0);
    if (strstr(text, "recon")) {
        const char *t = strstr(text, "recon=");
        float s = t ? (float)atof(t + 6) : 30.0f;
        if (!(s >= 30.0f)) s = 30.0f;
        settings_test_value("QUICK Reconnaissance", 1);
        settings_test_value("Recon Pit Open", s);
        settings_test_value("Recon Pit Closed", s);
    }
}

/* The test words of the content: the series (rfm=), the pit strategy, the vehicle (veh=), the sequences (seq=) and
   the pages (page=). */
static void autotest_read_content_words(const char *text) {
    {
        const char *t = strstr(text, "rfm=");
        if (t) {
            int k = 0;
            t += 4;
            while (*t > ' ' && k < (int)sizeof(g_auto.rfm) - 1) g_auto.rfm[k++] = *t++;
            g_auto.rfm[k] = 0;
            test_word_name(g_auto.rfm);
        }
    }
    {
        /* "pitstrat=" and "pitwindow=": the season plan's test lines (ai_test_season_plan). */
        const char *t = strstr(text, "pitstrat="), *w = strstr(text, "pitwindow=");
        char strat[256] = "";
        int k = 0;
        if (t) {
            t += 9;
            while (*t > ' ' && k < (int)sizeof(strat) - 1) strat[k++] = *t++;
            strat[k] = 0;
        }
        if (t || w) ai_test_season_plan(strat, w ? atoi(w + 10) : 0);
    }
    {
        const char *t = strstr(text, "veh=");
        if (t) {
            int k = 0;
            t += 4;
            while (*t > ' ' && k < (int)sizeof(g_auto.veh) - 1) g_auto.veh[k++] = *t++;
            g_auto.veh[k] = 0;
            test_word_name(g_auto.veh);
            str_copy(g_mpjoin_veh, sizeof(g_mpjoin_veh), g_auto.veh);
        }
        t = strstr(text, "vehs=");
        if (t) {
            int k = 0;
            t += 5;
            while (*t > ' ' && k < (int)sizeof(g_vehs) - 1) g_vehs[k++] = *t++;
            g_vehs[k] = 0;
        }
        t = strstr(text, "skin=");
        if (t) {
            int k = 0;
            t += 5;
            while (*t > ' ' && k < (int)sizeof(g_test_skin) - 1) g_test_skin[k++] = *t++;
            g_test_skin[k] = 0;
        }
        t = strstr(text, "vehstep=");
        if (t && atoi(t + 8) > 0) g_vehstep = atoi(t + 8);
    }
    {
        const char *t = strstr(text, "seq=");
        g_seq.n = 0;
        if (t && (t == text || t[-1] <= ' ')) {
            t += 4;
            while (*t > ' ' && g_seq.n < (int)(sizeof(g_seq.items) / sizeof(g_seq.items[0]))) {
                int k = 0;
                while (*t > ' ' && *t != ',' && k < (int)sizeof(g_seq.items[0]) - 1) g_seq.items[g_seq.n][k++] = *t++;
                g_seq.items[g_seq.n][k] = 0;
                while (*t > ' ' && *t != ',') t++;
                if (*t == ',') t++;
                if (k) g_seq.n++;
            }
        }
        t = strstr(text, "seqsecs=");
        g_seq.secs = t ? atoi(t + 8) : 25;
        t = strstr(text, "seqmenu=");
        g_seq.hold = t ? atoi(t + 8) : 0;
        if (g_seq.hold < 0) g_seq.hold = 0;
        g_seq.quit = strstr(text, "seqquit") != 0;
        g_seq.seed_load = strstr(text, "seedload") != 0;
        t = strstr(text, "seed=");
        g_seq.seed = t ? (unsigned)strtoul(t + 5, 0, 10) : 1u;
    }
    {
        const char *t = strstr(text, "page=");
        if (t) {
            int k = 0;
            t += 5;
            while (*t > ' ' && k < (int)sizeof(g_auto.page) - 1) g_auto.page[k++] = *t++;
            g_auto.page[k] = 0;
        }
    }
}

/* The test words of the weather (weather= and its companions). */
static void autotest_read_weather_words(const char *text) {
    {
        const char *t = strstr(text, "weather=");
        if (t) race_test_weather(atoi(t + 8));
        /* "wseed=N" (port tool): the sessions' weather seed fixed (the same Variable weather and sky at each run); N
           decimal or 0x hexadecimal. "timescale=N": RaceTimeScale N (the weather's and the sun's time N times faster in
           a race, TimeScaledWeather). "wcond=C": the conditions of the weathers 0..3 (a rain's strength, pictures). */
        t = strstr(text, "wseed=");
        if (t) race_test_weather_seed((unsigned)strtoul(t + 6, 0, 0));
        t = strstr(text, "wcond=");
        if (t) race_test_weather_cond((float)atof(t + 6));
        /* "watermap=H[,X,Z,R]" (port tool, ~Standing Water): the water map's picture at the track's load, the runoff of
           the rain h, the whole map or the square of half side R m about (X, Z) (track.h track_test_watermap). */
        t = strstr(text, "watermap=");
        if (t) {
            float v[4] = {0.8f, 0, 0, 0};
            int got = sscanf(t + 9, "%f,%f,%f,%f", &v[0], &v[1], &v[2], &v[3]);
            if (got < 4) v[3] = 0;
            track_test_watermap(v[0], v[1], v[2], v[3]);
        }
        /* "drymap=T1,T2,...[@X,Z,R]" (port tool, ~Dry Line): the surface's wetness from above at those times of the
           session's clock, the whole map or the square of half side R m about (X, Z) (race.h race_test_drymap_times). */
        t = strstr(text, "drymap=");
        if (t) {
            const char *at = strchr(t, '@');
            float v[3] = {0, 0, 0};
            if (at && sscanf(at + 1, "%f,%f,%f", &v[0], &v[1], &v[2]) == 3) track_test_drymap(v[0], v[1], v[2]);
            race_test_drymap_times(t + 7);
        }
        t = strstr(text, "timescale=");
        if (t) settings_test_value("RaceTimeScale", (float)atof(t + 10));
        /* "raintyre" (port tool, PORTING "AI: rain tyres at a stop (the port's choice ~AI Weather Tyre Stops)"): every
           TBC without the game's Wet Compound gets one (phys_test_rain_tyre), so that a series of the installation can
           show the AI's rain tyres. */
        if (strstr(text, "raintyre")) phys_test_rain_tyre(1);
        /* "skylayers=M" (port tool, the dynamic sky's pictures layer by layer, sky.h sky_test_layers): bit 1 SKYBOXI's
           own meshes left out, 2 the middle layer, 4 the high layer, 8 the low layer (the volume). */
        t = strstr(text, "skylayers=");
        if (t) {
            int m = atoi(t + 10);
            sky_test_layers(m);
            track_test_sky_layers(m);
        }
        /* "skylayer=MC,MK,HC,HS" (port tool): the middle layer's coverage and kind, the high layer's coverage and
           streaks forced (-1: the regime's; sky.h sky_test_layer_values). */
        t = strstr(text, "skylayer=");
        if (t) {
            float v[4] = {-1.0f, -1.0f, -1.0f, -1.0f};
            if (sscanf(t + 9, "%f,%f,%f,%f", &v[0], &v[1], &v[2], &v[3]) >= 1) sky_test_layer_values(v);
        }
        /* "skytest=C,K,S,A" (port tool, the dynamic sky, sky.h): the clouds' coverage C and kind K forced (-1: the
           weather's), a lightning every S seconds (0 none; < 0 a bolt held on, -S s of thunder away toward azimuth A). */
        t = strstr(text, "skytest=");
        if (t) {
            float c = -1.0f, k = -1.0f, s = 0, az = 0;
            const char *f = strstr(text, "skyfrom=");
            if (sscanf(t + 8, "%f,%f,%f,%f", &c, &k, &s, &az) >= 1) {
                /* "skyfrom=T" (the trailer's storm): the lightning of skytest only from the session's clock T on. */
                g_sky_from = f ? (float)atof(f + 8) : 0;
                g_sky_args[0] = c, g_sky_args[1] = k, g_sky_args[2] = s, g_sky_args[3] = az;
                sky_test(c, k, g_sky_from > 0 ? 0 : s, az);
            }
        }
        /* "look=P,H" (port tool): every view raised by P degrees and turned by H (the sky's pictures). */
        t = strstr(text, "look=");
        if (t && (t == text || t[-1] <= ' ')) {
            float pl = 0, hl = 0;
            if (sscanf(t + 5, "%f,%f", &pl, &hl) >= 1) race_test_look(pl, hl);
        }
        /* "viewat=EX,EY,EZ,TX,TY,TZ" (port tool, the soft pieces' pictures): the view's eye and target in the watched car's
           space, held. */
        /* "viewworld=EX,EY,EZ,TX,TY,TZ" (port tool, ~Standing Water's and ~Rain Shelter's pictures): the view's eye and
           target in the world, held. */
        t = strstr(text, "viewworld=");
        if (t) {
            float v[6];
            if (sscanf(t + 10, "%f,%f,%f,%f,%f,%f", v, v + 1, v + 2, v + 3, v + 4, v + 5) == 6) race_test_view_world(v);
        }
        t = strstr(text, "viewat=");
        if (t) {
            float v[6];
            if (sscanf(t + 7, "%f,%f,%f,%f,%f,%f", v, v + 1, v + 2, v + 3, v + 4, v + 5) == 6) race_test_view(v);
        }
        /* "carsolo" (port tool, the site's pictures of a car, race_test_car_solo): the watched car drawn alone over black
           and white in turn; with campath= (a car's key, a long lens) and rec= the pictures, tools/matte_pair.py their
           cut-out. */
        if (strstr(text, "carsolo")) {
            race_test_car_solo(1);
            log_line("carsolo: the main view draws the cars alone, over black and white in turn (a test)");
        }
        /* "starttime=M" (port tool, PORTING "Headlights (the game's rule)"): every session starts at M minutes after
           midnight, as the PLR's <Session>StartingTime keys would say (night tests of the headlights). */
        t = strstr(text, "starttime=");
        if (t) {
            static const char *const keys[4] = {"Practice1StartingTime", "QualifyingStartingTime", "WarmupStartingTime",
                                                "RaceStartingTime"};
            int k;
            for (k = 0; k < 4; k++) settings_test_value(keys[k], (float)atoi(t + 10));
        }
    }
}

/* The test words of the session's options: laps, detail, hatdump, opt=, the ground planes, the shadows and the
   effects. */
static void autotest_read_option_words(const char *text) {
    {
        const char *t = strstr(text, "laps=");
        g_auto.laps = t ? atoi(t + 5) : 0;
    }
    {
        /* detail=F: Auto Detail Framerate's factor held at F (a short view distance, to check the sky stays whole). */
        const char *t = strstr(text, "detail=");
        if (t) track_test_detail((float)atof(t + 7));
    }
    track_test_hat_dump(strstr(text, "hatdump") != 0);
    {
        /* "opt=Name_Of_Choice=V" (port tool, repeatable): the port's choice ~Name Of Choice at V for this run ('_' for a
           space), without writing rfvita_options.ini or rfpc.ini: the console's trials of a choice in the emulator (the
           beams as light, the lit instruments, the light sky). */
        const char *t;
        for (t = strstr(text, "opt="); t; t = strstr(t + 4, "opt=")) {
            char key[64], line[128];
            const char *p = t + 4, *eq;
            int k = 0;
            if (t != text && t[-1] > ' ') continue;
            eq = p;
            while (*eq > ' ' && *eq != '=') eq++;
            if (*eq != '=' || eq == p) continue;
            if (*p != '~') key[k++] = '~';
            while (p < eq && k < (int)sizeof(key) - 1) {
                key[k++] = *p == '_' ? ' ' : *p;
                p++;
            }
            key[k] = 0;
            settings_test_value(key, (float)atof(eq + 1));
            snprintf(line, sizeof(line), "opt: %s = %g for this run", key, atof(eq + 1));
            log_line(line);
        }
    }
    {
        /* groundplanes=N: ~Ground Planes for this run (1: the scene's triangles as planes, to compare with the game's
           ground; PORTING "Curved ground (the game's rule)"), without writing the options. */
        const char *t = strstr(text, "groundplanes=");
        if (t) settings_test_value("~Ground Planes", (float)atoi(t + 13));
    }
    {
        /* The shadows (PORTING "Shadows (the game's rule)"): "shadows=N", "shadowblur=N", "shadowcache=N" play with the
           PLR's Shadows, Shadow Blur and Shadow Cache N, "shadowdebug=N" with ~Shadow Debug N, "maxshadows=N",
           "shadowmapmax=N", "noshadowcars=N" and "shadowpool=N" with the port's choices ~Max Shadows, ~Shadow Map Max
           Size, ~No Shadows On Cars and ~Shadow Maps Each Frame N, without writing the profile or the options. */
        static const char *const words[8] = {"shadows=", "shadowblur=", "shadowcache=", "shadowdebug=", "maxshadows=", "shadowmapmax=",
                                             "noshadowcars=", "shadowpool="};
        static const char *const keys[8] = {"Shadows", "Shadow Blur", "Shadow Cache", "~Shadow Debug", "~Max Shadows", "~Shadow Map Max Size",
                                            "~No Shadows On Cars", "~Shadow Maps Each Frame"};
        int k;
        for (k = 0; k < 8; k++) {
            const char *t;
            /* A whole word ("shadows=" is also the end of "maxshadows="). */
            for (t = strstr(text, words[k]); t && !(t == text || t[-1] == ' ' || t[-1] == '\n'); t = strstr(t + 1, words[k])) {
            }
            if (t) settings_test_value(keys[k], (float)atoi(t + strlen(words[k])));
        }
    }
    {
        /* The effects (PORTING "Special effects"): "fx=N" plays with Special FX N without writing the profile;
           "fxlazy=0" probes every wheel at every frame for its skids (the game's way); "fxdrive" drives the player's car
           by a script (launch, braking with a downshift at high revs, a slide) to show backfires, skids and smoke. */
        const char *t = strstr(text, "fx=");
        if (t && (t == text || t[-1] == ' ' || t[-1] == '\n')) settings_test_value("Special FX", (float)atoi(t + 3));
        if (strstr(text, "fxlazy=0")) settings_test_value("~FX Lazy Skid Probe", 0);
        g_fxdrive = strstr(text, "fxdrive") != 0;
        {
            const char *ld = strstr(text, "limitdrive=");
            g_limitdrive = ld ? atoi(ld + 11) : 0;
            g_limitdrive_slot = ld && strchr(ld, ',') && strchr(ld, ',') < ld + 16 ? atoi(strchr(ld, ',') + 1) : 0;
        }
        /* The script has no clutch pedal: the auto clutch for this run (the profile keeps its own). */
        if (g_fxdrive || g_walldrive || g_geardrive || g_ffbdrive || g_pitdrive_back >= 0 || g_lf_back >= 0 || g_limitdrive > 0 || g_mppilot > 0)
            settings_test_value("Auto Clutch", 1);
        /* limitdrive: the throttle control aid at its highest for the run (no wheelspin at the launch on cold tyres; it lets
           go once the wheels grip, before the limiter's speed). */
        if (g_limitdrive > 0 || g_geardrive || g_mppilot > 0) settings_test_value("Throttle Control", 3);
        /* The replay's test needs a recording: Record Replays for this run (the profile keeps its own); "recreplays"
           (port tool, the animated crew's stop with the monitor's instant replay between: "A stop that ends early") the
           same. */
        if (g_replaytest || g_srp_at >= 0.0f || g_wshot_n || strstr(text, "recreplays")) settings_test_value("Record Replays", 1);
    }
}

void autotest_read(void) {
    char text[2048];
    int fd, n = 0;
    port_dir_path(text, sizeof(text), "autotest.txt");
    fd = plat_open(text, PLAT_O_READ);
    if (fd >= 0) {
        n = plat_read(fd, text, sizeof(text) - 1);
        plat_close(fd);
        if (n < 0) n = 0;
    }
    /* +cartool, +wipertool: their words before the file's (the first of a word is the one read) */
    n = cartool_words(text, sizeof(text), n);
    if (fd < 0 && !n) return;
    text[n] = 0;
    g_auto.on = 1;
    autotest_read_session_words(text);
    autotest_read_pit_crew_ai_words(text);
    autotest_read_menu_test_words(text);
    autotest_read_survey_words(text);
    autotest_read_drive_test_words(text);
    autotest_read_log_words(text);
    autotest_read_check_words(text);
    autotest_read_content_words(text);
    autotest_read_weather_words(text);
    autotest_read_option_words(text);
}

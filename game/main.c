/* SPDX-License-Identifier: MPL-2.0 */
/* Copyright (c) 2026 retromodding90 and the Open-rFactor contributors */
/* The program's start and its frame: main() starts the machine, the files, the menus and the sound, then runs the
   frames (the dedicated server's turn, the multiplayer, the pad, the driving or the menus, the drawing) until the
   player leaves; and the log. The rest of the program's frame is in the main_*.c files (main_internal.h). */

#include "ai.h"
#include "ai_plugin.h"

#include "apps.h"
#include "cartool.h"
#include "cockpit.h"
#include "common.h"
#include "content.h"
#include "controls.h"
#include "crew.h"
#include "dedicated.h"
#include "display.h"
#include "ffb.h"
#include "fsutil.h"
#include "gamerand.h"
#include "garage.h"
#include "glview.h"
#include "hud.h"
#include "inputtest.h"
#include "intro.h"
#include "kiosk.h"
#include "lang.h"
#include "main_internal.h"
#include "mas.h"
#include "menu.h"
#include "modfs.h"
#include "modplace.h"
#include "movie.h"
#include "nav.h"
#include "net.h"
#include "netdl.h"
#include "physics.h"
#include "plat.h"
#include "port.h"
#include "porttext.h"
#include "project.h"
#include "race.h"
#include "replay.h"
#include "rfm.h"
#include "settings.h"
#include "shaders.h"
#include "simthread.h"
#include "sky.h"
#include "sound.h"
#include "spin.h"
#include "steering.h"
#include "stepin.h"
#include "studio.h"
#include "texcache.h"
#include "textinput.h"
#include "theme.h"
#include "trace.h"
#include "track.h"
#include "ui.h"
#include "uikeys.h"
#include "vidstats.h"

#include <math.h>

/* The session's archives (protocol 21): the server's, read first while the session lasts, with the archives a download
   added (mounted, the lists read again once). */
/* The servers' copies (srvcopy.h; docs/MULTIPLAYER.md, "The servers' copies cleaned"): cleaned at the start and once
   back at the menus after an online session (g_srvcopy_due: a session was on since the last cleaning). */
static int g_srvcopy_due;

static int g_cb_click;
static int g_ready_held; /* the press on the start's READY button still held (menus_boxes) */

static int g_st_tap;      /* its press, given to the menu's frame */

/* The newlib heap's refusals in log.txt (common.c mem_set_log): a request its caller handles (the first 48 only), the
   emergency reserve given back, a request that stops the program. The reserve's size is the port's choice
   PORT_HEAP_RESERVE (port.h). */
#define MEM_RESERVE ((size_t)port_fixed(PORT_HEAP_RESERVE))

static const ThemeHost k_theme_host = {th_widget, th_capture,  th_press,  th_list_select, th_branch,   th_tab,
                                       th_back,   th_code,     th_open,   th_exit,        th_key_target, th_status,
                                       th_clear_status, th_download, th_download_answer, th_camera, th_car_turn, th_sound,
                                       th_page_tab};

static int g_log = -1;
const Menu *g_menu;

/* Each line opens, appends and closes the file, so the log survives a crash
   and is readable while the game runs (Vita3K only flushes on close). */
/* Port tool: the lines of the 5 s block of measures ("perf:", "prof ...") are kept (log_hold) and written together by
   one open and one close (log_release), beside the steps of the next driving frame. Measured on the console: each line
   opened, appended and closed the file, and the ten lines of a block cost 0.4 to 0.5 s in one frame every 5 s ("longest
   frame"), that the simulation then caught up. Any other line is written at once, after the lines kept. */
static char *g_log_kept;
static size_t g_log_kept_len, g_log_kept_cap;
static int g_log_holding;

/* A file of the port's folder (plat_port_dir: ux0:data/rfvita on the Vita). */

void log_line(const char *text) {
    char path[PATH_CAP];
    int fd;
    int flags = PLAT_O_WRITE | PLAT_O_CREATE | PLAT_O_APPEND;
    plat_log_echo(text);
    if (g_log_holding) {
        size_t n = strlen(text);
        if (g_log_kept_len + n + 2 > g_log_kept_cap) {
            size_t cap = (g_log_kept_cap ? g_log_kept_cap * 2 : 16384) + n + 2;
            char *p = realloc(g_log_kept, cap);
            if (p) {
                g_log_kept = p;
                g_log_kept_cap = cap;
            }
        }
        if (g_log_kept_len + n + 2 <= g_log_kept_cap) {
            memcpy(g_log_kept + g_log_kept_len, text, n);
            g_log_kept_len += n;
            g_log_kept[g_log_kept_len++] = '\n';
            return;
        }
    }
    if (g_log_kept_len) log_release();
    if (g_log < 0) {
        plat_port_dir_make();
        /* Port tool: the logs of the three runs before this one stay (log_1.txt the last, log_3.txt the oldest), and
           the shaders' log with them, under the same numbers: a run that went wrong is still there after the next. */
        port_dir_path(path, sizeof(path), "log.txt");
        fs_rotate(path, 3);
        port_dir_path(path, sizeof(path), "shaders.txt");
        fs_rotate(path, 3);
        flags = PLAT_O_WRITE | PLAT_O_CREATE | PLAT_O_TRUNC;
        g_log = 1;
    }
    port_dir_path(path, sizeof(path), "log.txt");
    fd = plat_open(path, flags);
    if (fd >= 0) {
        plat_write(fd, text, strlen(text));
        plat_write(fd, "\n", 1);
        plat_close(fd);
    }
}

void log_hold(void) {
    g_log_holding = 1;
}

void log_release(void) {
    char path[PATH_CAP];
    int fd;
    g_log_holding = 0;
    if (!g_log_kept_len) return;
    if (g_log < 0) {
        g_log_kept_len = 0;
        return;
    }
    port_dir_path(path, sizeof(path), "log.txt");
    fd = plat_open(path, PLAT_O_WRITE | PLAT_O_CREATE | PLAT_O_APPEND);
    if (fd >= 0) {
        plat_write(fd, g_log_kept, g_log_kept_len);
        plat_close(fd);
    }
    g_log_kept_len = 0;
}

/* The start's steps (a port tool): each said in the log as it begins, with the program's clock and how long the step
   before took, and given to the machine's watch (plat_watch_step: a step that lasts is said again with where the main
   thread is, a crash names it), so that a start stopped before its first picture, its window still black, names its
   step (docs/PORTING_PC.md, "The crash report and the start's watch"). 0: the start is over, its first frame drawn. */
static void start_step(const char *what) {
    static uint64_t before_at;
    static char before[96];
    uint64_t now = thread_now_us();
    char line[256];
    if (!what) {
        snprintf(line, sizeof(line), "start: the first frame drawn at %.2f s (%s: %.1f ms)", (double)now * 1.0e-6, before,
                 (double)(now - before_at) / 1000.0);
    } else if (before[0]) {
        snprintf(line, sizeof(line), "start: %s, at %.2f s (%s: %.1f ms)", what, (double)now * 1.0e-6, before,
                 (double)(now - before_at) / 1000.0);
    } else {
        snprintf(line, sizeof(line), "start: %s, at %.2f s", what, (double)now * 1.0e-6);
    }
    log_line(line);
    str_copy(before, sizeof(before), what ? what : "");
    before_at = now;
    plat_watch_step(what);
}

/* The main loop's turns: the second one begins once a whole frame was drawn, which ends the start's steps. */
static void start_first_frame_mark(void) {
    static int turns;
    if (++turns == 2) start_step(0);
}

static void log_pair(const char *fmt, int a, int b) {
    char buf[128];
    snprintf(buf, sizeof(buf), fmt, a, b);
    log_line(buf);
}

/* What the program keeps from its start to its end: the menus' file and its pictures, the navigation, the game folder,
   the menus' cursor and what the pad, the touch screen and the mouse did at the frame before. */
typedef struct ProgramState {
    Menu menu;
    MasLibrary library;
    Nav nav;
    char root[PATH_CAP];
    char osc_path[PATH_CAP];
    int branch;
    int running;
    int session_was;
    int cursor_x, cursor_y;
    unsigned prev_buttons;
    /* After a wait of the controls page: the pad's buttons and sticks it saw stay out of the menus until let go (the
       port's pad navigation never acts on what the game's capture takes). */
    unsigned capture_hold;
    int capture_sticks;
    int prev_touch;
    unsigned prev_ptr; /* the game mouse's buttons at the frame before (~Touch Gestures off) */
    int repeat;
    int scroll_accum;
    int pad_points; /* a PC's gamepad points in the menus (display_pad_pointer) */
    const Gizmo *drag;
    int drag_w, drag_h;
    char status[96];
    char spin_logged[96];
} ProgramState;

/* One frame's input: the pad, the page shown, what was pressed, how the pointer acts. */
typedef struct FrameInput {
    PlatPad pad;
    Layer *layer;
    Page *page;
    unsigned pressed;
    unsigned keys;
    unsigned ptr_buttons;
    const Gizmo *ptr_held;
    int touching;
    int cross;
    int nt_tap;
    int typing;
    int wheel;
    int gestures;
    int capturing;
    int ticks;
    int pad_led; /* the pad already pointed at the frame before */
} FrameInput;

/* The machine's start: the system's settings, the log's first lines, the dedicated server (started first, as rFactor
   Dedicated.exe reads its words at its start) and the heap's emergency reserve. */
static void machine_start(void) {
    /* The system's settings first (plat.h: on the Vita the large-block space, the heap's trimming off, the clocks, the
       pad and the touch screen). */
    plat_start();
    log_line("rfvita start");
    /* The project's mention (game/project.h; NOTICE's rule on the name), and a modified version's own name first. */
    {
        char mention[384];
        snprintf(mention, sizeof(mention), "%s%s%s, %s (%s)", PROJECT_MODIFIED, PROJECT_MODIFIED[0] ? ", modified from " : "",
                 PROJECT_MENTION, PROJECT_URL, PROJECT_LICENCE);
        log_line(mention);
    }
    /* Step 5: the dedicated server (dedicated.h), started first as rFactor Dedicated.exe reads its words at its start:
       dedicated.exe is a server from its first line (spec_multijoueur 7.4), on its own profile; rfpc.exe given +dedicated
       says that the dedicated server is dedicated.exe, and ends. */
    {
        static const DedHost k_ded_host = {log_line, leave_session, ded_test_step, net_profile_dir};
        if (ded_start(&k_ded_host) < 0) plat_exit();
    }
    mem_set_log(mem_note);
    mem_reserve(MEM_RESERVE);
}

/* The game folder: the first of the platform's roots that holds UIData/UI.OSC (its path kept for the menus' file). */
static void game_root_find(ProgramState *state) {
    int i;
    for (i = 0; plat_game_root(i) && !state->root[0]; i++) {
        char test[PATH_CAP];
        snprintf(test, sizeof(test), "%s/UIData", plat_game_root(i));
        if (find_ci(test, "UI.OSC", state->osc_path, sizeof(state->osc_path))) {
            str_copy(state->root, sizeof(state->root), plat_game_root(i));
        }
    }
}

/* One of the port's own folders of Mods (sub: Showrooms, a category) made when it is missing, said in the log. */
static void mods_folder_make(const char *root, const char *sub, const char *what) {
    char dir[PATH_CAP], line[PATH_CAP + 160];
    PlatStat st;
    int ok;
    snprintf(dir, sizeof(dir), "%s/Mods/%s", root, sub);
    if (plat_stat(dir, &st) == 0) return;
    snprintf(dir, sizeof(dir), "%s/Mods", root);
    plat_mkdir(dir);
    snprintf(dir, sizeof(dir), "%s/Mods/%s", root, sub);
    ok = plat_mkdir(dir) == 0;
    snprintf(line, sizeof(line), "mods: %s %s (%s)", dir, ok ? "made" : "could not be made", what);
    log_line(line);
}

/* The mod archives and folders of the game's Mods folder, mounted before any file of the game is read (modfs.h). */
static void mods_start(const char *root) {
    /* The mod archives of the game's Mods folder (port choice ~Mod Archives, modfs.h), mounted before any file of the
       game is read: read at the start, the machine's value or rfpc.ini's line (no profile is loaded yet). Before them,
       Mods folder only (port.h, no key): the mods installed loose outside Mods left out (the game's own content
       stays). */
    if (root[0]) modfs_only_mods(root, port_on(PORT_MODS_FOLDER_ONLY), log_line);
    /* The folders of Mods read as mods offline only (~Mod Folders, modfs.h modfs_set_folders): the dedicated server
       reads the archives alone, the player's game takes them away in the multiplayer (mods_online). */
    modfs_set_folders(!port_on(PORT_MOD_FOLDERS) ? -1 : ded_on() ? 0 : 1);
    /* The showrooms' folder, Mods/Showrooms (modfs.h modfs_showroom), and the categories, Mods/Series and
       Mods/Locations (modplace.h), made where the port writes in the game's folder: an Open-rFactor copy, the Vita's
       folder (plat_own_root is the game's folder itself); never in the player's own installation. */
    if (root[0] && strcmp(plat_own_root(root), root) == 0) {
        mods_folder_make(root, "Showrooms", "the showrooms' folder: a pack there is a showroom, ~Showroom picks it");
        mods_folder_make(root, MOD_SERIES, "a category: the mods that bring a series or cars");
        mods_folder_make(root, MOD_LOCATIONS, "a category: the mods that bring tracks only");
    }
    /* The servers' copies no longer needed deleted before the archives are mounted (the game's, never the dedicated
       server's: it downloads none). */
    if (root[0] && !ded_on()) srvcopy_menus(root);
    if (root[0]) modfs_mount(root, (int)port_value(PORT_MOD_ARCHIVES), plat_mods_disabled(), log_line);
    modfs_set_menus(port_on(PORT_MOD_MENUS));
    if (root[0] && modfs_count() > 0) {
        /* The archive of the profile's series read first (modfs.h modfs_select), before the menus, the shaders and the
           catalogue read their files; the game's open_mod chooses again at each series. */
        char rfm[PATH_CAP];
        apps_start_series(root, rfm, sizeof(rfm));
        modfs_select(rfm, log_line, 0);
    }
}

/* The display: its keys, the game's trace, the renderer opened, the frame counter. 0: the renderer could not be
   opened (the program ends). */
static int display_open(const char *root) {
    display_load(root[0] ? root : 0, log_line);
    /* The game's trace (trace.h): its words read once the game folder and its Config.ini are known, as WinMain reads
       them after Config.ini. */
    trace_init(root[0] ? root : plat_game_root(0), plat_command_line());
    if (trace_level() > 0) log_pair("trace: level %d, <LogDir>trace.txt (tracedyn.txt from 3; %d)", trace_level(), trace_level() >= 3);
    TRACE(2, "Entered main()");
    glview_set_log(log_line);
    TRACE(2, "Entered glview_init()");
    if (!glview_init()) {
        log_line("vitaGL init failed");
        TRACE(1, "the display could not be opened");
        plat_exit();
        return 0;
    }
    /* The game's frame counter and its gauge of texture memory: the memory the GPU gives at the start (vidstats.h). */
    vidstats_init();
    log_line(glview_target_report());
    glview_mem_log("start");
    return 1;
}

/* The language dictionary, then the menus' file UIData/UI.OSC (the series' own, when it names another, read once
   the catalogue made it current: apps_menus_read, menus_reload). 0: not found (the program ends). */
static int menus_read(ProgramState *state) {
    uint8_t *osc_data = 0;
    size_t osc_size = 0;
    /* The language dictionary before the interface reads its OSC (spec_langue 1.2). */
    TRACE(2, "Entered lang_load()");
    if (state->root[0]) lang_load(state->root, log_line);
    TRACE(2, "Entered menu_load()");
    if (!state->root[0] || !read_file(state->osc_path, &osc_data, &osc_size) || !menu_load(&state->menu,
            (char *)osc_data)) {
        log_line("UI.OSC not found");
        TRACE(1, "UIData/UI.OSC not found");
        char where[128];
        snprintf(where, sizeof(where), "Copy UIData to %s/UIData", plat_game_root(0));
        show_message("rFactor's UIData not found", where);
        glview_shutdown();
        plat_exit();
        return 0;
    }
    free(osc_data);
    apps_menus_read(state->osc_path);
    log_pair("layers %d attrs %d", state->menu.layer_count, state->menu.attribute_count);
    log_pair("fonts %d", state->menu.font_count, 0);
    return 1;
}

/* The menus' archives of pictures and fonts (the OSC's Source_MAS) and the interface that draws from them. Each
   archive is looked for in the menus' file's folder (OptionsDir: a series' own menus, GTPC's UIData\PTC), then in
   UIData. */
static void menus_library(ProgramState *state) {
    char menus_dir[PATH_CAP], ui_dir[PATH_CAP];
    int i;
    parent_of(state->osc_path, menus_dir, sizeof(menus_dir));
    snprintf(ui_dir, sizeof(ui_dir), "%s/UIData", state->root);
    /* (the dedicated program draws no menu: their archives of pictures and fonts are not read) */
    for (i = 0; !ded_on() && i < state->menu.source_count; i++) {
        const char *mas = state->menu.source_mas[i];
        char path[PATH_CAP];
        uint8_t *data = 0;
        size_t size = 0;
        int found = find_ci(menus_dir, mas, path, sizeof(path)) || find_ci(ui_dir, mas, path, sizeof(path));
        if (!found || !read_file(path, &data, &size) || !mas_load(&state->library, data, size)) {
            log_line(state->menu.source_mas[i]);
            free(data);
        }
    }
    log_pair("archives %d files %d", state->library.archives, state->library.count);
    movie_set_library(&state->library);
    ui_init(&state->menu, &state->library);
    menu_view();
}

/* The menus' archives, the interface and the navigation on the menus' first page. */
static void menus_start(ProgramState *state) {
    menus_library(state);
    if (!ded_on()) {
        /* The cursor's four shapes of OptionsDir (UIData), hidden until the menus show (spec_pc_video 9.2, 9.3). */
        char ui_dir[PATH_CAP];
        snprintf(ui_dir, sizeof(ui_dir), "%s/UIData", state->root);
        display_cursor_files(ui_dir);
        display_cursor_show(0);
    }
    nav_set_log(log_line);
    nav_init(&state->menu, state->menu.start_page);
}

/* Port choice ~Mod Menus 1 (PORTING "Change of series (port choice)"): the series just opened changed files under
   UIData or names another menus' file (OptionsDir + OSCFile, apps_menus_file), so its menus are read in place of the
   ones shown, as at the start (the OSC, its archives, the cursors of its folder), and the player is back on the same
   pages, a page the new menus lack left out. What points into the old menus is let go of before they are freed. When
   the new OSC cannot be read, the menus shown stay. */
static void menus_reload(ProgramState *state, FrameInput *frame) {
    char dir[PATH_CAP], osc_path[PATH_CAP], line[PATH_CAP + 256];
    uint8_t *osc_data = 0;
    size_t osc_size = 0;
    uint64_t t0 = thread_now_us();
    const Page *page;
    NavPath path;
    Menu fresh;
    memset(&fresh, 0, sizeof(fresh));
    if (!apps_menus_file(state->root, osc_path, sizeof(osc_path)) || !read_file(osc_path, &osc_data, &osc_size) ||
        !menu_load(&fresh, (char *)osc_data)) {
        free(osc_data);
        menu_free(&fresh);
        log_line("menus: the series' UI.OSC could not be read: the menus shown stay (~Mod Menus 1)");
        return;
    }
    free(osc_data);
    nav_path_save(&path);
    state->drag = 0;
    frame->ptr_held = 0;
    main_menu_forget();
    apps_widgets_forget();
    sound_ui_hover(0);
    ui_shutdown();
    mas_free(&state->library);
    menu_free(&state->menu);
    state->menu = fresh;
    str_copy(state->osc_path, sizeof(state->osc_path), osc_path);
    apps_menus_read(osc_path);
    menus_library(state);
    parent_of(osc_path, dir, sizeof(dir));
    if (!ded_on()) display_cursor_files(dir);
    nav_init(&state->menu, state->menu.start_page);
    nav_path_restore(&path);
    page = nav_page();
    snprintf(line, sizeof(line),
             "menus: the series' menus read again (~Mod Menus 1): %s, %d layers, %d fonts, %d archives; on %s (%.1f ms)",
             path_under(osc_path, state->root) ? path_under(osc_path, state->root) : osc_path, state->menu.layer_count,
             state->menu.font_count, state->library.archives, page ? page->name : "-",
             (double)(thread_now_us() - t0) / 1000.0);
    log_line(line);
}

/* The catalogue (series, cars, tracks), the multiplayer's options, the test words, the start's pictures, the port's
   choices in the log and the cars' texture cache. */
static void content_start(ProgramState *state) {
    char ui_dir[PATH_CAP];
    snprintf(ui_dir, sizeof(ui_dir), "%s/UIData", state->root);
    autotest_seed();
    apps_set_log(log_line);
    start_step("the catalogue: the series, the cars, the tracks, then the profile");
    TRACE(2, "Entered apps_init()");
    log_pair("vehicles %d", apps_init(state->root, ui_dir, &state->menu), 0);
    modfs_flush(log_line);
    net_set_log(log_line);
    /* The rules page's server options are Multiplayer.ini's (spec_multijoueur 2). */
    settings_on_mp_file(net_option, net_option_set);
    autotest_read();
    start_step("the start's pictures, the port's choices and the cars' texture cache");
    /* The first reading of the menus' file: the game's pictures of the start, faded from black (intro.h). The
       dedicated program reads no menus' file (its Options::Setup returns at once) and plays no video: none. */
    if (ded_on()) {
        movie_init(state->root, log_line);
        movie_none();
    } else {
        intro_start(state->root, log_line);
    }
    /* The cars' large textures at the port's cap, kept on the card (port; PORTING "Car texture cache"): ~Texture Max
       Size="1024" unless rfvita_options.ini says otherwise (0: the game's sizes), ~Texture Cache="0" caps them
       without the cache. What is new or changed is converted here, before the menu. */
    {
        /* The port's choices as this run reads them (port.h: the machine's column, rfvita_options.ini, test
           words). The table's line passed 1 024 characters: the line holds them all. */
        char line[4096];
        port_report(line, sizeof(line));
        log_line(line);
        /* The display keys, the zone and the menus' space (display.h). */
        display_plr_keys();
        display_report(line, sizeof(line));
        log_line(line);
        if (g_uizone) display_test(log_line);
    }
    texcache_setup(state->root, (int)port_value(PORT_TEXTURE_MAX_SIZE), port_value(PORT_TEXTURE_CACHE) > 0.5f);
    texcache_startup(texcache_frame, 0, log_line, g_tc_stop, g_tc_kill, texcache_kill);
    if (g_tc_verify) texcache_verify(g_tc_verify, texcache_frame, 0, log_line);
    if (g_auto.rfm[0]) {
        if (apps_test_series(g_auto.rfm)) log_line(apps_status());
        else log_line("autotest: rfm not found");
    }
}

/* "crashtest=stack": calls that never return, each holding 4 KiB of the stack, until the stack overflows (the depth's
   bound is never reached; it only tells the compiler that the calls may end). */
static int crash_test_dive(volatile char *above, int depth) {
    volatile char room[4096];
    room[0] = above ? above[0] : 1;
    room[1] = 0;
    return depth < 0x7fffffff ? crash_test_dive(room, depth + 1) + room[1] : 0;
}

/* The test words run at the start (the career's, the videos', the surveys of the catalogue), then the catalogue's
   report. */
static void startup_tests_run(void) {
    /* Test words "startwait=N" and "crashtest" (port tools): the start's watch and the crash's report seen at work
       (plat_watch_step; on the PC, their lines in log.txt): a step that waits N seconds, then a write at address 0
       ("crashtest") or a stack overflow ("crashtest=stack"). */
    if (g_auto.on && g_auto.startwait > 0) {
        start_step("the test word startwait");
        thread_sleep_us((unsigned)g_auto.startwait * 1000000u);
    }
    if (g_auto.on && g_auto.crashtest == 1) *(volatile int *)(uintptr_t)g_auto.crashtest_at = 0;
    if (g_auto.on && g_auto.crashtest == 2) crash_test_dive(0, 0);
    /* Test word "cchsave": the series' career written again at once (its round trip through the port). */
    if (g_auto.on && g_auto.cchsave) apps_test_career_save();
    /* Test word "gaintest": the career's gains computed on spec_carriere 2.12's examples. */
    if (g_auto.on && g_auto.gaintest) apps_test_gains(log_line);
    /* Test word "movies=": full-screen videos of the test's series (movie.h). */
    movie_test_run();
    if (g_feeltest) apps_feeler_test(log_line, g_feeltest_only, g_parttest);
    if (g_carsurvey) apps_car_survey(log_line, g_carsurvey_only);
    if (g_soundsurvey) apps_sound_survey(log_line, g_soundsurvey_only, g_soundsurvey == 2);
    if (g_upsurvey) apps_upgrade_survey(log_line, g_upsurvey_only);
    if (g_tracksurvey) apps_track_survey(log_line, g_tracksurvey_only);
    if (g_modcheck) modfs_check(log_line);
    if (g_auto.catalog) {
        apps_catalog_report(log_line);
    } else {
        char line[512];
        content_scan_report(line, sizeof(line));
        log_line(line);
    }
}

/* The current rFm's scan: VEH and scenes accepted and left out (spec_shared 1.1.6, spec_petits_systemes 5). */
static void rfm_scan_log(void) {
    char line[640];
    const char *notes = rfm_scan_notes(), *p;
    content_filter_report(line, sizeof(line));
    log_line(line);
    /* The rFm scan's traces (additional seasons, the network's name limits), one line each. */
    for (p = notes; p && *p;) {
        const char *e = strchr(p, '\n');
        size_t n = e ? (size_t)(e - p) : strlen(p);
        snprintf(line, sizeof(line), "rFm: %.*s", (int)(n < 600 ? n : 600), p);
        log_line(line);
        p = e ? e + 1 : p + n;
    }
}

/* The controls, the kiosk, the replays' temporary files and the sound; the first start's pages when no profile
   exists yet. */
static void controls_and_sound_start(ProgramState *state) {
    controls_set_log(log_line);
    ffb_set_log(log_line);
    steering_set_log(log_line);
    ai_plugin_set_log(log_line);
    controls_load(state->root);
    if (!ded_on()) {
        /* Config.ini's [AUTOLAUNCH] (the kiosk, spec_petits_systemes 9). */
        char line[400];
        kiosk_read(state->root);
        kiosk_note(line, sizeof(line));
        log_line(line);
    }
    replay_clean_temp(state->root);
    replay_on_notice(replay_notice);
    /* The dedicated program's Sound::Setup makes no sound system: no device opened, no sound read or played. */
    if (ded_on()) log_line("dedicated: no sound (rFactor Dedicated.exe opens no sound output)");
    else log_pair("sound %d", sound_init(state->root), 0);
    str_copy(state->status, sizeof(state->status), apps_status());
    log_line(state->status);
    {
        char line[256];
        apps_init_timing(line, sizeof(line));
        log_line(line);
    }
    /* No profile yet: the first start's pages, the name box taking the keyboard. */
    if (apps_first_start() && nav_open("FIRST_PROFILE_PAGE")) {
        nav_root();
        apps_page_shown(nav_page());
        if (!g_auto.on) textinput_open("TEXTINPUT_NEWPROFILENAME");
    }
}

/* The client's server gone 5 s ago (net.h): the session left for the main menu, as the game's network frame
   does ("Reset Main Nav Menu", MAIN MENU). */
static void session_lost(ProgramState *state) {
    log_line("net: the session left for the main menu (the server is gone)");
    if (race_active()) leave_session();
    int rj = net_rejoin_take(g_menu_rejoin.addr, sizeof(g_menu_rejoin.addr));
    if (rj) {
        char line[200];
        g_menu_rejoin.on = 1;
        /* (a car the server refused: its driver back at once to choose another, ~MP Used Cars) */
        g_menu_rejoin.pick = rj == 2;
        g_menu_rejoin.next_us = thread_now_us() + (g_menu_rejoin.pick ? 1000000u : 3000000u);
        g_menu_rejoin.until_us = thread_now_us() + 120000000u;
        snprintf(line, sizeof(line), "net: %s joined again in %d s (%s)", g_menu_rejoin.addr,
            g_menu_rejoin.pick ? 1 : 3,
                 g_menu_rejoin.pick ? "the server refused the car: its choice again" : "the dedicated server's next circuit, or the first server");
        log_line(line);
    }
    run_code(&state->nav, "Reset Main Nav Menu");
    nav_open(PAGE_MAIN);
    state->branch = 0;
    /* "mpthenlist" (test, step 5): the JOIN tab then, LOAD GAME on the list's first row (a driver back); with
       "mpusedtest" its own steps (mpused_frame) */
    if (g_mpthenlist && !g_mpu.on) {
        g_navtest = 12;
        g_mpthenlist_on = 1;
    }
}

/* The dedicated program: no input and no menus' frame; its turn is the circuit's load when one is due and
   the session (its pace is its own: ded_turn). */
static void dedicated_input(FrameInput *frame) {
    frame->layer = nav_layer();
    frame->page = nav_page();
    frame->pressed = 0;
    frame->touching = 0;
    frame->cross = 0;
    frame->typing = 0;
    frame->keys = 0;
    log_release();
    step_commands_reset();
}

/* The frame's start and its input: the pad, the display's frame and the loop's sleep, the pad's capture by the
   controls page let go, the menus' music, the game's keys. */
static void frame_inputs(ProgramState *state, FrameInput *frame) {
    /* The frame's stages into tracedyn.txt from trace level 3 (trace.h): a the start, b the inputs read, then the
       drive's (drive_frame) or the menus' c drawn, d presented. */
    trace_frame();
    trace_stage('a');
    navbar_place(frame->layer, state->branch);
    apps_set_game_mode(nav_game_mode());
    plat_pad_read(&frame->pad);
    trace_stage('b');
    drone_pad_frame(&frame->pad);
    /* A PC's gamepad in the menus: the pointer while it is used, the mouse's again when it moves (display.h). */
    frame->pad_led = state->pad_points; /* the pad already pointed at the frame before */
    state->pad_points = display_pad_pointer(frame->pad.buttons, frame->pad.lx, frame->pad.ly, frame->pad.rx,
                                            frame->pad.ry);
    /* "nopad" while driving: none of the game's devices either (controls.c: the three slots, the keyboard). */
    controls_test_no_devices(g_nopad && race_driving());
    inputtest_frame(state->root);
    inputtest_padwatch(frame->pad.buttons, frame->pad.rx, frame->pad.ry);
    g_shot_root = state->root;
    {
        /* The display (display.h): the zone against the screen's size, the menus' space for this frame, the focus,
           a scene's frame counted (their cost for "prof disp:"), then the loop's sleep. */
        uint64_t t0 = thread_now_us();
        int focus;
        display_frame();
        menu_view();
        focus = focus_frame();
        if (race_active()) display_scene_frame();
        display_note_cost(thread_now_us() - t0);
        display_loop_sleep(focus);
    }
    if (g_nopad && race_driving()) {
        memset(&frame->pad, 0, sizeof(frame->pad));
        frame->pad.lx = frame->pad.ly = frame->pad.rx = frame->pad.ry = 128;
    }
    /* Not driving: the next driving frame is a serial one (simthread.h). */
    if (!race_driving()) {
        g_par_drawn = 0;
        log_release();
        step_commands_reset();
        /* The input thread of Fixed Rate Inputs samples only while driving (stepin.h). */
        stepin_thread_update(0);
    }
    /* The front screen as a bindable pad bit (default key of Instant Replay). */
    if (frame->pad.touches > 0) frame->pad.buttons |= CTL_FRONT_TOUCH_BIT;
    if (!controls_capturing()) {
        state->capture_hold &= frame->pad.buttons;
        frame->pad.buttons &= ~state->capture_hold;
        if (state->capture_sticks) {
            int at_rest = abs((int)frame->pad.lx - 128) <= 40 && abs((int)frame->pad.ly - 128) <= 40 && abs((int)frame->pad.rx - 128) <= 40 &&
                          abs((int)frame->pad.ry - 128) <= 40;
            if (at_rest) state->capture_sticks = 0;
            else frame->pad.lx = frame->pad.ly = frame->pad.rx = frame->pad.ry = 128;
        }
    }
    frame->pressed = frame->pad.buttons & ~state->prev_buttons;
    /* The menus' music; the kiosk's session has it too, its way back stops it until a session is left again. */
    if (race_active()) g_kiosk_music_held = 0;
    sound_menu_music(((!race_active() && !g_kiosk_music_held) || (race_active() && g_kiosk_music)) && !cartool_studio());
    sound_update(1.0f / 60.0f);
    /* The menus' Bink backgrounds not drawn the frame before closed (movie.h). */
    movie_widgets_frame();
    {
        int st_tap = 0;
        frame->pressed |= sessiontest_frame(&state->cursor_x, &state->cursor_y, &st_tap);
        if (st_tap) g_st_tap = 1;
    }
    /* The game's keys this frame (the queue, ui_keys_frame, and game_keys: none on the Vita, none for "nopad" in the
       car). */
    ui_keys_frame();
    if (g_nopad && race_driving()) g_ui_keys.n = 0;
    frame->keys = game_keys();
    if (g_nopad && race_driving()) frame->keys = 0;
}

/* Car Tool (cartool.h): its own frame instead of the menus', the system's cursor shown. */
static void car_tool_frame(ProgramState *state) {
    int r;
    display_cursor_show(1);
    glview_begin();
    r = cartool_studio_frame(&g_ui_keys);
    display_limit();
    glview_swap();
    if (r == 1) {
        log_line("cartool: Car Tool closed");
        state->running = 0;
    } else if (r == 2) {
        /* "Try in a race": the session of the words (opponents=0 weather=3, the track) with the car of Car Tool,
           driven */
        char rfm[64];
        cartool_race_car(rfm, sizeof(rfm), g_auto.veh, sizeof(g_auto.veh));
        g_auto.race = 1;
        g_auto.drive = 1;
        g_auto.stage = 0;
    }
}

/* The test words of a driving frame (autotest.txt): the crew's and the monitor's times, the menu of Escape, the
   session left from the car. */
static void driving_tests(ProgramState *state) {
    if (g_auto.on && g_auto.crew_escape != 0 && race_driving()) {
        float ct[5];
        int have = crew_test_clock(0, ct);
        if ((have & 5) == 5 && ct[0] >= ct[2] + g_auto.crew_escape) {
            g_auto.to_monitor_at = race_clock();
            if (g_auto.crew_drive > 0) g_auto.redrive_at = race_clock() + g_auto.crew_drive;
            if (g_auto.crew_next > 0) g_auto.next_at = race_clock() + g_auto.crew_next;
            g_auto.crew_escape = 0;
        }
    }
    if (g_auto.on && g_auto.to_monitor_at > 0 && race_driving() && race_clock() >= g_auto.to_monitor_at) {
        char line[96];
        g_auto.to_monitor_at = 0;
        snprintf(line, sizeof(line), "tomonitor: the car left for the monitor at %.2f s", (double)race_clock());
        log_line(line);
        race_stop_drive();
        g_auto.to_monitor = 1;
        if (g_auto.mon_cam >= 0) g_auto.mon_cam_at = race_clock() + 3.0f;
        if (g_auto.redrive_real > 0) g_auto.redrive_real_us = thread_now_us() + (uint64_t)(g_auto.redrive_real * 1.0e6f);
    }
    if (g_auto.on && g_auto.esc_at > 0 && g_auto.esc_state < 2 && race_driving()) {
        /* "escmenu": the menu of Escape opened, then closed by its choice (the session's pause and its sounds,
           race.c exit_menu_close) */
        char line[128];
        if (g_auto.esc_state == 0 && race_clock() >= g_auto.esc_at && race_exit_request()) {
            g_auto.esc_state = 1;
            g_auto.esc_frames = 0;
            g_auto.esc_t0 = thread_now_us();
            snprintf(line, sizeof(line), "escmenu: the menu of Escape opened at %.2f s, the session %s", (double)race_clock(),
                     race_paused() ? "paused" : "going on");
            log_line(line);
        } else if (g_auto.esc_state == 1 && ++g_auto.esc_frames &&
                   thread_now_us() - g_auto.esc_t0 >= (uint64_t)(g_auto.esc_hold * 1e6f)) {
            static const char *const names[3] = {"Cancel", "Exit To Monitor", "Restart Race"};
            int c = g_auto.esc_choice >= 0 && g_auto.esc_choice < 3 ? g_auto.esc_choice : 0;
            g_auto.esc_state = 2;
            snprintf(line, sizeof(line), "escmenu: %s chosen at %.2f s after %d frames", names[c], (double)race_clock(), g_auto.esc_frames);
            log_line(line);
            if (c == 0) race_exit_key(0, 0, 0, 1);
            else {
                race_exit_select(c == 1 ? 0 : 1);
                race_exit_key(0, 0, 1, 0);
            }
            snprintf(line, sizeof(line), "escmenu: closed, the session %s", race_paused() ? "paused" : "going on");
            log_line(line);
        }
    }
    autotest_log();
    if (g_auto.on && (g_auto.stage == 2 || g_mpu.on || (g_mpreturns && g_auto.stage == 4)) && mpleavetrack_frame(&state->nav)) {
        state->branch = 0;
        g_auto.stage = 4;
    }
    if (g_auto.on && g_auto.stage == 2 && g_seq.n && thread_now_us() - g_seq.t0 > (uint64_t)g_seq.secs * 1000000u) {
        /* "seq": the session is left from the car, as the main menu's button leaves it from the monitor. */
        glview_mem_log("seq, before leaving the track");
        log_line("seq: leaving the track");
        run_code(&state->nav, "Check, then goto Main");
        state->branch = 0;
        g_seq.menu_frames = 0;
        g_auto.stage = 3;
    }
}

/* A driving frame: the menu of Escape, the car's frame (drive_frame), the test words', the system's cursor. */
static void driving_frame(ProgramState *state, FrameInput *frame) {
    const char *labels[4];
    int sel = 0;
    game_pointer_off();
    /* A PC (the game's pairs, ~Vita Pad Bindings 0): the menus' pad presses nothing in the car, its buttons act
       there only through the player's bindings (drive_frame's commands), as in the game; the keyboard's Escape
       below and the test words' keys stay. The Vita's pad is its commands' device: its Start stays the PC's
       Escape (docs/PORTING_PC.md, "XInput pads", 6.9.5.1). */
    if (controls_game_pairs()) frame->pressed &= ~(frame->pad.buttons & ~state->prev_buttons);
    /* The game's Escape in the car is the Vita's Start (spec_pc_video 9.3). */
    if (frame->keys & GK_ESCAPE) frame->pressed |= PLAT_BTN_START;
    if (race_exit_menu(labels, 4, &sel) && !port_on(PORT_TOUCH_GESTURES)) exit_menu_mouse(labels);
    if (race_exit_menu(labels, 4, &sel)) {
        /* The menu of Escape: the game reads no key while it is open, only its mouse; the port's choice ~Exit
           Box Keys (the Vita, without a mouse): the cross pad moves, Cross picks, Start (Escape) or Circle
           cancels, and the arrows and Enter of a keyboard. */
        if (port_on(PORT_EXIT_BOX_KEYS))
            race_exit_key((frame->pressed & PLAT_BTN_UP) || (frame->keys & GK_UP), (frame->pressed & PLAT_BTN_DOWN) ||
                          (frame->keys & GK_DOWN),
                          (frame->pressed & PLAT_BTN_CROSS) || (frame->keys & GK_ENTER), (frame->pressed & (PLAT_BTN_START | PLAT_BTN_CIRCLE)) != 0);
        if (race_driving() && race_exit_menu(labels, 4, &sel)) {
            if (net_active()) {
                /* Online the session goes on under the box (race_exit_request): its frame as in the car, the
                   box drawn over it (exit_box_over). With ~Exit Box Keys (the Vita) the pad is the box's: the
                   car gets none of it. */
                PlatPad still = frame->pad;
                if (port_on(PORT_EXIT_BOX_KEYS)) memset(&still, 0, sizeof(still));
                apps_frame();
                drive_frame(&still);
            } else {
                exit_menu_frame(&frame->pad);
            }
        }
    } else if (frame->pressed & PLAT_BTN_START) {
        /* Escape during an instant replay only ends it; otherwise the menu (Exit Confirmation) or the monitor. */
        if (race_instant_active()) race_instant_replay_stop();
        else race_exit_request();
    } else if (race_auto_monitor()) {
        /* No AI Control 0: 5 s after the finish, back to the monitor. */
        race_stop_drive();
    } else {
        apps_frame();
        drive_frame(&frame->pad);
        clocktest_frame();
        theme_trace_frame();
        theme_drive_frame();
    }
    driving_tests(state);
    /* The system's cursor: hidden in the car, shown while its Escape box is open (spec_pc_video 9.3). */
    {
        int box = race_driving() && race_exit_menu(labels, 4, &sel);
        /* the wiper tool draws its own pointer over the car */
        display_cursor_show(box && !cartool_on());
    }
}

/* The menus' pointer: the tests' presses, the pad's capture by the controls page, the commands, the touch screen and
   the mouse, the cursor moved by the left stick, the cross. */
static void menus_pointer(ProgramState *state, FrameInput *frame) {
    int tick;
    /* The menus and the monitor show the system's cursor. */
    display_cursor_show(1);
    frame->pressed |= navtest_frame(&state->nav, &state->cursor_x, &state->cursor_y, &frame->nt_tap);
    /* (its clicks clear the band's status line, as a player's click does) */
    if (mpused_frame(&state->nav)) state->status[0] = 0;
    if (g_st_tap) {
        frame->nt_tap = 1;
        g_st_tap = 0;
    }
    /* The system dialog or the port's keyboard take the pad; the game's keyboard (a PC) leaves the menus going. */
    frame->typing = textinput_modal();
    frame->capturing = controls_capturing();
    if (frame->capturing) {
        /* The wait takes every device as the game's does (spec_pc_entrees 2.8): the menus get nothing from the pad,
           neither now nor, for what is held, after the wait. */
        controls_feed_capture(&frame->pad, frame->pressed);
        frame->pressed = 0;
        frame->pad.touches = 0;
        state->capture_hold = frame->pad.buttons;
        state->capture_sticks = 1;
        frame->pad.lx = frame->pad.ly = frame->pad.rx = frame->pad.ry = 128;
    } else {
        /* The menus read the commands too (the options' test bars), and the main loop's own: Pause and Time
           Acceleration act at the monitor as in the car (spec_commandes 11.2, 11.3). */
        ControlState cs;
        controls_read(&frame->pad, &cs);
        bindwatch_log(&cs, race_active() ? "monitor" : "menus");
        main_commands(&cs);
        monitor_commands(&cs);
    }
    {
        /* The pointer of the menus: the touch screen (the Vita) and the mouse (a PC). As a finger (port choice
           ~Touch Gestures, the Vita): touching, its press acts at once, a list follows it; else the game's mouse
           (game_pointer, the PC), the touch screen as its left button. */
        unsigned mb;
        int mouse_down = mouse_frame(&state->cursor_x, &state->cursor_y, &frame->wheel, &mb);
        frame->gestures = port_on(PORT_TOUCH_GESTURES);
        frame->touching = frame->gestures && (frame->pad.touches > 0 || mouse_down);
        frame->ptr_buttons = frame->gestures ? 0u : mb | (frame->pad.touches > 0 ? (unsigned)PLAT_MOUSE_LEFT : 0u);
    }
    /* The port's steps: one a frame on the Vita, sixtieths of a second on a PC (display.h). */
    frame->ticks = display_menu_ticks();
    if (!frame->capturing && (frame->pad.buttons & (PLAT_BTN_UP | PLAT_BTN_DOWN | PLAT_BTN_LEFT | PLAT_BTN_RIGHT))) {
        for (tick = 0; tick < frame->ticks; tick++) {
            if (++state->repeat > 24 && state->repeat % 5 == 0) frame->pressed |= frame->pad.buttons & (PLAT_BTN_UP | PLAT_BTN_DOWN | PLAT_BTN_LEFT | PLAT_BTN_RIGHT);
        }
    } else {
        state->repeat = 0;
    }
    if (frame->pad.touches > 0) {
        /* The front touch screen: the finger's point of the screen through the menus' space. */
        display_menu_from_screen(&g_menu_map, frame->pad.touch_u * SCREEN_W, frame->pad.touch_v * SCREEN_H,
                                 &state->cursor_x, &state->cursor_y);
    } else if (frame->touching) {
        /* The mouse's button held: the cursor is where the mouse put it. */
    } else if (!frame->typing) {
        float dx = ((int)frame->pad.lx - 128) / 18.0f;
        float dy = ((int)frame->pad.ly - 128) / 18.0f;
        if (dx > -1.2f && dx < 1.2f) dx = 0;
        if (dy > -1.2f && dy < 1.2f) dy = 0;
        state->cursor_x += (int)dx * frame->ticks;
        state->cursor_y += (int)dy * frame->ticks;
    }
    if (state->cursor_x < 0) state->cursor_x = 0;
    if (state->cursor_y < 0) state->cursor_y = 0;
    if (state->cursor_x > 799) state->cursor_x = 799;
    if (state->cursor_y > 599) state->cursor_y = 599;
    frame->cross = ((frame->pressed & PLAT_BTN_CROSS) != 0) || (frame->touching && !state->prev_touch) || frame->nt_tap;
}

/* The boxes that take the input over the page: the creation page's boxes, the download box, the keyboard. */
static void menus_boxes(ProgramState *state, FrameInput *frame) {
    if (mpcreate_page() && !frame->typing && netdl_client_state() != NETDL_ASK) {
        /* the creation page's boxes (step 4): a click on one is theirs */
        int click = ((frame->touching && !state->prev_touch) || frame->nt_tap || ((frame->ptr_buttons & ~state->prev_ptr) & PLAT_MOUSE_LEFT)) && state->cursor_y >= k_cb_y &&
                    state->cursor_y < k_cb_y + 40 && state->cursor_x >= k_cb_x && state->cursor_x < k_cb_x + 560;
        g_cb_click = click;
        if (click) frame->cross = 0;
    }
    if (!frame->typing && netdl_client_state() != NETDL_ASK) {
        /* The start's READY button (main_mp.c): a press on it is its own, never the page's, the mouse's or the touch's
           button kept from the page until it is let go (the band stands where no game widget is: a press elsewhere
           never reaches it) */
        int press = (frame->touching && !state->prev_touch) || frame->nt_tap ||
                    ((frame->ptr_buttons & ~state->prev_ptr) & PLAT_MOUSE_LEFT) || (frame->pressed & PLAT_BTN_CROSS);
        /* (while that press is held, its button taken away from the page looks new each frame: it is not a new press) */
        if (press && !g_ready_held && ready_start_band_press(state->cursor_x, state->cursor_y)) {
            g_ready_held = 1;
            frame->cross = 0;
            frame->pressed &= ~(unsigned)PLAT_BTN_CROSS;
        }
        if (!(frame->ptr_buttons & PLAT_MOUSE_LEFT) && !frame->touching) g_ready_held = 0;
        if (g_ready_held) frame->ptr_buttons &= ~(unsigned)PLAT_MOUSE_LEFT;
    }
    if (netdl_client_state() == NETDL_ASK) {
        /* The download box has the input; the page under it stays drawn (a menu theme draws it and answers it). */
        unsigned dk = 0;
        dlbox_probe(&frame->pressed, &frame->ptr_buttons, &state->cursor_x, &state->cursor_y, &g_ui_keys);
        if (port_on(PORT_MP_BOX_KEYS) && !theme_active() && !frame->typing) {
            /* ~MP Box Keys: Enter is Start (Download, or Close), Escape is Circle (Refuse, or Close); the pad's Cross
               presses the button under the pointer, as the mouse's click. */
            int k;
            for (k = 0; k < g_ui_keys.n; k++) {
                if (g_ui_keys.code[k] == 28) dk |= PLAT_BTN_START;
                else if (g_ui_keys.code[k] == 1) dk |= PLAT_BTN_CIRCLE;
            }
            if (dk) g_ui_keys.n = 0;
        }
        if (theme_active()) dlbox_input(0, 0, -1000, -1000);
        else
            dlbox_input(frame->pressed | dk,
                        (frame->touching && !state->prev_touch) || frame->nt_tap ||
                                ((frame->ptr_buttons & ~state->prev_ptr) & PLAT_MOUSE_LEFT) ||
                            (port_on(PORT_MP_BOX_KEYS) && (frame->pressed & PLAT_BTN_CROSS)),
                        state->cursor_x, state->cursor_y);
        if (!theme_active()) frame->pressed = 0;
        frame->cross = 0;
        state->drag = 0;
    }
    if (frame->typing) {
        /* The keyboard has the pad; the page under it stays drawn. Closed with Enter, it presses the page's
           EnterTarget. */
        textinput_frame(frame->pressed, (frame->touching && !state->prev_touch) || frame->nt_tap || ((frame->ptr_buttons & ~state->prev_ptr) & PLAT_MOUSE_LEFT), state->cursor_x, state->cursor_y);
        if (textinput_take_done() == TEXTINPUT_DONE_ENTER) press_enter_target(&state->nav);
        frame->pressed = 0;
        frame->cross = 0;
        state->drag = 0;
    }
}

/* The session's test lines at the monitor and the test word "chat=" (autotest.txt). */
static void monitor_test_lines(void) {
    /* At the monitor too, the session's test lines ("msg:" and the others of race_simlog_take) reach log.txt. */
    if (g_auto.on && race_active()) {
        race_simlog_take(log_line);
        /* And the sounds' test lines ("soundlog": what the monitor hears). */
        sound_test_take(log_line);
    }
    /* Test word "chat=TEXT@T": typed in the chat's box at the session clock T. */
    if (g_auto.on && g_auto.chat[0] && !g_auto.chat_sent && race_active() && race_clock() >= g_auto.chat_at) {
        char line[160];
        g_auto.chat_sent = 1;
        /* Typed in the monitor's chat box and entered there (its own action), as the player does. */
        int learning = ai_learning();
        textinput_set("TEXTINPUT_MULTI_CHATINPUT", g_auto.chat);
        snprintf(line, sizeof(line), "chat: \"%s\" typed in the chat box at %.2f s, %s; box \"%s\" after", g_auto.chat, (double)race_clock(),
                 textinput_press_enter("TEXTINPUT_MULTI_CHATINPUT") ? (learning ? "sent" : "not sent (no learning)") : "not taken",
                 textinput_text("TEXTINPUT_MULTI_CHATINPUT"));
        log_line(line);
    }
}

/* The kiosk of Config.ini's [AUTOLAUNCH] (spec_petits_systemes 9): the main menu's idle counter, nothing of
   the mouse (its place, its buttons, its wheel), the keys, the pad or the screens moved since the frame
   before; in the launched session the first key, the pad's first button or a touch bring the main menu
   back, as does the field's first car finished with No AI Control 0. */
static void menus_kiosk_frame(ProgramState *state, FrameInput *frame) {
    static unsigned last_snap[6];
    static uint64_t last_us;
    unsigned snap[6] = {(unsigned)state->cursor_x, (unsigned)state->cursor_y, frame->pad.buttons, frame->ptr_buttons, (unsigned)frame->pad.touches, (unsigned)frame->wheel};
    uint64_t now_us = thread_now_us();
    float kdt = last_us && now_us > last_us ? (float)((double)(now_us - last_us) * 1e-6) : 0;
    int unchanged = memcmp(snap, last_snap, sizeof(snap)) == 0 && g_ui_keys.n == 0 && frame->keys == 0;
    memcpy(last_snap, snap, sizeof(snap));
    last_us = now_us;
    if (!race_active()) {
        if (kiosk_idle(!frame->page || nav_is(PAGE_MAIN), unchanged && !frame->typing && !frame->capturing, kdt)) {
            kiosk_launch();
            frame->layer = nav_layer();
            frame->page = nav_page();
        }
    } else if (kiosk_launched()) {
        /* Test word "kioskkey=T": a key T s into the session. */
        int test_key = 0;
        if (kiosk_first_frame()) {
            kiosk_session_first();
            g_auto.kiosk_t0 = now_us;
        }
        if (g_auto.on && g_auto.kiosk_key > 0 && g_auto.kiosk_t0 && now_us - g_auto.kiosk_t0 > (uint64_t)(g_auto.kiosk_key * 1e6f)) {
            test_key = 1;
            g_auto.kiosk_key = 0;
            log_line("kiosk: test key");
        }
        /* The way back: Escape in the keyboard's queue (code 1, the key that opens the box of Escape in a
           session; nothing else of the queue, no mouse, no game controller), or the automatic return of No AI
           Control 0. On the console (~Kiosk Pad Return) any button or touch. */
        int pad_back = port_on(PORT_KIOSK_PAD_RETURN) && (frame->pressed != 0 || (frame->touching &&
                !state->prev_touch));
        if (test_key || uikeys_has(&g_ui_keys, 1) || pad_back || race_kiosk_field_done()) {
            if (kiosk_leave()) state->branch = 0;
            frame->layer = nav_layer();
            frame->page = nav_page();
            frame->pressed = 0;
            frame->cross = 0;
            frame->ptr_buttons = 0;
            g_ui_keys.n = 0;
        }
    }
}

/* The rear look of the cameras watched on the monitor. */
static void monitor_rear_look(FrameInput *frame) {
    if (race_monitor_visible()) {
        /* The rear look of the cameras watched on the monitor (the glances run with the camera manager whatever the
           page: Rear Look, or Look Left and Right together with Alternate Rearlook Activation; spec_cameras
           1.4). */
        ControlState mcs;
        controls_read(&frame->pad, &mcs);
        race_monitor_look(mcs.value[CTL_REAR_LOOK] > 0.5f ||
                          (settings_value("Alternate Rearlook Activation", 1.0f) > 0.5f && mcs.value[CTL_LOOK_LEFT] > 0.5f &&
                           mcs.value[CTL_LOOK_RIGHT] > 0.5f));
    }
}

/* ~MP Box Keys: the multiplayer's boxes closed by the keyboard and the pad. */
static void menus_mp_box_keys(ProgramState *state, FrameInput *frame) {
    if (port_on(PORT_MP_BOX_KEYS) && frame->page && !frame->typing && !frame->capturing && !textinput_keys_mode()) {
        /* ~MP Box Keys: the multiplayer's boxes the game gives no key close with Enter / Cross and Escape / Circle,
           in the game's menus and under a theme alike (mp_box_key). */
        int k, acted = 0;
        for (k = 0; k < g_ui_keys.n && !acted; k++) {
            if (g_ui_keys.code[k] == 28) acted = mp_box_key(&state->nav, 0);
            else if (g_ui_keys.code[k] == 1) acted = mp_box_key(&state->nav, 1);
        }
        if (!acted && (frame->pressed & PLAT_BTN_CROSS)) acted = mp_box_key(&state->nav, 0);
        if (!acted && (frame->pressed & PLAT_BTN_CIRCLE)) acted = mp_box_key(&state->nav, 1);
        if (acted) {
            frame->pressed = 0;
            frame->cross = 0;
            frame->ptr_buttons = 0;
            g_ui_keys.n = 0;
            frame->layer = nav_layer();
            frame->page = nav_page();
        }
    }
}

/* A menu theme (theme.h): the frame's input is the theme's (its own layout); the game's keyboard still types
   into the box that has it. */
static void theme_frame_input(ProgramState *state, FrameInput *frame) {
    float sx, sy;
    ThemeInput ti;
    PlatMouse m;
    memset(&ti, 0, sizeof(ti));
    plat_mouse(&m);
    ti.mouse = 1;
    if (m.present) {
        /* (a PC's gamepad pointing moves the system's pointer to the menus' cursor: display_pad_cursor) */
        ti.mx = m.x;
        ti.my = m.y;
        ti.buttons = m.buttons;
    } else {
        /* No mouse (the Vita): the menus' cursor. */
        ui_to_screen((float)state->cursor_x, (float)state->cursor_y, &sx, &sy);
        ti.mx = (int)sx;
        ti.my = (int)sy;
    }
    /* The pad's cross is the left button at the pointer (theme_input), on the PC as on the Vita. */
    ti.wheel = frame->wheel;
    ti.pad_pressed = frame->typing || frame->capturing ? 0u : frame->pressed;
    ti.pad_held = frame->typing ? frame->pad.buttons & ~(unsigned)PLAT_BTN_CROSS : frame->pad.buttons;
    ti.stick_rows = frame->typing ? 0 : stick_rows(frame->pad.ry, frame->ticks, &state->scroll_accum);
    ti.lx = frame->pad.lx, ti.ly = frame->pad.ly, ti.rx = frame->pad.rx, ti.ry = frame->pad.ry;
    ti.keys = g_ui_keys.code;
    ti.key_n = g_ui_keys.n;
    if (g_probe.mouse) {
        /* "mpdlprobe": the mouse's press on the box's button the theme drew (dlbox_probe) */
        ti.mx = (int)g_probe.x;
        ti.my = (int)g_probe.y;
        ti.buttons = g_probe.buttons;
    }
    ti.typing = frame->typing || frame->capturing || textinput_keys_mode();
    ti.touch = frame->pad.touches > 0 && !frame->typing;
    ti.tx = (int)(frame->pad.touch_u * SCREEN_W);
    ti.ty = (int)(frame->pad.touch_v * SCREEN_H);
    game_pointer_off();
    if (!frame->typing && !frame->capturing && textinput_keys_mode() && textinput_keys(&g_ui_keys) == TEXTINPUT_TAB) next_text_box(frame->page);
    if (!frame->capturing) theme_input(&ti);
    menu_fps_frame();
    frame->layer = nav_layer();
    frame->page = nav_page();
}

/* The pad's buttons of the menus: Start, Triangle at the monitor, Square in the studio, Select on the session's
   pictures. */
static void menus_buttons(ProgramState *state, FrameInput *frame) {
    /* Start is the EXIT button: the EXIT GAME page, through "Check, then exit game" (a confirmation with a
       session), and on that page it quits. */
    if (frame->pressed & PLAT_BTN_START) {
        state->status[0] = 0;
        if (nav_is(PAGE_EXIT)) state->running = 0;
        else run_code(&state->nav, "Check, then exit game");
        frame->pressed = 0;
        frame->cross = 0;
    }
    /* Monitor: Triangle presses the next camera group's button (not under a dialog). */
    if ((frame->pressed & PLAT_BTN_TRIANGLE) && race_monitor_visible() && frame->page &&
        !frame->page->modal) race_monitor_camera();
    /* The Replay Studio's Ctrl+Z / Ctrl+Y on the console (~Studio Pad Undo): Square undoes, R held with Square redoes. */
    if ((frame->pressed & PLAT_BTN_SQUARE) && !frame->typing && port_on(PORT_STUDIO_PAD_UNDO) && replay_file_active() && frame->page && !frame->page->modal) {
        if (frame->pad.buttons & PLAT_BTN_RTRIGGER) studio_redo();
        else studio_undo();
    }
    /* Select is the PC's Enter on the session's pictures (full screen, the studio shown bare). */
    if (frame->pressed & PLAT_BTN_SELECT) {
        enter_on_picture(frame->page);
        frame->layer = nav_layer();
        frame->page = nav_page();
    }
    /* The bare studio takes no press: only its replay is on the screen. */
    if (bare_display(frame->page)) frame->cross = 0;
}

/* The game's mouse and keys in the menus. */
static void menus_keys(ProgramState *state, FrameInput *frame) {
    unsigned gear_keys = 0; /* the keys over the gear list this frame (gear_list_keys) */
    /* The game's mouse (~Touch Gestures off; spec_pc_video 9.8) and its keys: Enter presses the page's EnterTarget
       and the session's pictures, Escape its EscTarget (9.8.8). */
    if (!frame->gestures && !frame->typing && !frame->capturing && !bare_display(frame->page)) {
        apps_input_source("mouse");
        frame->ptr_held = game_pointer(&state->nav, frame->layer, frame->page, &state->branch, state->cursor_x,
                                       state->cursor_y, frame->ptr_buttons, frame->wheel);
        frame->layer = nav_layer();
        frame->page = nav_page();
    } else {
        game_pointer_off();
    }
    if (!frame->typing && !frame->capturing && textinput_keys_mode()) {
        /* The box that has the game's keyboard takes the queue; Tab gives the keyboard to the page's next box. */
        if (textinput_keys(&g_ui_keys) == TEXTINPUT_TAB) next_text_box(frame->page);
    } else if (!frame->typing && !frame->capturing && g_ui_keys.n) {
        /* The page: Enter its EnterTarget, Escape its EscTarget, each as queued; Ctrl+F the counter. */
        int k, ctrl_f = 0;
        static const unsigned char gear_dik[6] = {0xC8, 0xD0, 0xC9, 0xD1, 0xC7, 0xCF};
        for (k = 0; k < g_ui_keys.n; k++) {
            unsigned key = UIKEY_CODE(g_ui_keys.code[k]);
            if (g_ui_keys.code[k] == 28) {
                press_target(&state->nav, 0);
                enter_on_picture(nav_page());
            } else if (g_ui_keys.code[k] == 1) {
                press_target(&state->nav, 1);
            } else if (g_ui_keys.code[k] == (UIKEY_CTRL | 0x21)) {
                ctrl_f = 1;
            } else if (apps_gear_list_at(nav_page(), state->cursor_x, state->cursor_y)) {
                /* The arrows, Page Up / Down, Home and End over the gear list of a car of more than seven gears
                   (apps.h; gear_list_keys). */
                int j;
                for (j = 0; j < 6; j++) {
                    if (key == gear_dik[j]) gear_keys |= 1u << j;
                }
            }
        }
        if (ctrl_f) menu_fps_toggle();
        frame->layer = nav_layer();
        frame->page = nav_page();
    }
    gear_list_keys(gear_keys);
    gear_keys = 0;
    menu_fps_frame();
}

/* The list under the cursor scrolled; the interface's sounds of the hover, the release and the press. */
static void menus_scroll_and_sounds(ProgramState *state, FrameInput *frame) {
    /* Right stick and L/R scroll the list under the cursor without moving its selection. */
    if (!frame->typing) {
        int rows = stick_rows(frame->pad.ry, frame->ticks, &state->scroll_accum);
        if (frame->pressed & PLAT_BTN_LTRIGGER) rows -= 6;
        if (frame->pressed & PLAT_BTN_RTRIGGER) rows += 6;
        /* The mouse's wheel as a finger's: one line a frame, forward goes up, the list near the cursor (the game's
           mouse moves the list under the cursor itself, game_pointer). */
        if (frame->gestures) rows -= frame->wheel;
        if (rows && frame->page) {
            int lh = 0;
            const Gizmo *list = apps_gear_list_at(frame->page, state->cursor_x, state->cursor_y) ? 0 : list_near(frame->layer, frame->page, state->cursor_x, state->cursor_y, &lh);
            if (list) {
                apps_scroll(list, lh, rows);
            } else if (apps_gear_list_at(frame->page, state->cursor_x, state->cursor_y)) {
                /* The gear list of a car of more than seven gears under the cursor (apps.h). */
                garage_gear_scroll(rows);
            }
        }
    }

    if (!frame->typing) {
        int cb = cam_button_at(state->cursor_x, state->cursor_y);
        const Gizmo *hovered = cb >= 0 ? &g_cam_gizmo[cb] : sounding_gizmo(frame->layer, frame->page, state->cursor_x, state->cursor_y, GIZMO_SOUND_FOCUS);
        /* The game's mouse: no other hover while its button holds a gizmo. */
        if (frame->ptr_held) hovered = frame->ptr_held;
        sound_ui_hover(hovered);
        if ((state->prev_buttons & PLAT_BTN_CROSS && !(frame->pad.buttons & PLAT_BTN_CROSS)) || (state->prev_touch &&
                !frame->touching)) {
            sound_ui(cb >= 0 ? &g_cam_gizmo[cb] : sounding_gizmo(frame->layer, frame->page, state->cursor_x, state->cursor_y, GIZMO_SOUND_RELEASE), SOUND_UI_RELEASE);
        }
        if (frame->cross) {
            sound_ui(cb >= 0 ? &g_cam_gizmo[cb] : sounding_gizmo(frame->layer, frame->page, state->cursor_x, state->cursor_y, GIZMO_SOUND_CLICK), SOUND_UI_CLICK);
        }
    }
}

/* A gizmo dragged, the pad's arrows, L1 / R1, Circle and the press of the cross, a finger or the mouse. */
static void menus_press(ProgramState *state, FrameInput *frame) {
    if (frame->touching && state->prev_touch && state->drag) {
        apps_drag(state->drag, state->drag_w, state->drag_h, state->cursor_x, state->cursor_y, 0);
    } else if (!frame->touching) {
        state->drag = 0;
    }
    if (frame->page && (frame->pressed & (PLAT_BTN_UP | PLAT_BTN_DOWN)) && apps_gear_list_at(frame->page,
            state->cursor_x, state->cursor_y)) {
        /* Up / down over the gear list of a car of more than seven gears: a gear (apps.h). */
        garage_gear_scroll((frame->pressed & PLAT_BTN_UP) ? -1 : 1);
    } else if (frame->page && (frame->pressed & PLAT_BTN_UP)) {
        apps_move(frame->page, state->cursor_x, state->cursor_y, -1);
    } else if (frame->page && (frame->pressed & PLAT_BTN_DOWN)) {
        apps_move(frame->page, state->cursor_x, state->cursor_y, 1);
    } else if (frame->pressed & (PLAT_BTN_LEFT | PLAT_BTN_RIGHT)) {
        int w, h;
        const Gizmo *g = hit_gizmo(frame->layer, frame->page, state->cursor_x, state->cursor_y, &w, &h, 0);
        /* A BASIC PAGE preset (Basic Controls, Difficulty...) rewrites many settings at once: only a press of the cross
           itself changes it, never the cross held down (its repeat), and on a PC only while the pad already points
           (its cross drawn where it acts; the press that takes the pointer from the mouse changes nothing). */
        int fresh = (frame->pad.buttons & ~state->prev_buttons & (PLAT_BTN_LEFT | PLAT_BTN_RIGHT)) != 0;
        int pad_sees = port_on(PORT_DRAWN_CURSOR) || frame->pad_led;
        if (g && nav_widget_state(g) == WIDGET_SHOWN && (!apps_spinner_heavy(g) || (fresh && pad_sees))) {
            apps_input_source("pad cross left/right");
            apps_adjust(g, (frame->pressed & PLAT_BTN_LEFT) ? -1 : 1);
        }
    } else if (frame->page && (frame->pressed & (PLAT_BTN_L1 | PLAT_BTN_R1))) {
        /* L1 / R1 (a PC's LB / RB): the page's tab before or after. */
        const Gizmo *t = page_tab(frame->page, (frame->pressed & PLAT_BTN_L1) ? -1 : 1);
        if (t) {
            sound_ui(t, SOUND_UI_CLICK);
            state->status[0] = 0;
            press_gizmo(&state->nav, t, 0);
        }
    } else if (frame->pressed & PLAT_BTN_CIRCLE) {
        /* Circle is the interface's Escape on the Vita: back one page (Do_Last_Page), never out of the session;
           on the first page it folds the navbar. */
        state->status[0] = 0;
        if (!nav_back(1) && state->branch) set_branch(&state->branch, 0);
    } else if (frame->cross) {
        const Tab *tab = state->branch && frame->layer->has_navbar && !navbar_sliding() ? hit_tab(frame->layer, state->branch, state->cursor_x, state->cursor_y) : 0;
        /* A press of the pad takes the keyboard back from a box too (as the game's left press). */
        if (textinput_keys_mode()) textinput_blur();
        int cb = cam_button_at(state->cursor_x, state->cursor_y);
        state->status[0] = 0;
        if (cb >= 0) {
            race_camera_press(cb);
        } else if (tab) {
            press_tab(&state->nav, frame->layer, state->branch, tab);
        } else if (apps_gear_bar_pointer(frame->page, state->cursor_x, state->cursor_y, APPS_POINTER_PRESS, 0.0f)) {
            /* The pad's cross or a finger on the bar of the gear list (a car of more than seven gears, apps.h). */
            apps_gear_bar_pointer(frame->page, state->cursor_x, state->cursor_y, APPS_POINTER_RELEASE, 0.0f);
        } else {
            int depth;
            for (depth = 0; depth < 4; depth++) {
                int w, h;
                const Gizmo *g = hit_gizmo(frame->layer, frame->page, state->cursor_x, state->cursor_y, &w, &h, depth);
                if (!g || nav_widget_state(g) == WIDGET_DISABLED) {
                    /* A greyed button takes the press and does nothing. */
                    break;
                }
                if (apps_owns(g->kind)) {
                    int r;
                    apps_input_source(frame->touching ? "touch" : "pad A");
                    r = apps_click(g, w, h, state->cursor_x, state->cursor_y);
                    if (!r) continue;
                    if (frame->touching) {
                        state->drag = g;
                        state->drag_w = w;
                        state->drag_h = h;
                        apps_drag(g, w, h, state->cursor_x, state->cursor_y, 1);
                    }
                    if (r > 0) run_actions(&state->nav, g, 0);
                    break;
                }
                if (g->branch) {
                    press_branch(g, &state->branch);
                } else {
                    press_gizmo(&state->nav, g, 0);
                }
                break;
            }
        }
    }
}

/* A frame's input in the menus and at the monitor; a menu theme takes it after the boxes. */
static void menus_input(ProgramState *state, FrameInput *frame) {
    menus_pointer(state, frame);
    menus_boxes(state, frame);
    monitor_test_lines();
    menus_kiosk_frame(state, frame);
    monitor_rear_look(frame);
    menus_mp_box_keys(state, frame);
    if (theme_active() && !bare_display(frame->page)) {
        theme_frame_input(state, frame);
        return;
    }
    menus_buttons(state, frame);
    menus_keys(state, frame);
    menus_scroll_and_sounds(state, frame);
    menus_press(state, frame);
}

/* At the menus: the folders of Mods offline only, an archive a download kept, the session's archives ended, the
   servers' copies cleaned, a server joined again. */
static void menus_housekeeping(ProgramState *state, int req) {
    /* The folders of Mods offline only (apps_mods_online): taken away in the multiplayer's mode, brought back
       out of it, at the menus while nothing loads; the help band's start line (the series of before) gives way
       to the message. */
    if (!req && !race_active() && apps_mods_online(mods_online())) state->status[0] = 0;
    /* An archive a download kept before its connection was lost (netdl.h): mounted, the lists read again, before
       the next join looks for the server's files. */
    if (!apps_mp_join_pending(0)) dl_settle();
    /* The session's archives (protocol 21) end with the session: the player's own rules again at the menus. */
    if (apps_net_session_on() && net_role() == NET_ROLE_NONE && !race_active() && !apps_mp_join_pending(0))
        apps_net_session(0, 0, 0, 0, 0, 0);
    /* The servers' copies cleaned once back at the menus after an online session: never during a session, a join,
       a join again or a download (srvcopy.h) */
    if (net_role() != NET_ROLE_NONE) g_srvcopy_due = !ded_on();
    else if (g_srvcopy_due && !race_active() && !apps_mp_join_pending(0) && !apps_net_session_on() && !g_menu_rejoin.on && !dl_pending()) {
        g_srvcopy_due = 0;
        srvcopy_menus(state->root);
    }
    if (g_menu_rejoin.on && !race_active() && net_role() == NET_ROLE_NONE && !apps_mp_join_pending(0) && thread_now_us() >= g_menu_rejoin.next_us) {
        if (thread_now_us() > g_menu_rejoin.until_us) {
            g_menu_rejoin.on = g_menu_rejoin.pick = 0;
            log_line("net: the server to join again did not come back in 2 minutes");
        } else if (net_join_start(g_menu_rejoin.addr)) {
            apps_mp_join_begin();
            g_menu_rejoin.next_us = thread_now_us() + 5000000u;
            log_line("net: joining the server again");
        }
    }
}

/* LOAD GAME's join (spec_multijoueur 3.5): accepted, the server's series and track for the session (the
   profile's own choices kept, as the game restores them after a multiplayer session, spec_multijoueur 1.3);
   refused or timed out, JOIN FAILURE PAGE with the reason. */
static void menus_join_frame(void) {
    int st = net_join_state(0, 0);
    char refusal[128];
    if (st == NET_JOIN_ACCEPTED && net_server() && dl_pending()) {
        /* The server's files first (netdl.h): the box, then the download. */
    } else if (st == NET_JOIN_ACCEPTED && net_server() && dl_refused(refusal, sizeof(refusal))) {
        /* protocol 21: this machine cannot load the server's files exactly: the reason on JOIN FAILURE PAGE (no
           join again: its files would not change) */
        g_menu_rejoin.on = g_menu_rejoin.pick = 0;
        nav_open("JOIN FAILURE PAGE");
        join_failure_log();
    } else if (st == NET_JOIN_ACCEPTED && net_server()) {
        const NetServerInfo *si = net_server();
        apps_mp_join_pending(1);
        /* the server's archives read first for the session (protocol 21), then its series and its very track */
        dl_session();
        apps_test_series(si->rfm);
        if (apps_net_pick_track(si->track)) {
            /* CLIENT TEAM SELECT first: its LOAD CIRCUIT loads the track (apps.c). */
            if (!apps_mp_team_select()) net_close("No player cars");
            else if (g_menu_rejoin.on && g_menu_rejoin.pick) {
                /* ~MP Used Cars: the server refused the car (another driver took it first): CLIENT TEAM SELECT
                   with its refusal, the driver chooses again */
                g_menu_rejoin.on = g_menu_rejoin.pick = 0;
                apps_mp_used_refused();
                log_line("net: joined again: CLIENT TEAM SELECT, the car refused by the server to choose again");
            } else if (g_menu_rejoin.on) {
                /* back on the dedicated server's next circuit with the car kept */
                g_menu_rejoin.on = 0;
                g_menu_rejoin.loading = 1;
                log_line("net: joined again: CLIENT TEAM SELECT's LOAD CIRCUIT pressed");
                apps_button("APP_BUTTON_TEAMDRIVER");
            } else if (g_mpthenlist && !g_mpu.on) {
                /* "mpthenlist" (test, step 5): its LOAD CIRCUIT pressed at once (a driver back to his car) */
                log_line("mpthenlist: CLIENT TEAM SELECT's LOAD CIRCUIT pressed");
                apps_button("APP_BUTTON_TEAMDRIVER");
            }
        } else {
            net_close("Cannot find the current track (or rFm mismatch)");
            nav_open("JOIN FAILURE PAGE");
            join_failure_log();
        }
    } else if (st == NET_JOIN_FAILED && g_menu_rejoin.on && thread_now_us() < g_menu_rejoin.until_us) {
        /* the dedicated server still loading its circuit: tried again 5 s later, no failure page */
        apps_mp_join_pending(1);
        net_close(0);
        g_menu_rejoin.next_us = thread_now_us() + 5000000u;
    } else if (st == NET_JOIN_FAILED) {
        apps_mp_join_pending(1);
        g_menu_rejoin.on = g_menu_rejoin.pick = 0;
        nav_open("JOIN FAILURE PAGE");
        join_failure_log();
    }
}

/* Test word "seasontest": the season's settings read, then a new season created and its settings read again. */
static void autotest_season_test(void) {
    char line[192];
    const SettingDef *od = settings_find("APP_SPINBOX_CH_NUMOPPONENTS");
    /* (the spinner's opponents: in Min Championship Opponents .. Max Opponents, spec_nombre_adversaires 2.3) */
    snprintf(line, sizeof(line), "seasontest: read fuel_mult=%g tire_mult=%g opponents=%g (spinner %g) race_length=%g timescale=%g",
             settings_season_value(22), settings_season_value(23), settings_season_value(21), od ? settings_get(od) : -1.0f,
             settings_season_value(20), settings_season_value(11));
    log_line(line);
    settings_set(settings_find("APP_SPINBOX_GAMEOPT_CH_FUELUSAGE"), 3);
    settings_set(settings_find("APP_SPINBOX_GAMEOPT_CH_TIREWEAR"), 2);
    apps_button("APP_BUTTON_CH_NEWSEASON");
    settings_champ(1);
    snprintf(line, sizeof(line), "seasontest: season created; championship reads fuel %g tyres %g flags %g, QUICK fuel %g",
             settings_value("Fuel Consumption Multiplier", -1), settings_value("Tire Wear Multiplier", -1),
             settings_value("Flag Rules", -1), settings_value("QUICK Fuel Consumption Multiplier", -1));
    settings_champ(0);
    log_line(line);
}

/* The tests that hold the menus (no track is loaded): the pages, the surveys, the server list, the menus' pictures. */
static void autotest_menus_held(void) {
    if (g_auto.frame > 40) theme_test_frame();
    if (g_matsurvey && g_auto.frame >= 40 && !apps_material_survey(log_line, g_matsurvey_only)) {
        log_line("matsurvey: the survey is done, the test ends");
        plat_exit();
    }
    if (g_partsurvey && g_auto.frame >= 40 && !apps_part_survey(log_line, g_partsurvey_only)) {
        log_line("partsurvey: the survey is done, the test ends");
        plat_exit();
    }
    if (g_auto.frame == 30 && g_auto.page[0] && g_menushot_n && g_auto.veh[0] && !apps_test_vehicle(g_auto.veh))
        log_line("autotest: veh not found in the series");
    if (g_auto.frame == 35 && g_auto.page[0] && net_test_lan()) {
        /* "mplan" with "page=MPLOBBY": the server list's LAN search, as the JOIN tab starts it. */
        char dir[PATH_CAP];
        net_profile_dir(dir, sizeof(dir));
        net_options_load(dir);
        net_lan_search();
    }
    if (g_auto.frame == 40 && g_auto.page[0]) autotest_open_pages(g_auto.page);
    if (g_mpboxtest && g_auto.frame > 40) {
        static char was[MENU_NAME];
        static int since;
        const char *name = nav_page() ? nav_page()->name : "";
        if (!str_eq(was, name)) {
            char line[160];
            snprintf(line, sizeof(line), "mpboxtest: page %s (was %s)", name, was[0] ? was : "-");
            log_line(line);
            str_copy(was, sizeof(was), name);
            since = g_auto.frame;
            if (str_eq(name, "JOIN FAILURE PAGE")) join_failure_log();
        }
        if (str_eq(name, "MPLOBBY") && g_auto.frame - since == 120) nav_open("JOIN FAILURE PAGE");
    }
    if (g_auto.page[0]) vehs_frame(g_auto.frame);
    if (g_auto.page[0] && g_auto.frame == 35 && g_test_skin[0]) {
        char line[128];
        snprintf(line, sizeof(line), "autotest: skin %s: %s", g_test_skin, apps_test_skin(g_test_skin) ? "picked" : "not found");
        log_line(line);
    }
    if (g_auto.page[0]) menushots_frame(g_auto.frame);
    if (g_auto.frame == 120 && g_auto.page[0]) {
        char line[512];
        apps_skin_line(line, sizeof(line));
        log_line(line);
    }
}

/* The test's first load: the game mode, the track, the car and the opponents of the test words, then the track's
   load asked for (or the series' menus held first). Returns the frame's request. */
static int autotest_start(int req) {
    /* A race needs a race weekend, not the test day of the practice mode. The weekend's field is drawn
       below in this frame, in apps.c's mode: a mode left for apps.c to take at the next frame would let
       a profile left in Testing (Settings Type 1, with Private Test Day 1) draw the test day's empty
       field for the race ("ai 0" on Vita3K). Without "race" the run keeps the profile's mode: Testing
       with Private Test Day 1 is the player alone, the game's rule (spec_seances 6.1). */
    if (g_auto.race || g_sessiontest || net_test_host()) apps_test_game_mode(GAME_MODE_GRANDPRIX);
    if (g_auto.testday) {
        apps_test_game_mode(GAME_MODE_PRACTICE);
        /* "testpriv" (port tool, the trailer's empty track): the private Test Day, the player alone. */
        settings_test_value("Private Test Day", g_testpriv ? 1.0f : 0.0f);
    }
    if (g_auto.autocal) settings_test_value("Autocalibrate AI Mode", 1.0f);
    if (g_auto.track[0] && !apps_pick_track(g_auto.track)) log_line("autotest: track not found");
    if (g_auto.veh[0] && !apps_test_vehicle(g_auto.veh)) log_line("autotest: veh not found in the series");
    if (g_auto.opponents >= 0) settings_test_value("QUICK Opponents", (float)g_auto.opponents);
    int next = g_seq.n ? seq_next() : 1;
    if (next == 2) {
        /* a change of series: its menus held again before the load */
        g_seq.menu_frames = 0;
        g_auto.stage = 3;
    } else if (next) {
        req = APPS_REQ_LOAD_TRACK;
        g_auto.stage = 1;
    } else {
        g_auto.stage = 4;
    }
    return req;
}

/* The test's track loaded: the session of the test words, the server opened or the client ready, the drive, the
   pits' and garages' lines. */
static void autotest_loaded(void) {
    if (net_role() == NET_ROLE_CLIENT && net_server()) {
        /* A client: the server's session (spec_multijoueur 8.1: the clients' session follows the
           server's), then its ready message. */
        net_client_loaded();
    } else if (g_auto.race) {
        int guard = 0;
        while (!race_session_is_race() && guard++ < 10 && race_next_session()) {
        }
    } else {
        int k;
        for (k = 0; k < g_auto.session && !race_session_is_race() && race_next_session(); k++) {
        }
    }
    if (net_test_host()) {
        /* "mphost": the server opens on the session loaded (spec_multijoueur 3.4). */
        char dir[PATH_CAP];
        net_profile_dir(dir, sizeof(dir));
        net_options_load(dir);
        net_host_start();
    }
    if (g_auto.drive) race_start_drive();
    log_line(race_session_name());
    {
        char line[512];
        apps_skin_line(line, sizeof(line));
        log_line(line);
        if (race_pitbox_note()[0]) log_line(race_pitbox_note());
        {
            /* Each AI car's pit (PitGroup, spec_placement 3.9) as its PITBOXnn. */
            char pits[700 + 40 * ai_count()];
            size_t pn = (size_t)snprintf(pits, sizeof(pits), "pits:");
            int k;
            for (k = 0; k < ai_count() && pn < sizeof(pits); k++) {
                AiDash d;
                int pit = -1, place = 0;
                const char *stem;
                if (!ai_dash(k, &d) || !ai_pit_info(k, &pit, &place)) continue;
                stem = strrchr(d.veh_file, '/');
                pn += (size_t)snprintf(pits + pn, sizeof(pits) - pn, " %s->PITBOX%02d", stem ? stem + 1 : d.veh_file, pit + 1);
            }
            log_line(pits);
        }
        {
            /* The garage of the player and of each car (spec_nombre_adversaires 3.3). */
            char gar[200 + 48 * ai_count()];
            if (ai_garage_line(gar, sizeof(gar))) log_line(gar);
        }
    }
    g_auto.stage = 2;
    g_seq.t0 = thread_now_us();
}

/* Test word "seq": the menu between two items held, then the next item's load. Returns the frame's request. */
static int autotest_seq_menus(int req) {
    ++g_seq.menu_frames;
    if (g_seq.hold && g_seq.menu_frames == g_seq.hold - 1) seq_menu_shot();
    if (g_seq.menu_frames == (g_seq.hold ? g_seq.hold : 180)) {
        int next;
        glview_mem_log("seq, in the menu");
        next = seq_next();
        if (next == 2) {
            g_seq.menu_frames = 0;
        } else if (next) {
            req = APPS_REQ_LOAD_TRACK;
            g_auto.stage = 1;
        } else {
            g_auto.stage = 4;
            if (g_seq.quit) {
                log_line("seqquit: the last item's menu seen, the test ends");
                plat_exit();
            }
        }
    }
    return req;
}

/* Test mode (autotest.txt): the selected track loaded half a second in, then the race and the car; the tests that
   hold the menus, the joins and the sequences of sessions. Returns the frame's request. */
static int autotest_frame(ProgramState *state, int req) {
    if (g_auto.stage < 2) g_auto.frame++;
    /* (stage 4 too with "mpreturns": the session joined again from the menus; any with "mpusedtest": its
       joins are the pages') */
    if ((g_auto.stage == 2 || g_mpu.on || (g_mpreturns && g_auto.stage == 4)) && mpleavetrack_frame(&state->nav)) {
        state->branch = 0;
        g_auto.stage = 4;
    }
    if (g_auto.stage == 2 && g_mpownlist >= 0 && race_active() && !race_driving() && race_clock() >= g_mpownlist) {
        /* "mpownlist=T": the server list from the monitor (k_mpownlist) */
        log_line("mpownlist: the server list opened from the monitor");
        g_mpownlist = -1.0f;
        g_navtest = 13;
    }
    if (g_auto.stage == 0 && g_auto.frame == 20 && g_auto.seasontest) autotest_season_test();
    if (g_auto.page[0] || g_navtest || g_mpu.on || g_auto.kiosk || g_matsurvey || g_partsurvey || theme_testing()) {
        /* Hold the menus: no track is loaded. */
        autotest_menus_held();
    } else if (g_auto.stage == 0 && g_auto.frame > 30 && g_studiotest) {
        /* "studiotest": no drive; replaytest's second half at once (the REPLAY page, its first file in the
           studio, the studio's buttons, the replay left), the file's track being the run's first load. */
        g_replaytest = 1;
        g_rt_t0 = thread_now_us() - 150000000ull;
        g_auto.stage = 2;
        log_line("studiotest: the first file of ReplayDir in the studio");
    } else if (g_auto.stage == 0 && g_seq.n && g_seq.hold && g_auto.frame < g_seq.hold) {
        /* "seqmenu=F": the first menu held, its picture at the last frame. */
        if (g_auto.frame == g_seq.hold - 1) {
            glview_mem_log("seq, the menu before the first session");
            seq_menu_shot();
        }
    } else if (g_auto.stage == 0 && g_auto.frame > 30 && net_test_join()[0]) {
        /* "mpjoin=": the join first, the server's track then (stage 10). */
        mpjoin_frame(0);
        g_auto.stage = 10;
    } else if (g_auto.stage == 10) {
        int r = mpjoin_frame(1);
        if (r > 0) {
            req = APPS_REQ_LOAD_TRACK;
            g_auto.stage = 1;
        } else if (r < 0) {
            g_auto.stage = 4;
        }
    } else if (g_auto.stage == 0 && g_auto.frame > 30 && net_test_host() && apps_mp_folder_series()[0]) {
        /* "mphost" with the profile's series only in a folder of Mods: no server (apps_mods_online) */
        char line[300];
        snprintf(line, sizeof(line), "mphost: no server: the series %s is a folder of Mods: %s", apps_mp_folder_series(), apps_message());
        log_line(line);
        g_auto.stage = 4;
    } else if (g_auto.stage == 0 && g_auto.frame > 30) {
        req = autotest_start(req);
    } else if (g_auto.stage == 1 && race_active()) {
        autotest_loaded();
    } else if (g_auto.stage == 2 && g_seq.n && thread_now_us() - g_seq.t0 > (uint64_t)g_seq.secs * 1000000u) {
        /* The session is left as the main menu's button leaves it. */
        glview_mem_log("seq, before leaving the track");
        log_line("seq: leaving the track");
        run_code(&state->nav, "Check, then goto Main");
        state->branch = 0;
        g_seq.menu_frames = 0;
        g_auto.stage = 3;
    } else if (g_auto.stage == 3) {
        req = autotest_seq_menus(req);
    } else if (g_auto.stage == 2) {
        autotest_log();
    }
    return req;
}

/* The test words at the monitor: back to it, its camera, its DRIVE pressed again, the crew's pictures, the next
   session, the replay. */
static void autotest_monitor_frame(ProgramState *state) {
    if (g_auto.to_monitor) {
        g_auto.to_monitor = 0;
        if (nav_open(PAGE_MONITOR)) state->branch = 0;
    }
    if (g_auto.on && g_auto.mon_cam_at > 0 && race_active() && !race_driving() && race_clock() >= g_auto.mon_cam_at) {
        char line[96];
        g_auto.mon_cam_at = 0;
        race_camera_press(g_auto.mon_cam);
        snprintf(line, sizeof(line), "moncam: the monitor's camera group %d pressed at %.2f s, view %s", g_auto.mon_cam, (double)race_clock(),
                 race_camera_name());
        log_line(line);
    }
    if (g_auto.on && g_auto.redrive_real_us && race_active() && !race_driving() && thread_now_us() >= g_auto.redrive_real_us) {
        char line[128];
        g_auto.redrive_real_us = 0;
        snprintf(line, sizeof(line), "redrive: the monitor's DRIVE pressed at %.2f s, the monitor's instant replay %s",
                 (double)race_clock(), race_instant_active() ? "playing" : "off");
        log_line(line);
        apps_test_drive();
    }
    if (g_auto.on && race_active() && !race_driving()) crewpics_frame();
    if (g_auto.on && g_auto.redrive_at > 0 && race_active() && !race_driving() && race_clock() >= g_auto.redrive_at) {
        char line[96];
        g_auto.redrive_at = 0;
        snprintf(line, sizeof(line), "redrive: the monitor's DRIVE pressed at %.2f s", (double)race_clock());
        log_line(line);
        apps_test_drive();
    }
    if (g_auto.on && g_auto.next_at > 0 && race_active() && !race_driving() && race_clock() >= g_auto.next_at) {
        /* "nextat", "crewnext": the monitor's NEXT SESSION (apps.c, race_next_session) */
        char line[128];
        float at = race_clock();
        int ok;
        g_auto.next_at = 0;
        ok = race_next_session();
        snprintf(line, sizeof(line), "nextat: the weekend's next session at %.2f s: %s", (double)at, ok ? "started" : "no more sessions");
        log_line(line);
    }
    if (g_auto.to_replay) {
        g_auto.to_replay = 0;
        run_code(&state->nav, "Check, then goto replay");
    }
}

/* The track's load the menus asked for (LOAD CIRCUIT, the kiosk's launch, the dedicated server's circuit, a test):
   the weekend, the HUD, the track and its first session, then the monitor and the multiplayer's server or client. */
static void request_load_track(ProgramState *state) {
    RaceWeekend weekend;
    if (g_auto.on && g_seq.seed_load) {
        char line[96];
        game_srand(g_seq.seed);
        snprintf(line, sizeof(line), "seedload: the game's generator seeded with %u before the load", g_seq.seed);
        log_line(line);
    }
    /* A folder of Mods (a mod being edited): its files as they are now, a MAS's directory checked again
       (modfs.h modfs_folders_fresh). */
    modfs_folders_fresh();
    apps_frame();
    /* The weekend's opponents first (DynMan::Init: the draw, or the season's entries). */
    apps_weekend_field();
    build_weekend(&weekend);
    /* The essentials first (GPU memory budget, glview.h): the HUD (read at each entry into a session, spec_hud
       1; read after the track and the cars, a heavy mod would leave it no GPU memory: no HUD) and the rear
       view's target. A heavy track or car never leaves them without room. */
    char track_dir[PATH_CAP];
    int hud_ok, cat;
    /* The menu's pictures go first: the session's own pages (monitor, garage) load theirs back. */
    ui_release_pictures();
    /* The loading screen has no cursor (spec_pc_video 9.3); the monitor shows it again. */
    display_cursor_show(0);
    cat = glview_mem_category(GLM_ESSENTIAL);
    parent_of(apps_track_path(), track_dir, sizeof(track_dir));
    /* (the dedicated program shows no HUD) */
    hud_ok = ded_on() ? 1 : hud_load(state->root, track_dir, &state->library);
    cockpit_reserve_mirror();
    glview_mem_category(cat);
    if (race_load_screen(apps_track_path(), apps_vehicle_path(), &weekend)) {
        /* A scene's frames counted from here (Sky Update Frames, Shadow Updates; display.h); the game's counter made
           again, hidden (vidstats.h). */
        display_scene_start();
        vidstats_scene_start();
        log_line(race_status());
        if (phys_load_notes()[0]) {
            char notes[700];
            snprintf(notes, sizeof(notes), "physics, reading notes: %s", phys_load_notes());
            log_line(notes);
        }
        {
            /* The player's collision feelers: read from the HDV or generated from the race model. */
            char line[300];
            const char *veh = apps_vehicle_path(), *slash = strrchr(veh, '/');
            snprintf(line, sizeof(line), "physics, player %s: %s", slash ? slash + 1 : veh, phys_def_feelers_note(0));
            log_line(line);
        }
        {
            char line[2100];
            snprintf(line, sizeof(line), "physics, player's upgrades: %s", phys_upgrade_note());
            log_line(line);
        }
        /* the pipelines of the materials read and of the port's effects (gfx_prog_prepare), and the passes of the
           sky's effects (gfx_post_prepare), made before the session draws */
        shaders_effects_prepare();
        sky_post_prepare();
        gfx_prog_prepared_wait();
        glview_mem_log("after the track and its first session");
        if (!hud_ok) log_line("hud: rFHUD.mas or its font not found");
        if (nav_open(PAGE_MONITOR)) {
            state->branch = 0;
            state->status[0] = 0;
        }
        apps_set_message("");
        /* The multiplayer from its pages (spec_multijoueur 3.4, 3.5): the server opens on the track the rules
           page's LOAD CIRCUIT loaded ("Starting Session..."); a client takes the server's session and says it
           is ready. (The test words do the same in their own steps.) The dedicated server opens on the circuit
           it loaded (dedicated.h ded_track_loaded: 1 opened, -1 its end). */
        int ded = ded_track_loaded(1);
        if (ded < 0) {
            state->running = 0;
        } else if (!ded && apps_mp_take_host()) {
            char dir[PATH_CAP];
            net_profile_dir(dir, sizeof(dir));
            net_options_load(dir);
            /* The creation page's name, password and message of the day become Multiplayer.ini's (the game
               edits those keys themselves): the server opens with them, keeping its password's key only. */
            net_server_texts_set(textinput_text("TEXTINPUT_MULTIGAMENAME"), textinput_text("TEXTINPUT_MULTIGAMEPASSWORD"),
                                 textinput_text("TEXTINPUT_SERVERMOTD"));
            textinput_set("TEXTINPUT_MULTIGAMEPASSWORD", "");
            if (!net_host_start()) apps_set_message("The server cannot be opened");
        }
        /* (a test's join sends it from its own steps, except a join again: a driver back from the list, or on the
           dedicated server's next circuit) */
        if (net_role() == NET_ROLE_CLIENT && net_server() && (!net_test_join()[0] || g_mpthenlist_on || g_menu_rejoin.loading)) net_client_loaded();
        g_menu_rejoin.loading = 0;
    } else {
        hud_unload();
        log_line(track_status());
        apps_set_message(track_status());
        /* The kiosk's launch without a track: what it set is put back. */
        if (g_kiosk_quick) kiosk_leave();
        if (ded_track_loaded(0) < 0) state->running = 0;
    }
}

/* PLAY REPLAY: the file's track and cars are loaded as a frozen session, then the frames. */
static void request_play_replay(ProgramState *state) {
    char gdb[320], veh[320];
    int slots[REPLAY_SLOTS], n = 0, pslot = 0, ok = 0;
    if (apps_replay_prepare(gdb, sizeof(gdb), veh, sizeof(veh), &pslot, slots, REPLAY_SLOTS, &n)) {
        if (race_active()) race_unload();
        race_replay_mode(1);
        /* Each replayed vehicle with the levels its entry's upgrade code gives. */
        apps_replay_upgrade_codes(log_line);
        apps_frame();
        ui_release_pictures();
        display_cursor_show(0);
        {
            int cat = glview_mem_category(GLM_ESSENTIAL);
            cockpit_reserve_mirror();
            glview_mem_category(cat);
        }
        if (race_load_screen(gdb, veh, 0)) {
            display_scene_start();
            vidstats_scene_start();
            ok = replay_file_open(state->root, apps_replay_path());
            if (ok) race_replay_map(pslot, slots, n);
            {
                char line[2100];
                int i;
                snprintf(line, sizeof(line), "physics, player's upgrades: %s", phys_upgrade_note());
                log_line(line);
                /* Each replayed AI car's levels as its physics took them (its definition's code), and its entry's. */
                for (i = 0; ok && i < ai_count(); i++) {
                    unsigned char c[8], e[8];
                    AiDash d;
                    int has = ai_replay_upgrade_code(i, e);
                    if (!ai_dash(i, &d) || !ai_upgrade_code(i, c)) continue;
                    snprintf(line, sizeof(line), "replay: AI %d %s: its physics' levels %02x%02x%02x%02x %02x%02x%02x%02x, its entry's %s%02x%02x%02x%02x %02x%02x%02x%02x", i,
                             d.veh_file, c[0], c[1], c[2], c[3], c[4], c[5], c[6], c[7], has ? "" : "(none) ", has ? e[0] : 0, has ? e[1] : 0,
                             has ? e[2] : 0, has ? e[3] : 0, has ? e[4] : 0, has ? e[5] : 0, has ? e[6] : 0, has ? e[7] : 0);
                    log_line(line);
                }
            }
        }
        if (!ok) {
            race_unload();
            race_replay_mode(0);
        }
    }
    {
        char line[400];
        snprintf(line, sizeof(line), "replay: %s %s (%s, %s)", ok ? "playing" : "cannot play", apps_replay_path(), gdb, veh);
        log_line(line);
    }
    if (ok) {
        nav_set_game_mode(GAME_MODE_REPLAY);
        if (nav_open("REPLAY STUDIO PAGE")) state->branch = 0;
        apps_set_message("");
    } else {
        apps_set_message("Replay could not be loaded");
    }
}

/* The menus' request of the frame (apps.h): the track's load, the drive or a replay; before it, the menus'
   housekeeping, the multiplayer's join, the kiosk's and the dedicated server's requests and the test words. */
static void requests_frame(ProgramState *state) {
    int req = apps_take_request();
    menus_housekeeping(state, req);
    if (!req && apps_mp_join_pending(0)) menus_join_frame();
    /* The kiosk's launch asks for the track's load like the menus' button. */
    if (!req && g_kiosk_req) {
        req = g_kiosk_req;
        g_kiosk_req = 0;
    }
    /* The dedicated server's circuit (ded_request) likewise. */
    if (!req) req = ded_request();
    /* Test mode: load the selected track half a second in, then the race and the car. */
    if (g_auto.on) req = autotest_frame(state, req);
    autotest_monitor_frame(state);
    switch (req) {
    case APPS_REQ_LOAD_TRACK:
        request_load_track(state);
        break;
    case APPS_REQ_DRIVE:
        if (race_active()) {
            /* The menus leaving for a race of the championship: Championship.bik first (movie.h). */
            if (nav_game_mode() == GAME_MODE_CHAMPIONSHIP && race_session_is_race()) movie_championship_start();
            race_start_drive();
        }
        break;
    case APPS_REQ_PLAY_REPLAY:
        request_play_replay(state);
        break;
    default:
        break;
    }
}

/* Entering or leaving a session: the page shown becomes the first of the history (Circle never crosses it). */
static void session_change(ProgramState *state) {
    if (!!race_active() != state->session_was) {
        state->session_was = !!race_active();
        /* The emergency reserve of the heap is taken again when a load had to give it back. */
        mem_reserve(MEM_RESERVE);
        nav_root();
        /* Back in the menus: a vehicle the player may not drive gives way ("Reverted to ..."). */
        if (!state->session_was) apps_menus_entered();
        /* Back in the menus' loop the kiosk's launch and its counter start again. */
        if (!state->session_was) {
            kiosk_set_launched(0);
            kiosk_idle_reset();
        }
    }
}

/* The menus' frame: the interface's, the session's steps at the monitor, the pictures drawn before the frame, the
   texture cache's and the cars' loading lines. */
static void menus_frame_steps(ProgramState *state) {
    {
        uint64_t t0 = thread_now_us();
        apps_frame();
        menu_perf_frame(thread_now_us() - t0);
    }
    {
        /* The session at the monitor: the steps of 1/60 s of the game's clock, as in the car (frame_clock: the real
           time times the time scale, 0.5 s a frame at most), none while paused. A session's first frame starts the
           clock (no catch-up of its load). */
        static int was_active;
        float scale = race_frame_scale();
        int steps = 0;
        g_off_drive = 1;
        sim_workers_set((int)port_value(PORT_SIMULATION_WORKERS));
        tyre_lanes_set();
        if (!textinput_active()) studio_keys();
        if (race_active() && !was_active) g_drive_paused = 1;
        was_active = race_active();
        if (race_active() && !race_driving()) {
            uint64_t t0;
            float left = 0;
            steps = frame_clock(scale, 0, 0, 0, &left);
            /* The vehicles drawn at the frame's game clock, at the monitor as in the car: the time the frame leaves
               unstepped. */
            race_set_display_lead(left);
            t0 = thread_now_us();
            race_idle(steps, scale > 0);
            step_cost(thread_now_us() - t0, steps);
            g_menu_steps_us += thread_now_us() - t0;
            g_clock_steps += steps;
        } else {
            race_idle(0, scale > 0);
        }
        clocktest_frame();
        /* The session's notes made at the monitor (the AI's switches and the reloads, the start's phases, the
           relocations, the messages), written now, not at the next driving frame: that would be the next session's
           if the player left from the monitor, and a log would read them in the wrong session. */
        if (race_active() && !race_driving()) race_simlog_take(log_line);
    }
    /* The watched car's cockpit gauges and mirror render before the frame (none in the dedicated program). */
    if (race_monitor_visible() && !ded_on()) race_offscreen();
    /* The studio's clip pictures asked for by the last frame's timeline, before the frame's views. */
    race_studio_thumbs_exec();
    /* A menu theme's pictures at other sizes (test word "themesizes"). */
    theme_offscreen();
    g_menu_tick++;
    {
        /* The texture cache's line on the car loads just made (written once they are over). */
        char line[400];
        if (texcache_take_line(line, sizeof(line))) log_line(line);
    }
    if (!str_eq(state->spin_logged, spin_status())) {
        str_copy(state->spin_logged, sizeof(state->spin_logged), spin_status());
        if (state->spin_logged[0]) {
            log_line(state->spin_logged);
        }
    }
}

/* The menus' frame drawn: the page (a theme's or the game's), the help line, the boxes, the cursor, then presented. */
static void menus_draw(ProgramState *state, FrameInput *frame) {
    float sx, sy;
    int i;
    int themed;
    glview_begin();
    /* The whole surface cleared under menus narrower than it (the game's zone in a band or a third). */
    display_menu_frame();
    g_cam_x = -1;
    /* A menu theme draws the page, the monitor and its boxes (theme.h); stopped, the game's menus draw again. */
    themed = theme_active() && !bare_display(frame->page) && theme_draw();
    if (!themed) {
        /* A dialog (Layer="Modal") is drawn over the page it was opened from, which neither lights up nor takes
           presses meanwhile. */
        Layer *under_layer = 0;
        const Page *under = nav_under(&under_layer);
        const Gizmo *bare = bare_display(frame->page);
        if (bare) {
            draw_gizmo(bare, -1000, -1000, 0);
            vidstats_frame();
            display_limit();
            glview_swap();
            return;
        }
        if (under) {
            navbar_place(under_layer, state->branch);
            draw_page(under_layer, under, -1000, -1000, state->branch);
            if (race_monitor_visible()) draw_cam_buttons(-1000, -1000);
            g_cam_x = -1;
        }
        draw_page(frame->layer, frame->page, state->cursor_x, state->cursor_y, state->branch);
        if (!under && race_monitor_visible()) draw_cam_buttons(state->cursor_x, state->cursor_y);
        apps_drag_draw(state->cursor_x, state->cursor_y);
    }
    if (!themed) {
        /* The help line: the port's band (~Help Band), else the game's GENERIC_TOOLTIPGIZMO widgets; the port's own
           messages keep the band. */
        int band = port_on(PORT_HELP_BAND);
        /* (the port's own messages and status in the game's language, porttext.h; the game's through its dictionary) */
        const char *line = state->status[0] ? port_ui_tr(state->status) : apps_message()[0] ? port_ui_tr(apps_message()) : band ? hover_tooltip(frame->layer, frame->page, state->cursor_x, state->cursor_y) : "";
        int shown = 0;
        if (!band && !line[0]) draw_help_gizmos(frame->layer, frame->page, hover_widget(frame->layer, frame->page,
                state->cursor_x, state->cursor_y));
        for (i = 0; i < frame->layer->gizmo_count && !state->status[0]; i++) {
            shown |= str_eq(frame->layer->gizmos[i].kind, "APP_TEXTVALUE_GAMEMESSAGE") && apps_message()[0];
        }
        if (line[0] && !shown) {
            ui_rect(0, 577, 800, 23, RGBA8(0, 0, 0, 170));
            ui_text_box("12fonttest", 8, 577, 784, 23, 'l', state->status[0] || apps_message()[0] ? RGBA8(255, 170, 40, 255) : 0, line);
        }
    }
    if (!themed) tooltip_draw();
    textinput_draw();
    if (!themed) dlbox_draw(state->cursor_x, state->cursor_y);
    /* The port's own controls of steps 3 and 4 (the creation page's boxes, the vote page's REPLAY) are not in the themes'
       page model yet: drawn over a theme too, so that a themed page keeps every function. */
    mpcreate_boxes(g_cb_click, state->cursor_x, state->cursor_y);
    vote_replay_button(g_cb_click, state->cursor_x, state->cursor_y);
    ready_start_band(state->cursor_x, state->cursor_y);
    if (g_porttexts == 1) {
        g_porttexts = 2;
        port_texts_check(ui_text_width, log_line);
    }
    g_cb_click = 0;
    mplobby_line();
    menu_fps_draw();
    ui_to_screen((float)state->cursor_x, (float)state->cursor_y, &sx, &sy);
    /* A PC's gamepad pointing: the game's own cursor taken to the menus' cursor (display.h); the port's cross only
       where the system's pointer cannot be moved (no focus, a test's mouse). */
    if (themed && !port_on(PORT_DRAWN_CURSOR) && !state->pad_points) {
        /* the system's pointer (a theme may hide it, sys.cursor) */
    } else if (port_on(PORT_DRAWN_CURSOR) || (state->pad_points && !display_pad_cursor((int)(sx + 0.5f),
            (int)(sy + 0.5f)))) {
        /* The port's cross at the menus' cursor (the console has no system pointer; port choice ~Drawn Cursor). */
        glview_rect(sx - 6, sy - 1, 12, 2, RGBA8(255, 180, 40, 255));
        glview_rect(sx - 1, sy - 6, 2, 12, RGBA8(255, 180, 40, 255));
    }
    /* The game's frame counter and gauge (Ctrl+F, vidstats.h), then Max Framerate, just before the frame is presented
       (display.h). */
    vidstats_frame();
    trace_stage('c');
    {
        uint64_t t0 = thread_now_us();
        display_limit();
        glview_swap();
        g_menu_swap_us += thread_now_us() - t0;
    }
    trace_stage('d');
    glview_heap_watch("in a menu frame");
}

int main(void) {
    ProgramState state;

    memset(&state, 0, sizeof(state));
    state.cursor_x = 120;
    state.cursor_y = 240;
    state.running = 1;
    g_menu = &state.menu;
    state.nav.branch = &state.branch;
    state.nav.running = &state.running;
    state.nav.status = state.status;
    state.nav.cap = sizeof(state.status);
    g_seq.status = state.status;
    g_seq.status_cap = sizeof(state.status);

    machine_start();
    start_step("the game's folder and the mods' archives");
    /* The game folder, then its display keys (Config.ini, read once as the game reads them when it opens the video):
       the renderer may take them when it opens (display.h). */
    game_root_find(&state);
    mods_start(state.root);
    start_step("the window and the renderer");
    if (!display_open(state.root)) return 0;
    start_step("the menus' file, its pictures and fonts");
    if (!menus_read(&state)) return 0;
    menus_start(&state);
    content_start(&state);
    start_step("the start's tests and the series' scan");
    startup_tests_run();
    rfm_scan_log();
    start_step("the controls and the sound");
    controls_and_sound_start(&state);
    /* A menu theme (port choice ~Menu Theme, theme.h): none by default, the game's menus. */
    start_step("the menu theme, then the first frame");
    g_th_nav = &state.nav;
    if (!ded_on()) theme_start(state.root, &k_theme_host, log_line);

    while (state.running) {
        FrameInput frame;
        start_first_frame_mark();
        /* The dedicated server's loop at its rate, its circuits, the steps' damage it does not draw, its end (dedicated.h). */
        if (ded_turn()) {
            state.running = 0;
            continue;
        }
        /* The multiplayer's datagrams in and out (net.h): between the frames' steps (none runs here). */
        net_frame();
        if (net_session_lost()) session_lost(&state);
        memset(&frame, 0, sizeof(frame));
        frame.layer = nav_layer();
        frame.page = nav_page();
        frame.gestures = 1;
        if (ded_on()) {
            dedicated_input(&frame);
        } else {
            frame_inputs(&state, &frame);
            if (!race_active() && cartool_studio()) {
                car_tool_frame(&state);
                state.prev_buttons = frame.pad.buttons;
                continue;
            }
            if (race_driving()) {
                driving_frame(&state, &frame);
                state.prev_buttons = frame.pad.buttons;
                continue;
            }
            menus_input(&state, &frame);
        }
        state.prev_buttons = frame.pad.buttons;
        state.prev_touch = frame.touching;
        state.prev_ptr = frame.ptr_buttons;
        requests_frame(&state);
        session_change(&state);
        /* A series with menus of its own just opened (~Mod Menus 1): they replace the old ones before the frame
           goes on. */
        if (apps_menus_changed()) menus_reload(&state, &frame);
        frame.layer = nav_layer();
        frame.page = nav_page();
        navbar_place(frame.layer, state.branch);
        apps_set_game_mode(nav_game_mode());
        page_shown_check();
        menus_frame_steps(&state);
        /* The dedicated program draws nothing. */
        if (ded_on()) continue;
        menus_draw(&state, &frame);
    }

    TRACE(2, "Entered leave()");
    theme_shutdown();
    /* A session still loaded is left as the game leaves it when it closes (DynMan::Post: the weekend's gains). */
    if (race_active()) leave_session();
    /* the multiplayer's session closed and the router's ports given back before the program ends */
    net_shutdown();
    apps_exit_save();
    race_unload();
    {
        /* ~AI Player Physics: the models made and freed over the run (as many freed as made). */
        char note[256];
        if (phys_full_note(note, sizeof(note))) log_line(note);
    }
    sound_shutdown();
    ui_shutdown();
    movie_set_library(0);
    mas_free(&state.library);
    menu_free(&state.menu);
    spin_shutdown();
    glview_shutdown();
    plat_exit();
    return 0;
}

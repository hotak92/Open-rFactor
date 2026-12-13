/* SPDX-License-Identifier: MPL-2.0 */
/* Copyright (c) 2026 retromodding90 and the Open-rFactor contributors */
/* The platform layer on the PC (plat.h), everything but the files (plat_pc_fs.c) and the inputs (plat_pc_input.c):
   the machine and its settings, the log, the memory, the threads and the clock (with the word of the game's random
   generator kept per thread), the sound output (SDL3) and the system's keyboard (SDL3 text input).
   docs/PORTING_PC.md, "The PC platform layer (`src/platform`)". */
#include "plat.h"
#include "ascii.h"
#include "dedicated.h"
#include "exitlist.h"
#include "lang.h"
#include "pc.h"
#include "port.h"
#include "steerfile.h"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>
#include <mmsystem.h>
#include <xmmintrin.h>
/* after windows.h, which it includes: WIN32_LEAN_AND_MEAN first */
#include "orf_console.h"

#include <SDL3/SDL.h>
/* The program's main is the game's (main.c): SDL only declares SDL_SetMainReady here. */
#define SDL_MAIN_HANDLED
#include <SDL3/SDL_main.h>

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* ---- settings: rfpc.ini, then the command line ---- */

/* rfpc.ini's keys, the window's and the options', and the port's choices the launcher writes there (~Name, one a
   choice: 143 today). */
#define SETTINGS_MAX 320
static struct {
    char key[48];
    char value[512];
} g_set[SETTINGS_MAX];
static int g_set_n;
static char g_exe_dir[MAX_PATH * 3];

static void setting_put(const char *key, const char *value) {
    int i;
    for (i = 0; i < g_set_n; i++) {
        if (_stricmp(g_set[i].key, key) == 0) break;
    }
    if (i == g_set_n) {
        if (g_set_n >= SETTINGS_MAX) return;
        g_set_n++;
    }
    snprintf(g_set[i].key, sizeof(g_set[i].key), "%s", key);
    snprintf(g_set[i].value, sizeof(g_set[i].value), "%s", value);
}

const char *pc_setting(const char *key, const char *def) {
    int i;
    for (i = 0; i < g_set_n; i++) {
        if (_stricmp(g_set[i].key, key) == 0) return g_set[i].value;
    }
    return def;
}

int pc_setting_int(const char *key, int def) {
    const char *v = pc_setting(key, 0);
    return v && v[0] ? atoi(v) : def;
}

int pc_setting_given(const char *key) {
    const char *v = pc_setting(key, 0);
    return v && v[0];
}

const char *pc_exe_dir(void) {
    return g_exe_dir;
}

static void settings_read_ini(void) {
    char path[sizeof(g_exe_dir) + 16];
    wchar_t *wpath;
    FILE *f;
    char line[640];
    snprintf(path, sizeof(path), "%s/rfpc.ini", g_exe_dir);
    wpath = pc_wide(path);
    f = wpath ? _wfopen(wpath, L"rb") : 0;
    free(wpath);
    if (!f) return;
    while (fgets(line, sizeof(line), f)) {
        char *s = trim_blanks(line), *eq;
        if (!s[0] || s[0] == ';' || s[0] == '#' || s[0] == '[') continue;
        eq = strchr(s, '=');
        if (!eq) continue;
        *eq = 0;
        s = trim_blanks(s);
        eq = trim_blanks(eq + 1);
        if (eq[0] == '"' && eq[1] && eq[strlen(eq) - 1] == '"') {
            eq[strlen(eq) - 1] = 0;
            eq++;
        }
        setting_put(s, eq);
    }
    fclose(f);
}

/* "--key value", "--key" alone (1); two short names: --root (GameRoot), --run (RunDir). */
static void settings_read_args(void) {
    int argc = 0, i;
    wchar_t **argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (!argv) return;
    for (i = 1; i < argc; i++) {
        char arg[512], value[512];
        const char *key;
        if (!pc_utf8(argv[i], arg, sizeof(arg)) || strncmp(arg, "--", 2) != 0) continue;
        key = arg + 2;
        if (_stricmp(key, "root") == 0) key = "GameRoot";
        else if (_stricmp(key, "run") == 0) key = "RunDir";
        if (i + 1 < argc && wcsncmp(argv[i + 1], L"--", 2) != 0 && pc_utf8(argv[i + 1], value, sizeof(value))) {
            setting_put(key, value);
            i++;
        } else {
            setting_put(key, "1");
        }
    }
    LocalFree(argv);
}

/* The port's choices given in rfpc.ini or on the command line ("~Dynamic Shadows=0", the lines the launcher writes):
   each the machine's value of its choice for this run (port_override, as FovBelow34 is), set before any choice is read.
   A profile's rfvita_options.ini keeps the priority over it, as over the table (port.h). An unknown key is said. */
static void settings_port_choices(void) {
    char line[900];
    size_t n = 0;
    int i, c, count = 0;
    for (i = 0; i < g_set_n; i++) {
        if (g_set[i].key[0] != '~') continue;
        for (c = 0; c < PORT_CHOICES && _stricmp(port_key((PortChoice)c), g_set[i].key) != 0; c++) {
        }
        if (c == PORT_CHOICES) {
            pc_log("rfpc: rfpc.ini: %s is not a port choice (game/port.h): not read", g_set[i].key);
            continue;
        }
        port_override((PortChoice)c, (float)atof(g_set[i].value));
        count++;
        if (n < sizeof(line))
            n += (size_t)snprintf(line + n, sizeof(line) - n, "%s%s %g", n ? ", " : "", g_set[i].key, (double)port_fixed((PortChoice)c));
    }
    if (count)
        pc_log("rfpc: rfpc.ini sets %d port choices (the machine's value; a profile's rfvita_options.ini keeps the priority): %s%s", count, line,
               n >= sizeof(line) ? "..." : "");
}

/* ---- the log ---- */

static void (*g_log_fn)(const char *line);
static char *g_log_early;
static size_t g_log_early_len;
static int g_log_quiet; /* the early lines, already shown, going to log.txt */

void plat_log_echo(const char *line) {
    /* The console when there is one (orf_console: rfpc.exe is a window program), and the debugger's output. */
    if (g_log_quiet) return;
    fputs(line, stdout);
    fputc('\n', stdout);
    fflush(stdout);
    OutputDebugStringA(line);
    OutputDebugStringA("\n");
}

void pc_log(const char *fmt, ...) {
    char line[1024];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(line, sizeof(line), fmt, ap);
    va_end(ap);
    if (g_log_fn) {
        g_log_fn(line);
        return;
    }
    plat_log_echo(line);
    {
        size_t n = strlen(line);
        char *p = realloc(g_log_early, g_log_early_len + n + 2);
        if (!p) return;
        g_log_early = p;
        memcpy(p + g_log_early_len, line, n + 1);
        g_log_early_len += n + 1;
    }
}

void pc_log_attach(void (*fn)(const char *line)) {
    size_t at = 0;
    g_log_fn = fn;
    if (!fn) return;
    g_log_quiet = 1;
    while (at < g_log_early_len) {
        fn(g_log_early + at);
        at += strlen(g_log_early + at) + 1;
    }
    g_log_quiet = 0;
    free(g_log_early);
    g_log_early = 0;
    g_log_early_len = 0;
}

void pc_fatal(const char *title, const char *text) {
    pc_log("rfpc: %s: %s", title, text);
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, title, text, pc_window());
}

static char g_gfx_refusal[320];

void pc_gfx_refusal(const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(g_gfx_refusal, sizeof(g_gfx_refusal), fmt, ap);
    va_end(ap);
}

const char *pc_gfx_refusal_text(void) {
    return g_gfx_refusal;
}

void plat_message_box(const char *title, const char *text) {
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_INFORMATION, title, text, pc_window());
}

/* ---- the machine ---- */

static LARGE_INTEGER g_qpc_freq, g_qpc_start;

int plat_id(void) {
    return PLAT_PC;
}

void pc_roots_init(void);   /* plat_pc_fs.c */
int pc_game_root_ok(void);  /* plat_pc_fs.c */
int pc_game_root_found(void); /* plat_pc_fs.c */

/* The command line after the program's name, in UTF-8 (plat.h): the game's words ("trace=N", "+logtime", "+fullproc",
   "+highprio") are looked for anywhere in it, as WinMain looks for them in lpCmdLine. */
static char g_cmdline[2048];

static void command_line_read(void) {
    const wchar_t *w = GetCommandLineW();
    int quoted = 0;
    if (!w) return;
    /* The program's name: up to the first blank outside quotes (lpCmdLine leaves it out). */
    while (*w && (quoted || (*w != L' ' && *w != L'\t'))) {
        if (*w == L'"') quoted = !quoted;
        w++;
    }
    while (*w == L' ' || *w == L'\t') w++;
    if (!pc_utf8(w, g_cmdline, sizeof(g_cmdline))) g_cmdline[0] = 0;
}

const char *plat_command_line(void) {
    return g_cmdline;
}

/* The mod archives the player turned off (plat.h, game/modfs.h): rfpc.ini's DisabledMods (or --DisabledMods), their file
   names in the game's Mods folder with '|' between them, as Open-rFactor.exe's Mods page writes it; the archives stay
   where they are. */
const char *plat_mods_disabled(void) {
    const char *v = pc_setting("DisabledMods", 0);
    return v ? v : "";
}

/* The showroom picked (plat.h, port choice ~Showroom): rfpc.ini's Showroom (or --Showroom), a pack's name in the game's
   Mods\Showrooms as Open-rFactor.exe's Mods page writes it; none: each series' own, the game's. */
const char *plat_showroom(void) {
    const char *v = pc_setting("Showroom", 0);
    return v ? v : "";
}

/* The force feedback's recorder (plat.h, game/ffbrec.h; docs/PORTING_PC.md, "The force feedback's recorder"):
   rfpc.ini's FFBRecord (off by default), FFBRecordMarkKey (a DIK code: Scroll Lock by default, 0 none) and
   FFBRecordMarkButton (the steering wheel's button, 0 none), as the launcher's card "Force feedback" writes them; the
   build's version (platforms/pc/cmake/version.cmake). */
#if defined(__has_include)
#if __has_include("orf_version.h")
#include "orf_version.h"
#endif
#endif
#ifndef ORF_VERSION_TEXT
#define ORF_VERSION_TEXT "unknown"
#endif
#ifndef ORF_VERSION_NUMBER
#define ORF_VERSION_NUMBER "0.0.0"
#endif
void plat_ffb_record_settings(PlatFfbRecordSettings *out) {
    int k = pc_setting_int("FFBRecordMarkKey", 70), b = pc_setting_int("FFBRecordMarkButton", 0);
    memset(out, 0, sizeof(*out));
    out->on = pc_setting_int("FFBRecord", 0) != 0;
    out->mark_key = k > 0 && k < 256 ? k : 0;
    out->mark_button = b > 0 && b <= PLAT_JOY_BUTTONS ? b : 0;
    snprintf(out->version, sizeof(out->version), "rfpc %s", ORF_VERSION_TEXT);
}

/* The animated pit crew's sets (game/crew.h): rfpc.ini's PitCrewDir (or --PitCrewDir), a folder of sets outside the
   game's files; relative to rfpc.exe's folder unless absolute. Without the key, pitcrew beside rfpc.exe (the pack of
   packs/pitcrew, copied there by the build); the key given empty: none (the game's crew). */
const char *plat_pit_crew_dir(void) {
    static char dir[1024];
    const char *d = pc_setting("PitCrewDir", 0);
    if (!d) d = "pitcrew";
    if (!d[0]) return "";
    if (d[0] == '/' || d[0] == '\\' || (d[0] && d[1] == ':')) snprintf(dir, sizeof(dir), "%s", d);
    else snprintf(dir, sizeof(dir), "%s/%s", pc_exe_dir(), d);
    return dir;
}

/* The player's steering files (game/steering.c): Steering beside rfpc.exe, the folder the launcher writes them in. */
const char *plat_steering_dir(void) {
    static char dir[1024];
    snprintf(dir, sizeof(dir), "%s/Steering", pc_exe_dir());
    return dir;
}

/* The player's wiper files (Car Tool's wipertool.c, spin.c): Wipers beside rfpc.exe (and cartool.exe), the folder the
   wiper tool writes them in. */
const char *plat_wipers_dir(void) {
    static char dir[1024];
    snprintf(dir, sizeof(dir), "%s/Wipers", pc_exe_dir());
    return dir;
}

/* The steering pack of the game's cars (packs/steering), copied beside rfpc.exe by the build. */
const char *plat_steering_pack_dir(void) {
    static char dir[1024];
    snprintf(dir, sizeof(dir), "%s/" STEER_PACK_DIR, pc_exe_dir());
    return dir;
}

/* The port's weather sounds (game/sound.c): rfpc.ini's WeatherDir (or --WeatherDir), relative to rfpc.exe's folder
   unless absolute; without the key, weather beside rfpc.exe (packs/weather, copied there by the build); given empty:
   none. */
const char *plat_weather_dir(void) {
    static char dir[1024];
    const char *d = pc_setting("WeatherDir", 0);
    if (!d) d = "weather";
    if (!d[0]) return "";
    if (d[0] == '/' || d[0] == '\\' || (d[0] && d[1] == ':')) snprintf(dir, sizeof(dir), "%s", d);
    else snprintf(dir, sizeof(dir), "%s/%s", pc_exe_dir(), d);
    return dir;
}

/* The menu themes (game/theme.h; port choice ~Menu Theme): rfpc.ini's ThemesDir, a folder relative to rfpc.exe's unless
   absolute; without the key, themes beside rfpc.exe (the repository's themes/, copied there by the build); given empty:
   none. The theme chosen: rfpc.ini's MenuTheme (the launcher writes it), "" without. */
const char *plat_themes_dir(void) {
    static char dir[1024];
    const char *d = pc_setting("ThemesDir", 0);
    if (!d) d = "themes";
    if (!d[0]) return "";
    if (d[0] == '/' || d[0] == '\\' || (d[0] && d[1] == ':')) snprintf(dir, sizeof(dir), "%s", d);
    else snprintf(dir, sizeof(dir), "%s/%s", pc_exe_dir(), d);
    return dir;
}

const char *plat_menu_theme(void) {
    const char *t = pc_setting("MenuTheme", 0);
    return t ? t : "";
}

uint32_t plat_tick_ms(void) {
    return (uint32_t)GetTickCount();
}

/* A test run (an autotest.txt in the port's folder): TestVolume, and no single instance (the tests run several copies of
   the program at once, each in its own folder). */
int pc_test_run(void) {
    char path[1024];
    PlatStat st;
    snprintf(path, sizeof(path), "%s/autotest.txt", plat_port_dir());
    return plat_stat(path, &st) == 0;
}

int pc_test_word(const char *word) {
    char path[1024], text[8192];
    int fd, n;
    snprintf(path, sizeof(path), "%s/autotest.txt", plat_port_dir());
    fd = plat_open(path, PLAT_O_READ);
    if (fd < 0) return 0;
    n = plat_read(fd, text, sizeof(text) - 1);
    plat_close(fd);
    text[n > 0 ? n : 0] = 0;
    return strstr(text, word) != 0;
}

/* One rFactor at a time, as the game (OSMan::Enter; spec_finitions_pc 2.1): the named mutex of the game taken at the
   start; already there (the game, or this program, running): the game's message box over the desktop, and the end. The
   game also turns the system's screen saver off for its run (and back on at its end); SDL keeps the screen saver and
   the screen's sleep away while its video runs, without touching the system's setting. */
static HANDLE g_instance;

/* "+dedicated" as a whole word of the command line (dedicated_public.c reads it the same way). */
static int dedicated_word(void) {
    const char *c = g_cmdline, *p = c;
    while ((p = strstr(p, "+dedicated")) != 0) {
        if ((p == c || p[-1] == ' ' || p[-1] == '"') && (p[10] == 0 || p[10] == ' ' || p[10] == '"')) return 1;
        p += 10;
    }
    return 0;
}

/* The dedicated program (dedicated.exe: dedicated.h ded_program), or rfpc.exe given the game's word +dedicated, which it
   only answers (the dedicated server is dedicated.exe: main.c ends it at its start): no single instance's mutex, none of
   SDL's gamepads, joysticks or sound, no game controller read. */
int pc_dedicated(void) {
    return ded_program() || dedicated_word();
}

static void single_instance(void) {
    /* The dedicated server is the program of rFactor Dedicated.exe, which takes no named mutex at all (its start opens
       no rFactor_APP_MUTEX_; its CreateMutexA calls are the unnamed locks of its threads): the game starts while the
       dedicated server runs, beside it, and joins it; several dedicated servers run at once, each in its own folder
       (spec_multijoueur 7.3). The game keeps its one instance. */
    if (pc_dedicated()) {
        pc_log(ded_program() ? "rfpc: the dedicated program: no single instance's mutex (rFactor Dedicated.exe takes none)"
                             : "rfpc: +dedicated: no single instance's mutex (the dedicated server is dedicated.exe: this program ends)");
        return;
    }
    /* TestSingleInstance=1 takes it in a test run too (to try the rule). */
    if (pc_test_run() && !pc_setting_int("TestSingleInstance", 0)) {
        pc_log("rfpc: test run (autotest.txt): the single instance's mutex not taken");
        return;
    }
    g_instance = CreateMutexA(0, TRUE, "Global\\rFactor_APP_MUTEX_");
    if (!g_instance || GetLastError() == ERROR_ALREADY_EXISTS) {
        pc_log("rfpc: Another instance of rFactor is already running.");
        MessageBoxA(GetDesktopWindow(), "Another instance of rFactor is already running.", "Error", MB_OK);
        if (g_instance) CloseHandle(g_instance);
        timeEndPeriod(1);
        ExitProcess(1);
    }
}

/* The game's words for the process (WinMain): "+highprio" puts it in the high priority class. Without "+fullproc" the
   game holds itself to the first processor of its mask; the PC always runs on all of them (step E: a limit of 2006
   lifted, docs/PORTING_PC.md 1), as with "+fullproc". */
static void process_words(void) {
    if (strstr(g_cmdline, "+highprio")) {
        SetPriorityClass(GetCurrentProcess(), HIGH_PRIORITY_CLASS);
        pc_log("rfpc: +highprio: the process in the high priority class");
    }
    if (strstr(g_cmdline, "+fullproc")) pc_log("rfpc: +fullproc: every processor (the PC's way in any case)");
}

void plat_start(void) {
    wchar_t wexe[MAX_PATH * 2];
    DWORD n;
    orf_console();
    SetConsoleOutputCP(CP_UTF8);
    QueryPerformanceFrequency(&g_qpc_freq);
    QueryPerformanceCounter(&g_qpc_start);
    /* Sleeps of a millisecond (thread_sleep_us falls back on Sleep where high-resolution timers are missing). */
    timeBeginPeriod(1);
    /* A crash said in log.txt from now on (plat_pc_crash.c). */
    pc_crash_install();

    n = GetModuleFileNameW(0, wexe, (DWORD)(sizeof(wexe) / sizeof(wexe[0])));
    if (n > 0 && n < sizeof(wexe) / sizeof(wexe[0])) {
        wchar_t *slash = wcsrchr(wexe, L'\\');
        if (slash) *slash = 0;
        /* Relative paths (run/ by default) are taken from the program's folder whatever the folder it was started
           from. */
        SetCurrentDirectoryW(wexe);
        pc_utf8(wexe, g_exe_dir, sizeof(g_exe_dir));
        for (char *c = g_exe_dir; *c; c++) {
            if (*c == '\\') *c = '/';
        }
    }
    settings_read_ini();
    settings_read_args();
    settings_port_choices();
    command_line_read();
    /* The processor's time by function, when SampleEvery asks it (plat_pc_sample.c, a test tool). */
    pc_sample_init();
    /* The version first (VERSION and the revision, platforms/pc/cmake/version.cmake); the project's mention follows,
       every machine's (main.c, game/project.h). */
    pc_log("rfpc %s", ORF_VERSION_TEXT);
    pc_roots_init();
    single_instance();
    process_words();

    SDL_SetMainReady();
    SDL_SetAppMetadata("rFactor (Open-rFactor PC)", ORF_VERSION_NUMBER, "org.openrfactor.rfpc");
    /* The game's controllers are DirectInput's, opened exclusively by plat_pc_dinput.c as the game opens them: SDL
       keeps out of DirectInput (its joysticks would take the same devices exclusively) and has no haptics here. Its
       gamepads (XInput, HIDAPI) only give the pad of the menus. */
    SDL_SetHint(SDL_HINT_JOYSTICK_DIRECTINPUT, "0");
    /* The dedicated program (+dedicated, spec_multijoueur 7.4) imports neither DirectInput nor Direct3D and opens no
       sound output: none of SDL's gamepads, joysticks or sound here. */
    if (!SDL_Init(pc_dedicated() ? 0 : SDL_INIT_GAMEPAD | SDL_INIT_JOYSTICK | SDL_INIT_AUDIO))
        pc_log("rfpc: SDL_Init: %s", SDL_GetError());
    /* No GameRoot (rfpc.ini, --root) and rfpc.exe is not inside an installation: there is nothing to read, in a
       window or not. A message box that says where to give the game's folder, and the end. */
    if (!pc_game_root_found()) {
        char text[900];
        snprintf(text, sizeof(text),
                 "No rFactor 1 installation found: no folder above \"%s\" holds UIData\\UI.OSC.\n\nPut rfpc in your "
                 "rFactor folder, or give the game's folder with GameRoot=<folder> in rfpc.ini beside rfpc.exe, or with "
                 "--root <folder>.",
                 pc_exe_dir());
        pc_fatal("Open-rFactor", text);
        plat_exit();
    }
    /* A GameRoot without UIData/UI.OSC: the game says so itself on the screen (show_message, main.c), and waits for
       Start; with no window (Headless) nothing would show it: a message box instead, and the end. */
    if (!pc_game_root_ok() && pc_setting_int("Headless", 0)) {
        char text[700];
        snprintf(text, sizeof(text),
                 "rFactor not found in \"%s\" (UIData/UI.OSC is missing).\n\nGive the game's folder in rfpc.ini "
                 "(GameRoot=...) beside rfpc.exe, or with --root <folder>.",
                 plat_game_root(0));
        pc_fatal("Open-rFactor", text);
        plat_exit();
    }
    pc_userdata_setup();
    pc_log("rfpc: %d logical cores, %s", thread_core_count(), pc_setting_int("Headless", 0) ? "headless (no window)" : "window");
    /* The game's controllers (HWInput::Setup): once its window exists, on it (pc_joy_window); without a window
       (Headless), here, on the port's message-only window. The dedicated program has none: no device enumerated, no
       force feedback. */
    if (pc_dedicated())
        pc_log(ded_program() ? "rfpc: the dedicated program: no game controller read, no force feedback, no sound device"
                             : "rfpc: +dedicated: no game controller read, no sound device (this program ends at its start)");
    else if (pc_setting_int("Headless", 0)) pc_joy_start();
}

static void (*g_exit_fn)(void);

void pc_on_exit(void (*fn)(void)) {
    g_exit_fn = fn;
}

static void audio_stop_writers(void);

/* The common code's functions run first at plat_exit (plat.h). */
static ExitFn g_at_exit[EXIT_LIST_MAX];

void plat_at_exit(void (*fn)(void)) {
    exit_list_add(g_at_exit, fn);
}

void plat_exit(void) {
    void (*fn)(void) = g_exit_fn;
    pc_sample_report();
    exit_list_run(g_at_exit);
    g_exit_fn = 0;
    /* The mixer's thread out of the sound output before SDL_Quit frees it (it would read a freed stream: the end of
       a run stopped by an access violation, now and then). */
    audio_stop_writers();
    if (fn) fn();
    pc_joy_shutdown();
    fflush(stdout);
    SDL_Quit();
    timeEndPeriod(1);
    /* OSMan::Exit: the single instance's mutex given back. */
    if (g_instance) CloseHandle(g_instance);
    ExitProcess(0);
}

void plat_exit_now(void) {
    /* (no DLL's detach nor thread's end waited for: the main thread may hold the renderer's or the heap's locks) */
    fflush(stdout);
    if (g_instance) CloseHandle(g_instance);
    TerminateProcess(GetCurrentProcess(), 0);
}

const char *plat_emulator_words(void) {
    return 0;
}

/* ---- memory: the system's heap, no floor, no space of its own (port.h's PC column) ---- */

size_t plat_heap_size(void) {
    return 0;
}

size_t plat_heap_used(void) {
    return 0;
}

int plat_heap_info(PlatHeap *out) {
    memset(out, 0, sizeof(*out));
    return 0;
}

void plat_large_info(PlatLarge *out) {
    memset(out, 0, sizeof(*out));
}

void *plat_large_malloc(size_t size) {
    return malloc(size ? size : 1);
}

size_t plat_block_size(void *p) {
    return p ? _msize(p) : 0;
}

int plat_block_range(uintptr_t addr, uintptr_t *lo, uintptr_t *hi) {
    (void)addr;
    (void)lo;
    (void)hi;
    return 0;
}

void *plat_mspace_create(void *block, size_t size) {
    (void)block;
    (void)size;
    return 0;
}

void plat_mspace_destroy(void *ms) {
    (void)ms;
}

void *plat_mspace_malloc(void *ms, size_t size) {
    (void)ms;
    (void)size;
    return 0;
}

void *plat_mspace_realloc(void *ms, void *p, size_t size) {
    (void)ms;
    (void)p;
    (void)size;
    return 0;
}

void plat_mspace_free(void *ms, void *p) {
    (void)ms;
    (void)p;
}

/* ---- libraries (the AI's plugin, ai_plugin.c; docs/AI_PLUGIN.md) ---- */

void *plat_lib_open(const char *path) {
    /* What the library needs is taken from its own folder and from the system's, never from the current folder nor
       from the PATH. */
    wchar_t *w = pc_wide(path);
    HMODULE lib = w ? LoadLibraryExW(w, 0, LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_DEFAULT_DIRS) : 0;
    free(w);
    return (void *)lib;
}

void *plat_lib_symbol(void *lib, const char *name) {
    FARPROC fn = lib ? GetProcAddress((HMODULE)lib, name) : 0;
    return (void *)(void (*)(void))fn;
}

void plat_lib_close(void *lib) {
    if (lib) FreeLibrary((HMODULE)lib);
}

/* ---- clock and dates ---- */

long long plat_unix_time(void) {
    return (long long)time(0);
}

void plat_local_date(PlatDate *out) {
    SYSTEMTIME st;
    GetLocalTime(&st);
    out->year = st.wYear;
    out->month = st.wMonth;
    out->day = st.wDay;
    out->hour = st.wHour;
    out->minute = st.wMinute;
    out->second = st.wSecond;
}

/* The microseconds since the first call. At the counter's usual 10 MHz the two divisions by its frequency come to one
   by 10, the same figure (d = q f + r: q 10^6 + r / 10), which the compiler makes a multiplication: the clock is read
   thousands of times a frame (the parts' costs of the "prof" lines). */
uint64_t thread_now_us(void) {
    LARGE_INTEGER now;
    uint64_t d, f = (uint64_t)g_qpc_freq.QuadPart;
    if (!f) {
        QueryPerformanceFrequency(&g_qpc_freq);
        QueryPerformanceCounter(&g_qpc_start);
        f = (uint64_t)g_qpc_freq.QuadPart;
    }
    QueryPerformanceCounter(&now);
    d = (uint64_t)(now.QuadPart - g_qpc_start.QuadPart);
    if (f == 10000000u) return d / 10u;
    return d / f * 1000000u + d % f * 1000000u / f;
}

#ifndef CREATE_WAITABLE_TIMER_HIGH_RESOLUTION
#define CREATE_WAITABLE_TIMER_HIGH_RESOLUTION 0x00000002
#endif

void thread_sleep_us(unsigned us) {
    static _Thread_local HANDLE timer;
    static _Thread_local int tried;
    if (!us) {
        SwitchToThread();
        return;
    }
    if (!tried) {
        tried = 1;
        timer = CreateWaitableTimerExW(0, 0, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
    }
    if (timer) {
        LARGE_INTEGER due;
        due.QuadPart = -(LONGLONG)us * 10;
        if (SetWaitableTimer(timer, &due, 0, 0, 0, FALSE)) {
            WaitForSingleObject(timer, INFINITE);
            return;
        }
    }
    Sleep((us + 999u) / 1000u);
}

/* ---- the word of the game's random generator (gamerand.h), one per thread, 1 in a new thread ---- */

static _Thread_local unsigned long long t_rand_next = 1;

unsigned long long *thread_rand_state(void) {
    return &t_rand_next;
}

/* ---- threads ---- */

typedef struct PcThread {
    HANDLE h;
    DWORD tid;
    void (*fn)(void *arg);
    void *arg;
    char name[32];
} PcThread;

/* The machine's logical cores, held to those the process may run on when whoever started it limited its affinity (a
   measure on a few cores: tools/perf_bench.py --affinity; one group of 64 at most, the affinity's reach). */
int thread_core_count(void) {
    DWORD n = GetActiveProcessorCount(ALL_PROCESSOR_GROUPS);
    DWORD_PTR mine = 0, all = 0;
    if (n <= 64 && GetProcessAffinityMask(GetCurrentProcess(), &mine, &all) && mine) {
        DWORD bits = 0;
        for (; mine; mine &= mine - 1) bits++;
        if (bits < n) n = bits;
    }
    return n > 0 ? (int)n : 1;
}

static DWORD WINAPI thread_entry(LPVOID p) {
    PcThread *t = (PcThread *)p;
    pc_sample_thread_self(t->name);
    t->fn(t->arg);
    pc_sample_thread_end();
    return 0;
}

static void thread_name(HANDLE h, const char *name) {
    typedef HRESULT(WINAPI * SetDesc)(HANDLE, PCWSTR);
    static SetDesc set;
    static int looked;
    wchar_t *w;
    if (!looked) {
        looked = 1;
        set = (SetDesc)(void (*)(void))GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "SetThreadDescription");
    }
    if (!set || !name) return;
    w = pc_wide(name);
    if (w) set(h, w);
    free(w);
}

/* A core of the PC is a hint (the ideal processor), never a hard affinity: the system's scheduler knows the machine
   (hybrid cores, other programs) better than a fixed binding. */
static void ideal_core(HANDLE h, int core) {
    if (core >= 0 && core < thread_core_count()) SetThreadIdealProcessor(h, (DWORD)core);
}

int thread_create_prio(Thread *t, const char *name, void (*fn)(void *arg), void *arg, int core, int stack_bytes, int prio) {
    PcThread *p = calloc(1, sizeof(*p));
    int level;
    t->id = -1;
    if (!p) return -1;
    p->fn = fn;
    p->arg = arg;
    snprintf(p->name, sizeof(p->name), "%s", name ? name : "thread");
    /* The stack sizes are the Vita's (32 KiB for the sound's mixer): on x64 the frames are larger and the system's
       calls (SDL, the C library) deeper, so the PC reserves at least 1 MiB, the system's default (address space; the
       pages are taken as they are used). */
    if (stack_bytes < (1 << 20)) stack_bytes = 1 << 20;
    p->h = CreateThread(0, (SIZE_T)stack_bytes, thread_entry, p, CREATE_SUSPENDED | STACK_SIZE_PARAM_IS_A_RESERVATION, &p->tid);
    if (!p->h) {
        free(p);
        return -1;
    }
    if (prio == THREAD_PRIO_SOUND_OUT) level = THREAD_PRIORITY_HIGHEST;
    else if (prio == THREAD_PRIO_SOUND_FEED) level = THREAD_PRIORITY_ABOVE_NORMAL;
    else level = GetThreadPriority(GetCurrentThread());
    if (level != THREAD_PRIORITY_ERROR_RETURN) SetThreadPriority(p->h, level);
    ideal_core(p->h, core);
    thread_name(p->h, name);
    t->id = (intptr_t)p;
    ResumeThread(p->h);
    return 0;
}

int thread_create(Thread *t, const char *name, void (*fn)(void *arg), void *arg, int core, int stack_bytes) {
    return thread_create_prio(t, name, fn, arg, core, stack_bytes, THREAD_PRIO_CALLER);
}

void thread_join(Thread *t) {
    PcThread *p = (PcThread *)t->id;
    if (t->id <= 0) return;
    WaitForSingleObject(p->h, INFINITE);
    CloseHandle(p->h);
    free(p);
    t->id = -1;
}

void thread_pin_self(int core) {
    ideal_core(GetCurrentThread(), core);
}

int thread_self_is(const Thread *t) {
    return t->id > 0 && ((const PcThread *)t->id)->tid == GetCurrentThreadId();
}

intptr_t thread_self_id(void) {
    return (intptr_t)GetCurrentThreadId();
}

int thread_sema_create(ThreadSema *s, const char *name, int initial) {
    HANDLE h = CreateSemaphoreW(0, initial, 0x7FFFFFFF, 0);
    (void)name;
    s->id = h ? (intptr_t)h : -1;
    return h ? 0 : -1;
}

void thread_sema_post(ThreadSema *s) {
    if (s->id > 0) ReleaseSemaphore((HANDLE)s->id, 1, 0);
}

void thread_sema_wait(ThreadSema *s) {
    if (s->id > 0) WaitForSingleObject((HANDLE)s->id, INFINITE);
}

void thread_sema_free(ThreadSema *s) {
    if (s->id > 0) CloseHandle((HANDLE)s->id);
    s->id = -1;
}

int thread_mutex_create(ThreadMutex *m, const char *name) {
    SRWLOCK *l = malloc(sizeof(*l));
    (void)name;
    m->id = -1;
    if (!l) return -1;
    InitializeSRWLock(l);
    m->id = (intptr_t)l;
    return 0;
}

void thread_mutex_lock(ThreadMutex *m) {
    if (m->id > 0) AcquireSRWLockExclusive((SRWLOCK *)m->id);
}

void thread_mutex_unlock(ThreadMutex *m) {
    if (m->id > 0) ReleaseSRWLockExclusive((SRWLOCK *)m->id);
}

void thread_mutex_free(ThreadMutex *m) {
    if (m->id > 0) free((SRWLOCK *)m->id);
    m->id = -1;
}

/* The SSE control register (rounding, flush to zero, denormals as zero) stands for the Vita's FPSCR. */
void thread_state_get(ThreadState *out) {
    out->fpscr = _mm_getcsr();
    out->rand_next = t_rand_next;
}

void thread_state_set(const ThreadState *in) {
    _mm_setcsr(in->fpscr);
    t_rand_next = in->rand_next;
}

/* ---- the system's keyboard: SDL3 text input over the window ----
   The text typed with the PC's keyboard goes to the box in the game's code page 850 (its fonts and keyboard tables,
   spec_langue 3; a character the page lacks is left out); Enter accepts, Escape cancels (plat_pc_input.c feeds the
   events). Without a window (Headless), 0: the port's own keyboard serves. */

static char g_text[256];
static int g_text_cap, g_text_state = -1;

int plat_text_start(const char *title, const char *initial, int max_len) {
    (void)title;
    /* No window, or the menus driven by a gamepad: the port's keyboard, drawn and driven by the pad (textinput.c). */
    if (!pc_window() || pc_gamepad_last()) return 0;
    if (max_len > (int)sizeof(g_text) - 1) max_len = (int)sizeof(g_text) - 1;
    g_text_cap = max_len;
    snprintf(g_text, sizeof(g_text), "%.*s", max_len, initial ? initial : "");
    g_text_state = PLAT_TEXT_RUNNING;
    SDL_StartTextInput(pc_window());
    return 1;
}

void plat_text_cancel(void) {
    if (g_text_state == PLAT_TEXT_RUNNING) g_text_state = PLAT_TEXT_CANCEL;
}

int plat_text_poll(char *out, size_t cap) {
    int state = g_text_state;
    if (state == PLAT_TEXT_RUNNING) return PLAT_TEXT_RUNNING;
    if (state < 0) return PLAT_TEXT_GONE;
    if (cap) snprintf(out, cap, "%s", g_text);
    g_text_state = -1;
    if (pc_window()) SDL_StopTextInput(pc_window());
    return state;
}

int pc_text_active(void) {
    return g_text_state == PLAT_TEXT_RUNNING;
}

void pc_text_event(const char *utf8, int key) {
    size_t n;
    if (g_text_state != PLAT_TEXT_RUNNING) return;
    n = strlen(g_text);
    if (utf8) {
        const unsigned char *s = (const unsigned char *)utf8;
        while (*s && (int)n < g_text_cap) {
            unsigned u;
            int c;
            if (*s < 0x80) {
                u = *s++;
            } else if (*s < 0xE0) {
                u = ((unsigned)(s[0] & 0x1F) << 6) | (s[1] & 0x3F);
                s += s[1] ? 2 : 1;
            } else if (*s < 0xF0) {
                u = ((unsigned)(s[0] & 0x0F) << 12) | ((unsigned)(s[1] & 0x3F) << 6) | (s[2] & 0x3F);
                s += s[1] && s[2] ? 3 : 1;
            } else {
                u = 0;
                s++;
                while ((*s & 0xC0) == 0x80) s++;
            }
            c = cp850_from_unicode(u);
            if (c) g_text[n++] = (char)c;
        }
        g_text[n] = 0;
    } else if (key == 1 && n) {
        g_text[n - 1] = 0;
    } else if (key == 2) {
        g_text_state = PLAT_TEXT_ENTER;
    } else if (key == 3) {
        g_text_state = PLAT_TEXT_CANCEL;
    }
}

/* ---- sound output: an SDL3 stream on the default device ----
   plat_audio_write queues one block and waits while more than one is queued: the block before is playing, as the
   Vita's output waits for it. */

static SDL_AudioStream *g_audio;
static int g_audio_block;

/* Tests (an autotest.txt in the port's folder): the whole output is turned down to TestVolume per cent (rfpc.ini or
   --TestVolume; 2 by default, 100 leaves it as it is), after the game's own mixing and volumes. Each test build runs
   from a folder of its own, and the Windows mixer, which keeps one volume per program path, starts every new one at
   full volume. A player's game (no autotest.txt) is never turned down. */
static float audio_test_gain(void) {
    char path[1024];
    PlatStat st;
    double pc;
    snprintf(path, sizeof(path), "%s/autotest.txt", plat_port_dir());
    if (plat_stat(path, &st) != 0) return 1.0f;
    pc = atof(pc_setting("TestVolume", "2"));
    if (pc < 0) pc = 0;
    if (pc > 100) pc = 100;
    return (float)(pc / 100.0);
}

int plat_audio_open(int rate, int frames) {
    SDL_AudioSpec spec;
    float gain;
    if (!SDL_WasInit(SDL_INIT_AUDIO) && !SDL_InitSubSystem(SDL_INIT_AUDIO)) {
        pc_log("rfpc: sound: %s", SDL_GetError());
        return 0;
    }
    spec.format = SDL_AUDIO_S16LE;
    spec.channels = 2;
    spec.freq = rate;
    g_audio = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, 0, 0);
    if (!g_audio) {
        pc_log("rfpc: sound: no output (%s)", SDL_GetError());
        return 0;
    }
    g_audio_block = frames * 4;
    gain = audio_test_gain();
    if (gain < 1.0f && !SDL_SetAudioStreamGain(g_audio, gain)) pc_log("rfpc: sound: test volume not set (%s)", SDL_GetError());
    SDL_ResumeAudioStreamDevice(g_audio);
    pc_log("rfpc: sound: %d Hz stereo, blocks of %d frames, device \"%s\"", rate, frames,
           SDL_GetAudioDeviceName(SDL_GetAudioStreamDevice(g_audio)) ? SDL_GetAudioDeviceName(SDL_GetAudioStreamDevice(g_audio)) : "?");
    if (gain < 1.0f) pc_log("rfpc: sound: test (autotest.txt): output turned down to %g %% (TestVolume)", gain * 100.0f);
    return 1;
}

/* The program's end (plat_exit) comes from the main thread at any time (QuitAfter, the window closed), while the
   mixer's thread (audio.c) is inside plat_audio_write: SDL_Quit would free the stream under it. plat_exit raises
   g_audio_stop, then waits until no call is inside (g_audio_in); a call that comes after does nothing. */
static volatile LONG g_audio_stop, g_audio_in;

void plat_audio_write(const int16_t *block) {
    if (!g_audio) return;
    InterlockedIncrement(&g_audio_in);
    while (!InterlockedCompareExchange(&g_audio_stop, 0, 0) && SDL_GetAudioStreamQueued(g_audio) > g_audio_block) thread_sleep_us(1000);
    if (!InterlockedCompareExchange(&g_audio_stop, 0, 0)) SDL_PutAudioStreamData(g_audio, block, g_audio_block);
    InterlockedDecrement(&g_audio_in);
    /* Stopped: the mixer waits here for the end instead of mixing in a loop. */
    if (InterlockedCompareExchange(&g_audio_stop, 0, 0)) Sleep(5);
}

static void audio_stop_writers(void) {
    InterlockedExchange(&g_audio_stop, 1);
    while (InterlockedCompareExchange(&g_audio_in, 0, 0) > 0) Sleep(1);
}

void plat_audio_close(void) {
    if (g_audio) SDL_DestroyAudioStream(g_audio);
    g_audio = 0;
}

/* ---- the system's TrueType text (game/plat.h plat_ttf_atlas; spec_affichage_restes 5.2) ----
   The engine's way of making a font picture with GDI: a 32-bit picture w x h, the text colour white on black; the widest
   and the tallest of the characters measured first; then each character at the pen, a new row (y + its height + 1) when
   the widest would not fit, measured and drawn by DrawText on one line without clipping; its cell = the rectangle DrawText
   measured, widened by the negative part of its C width; the pen goes on by its width plus twice ceil(0.3 x its height).
   The process is not aware of the screen's scaling, as the game: 96 pixels an inch. */
int plat_ttf_atlas(const char *face, int points, int weight, int w, int h, int last, PlatTtfAtlas *out) {
    HDC dc;
    HFONT font, old_font;
    HBITMAP bmp, old_bmp;
    BITMAPINFO bi;
    void *bits = 0;
    int c, maxw = 0, maxh = 0, x = 0, y = 0;
    memset(out, 0, sizeof(*out));
    if (last > 128) last = 128;
    dc = CreateCompatibleDC(0);
    if (!dc) return 0;
    memset(&bi, 0, sizeof(bi));
    bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
    bi.bmiHeader.biWidth = w;
    bi.bmiHeader.biHeight = -h;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bmp = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, 0, 0);
    font = CreateFontA(-MulDiv(points, 96, 72), 0, 0, 0, weight, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                       ANTIALIASED_QUALITY, DEFAULT_PITCH, face);
    if (!bmp || !font || !bits) {
        if (bmp) DeleteObject(bmp);
        if (font) DeleteObject(font);
        DeleteDC(dc);
        return 0;
    }
    old_bmp = (HBITMAP)SelectObject(dc, bmp);
    old_font = (HFONT)SelectObject(dc, font);
    memset(bits, 0, (size_t)w * (size_t)h * 4u);
    SetMapMode(dc, MM_TEXT);
    SetTextColor(dc, RGB(255, 255, 255));
    SetBkColor(dc, RGB(0, 0, 0));
    SetTextAlign(dc, TA_LEFT | TA_TOP);
    for (c = 32; c < last; c++) {
        char s[2] = {(char)c, 0};
        SIZE sz;
        GetTextExtentPoint32A(dc, s, 1, &sz);
        if ((int)(unsigned char)sz.cx > maxw) maxw = (unsigned char)sz.cx;
        if (sz.cy > maxh) maxh = sz.cy;
    }
    for (c = 32; c < last; c++) {
        char s[2] = {(char)c, 0};
        SIZE sz;
        ABCFLOAT abc;
        RECT rc;
        float cneg;
        int gap;
        if (!GetCharABCWidthsFloatA(dc, (UINT)c, (UINT)c, &abc)) {
            INT width = 0;
            GetCharWidth32A(dc, (UINT)c, (UINT)c, &width);
            abc.abcfA = 1.0f;
            abc.abcfB = (float)width;
            abc.abcfC = 1.0f;
        }
        GetTextExtentPoint32A(dc, s, 1, &sz);
        gap = (int)ceil((double)sz.cy * (double)0.3f);
        if (x + maxw > w) {
            x = 0;
            y += sz.cy + 1;
        }
        rc.left = x;
        rc.top = y;
        rc.right = x + sz.cx;
        rc.bottom = y + maxh;
        DrawTextA(dc, s, 1, &rc, DT_CALCRECT | DT_NOCLIP | DT_SINGLELINE);
        DrawTextA(dc, s, 1, &rc, DT_NOCLIP | DT_SINGLELINE);
        x = x + sz.cx + 2 * gap;
        cneg = abc.abcfC > 0.0f ? 0.0f : abc.abcfC;
        out->cell[c].x = (short)rc.left;
        out->cell[c].y = (short)rc.top;
        out->cell[c].h = (unsigned char)(rc.bottom - rc.top);
        out->cell[c].w = (unsigned char)(int)((double)(rc.right - rc.left) - (double)cneg);
    }
    GdiFlush();
    out->w = w;
    out->h = h;
    out->last = last;
    out->bgrx = (uint8_t *)malloc((size_t)w * (size_t)h * 4u);
    if (out->bgrx) memcpy(out->bgrx, bits, (size_t)w * (size_t)h * 4u);
    SelectObject(dc, old_font);
    SelectObject(dc, old_bmp);
    DeleteObject(font);
    DeleteObject(bmp);
    DeleteDC(dc);
    return out->bgrx != 0;
}
/* SPDX-License-Identifier: MPL-2.0 */
/* Copyright (c) 2026 retromodding90 and the Open-rFactor contributors */
/* The platform layer (port tool, not in the game): everything the program asks of the machine it runs on, except the
   drawing (glview.c and the renderer, PORTING "Platform layer and the port's choices per platform"). The game's own
   code (physics, AI, the game's files, menus, the logic of the rendering, sound) calls only this and the C library. One
   header, one implementation per machine: plat_vita.c and plat_vita_fs.c on the Vita (the only files with sce* calls,
   with the vitaGL renderer); the PC version (platforms/pc) has its own, with the same interface.
   Return values follow the system calls they stand for: a handle >= 0 or a negative number on failure, unless said
   otherwise. */
#pragma once

#include <stddef.h>
#include <stdint.h>

/* ---- the machine ---- */

enum { PLAT_VITA = 1, PLAT_PC = 2 };

/* Which machine this is: selects the column of the port's choices (port.h). */
int plat_id(void);
/* The system's settings the program needs before anything else, called first by main (Vita: the large-block space,
   the heap's trimming off, the clocks at 444 / 222 / 222 / 166 MHz, the pad's analog sampling and the front touch
   screen). */
void plat_start(void);
/* Ends the program at once, after the common code's functions given to plat_at_exit (in their order; 4 at most): what
   must be written before the end (the force feedback's recorder closes its file). */
void plat_exit(void);
void plat_at_exit(void (*fn)(void));
/* Ends the program at once from any thread, without plat_exit's cleanup (the renderer and the sound are left to the
   system: the thread using them may be in their middle): the dedicated server stopped while it starts or loads a
   circuit (the dedicated program's stop: dedicated.h). */
void plat_exit_now(void);
/* A message to the player in a box of the system over the desktop or the window (UTF-8), waiting for its OK (the PC);
   the Vita shows none (the caller writes it in the log): rfpc.exe given +dedicated (dedicated.h ded_start: the
   dedicated server is dedicated.exe). */
void plat_message_box(const char *title, const char *text);
/* The words of the emulator's file (Vita: ux0:data/rfvita/vita3k.txt, a file only the emulator's copy of the data has:
   its compatibility switches and test words), read once, at most 255 bytes; 0 when there is none (the console, the
   PC). Its existence is what says "emulator". */
const char *plat_emulator_words(void);
/* A measure of the drawing's cost opens (span 0, 1 ...: the perf spans of the test word perfspan, on the session's
   clock t0 to t1) or closes (span -1): the PC's sampling of the processor's time by function counts its samples by
   span (rfpc's test option SampleEvery, docs/PORTING_PC.md "The processor's time by function"); nothing on the Vita. */
void plat_profile_span(int span, float t0, float t1);
/* The program's command line as the game reads its words (WinMain's lpCmdLine: "trace=N", "+logtime", "+fullproc"...,
   found anywhere in it; spec_pc_video 1.3, spec_finitions_pc 2), in UTF-8, the program's name left out; "" when there
   is none (the Vita). */
const char *plat_command_line(void);
/* The system's millisecond count since it started, wrapping at 2^32 (the GetTickCount the game's "+logtime" prints). */
uint32_t plat_tick_ms(void);

/* ---- folders ----
   The game's files are read where the player keeps them, read-only; the port writes its own files (a copy of
   UserData, its caches, its log) in a folder of its own. On the Vita both are the same folder, as before. */

/* The i-th folder where the game may be (the first whose UIData holds UI.OSC is taken), 0 after the last.
   Vita: ux0:data/rfvita, then uma0:data/rfvita. PC: the rFactor installation. */
const char *plat_game_root(int i);
/* The folder that holds the port's UserData and its caches for that game folder. Vita: the game folder itself. PC:
   run/ (its own copy of UserData, never the installation's), but in a copy made by Open-rFactor's installer (its
   OpenRFactor.install), the copy itself: its UserData and ReplayFridge, as the game's. */
const char *plat_own_root(const char *game_root);
/* The port's own files: log.txt, shaders.txt, autotest.txt, the test pictures, weather/. Vita: ux0:data/rfvita. */
const char *plat_port_dir(void);
/* Makes the port's folder and its parents when they are missing. */
void plat_port_dir_make(void);
/* The port's caches that do not depend on the game folder (compiled shaders, catalogue). Vita:
   ux0:data/rfvita/cache, always on ux0. */
const char *plat_cache_dir(void);
/* The folder of the port's animated pit crew sets (crew.h: one folder per set, its crew.ini and models; never the
   game's files), the machine's default ("~Pit Crew Folder" of rfvita_options.ini comes first). Vita:
   ux0:data/rfvita/pitcrew when it is there, else the VPK's app0:pitcrew (the pack of packs/pitcrew/). PC: rfpc.ini's
   PitCrewDir, by default pitcrew beside rfpc.exe (the same pack, copied by the build); given empty: none. */
const char *plat_pit_crew_dir(void);
/* The folder of the port's weather sounds (the pack of packs/weather/: the rain's loop and the thunders; sound.c, the
   port's choice ~Weather Sounds), the machine's default ("~Weather Sounds Folder" of rfvita_options.ini comes first).
   Vita: ux0:data/rfvita/weather when it is there, else the VPK's app0:weather. PC: rfpc.ini's WeatherDir, by default
   weather beside rfpc.exe (the pack, copied by the build); given empty: none. */
const char *plat_weather_dir(void);
/* The folder of the menu themes (theme.h: one folder per theme, its theme.ini and Lua scripts; never the game's files),
   and the theme the player chose there ("" none; port choice ~Menu Theme). Vita: ux0:data/rfvita/themes when it is
   there, else the VPK's app0:themes; the choice is rfvita_options.ini's ~Menu Theme Name (theme.c). PC: rfpc.ini's
   ThemesDir, by default themes beside rfpc.exe (the repository's themes/, copied by the build); the choice is rfpc.ini's
   MenuTheme, which the launcher writes. */
const char *plat_themes_dir(void);
const char *plat_menu_theme(void);
/* The folder of the player's steering files, one per car (steerfile.h; the launcher's "Steering per car" writes them):
   PC: Steering beside rfpc.exe (in a copy, <copy>\rfpc\Steering, the copy's port folder). Vita: ux0:data/rfvita/
   Steering. Never under the game's files. */
const char *plat_steering_dir(void);
/* The folder of the steering pack of the game's cars (packs/steering; steerfile.h): STEER_PACK_DIR beside rfpc.exe on
   the PC, "" on the Vita (~Steering Per Car 0 there: no wheel). */
const char *plat_steering_pack_dir(void);
/* The folder of the player's wiper files, one per car model (wiperfile.h; the wiper tool, rfpc +wipertool, writes them):
   PC: Wipers beside rfpc.exe (in a copy, <copy>\rfpc\Wipers). Vita: ux0:data/rfvita/Wipers. Never under the game's
   files. */
const char *plat_wipers_dir(void);

/* ---- files ----
   Paths use '/' (the Vita's file system is case-sensitive: fsutil.c finds names without case). */

enum { PLAT_O_READ = 1, PLAT_O_WRITE = 2, PLAT_O_CREATE = 4, PLAT_O_TRUNC = 8, PLAT_O_APPEND = 16 };
enum { PLAT_SEEK_SET = 0, PLAT_SEEK_CUR = 1, PLAT_SEEK_END = 2 };

/* A date as the file system gives it (0 everywhere when it gives none). */
typedef struct PlatTime {
    unsigned short year, month, day, hour, minute, second;
    unsigned microsecond;
} PlatTime;

typedef struct PlatStat {
    int is_dir;
    uint64_t size;
    PlatTime mtime, ctime; /* modification and creation */
} PlatStat;

/* One entry of a folder's listing, in the order the system lists them. */
typedef struct PlatDirEntry {
    char name[256];
    PlatStat st;
} PlatDirEntry;

/* The reading functions: the common code's (modfs.c), which see the mod archives of the game's Mods folder as files
   under the game's folder (port choice ~Mod Archives, modfs.h); with none mounted each is its plat_sys_* call below.
   A handle they give is the machine's own number (a stored member's handle is one on its archive, a folder only the
   archives have takes one on the Mods folder): plat_write and the others take it as any other. */
int plat_open(const char *path, int flags);
int plat_read(int fd, void *buf, size_t size);
int plat_pread(int fd, void *buf, size_t size, uint64_t offset);
int64_t plat_seek(int fd, int64_t offset, int whence);
int plat_close(int fd);
/* 0 when the file or folder is there (*out filled), negative otherwise. */
int plat_stat(const char *path, PlatStat *out);
/* A folder's listing: plat_dir_read gives the next entry (> 0), 0 at the end. */
int plat_dir_open(const char *path);
int plat_dir_read(int dir, PlatDirEntry *out);
int plat_dir_close(int dir);
/* The same on the machine's own files and folders only (each platform's): what modfs.c reads the game's folder and the
   archives with. */
int plat_sys_open(const char *path, int flags);
int plat_sys_read(int fd, void *buf, size_t size);
int plat_sys_pread(int fd, void *buf, size_t size, uint64_t offset);
int64_t plat_sys_seek(int fd, int64_t offset, int whence);
int plat_sys_close(int fd);
int plat_sys_stat(const char *path, PlatStat *out);
int plat_sys_dir_open(const char *path);
int plat_sys_dir_read(int dir, PlatDirEntry *out);
int plat_sys_dir_close(int dir);
/* Writing: always the machine's own files (nothing is ever written in an archive). */
int plat_write(int fd, const void *buf, size_t size);
int plat_mkdir(const char *path);
int plat_rmdir(const char *path);
int plat_remove(const char *path);
int plat_rename(const char *from, const char *to);
/* The mod archives the player turned off (port choice ~Mod Archives, modfs.h): their file names in the Mods folder, '|'
   between them, "" for none. PC: rfpc.ini's DisabledMods (the launcher's Mods page writes it; the archives stay where
   they are). Vita: "" (an archive is turned off there by moving it into a subfolder of Mods, which is not read). */
const char *plat_mods_disabled(void);
/* The showroom picked (port choice ~Showroom, modfs.h modfs_showroom): the machine's value, the name of a pack of the
   game's Mods/Showrooms, "" none (each series' own showroom, the game's); a profile's rfvita_options.ini ~Showroom comes
   first. PC: rfpc.ini's Showroom (the launcher's Mods page writes it). Vita: "". */
const char *plat_showroom(void);
/* Free and total bytes of the device that holds path; 0 when the system does not tell, 1 otherwise. */
int plat_space(const char *path, uint64_t *free_bytes, uint64_t *total_bytes);

/* ---- libraries ----
   A library the program opens while it runs: the AI's plugin, one the player names in his profile (ai_plugin.c,
   docs/AI_PLUGIN.md). The game's own code links none. */

/* The library at that path (as the paths above; its full path is best: what it needs is then taken from its own folder
   and the system's). Its handle, 0 when there is none or the machine cannot open it. A machine that loads no library
   (the Vita) gives 0 always: the game then runs as without the plugin. */
void *plat_lib_open(const char *path);
/* The library's function of that name, 0 when it has none. */
void *plat_lib_symbol(void *lib, const char *name);
/* The library is let go; the handle is not used afterwards. */
void plat_lib_close(void *lib);

/* ---- clock and dates ---- */

/* Seconds since 1970 (UTC); 0 when unknown. */
long long plat_unix_time(void);
typedef struct PlatDate {
    int year, month, day, hour, minute, second;
} PlatDate;
/* The local date and time now (zeros when unknown). */
void plat_local_date(PlatDate *out);

/* ---- threads, the steady clock, waits ----
   Creating a thread on a core, semaphores, mutexes, waiting for a thread, and the per-thread state a worker takes from
   the thread that hands it work. */

typedef struct Thread {
    intptr_t id;
} Thread;

typedef struct ThreadSema {
    intptr_t id;
} ThreadSema;

typedef struct ThreadMutex {
    intptr_t id;
} ThreadMutex;

/* What a computation depends on besides memory and is kept per thread: the floating-point control register
   (rounding, flush to zero, default NaN of the VFP) and the word of the game's random generator (gamerand.h; the
   game's C run-time keeps one per thread). A worker set to the state of the thread it replaces computes exactly what
   that thread would. */
typedef struct ThreadState {
    uint32_t fpscr;
    unsigned long long rand_next; /* *thread_rand_state() */
} ThreadState;

#define THREAD_CORE_ANY (-1)    /* any user core */
#define THREAD_CORE_SYSTEM (-2) /* where the system puts it (Vita: affinity mask 0) */

/* The cores the program may give its threads, numbered 0 .. n-1: 3 on the Vita (the fourth is the system's), the
   machine's logical cores on a PC. Work split between them: jobs.h. */
int thread_core_count(void);

/* Priorities: the calling thread's, or two above it for the sound (Vita: 0x40 for its output, 0x50 for the decoding of
   its streams). */
enum { THREAD_PRIO_CALLER = 0, THREAD_PRIO_SOUND_OUT = 1, THREAD_PRIO_SOUND_FEED = 2 };

/* Starts fn(arg) on a new thread bound to a core 0 .. thread_core_count() - 1 (or THREAD_CORE_ANY /
   THREAD_CORE_SYSTEM), at the calling thread's priority, with stack_bytes of stack. Returns 0 on success. */
int thread_create(Thread *t, const char *name, void (*fn)(void *arg), void *arg, int core, int stack_bytes);
/* The same at a priority of THREAD_PRIO_*. */
int thread_create_prio(Thread *t, const char *name, void (*fn)(void *arg), void *arg, int core, int stack_bytes, int prio);
/* Waits for the thread's function to return, then frees the thread. */
void thread_join(Thread *t);
/* Binds the calling thread to a core. */
void thread_pin_self(int core);
/* The calling thread is t. */
int thread_self_is(const Thread *t);
/* A number for the calling thread, different for every live thread. */
intptr_t thread_self_id(void);

/* A counting semaphore: post adds one, wait takes one (waiting while there is none). Returns 0 on success. */
int thread_sema_create(ThreadSema *s, const char *name, int initial);
void thread_sema_post(ThreadSema *s);
void thread_sema_wait(ThreadSema *s);
void thread_sema_free(ThreadSema *s);

/* A mutex (not recursive). Returns 0 on success; lock and unlock do nothing on one that failed. */
int thread_mutex_create(ThreadMutex *m, const char *name);
void thread_mutex_lock(ThreadMutex *m);
void thread_mutex_unlock(ThreadMutex *m);
void thread_mutex_free(ThreadMutex *m);

/* The calling thread's state (see ThreadState), read and set. */
void thread_state_get(ThreadState *out);
void thread_state_set(const ThreadState *in);

/* The calling thread's word of the game's random generator (game_rand, gamerand.h): one per thread, 1 in a new thread,
   as the C run-time the game was built with keeps it. Vita: newlib's own per-thread rand() word, which nothing else
   draws from (the port never calls rand()). */
unsigned long long *thread_rand_state(void);

/* Microseconds of a steady clock (Vita: the process time), for every measure and wait of the port. */
uint64_t thread_now_us(void);
/* The same clock in seconds. */
static inline double thread_now_s(void) { return (double)thread_now_us() * 1.0e-6; }

/* The calling thread sleeps. */
void thread_sleep_us(unsigned us);

/* ---- memory ----
   The C library's heap (malloc) and, on the Vita, the port's space for the large blocks (PORTING "The newlib
   heap, decoding and raising the textures"): malloc's blocks of 64 KiB and more live in a space of their own. */

/* The heap's size; 0 when the system sets none (PC: then nothing is measured against it). */
size_t plat_heap_size(void);
/* The bytes in use in the heap (the large-block space counting for what is in use inside it); 0 when unknown. */
size_t plat_heap_used(void);
/* The heap's figures (newlib's mallinfo on the Vita); 0 when the system tells nothing. */
typedef struct PlatHeap {
    size_t size;        /* plat_heap_size */
    size_t top;         /* the most the heap ever took from its block (arena) */
    size_t in_use;      /* bytes in use, the large-block space's block counting whole (uordblks) */
    size_t free_bytes;  /* fordblks */
    size_t free_pieces; /* ordblks */
    size_t keepcost;
} PlatHeap;
int plat_heap_info(PlatHeap *out);
/* The large-block space: its size (0 when there is none or before it is made), what is in use, the most there was,
   and the blocks that went to the other space for want of room; the blocks of the space the C library gave back with
   its own free (Vita: setvbuf's buffers closed by fclose). */
typedef struct PlatLarge {
    size_t size, used, peak;
    unsigned large_to_heap, small_to_large;
    unsigned libc_frees;
} PlatLarge;
void plat_large_info(PlatLarge *out);
/* A block for the large space whatever its size (common.c mem_large); plain malloc where there is no such space.
   Freed and grown like any other block. */
void *plat_large_malloc(size_t size);
/* The usable size of a block of the heap (malloc_usable_size). */
size_t plat_block_size(void *p);
/* The bounds of the system's memory block that holds the address (Vita: the newlib heap's block); 0 when unknown. */
int plat_block_range(uintptr_t addr, uintptr_t *lo, uintptr_t *hi);
/* A small heap inside a block the caller gives (Vita: sceClibMspace); 0 when the platform has none. */
void *plat_mspace_create(void *block, size_t size);
void plat_mspace_destroy(void *ms);
void *plat_mspace_malloc(void *ms, size_t size);
void *plat_mspace_realloc(void *ms, void *p, size_t size);
void plat_mspace_free(void *ms, void *p);

/* ---- the log ----
   main.c's log_line writes log.txt in plat_port_dir() (lines kept in blocks, the former runs' logs kept). Each line is
   also handed here: nothing on the Vita, the console or the debugger on a PC. */
void plat_log_echo(const char *line);
/* The start's step under way (main.c start_step), 0 once the first frame is drawn. The PC watches it from a thread: a
   step that lasts is said again in the log with where the main thread is, and a crash's report names it
   (plat_pc_crash.c). Nothing on the Vita. */
void plat_watch_step(const char *what);

/* ---- inputs ----
   The Vita's pad as one state read once per frame: the menus and the main loop read its buttons and sticks, and the
   Vita's commands (controls.c, port choice PORT_VITA_PAD_BINDINGS) read their bindings in it. Button bits are those
   of the Vita (the controller file of the port writes pad bindings as 32 + bit number). The game's own devices
   (keyboard, game controllers, force feedback) follow. */

enum {
    PLAT_BTN_SELECT = 0x00000001,
    PLAT_BTN_L3 = 0x00000002,
    PLAT_BTN_R3 = 0x00000004,
    PLAT_BTN_START = 0x00000008,
    PLAT_BTN_UP = 0x00000010,
    PLAT_BTN_RIGHT = 0x00000020,
    PLAT_BTN_DOWN = 0x00000040,
    PLAT_BTN_LEFT = 0x00000080,
    PLAT_BTN_LTRIGGER = 0x00000100,
    PLAT_BTN_RTRIGGER = 0x00000200,
    PLAT_BTN_L1 = 0x00000400,
    PLAT_BTN_R1 = 0x00000800,
    PLAT_BTN_TRIANGLE = 0x00001000,
    PLAT_BTN_CIRCLE = 0x00002000,
    PLAT_BTN_CROSS = 0x00004000,
    PLAT_BTN_SQUARE = 0x00008000,
    PLAT_BTN_VOLUP = 0x00100000,
    /* Not a button of the system: main.c sets it while the front touch screen is touched, so a command can be bound
       to it like a button. */
    PLAT_BTN_TOUCH = 0x01000000,
    /* Not a button of the system either: the Vita's rear touch pad touched (plat_pad_read); never on a PC. */
    PLAT_BTN_REAR_TOUCH = 0x02000000
};

typedef struct PlatPad {
    unsigned buttons;               /* PLAT_BTN_* held */
    unsigned char lx, ly, rx, ry;   /* the sticks, 0..255, 128 at rest */
    int touches;                    /* fingers on the front touch screen (0: none) */
    float touch_u, touch_v;         /* the first one, 0..1 across and down the screen */
} PlatPad;

/* Reads every input device now: the pad the menus and the main loop read (out; on a PC the keyboard and the first
   game controller standing for it), and the state the plat_joy_* and plat_keys reads below answer from until the
   next call. On the Vita: the pad and the front touch screen. */
void plat_pad_read(PlatPad *out);

/* ---- the game's input devices (step D1 of the PC version; spec_pc_entrees 1, 2, 7.2) ----
   What the game reads through DirectInput, as its controller file names it. The keyboard by the DirectInput position
   code (DIK) of each key. At most three game controllers, the game's JOY1 to JOY3: the slots 0, 1, 2, filled with the
   first three game controllers the system lists when the devices are enumerated (start, plat_joy_enumerate), in its
   order, kept until the next enumeration: a device unplugged keeps its slot with its last values, a new one waits for
   the next enumeration. Each slot has the 8 axes of DirectInput's plain joystick format in its order (X, Y, Z, RX, RY,
   RZ, slider 0, slider 1: PLAT_AXIS_*), 4 hats and 32 buttons. controls.c turns the controller file's pairs into these
   elements (the game's codes) and reads them; ffb.c drives the force feedback of the same slots.
   The Vita: no keyboard, the pad in slot 0 (its sticks as X, Y, RX, RY, its buttons by bit number, the d-pad as hat 0);
   the Vita's commands keep the port's own controller file (port choice PORT_VITA_PAD_BINDINGS), these reads serve the
   PC path and its test words. A PC's XInput pad (port choice PORT_XINPUT_PADS) keeps the place the system's order
   gives it and its DirectInput layout, with its triggers also on axes of their own and its two motors as actuators
   X and Y of a rumble pad (platforms/pc, docs/PORTING_PC.md).
   Port choice PORT_ALL_CONTROLLERS (~All Game Controllers, a PC's): the game controllers the system lists after the
   first three take the slots 3.. (JOY4..), in its order, up to PLAT_JOY_SLOTS_MAX, instead of being ignored (the
   game's rule); the first three stay the game's JOY1 to JOY3. Off, the slots past 2 stay empty.
   Port choice PORT_KEEP_CONTROLLER_SLOTS (~Controllers Keep Their Slots, a PC's): the slots the profile remembers
   instead of the system's order (plat_joy_memory). */
#define PLAT_JOY_SLOTS 3
#define PLAT_JOY_SLOTS_MAX 16
#define PLAT_JOY_AXES 8
#define PLAT_JOY_HATS 4
#define PLAT_JOY_BUTTONS 32
#define PLAT_HAT_CENTRED (-1)
enum { PLAT_AXIS_X, PLAT_AXIS_Y, PLAT_AXIS_Z, PLAT_AXIS_RX, PLAT_AXIS_RY, PLAT_AXIS_RZ, PLAT_AXIS_S0, PLAT_AXIS_S1 };
/* An actuator that is none of the format's eight axes (PlatJoyInfo.actuator). */
#define PLAT_AXIS_NONE 0xFF

typedef struct PlatJoyInfo {
    char name[64];                     /* the product name DirectInput gives ("Logitech G27 Racing Wheel USB") */
    int buttons, hats;                 /* buttons and hats the device declares */
    unsigned axes;                     /* bit a: the device has axis a (PLAT_AXIS_*) */
    int range_min[PLAT_JOY_AXES];      /* each axis's range as the device gives it (0..65535 on most); the game never */
    int range_max[PLAT_JOY_AXES];      /* sets it */
    int ffb;                           /* the device has force feedback */
    int actuators;                     /* its force feedback axes, at most 8 */
    unsigned char actuator[PLAT_JOY_AXES]; /* their axes in the device's own order (the game's enumeration of the
                                          device's axes): rank k is the controller file's "FFB Joy[j]
                                          Axis[k] Spring ..."; each the format's axis (PLAT_AXIS_*) whose object it is,
                                          PLAT_AXIS_NONE for an actuator none of them is. An axis a of the format is an
                                          actuator (the game's test of the object at its offset) when it is in the
                                          list. Never the device's own offsets, which differ from the format's on
                                          some devices (a Cammus wheel's X sits at slider 1's) */
    unsigned vendor, product;          /* its USB vendor and product (DirectInput's product identity), 0 unknown */
} PlatJoyInfo;

typedef struct PlatJoyState {
    int axis[PLAT_JOY_AXES]; /* raw values; an axis the device lacks reads 0 (the game then reads it at its bottom) */
    int hat[PLAT_JOY_HATS];  /* hundredths of a degree clockwise from up (0, 4500 .. 31500), or PLAT_HAT_CENTRED */
    unsigned buttons;        /* bit b: button of rank b (the game's "B<b+1>") down */
    int lost;                /* the last read failed (unplugged, not acquired): the values are the last read that
                                worked; the platform tries to take the device back at most every 3 s */
} PlatJoyState;

/* 1 when a device sits in the slot (out filled), 0 for an empty slot. */
int plat_joy_info(int slot, PlatJoyInfo *out);
/* The slot's state at the last plat_pad_read (all 0, hats centred, for an empty slot). 1 when a device sits there. */
int plat_joy_state(int slot, PlatJoyState *out);
/* The slot's controller read now, from any thread (the input thread of the game's Fixed Rate Inputs, stepin.h): the
   same as plat_pad_read's reading of it, under the platform's own lock. 1 when read; 0 for an empty slot, or on a
   platform that reads its controllers on the main thread only (plat_joy_can_sample 0: the Vita). */
int plat_joy_sample(int slot, PlatJoyState *out);
int plat_joy_can_sample(void);
/* A PC's XInput pad in the slot (port choice PORT_XINPUT_PADS), whose layout is then known: X and Y the left stick, RX
   and RY the right one (0 left / up .. 65535 right / down), Z both triggers as DirectInput shows them, S0 and S1 LT and
   RT each on its own (0 released .. 65535), the buttons of ranks PLAT_XPAD_*, hat 0 the cross pad. 1 when the slot
   holds one, rest then its state untouched (the sticks centred, the triggers released, nothing pressed); 0 for any
   other device, an empty slot, and on the Vita. The port's drone camera flies with it (drone.c). */
enum { PLAT_XPAD_A, PLAT_XPAD_B, PLAT_XPAD_X, PLAT_XPAD_Y, PLAT_XPAD_LB, PLAT_XPAD_RB, PLAT_XPAD_BACK, PLAT_XPAD_START };
int plat_joy_xpad(int slot, PlatJoyState *rest);
/* Lists the game controllers again and fills the slots anew (the game's re-enumerations, spec_pc_entrees 6). The
   force feedback effects of the slots must have been freed (ffb.c does it). Nothing on the Vita. */
void plat_joy_enumerate(void);
/* Port choice PORT_KEEP_CONTROLLER_SLOTS (~Controllers Keep Their Slots, a PC's): the game's controller file names an
   element by its slot alone (spec_pc_entrees 1.4), so the profile remembers which device each slot held, in the file
   path (beside its controller file, in the port's own UserData; 0: no profile). plat_joy_memory reads it; from then on
   each enumeration (plat_joy_enumerate, the start, a device's arrival with the PC's ControllerHotPlug) puts every
   remembered device back in its slot (the same device, else the same product and name, identical models in their
   remembered order) and the new ones in the free slots in the system's order; a slot whose device is away stays
   empty, unless the new ones have no free slot left. A profile without the file remembers the slots as they are (the
   file written). Returns 1 when the slots the memory gives differ from the slots now: the caller then enumerates the
   devices again (ffb_enumerate). plat_joy_memory_save: each slot's device now remembered (a slot left empty keeps its
   device), the file written when it changed; at each save of the controller file and each binding captured. With the
   choice off: the game's order, nothing read or written (plat_joy_memory returns 1 when the slots must go back to it).
   Nothing on the Vita (one pad). */
int plat_joy_memory(const char *path);
void plat_joy_memory_save(void);
/* The keyboard at the last plat_pad_read: down[k] = 1 for each DIK key k (1..255) held, all 0 while the program does
   not have the focus (the game reads no key then) and on a machine without a keyboard. */
void plat_keys(unsigned char down[256]);
/* The controller file's Keyboard Flags (the game's keyboard's cooperative level, spec_pc_entrees 4.1: 1 foreground, 2
   exclusive, 4 the Windows key allowed), given at each reading of the profile's controller file. Nothing on the Vita. */
void plat_keyboard_flags(int flags);
/* 1 while the program's window has the focus (always on the Vita). */
int plat_focus(void);
/* 1 when losing the focus pauses a session, as the game does (spec_pc_video 2.3); 0 when the platform's option says no
   (the PC's NoFocusPause, off by default): the session goes on in the background, all the rest of the focus's rule kept
   (Inactive Sleep Time, the keyboard and the mouse unread, the force feedback reset at its return). 1 on the Vita. */
int plat_focus_pause(void);
/* The game's keyboard for typing in the menus' boxes (spec_pc_entrees 4.1, spec_pc_video 9.8.8; uikeys.h).
   plat_keyboard_language: the Windows language number of the keyboard the player types with (1033 US English, 1036
   French...), 0 when there is no keyboard to type with: the Vita, a PC whose menus follow its gamepad (the system dialog
   or the port's keyboard then, plat_text_start).
   plat_key_char: the character a key types, a byte of the Windows page 1252 (Latin-1), 0 for none (uikeys_char gives
   a game table's in the page 850, spec_langue 3.2); code = its DIK | UIKEY_* (uikeys.h). language 0:
   the system's own conversion, with the keyboard as it is (the game's Keyboard Layout Override 1); otherwise the
   standard layout of that Windows language, with the code's Shift, its Alt as AltGr and its Num Lock. 0 on the Vita. */
int plat_keyboard_language(void);
int plat_key_char(unsigned code, int language);
/* The window's closing held (Car Tool's work not saved, cartool.c): while on, closing the window does not end the
   program; plat_close_asked then returns 1 once for each close asked. Nothing on the Vita (no window). */
void plat_close_hold(int on);
int plat_close_asked(void);
/* The window's title (UTF-8): Car Tool's while it is on (cartool.c). Nothing on the Vita (no window). */
void plat_window_title(const char *utf8);

/* ---- the surface, the mouse and the cursor (step D2 of the PC version; spec_pc_video 2.3, 4.1, 4.6, 9.2 to 9.4) ----
   The common code lays the interface out on the surface's real size (display.c: the zone, the menus' 800 x 600, the
   mouse); the platform only gives the surface, the pointer and the system's cursor. */

/* The drawing surface: the window's client area in pixels (high density included; 0 x 0 while minimised) and a number
   that changes each time that size does. The renderer draws each frame at this size (gfx_screen_size), taken between
   two frames, never in the middle of one. The Vita: the screen, 960 x 544, number 0 for ever. */
unsigned plat_surface_size(int *w, int *h);

enum { PLAT_MOUSE_LEFT = 1, PLAT_MOUSE_RIGHT = 2, PLAT_MOUSE_MIDDLE = 4 };
typedef struct PlatMouse {
    int present;      /* a pointer exists (0 on the Vita: its touch screen stays in PlatPad) */
    int x, y;         /* the pointer in the surface's pixels, as the last move left it */
    int inside;       /* the pointer is over the surface */
    unsigned buttons; /* PLAT_MOUSE_* held */
    int wheel;        /* wheel messages since the last read: +1 for each forward, -1 for each backward, whatever their
                         amount (the game counts messages) */
    float dx, dy;     /* the mouse's moves since the last read, pixels of the surface (held or not: plat_mouse_capture) */
} PlatMouse;
/* The mouse at the last plat_pad_read (all 0 without one; nothing while the program has not the focus). */
void plat_mouse(PlatMouse *out);
/* The system's pointer put at (x, y), pixels of the surface, while the window has the focus (the PC's gamepad pointing
   in the menus: the game's own cursor shows where); 1 when it was moved; 0 and nothing on the Vita, which draws its own
   (~Drawn Cursor). */
int plat_mouse_warp(int x, int y);
/* The pointer held (the drone camera's look, drone.h): hidden and kept where it is while the mouse moves, which gives its
   moves in dx, dy only; let go when on is 0, when no button is held any more or the window loses the focus, and put back
   where it was. A test's mouse (the PC's window.txt) never takes the system's pointer. Nothing on the Vita. */
void plat_mouse_capture(int on);
/* The system's cursor shape k (0..3) from a cursor file (path: UIData's cursorK.cur, which the game reads), or the
   system's own when path is 0 (shape 0 the arrow, 1 the waiting cursor; 2 and 3 are never chosen). Nothing on the Vita. */
void plat_cursor_load(int shape, const char *path);
/* The system's cursor shape k from the cursor resource `resource` (105 + k: the game's own) of the program file
   exe_path (the player's rFactor.exe, read as data where it lies; nothing of it is kept but the cursor). Returns 1 when
   the shape was made, 0 when the machine cannot read it (the caller then takes the system's own). 0 on the Vita. */
int plat_cursor_load_exe(int shape, const char *exe_path, int resource);
/* The folder where a copy of the game made by Open-rFactor's installation keeps the game's four cursors, the cursor
   resources 105 to 108 of the original's rFactor.exe as cursor files (cursor105.cur to cursor108.cur: such a copy holds
   none of the game's programs), "" when the game folder is no such copy. PC: <copy>\rfpc\cursors of a copy marked
   OpenRFactor.install. Vita: "". */
const char *plat_kept_cursors_dir(void);
/* The system's cursor shown or hidden, with shape k. Returns 1 when the machine has one (0 on the Vita). */
int plat_cursor_show(int visible, int shape);

/* The system's TrueType text, as the game's engine makes a font of a .TTF file (a PC: GDI; spec_affichage_restes 5.2):
   the font `face` (the file's name without its extension, "ARIAL") of `points` points at 96 pixels an inch (the game
   does not know the screen's scaling), `weight`, antialiased, the default character set; the characters 32 .. last - 1
   drawn white on black one by one into a picture of w x h, as the engine lays them out (left to right, a new row when
   the widest would not fit, a gap of twice ceil(0.3 x the height) after each), each one's cell kept. bgrx: 4 bytes a
   pixel (blue, green, red, unused), rows from the top, for the caller to free(). Returns 0 when the machine has no such
   text (the Vita). */
typedef struct PlatTtfAtlas {
    int w, h, last;
    uint8_t *bgrx;
    struct {
        short x, y;
        unsigned char w, h;
    } cell[128];
} PlatTtfAtlas;
int plat_ttf_atlas(const char *face, int points, int weight, int w, int h, int last, PlatTtfAtlas *out);

/* ---- force feedback (spec_pc_entrees 5, 7.4) ----
   The effects of DirectInput the game uses, on the slots' actuators: ffb.c computes them (the same on every machine),
   the platform plays them (PC: DirectInput 8 itself, as the game, the G27's lights included). The Vita has no
   motor: nothing is created there (plat_ffb_device returns 0). Magnitudes, offsets, levels and coefficients are in
   DirectInput's units (-10000..10000), periods and times in microseconds. */
enum { PLAT_FFB_PERIODIC, PLAT_FFB_CONSTANT, PLAT_FFB_FRICTION, PLAT_FFB_DAMPER, PLAT_FFB_SPRING };
enum { PLAT_WAVE_SINE, PLAT_WAVE_SQUARE, PLAT_WAVE_TRIANGLE, PLAT_WAVE_SAW_UP, PLAT_WAVE_SAW_DOWN };
#define PLAT_FFB_INFINITE 0xFFFFFFFFu

/* A condition (friction, damper, spring) on one axis. */
typedef struct PlatFfbCond {
    int offset, dead_band;
    int pos_coef, neg_coef;
    int pos_sat, neg_sat;
} PlatFfbCond;

typedef struct PlatFfbEffect {
    int type;                         /* PLAT_FFB_* */
    int slot;                         /* the controller it plays on */
    int axes;                         /* 1..8 */
    unsigned char axis[PLAT_JOY_AXES]; /* PLAT_AXIS_* of each, actuators of the device; a spring's axis k is the
                                         slot's actuator of rank k (PlatJoyInfo.actuator[k], PLAT_AXIS_NONE included):
                                         the game names a spring's axes by their objects, every other effect's by
                                         their offsets in the format */
    int dir[PLAT_JOY_AXES];           /* cartesian direction, one value per axis (only the ratios count) */
    unsigned duration_us;             /* PLAT_FFB_INFINITE: until stopped */
    int gain;                         /* the effect's own gain, 0..10000 */
    /* PLAT_FFB_PERIODIC: wave, magnitude 0..10000, offset -10000..10000, period. */
    int wave, magnitude, offset;
    unsigned period_us;
    /* PLAT_FFB_CONSTANT: the level, -10000..10000. */
    int level;
    /* Envelope of a periodic or constant effect (0 times: none): from attack_level to the effect's level over attack_us,
       then to fade_level over the last fade_us. */
    int attack_level, fade_level;
    unsigned attack_us, fade_us;
    /* Conditions: one per axis. */
    PlatFfbCond cond[PLAT_JOY_AXES];
} PlatFfbEffect;

/* Prepares a slot's device for effects, before the first one is created on it (the game: device gain = gain, 0..10000;
   the driver's own centring spring off). Returns 0 when the device has no force feedback or the centring cannot be
   turned off: no effect is then created on it. Called again after plat_ffb_release. */
int plat_ffb_device(int slot, int gain);
/* Downloads an effect without starting it: a handle >= 0, negative on failure. */
int plat_ffb_create(const PlatFfbEffect *e);
/* Sends the effect's new parameters (same type and axes) without starting it again. */
int plat_ffb_update(int handle, const PlatFfbEffect *e);
/* Starts it from its beginning, iterations times (0: until stopped); plat_ffb_stop stops it, plat_ffb_free stops and
   removes it. */
int plat_ffb_start(int handle, int iterations);
void plat_ffb_stop(int handle);
void plat_ffb_free(int handle);
/* Every effect of the slot freed: the device as plat_ffb_device left it (gain, centring off), until it is prepared
   again or enumerated. */
void plat_ffb_release(int slot);
/* The actuators of the slot's device off (the effects keep running, no force comes out, conditions included) or on
   again: the game's pause. */
void plat_ffb_actuators(int slot, int on);
/* The rev lights of a Logitech G27 in the slot (the game's DirectInput escape to Logitech's driver): lit from rpm_first
   to all lit at rpm_red, rpm the engine's (rpm under rpm_first: all off). Nothing for another device. */
void plat_ffb_leds(int slot, float rpm, float rpm_first, float rpm_red);
/* The result of the last plat_ffb_create or plat_ffb_update (the machine's code: DirectInput's HRESULT, 0 for success),
   read by the caller right after its call under the lock it holds around it. 0 on the Vita. */
long plat_ffb_last_result(void);
/* What the platform knows of a slot's device with force feedback (the force feedback's recorder, ffbrec.h): the gain
   plat_ffb_device asked and whether its driver took it, the gain each effect carries when it did not (~Wheel Firmware
   Fixes), its periodic effects made sines, and the wheels pack's model it was recognised as ("" none: its maker, name,
   drive, its maker's peak torque and rotation). 0 for a slot without one, and on the Vita. */
typedef struct PlatFfbDeviceInfo {
    int gain_asked;           /* 0..10000; -1 not prepared */
    int gain_taken;           /* 1 the driver took it, 0 refused */
    int fx_gain;              /* 0, or the gain each effect carries */
    int sine_only;
    int test_device;          /* a device of the test words (nothing is sent to it) */
    char model[80], maker[32], drive[16];
    float peak_nm, rot_min, rot_max, rot_default;
} PlatFfbDeviceInfo;
int plat_ffb_device_info(int slot, PlatFfbDeviceInfo *out);
/* The force feedback's recorder's settings (PC: rfpc.ini's FFBRecord, off by default; FFBRecordMarkKey, the DIK code of
   the key that marks a moment, Scroll Lock's 70 by default, 0 none; FFBRecordMarkButton, the steering wheel's button
   that marks it, 1..32, 0 none) and the build's revision. The Vita: off. */
typedef struct PlatFfbRecordSettings {
    int on, mark_key, mark_button;
    char version[48];
} PlatFfbRecordSettings;
void plat_ffb_record_settings(PlatFfbRecordSettings *out);

/* ---- the system's keyboard (text input) ----
   plat_text_start opens it over the program with a title and the text to edit (in the game's code page 850, its
   fonts' and keyboard tables'; spec_langue 3), max_len characters at most; 0 when there is none (the port's own
   keyboard serves). Then plat_text_poll each frame until it is not RUNNING; the text typed is copied to out in that
   page (a character the page lacks is left out). */
enum { PLAT_TEXT_RUNNING = 0, PLAT_TEXT_ENTER = 1, PLAT_TEXT_CANCEL = 2, PLAT_TEXT_GONE = 3 };
int plat_text_start(const char *title, const char *initial, int max_len);
int plat_text_poll(char *out, size_t cap);
/* Closes the open keyboard as cancelled (the menu themes' ui.typing(false), the themes' tests): plat_text_poll then
   gives PLAT_TEXT_CANCEL (or GONE) as for a cancel by the player. */
void plat_text_cancel(void);

/* ---- the network (UDP datagrams: the multiplayer, docs/MULTIPLAYER.md, net.c) ----
   Datagrams in both families, IPv4 and IPv6 (docs/MULTIPLAYER.md, "Step 4: IPv6"), never blocking. The common code
   reaches the network only through these (no socket call outside the platform layer; game/netaddr.h compares and writes
   the addresses). An address: IPv4 in ip[0..3] (ip[0] the first number of the dotted form, the rest 0) with v6 0, or
   IPv6's 16 bytes in network order with v6 1 (scope: a link-local address's interface, 0 otherwise). A machine whose
   system has no IPv6 (the PS Vita's network library) opens IPv4 only and never gives an IPv6 address. */
typedef struct PlatAddr {
    unsigned char ip[16];
    unsigned short port;
    unsigned char v6;
    unsigned int scope;
} PlatAddr;
/* 1 where the machine has the network (the PC); 0 elsewhere (the Vita for now: its sockets come with step 6). */
int plat_net_available(void);
/* plat_udp_open's flags: PLAT_UDP_BROADCAST allows sending to 255.255.255.255 (the LAN search); PLAT_UDP_BOTH opens
   the other family beside the one of *at at the same port, when the machine has it (IPv4's any address 0.0.0.0 with
   IPv6's ::, IPv4's loopback 127.0.0.1 with ::1): one handle, its datagrams of both families. */
enum { PLAT_UDP_BROADCAST = 1, PLAT_UDP_BOTH = 2 };
/* A socket bound to *at (any address: every interface; port 0: any free port), its datagrams never blocking. A handle
   >= 0, or < 0 (the port taken, no network). */
int plat_udp_open(const PlatAddr *at, int flags);
/* The address and port a socket is bound to (its first family's; the port the system gave for 0). */
int plat_udp_local(int sock, PlatAddr *out);
/* The families a socket has: 1 IPv4, 2 IPv6 (3 both). */
int plat_udp_families(int sock);
/* One datagram of size bytes (at most 1400) to *to, on the socket of its family; size, or < 0 (none of that family). */
int plat_udp_send(int sock, const PlatAddr *to, const void *data, int size);
/* The next waiting datagram into buf (cap bytes; a longer one is cut and dropped: -2), its sender in *from (an IPv4
   peer always as IPv4, never IPv4-mapped); 0 when none waits, < 0 on an error. */
int plat_udp_recv(int sock, PlatAddr *from, void *buf, int cap);
void plat_udp_close(int sock);
/* A dotted address ("192.168.1.10"), an IPv6 address ("2001:db8::1", no brackets) or a host name into *out (port
   untouched); plat_net_resolve_family's v6: 0 IPv4 only (a name's A record), 1 IPv6 only (its AAAA record), 2 either
   (IPv4 first), plat_net_resolve's; 1 found. */
int plat_net_resolve(const char *host, PlatAddr *out);
int plat_net_resolve_family(const char *host, int v6, PlatAddr *out);
/* n bytes from the system's cryptographic generator (nonces, session tokens); 1 done. */
int plat_random(void *out, size_t n);
/* The machine's default gateway (the router the Internet's traffic leaves through) and this machine's own address on
   that interface, from the system's routing table (nothing is sent); 1 found. The multiplayer's router mapping
   (netgate.h) asks that gateway, and only it, to forward the server's ports. plat_net_gateway6: IPv6's (its gateway
   usually a link-local address, with its scope; the address: this machine's own global address that the Internet's
   traffic leaves from; the gateway all zero when the system names none); 0 without IPv6 or without a global address. */
int plat_net_gateway(PlatAddr *gateway, PlatAddr *local);
int plat_net_gateway6(PlatAddr *gateway, PlatAddr *local);
/* A TCP connection (the router's UPnP: its description and SOAP over HTTP), never blocking: a handle >= 0 while it
   connects, < 0 refused at once. state: 0 connecting, 1 connected, < 0 failed. send: bytes taken (0 none now), < 0
   failed. recv: bytes into buf, 0 none waiting, < 0 closed by the other side or failed. */
int plat_tcp_connect(const PlatAddr *to);
int plat_tcp_state(int h);
int plat_tcp_send(int h, const void *data, int n);
int plat_tcp_recv(int h, void *buf, int cap);
void plat_tcp_close(int h);

/* ---- sound output ----
   One stereo output of 16-bit samples at `rate` Hz, by blocks of `frames` frames, at the system's full volume.
   plat_audio_write hands one block and waits while the one before plays (the mixer's thread, audio.c). */
int plat_audio_open(int rate, int frames);
void plat_audio_write(const int16_t *block);
void plat_audio_close(void);

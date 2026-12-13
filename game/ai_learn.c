/* SPDX-License-Identifier: MPL-2.0 */
/* Copyright (c) 2026 retromodding90 and the Open-rFactor contributors */
/* The AI's learning of the track (spec_apprentissage): its files read and written, its steps and laps, the
   chat. */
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

int ai_learn_read_take(char *path, size_t cap) {
    int n = g_lrn_read_n;
    str_copy(path, cap, g_lrn_read_last);
    g_lrn_read_n = 0;
    return n;
}
int g_learning;
static void (*g_learn_hook)(int what, float value);

void ai_set_learn_hook(void (*learn)(int what, float value)) {
    g_learn_hook = learn;
}

void ai_set_no_player(int on) {
    g_ai_no_player = on != 0;
}

void ai_set_full_physics(int on) {
    g_ai_full = on != 0;
}

int ai_learning(void) {
    return g_learning;
}

void lrn_room(void) {
    int n = track_line_count();
    unsigned serial = track_lines_serial();
    if (g_lrn_lat && g_lrn_n == n && g_lrn_serial == serial) return;
    free(g_lrn_lat);
    free(g_lrn_spd);
    g_lrn_lat = g_lrn_spd = 0;
    g_lrn_n = 0;
    g_lrn_serial = serial;
    g_learning = 0;
    if (n <= 0) return;
    g_lrn_lat = xmalloc(sizeof(float) * (size_t)n);
    g_lrn_spd = xmalloc(sizeof(float) * (size_t)n);
    memset(g_lrn_lat, 0, sizeof(float) * (size_t)n);
    memset(g_lrn_spd, 0, sizeof(float) * (size_t)n);
    g_lrn_n = n;
}

/* The vehicles of the session (the game's Value): the player's car, then the field's cars present. */
static int field_vehicles(void) {
    int i, n = g_ai_no_player ? 0 : 1;
    for (i = 0; i < g_count; i++) n += !g_bot[i].booted;
    return n;
}

/* The learned (while learning) or loaded (its <scene>.ini) offsets of waypoint w for a car on the dry line (mode 8), on
   the main path only. */
float lrn_lat_at(const Bot *b, int w, const TrackPoint *p) {
    if (b->line != 8 || p->branch != 0 || w < 0) return 0;
    if (g_learning) return w < g_lrn_n ? g_lrn_lat[w] : 0;
    return w < b->lt_n && b->lt_lat ? b->lt_lat[w] : 0;
}

/* The speed offset: walk_lrn_spd_at, from the braking walk's inputs. */

/* The file's name: the scene's (its GDB's file name without folder and extension) and ".ini". */
static void lrn_file_name(char *out, size_t cap) {
    const char *g = phys_track_gdb(), *s = strrchr(g, '/'), *b = strrchr(g, '\\'), *dot;
    if (b && (!s || b > s)) s = b;
    str_copy(out, cap, s ? s + 1 : g);
    dot = strrchr(out, '.');
    if (dot) out[dot - out] = 0;
    if (strlen(out) + 5 < cap) strcat(out, ".ini");
}

/* Port: the folder of the port's copy of a vehicle folder, under its own UserData (LearnedAI, then the folder's path
   below VehiclesDir); 0 for a folder outside VehiclesDir. */
static int lrn_mirror(const char *dir, char *out, size_t cap) {
    const char *vabs = vref_vehicles_dir();
    size_t n = strlen(vabs);
    while (n > 1 && (vabs[n - 1] == '/' || vabs[n - 1] == '\\')) n--;
    if (!n || strlen(dir) < n || strncasecmp(dir, vabs, n) != 0 || (dir[n] && dir[n] != '/' && dir[n] != '\\')) return 0;
    snprintf(out, cap, "%s/UserData/LearnedAI%s", plat_own_root(apps_root()), dir + n);
    return 1;
}

/* Its file, as the game looks for it: from the VEH's folder up to VehiclesDir; the port's copy of each folder
   (lrn_mirror) first, the game's folder then. */
static int lrn_find(const char *veh_file, char *out, size_t cap) {
    char name[128], dir[PATH_CAP], mir[PATH_CAP];
    size_t floor = strlen(vref_vehicles_dir());
    int i;
    if (!veh_file[0]) return 0;
    lrn_file_name(name, sizeof(name));
    parent_of(veh_file, dir, sizeof(dir));
    for (i = 0; i < 32 && dir[0]; i++) {
        if (lrn_mirror(dir, mir, sizeof(mir)) && find_ci(mir, name, out, cap)) return 1;
        if (strlen(dir) <= floor) break;
        parent_of(dir, dir, sizeof(dir));
    }
    parent_of(veh_file, dir, sizeof(dir));
    return veh_ref_find(dir, vref_vehicles_dir(), name, ".ini", out, cap);
}

/* The tables of a car's file: "size=n" makes two tables of n zeros, each "lat=(i,a,b)" with 0 <= i < n fills them. */
void lrn_read(Bot *b) {
    char path[PATH_CAP];
    uint8_t *data = 0;
    size_t size = 0;
    const char *p;
    free(b->lt_lat);
    free(b->lt_spd);
    b->lt_lat = b->lt_spd = 0;
    b->lt_n = 0;
    if (!lrn_find(b->veh_file, path, sizeof(path)) || !read_file(path, &data, &size) || !data) {
        free(data);
        return;
    }
    g_lrn_read_n++;
    str_copy(g_lrn_read_last, sizeof(g_lrn_read_last), path);
    for (p = (const char *)data; p && *p;) {
        const char *e = strchr(p, '\n');
        char line[160];
        size_t n = e ? (size_t)(e - p) : strlen(p);
        float f[3];
        if (n >= sizeof(line)) n = sizeof(line) - 1;
        memcpy(line, p, n);
        line[n] = 0;
        if (strncasecmp(line, "size=", 5) == 0) {
            int k = atoi(line + 5);
            free(b->lt_lat);
            free(b->lt_spd);
            b->lt_lat = b->lt_spd = 0;
            b->lt_n = 0;
            if (k > 0 && k < 1000000) {
                b->lt_lat = xmalloc(sizeof(float) * (size_t)k);
                b->lt_spd = xmalloc(sizeof(float) * (size_t)k);
                memset(b->lt_lat, 0, sizeof(float) * (size_t)k);
                memset(b->lt_spd, 0, sizeof(float) * (size_t)k);
                b->lt_n = k;
            }
        } else if (strncasecmp(line, "lat=", 4) == 0) {
            const char *q = strchr(line, '(');
            if (q && floats_in(q + 1, f, 3) == 3) {
                int i = file_ftoi(f[0]);
                if (i >= 0 && i < b->lt_n) {
                    b->lt_lat[i] = f[1];
                    b->lt_spd[i] = f[2];
                }
            }
        }
        p = e ? e + 1 : 0;
    }
    free(data);
}

/* The file of the learning car, with two vehicles only: the port writes it in its own UserData (lrn_mirror of the VEH's
   folder), never in the game's folders. */
static void lrn_write(const Bot *b) {
    char dir[PATH_CAP], mir[PATH_CAP], name[128], path[PATH_CAP + 136];
    char *text;
    size_t cap, len = 0;
    int i;
    if (field_vehicles() != 2 || !b->veh_file[0] || !g_lrn_lat) return;
    parent_of(b->veh_file, dir, sizeof(dir));
    if (!lrn_mirror(dir, mir, sizeof(mir))) return;
    lrn_file_name(name, sizeof(name));
    make_dirs(mir);
    snprintf(path, sizeof(path), "%s/%s", mir, name);
    cap = 32 + (size_t)g_lrn_n * 48;
    text = xmalloc(cap);
    len += (size_t)snprintf(text + len, cap - len, "size=%d\r\n", g_lrn_n);
    for (i = 0; i < g_lrn_n && len < cap; i++)
        len += (size_t)snprintf(text + len, cap - len, "lat=(%d,%.3f,%.3f)\r\n", i, (double)g_lrn_lat[i], (double)g_lrn_spd[i]);
    if (len + 3 < cap) len += (size_t)snprintf(text + len, cap - len, "\r\n");
    if (write_file(path, text, len)) str_copy(g_lrn_written, sizeof(g_lrn_written), path);
    free(text);
}

const char *ai_learn_file(void) {
    return g_lrn_written;
}

/* The learning's cost (port tool, the "learn:" line of each lap): steps and their time since the last lap. */
unsigned g_lrn_steps;
uint64_t g_lrn_us;

void ai_learn_stats(unsigned *steps, double *us_each, float *tol, float *err) {
    int i;
    *steps = g_lrn_steps;
    *us_each = g_lrn_steps ? (double)g_lrn_us / (double)g_lrn_steps : 0;
    *tol = *err = 0;
    for (i = 0; i < g_count; i++) {
        if (g_bot[i].slot == 1) {
            *tol = g_bot[i].lr_tol;
            *err = g_bot[i].lr_err;
        }
    }
}

static void lrn_say(int what, float value) {
    if (g_learn_hook) g_learn_hook(what, value);
}

/* Three points' learned values moved toward their mean: 0.75 of their own plus a quarter of the mean (the sum in the
   game's order, a + b + c). */
static void lrn_smooth(float *v, int a, int b, int c, int cap15) {
    float m = (v[a] + v[b] + v[c]) * 0.33333334f * 0.25f;
    v[a] = v[a] * 0.75f + m;
    v[b] = v[b] * 0.75f + m;
    v[c] = v[c] * 0.75f + m;
    if (cap15) {
        if (v[a] > 15.0f) v[a] = 15.0f;
        if (v[b] > 15.0f) v[b] = 15.0f;
        if (v[c] > 15.0f) v[c] = 15.0f;
    }
}

/* One learning step at waypoint w: lat the car's latitude from the line there, first 0 in the step's call on the point
   before. The order of each write is the game's (spec_petits_systemes 2, the step's six points). */
void lrn_step(Bot *b, int w, float lat, int first, int depth) {
    TrackPoint p;
    float lp, a, u[4], f, q = 1.0f, alp;
    double c = b->lr_bend;
    int armed, n, pp, pn;
    if (w < 0 || w >= g_lrn_n || !wp_line(w, &p) || p.prev < 0 || p.next < 0 || p.prev >= g_lrn_n || p.next >= g_lrn_n) return;
    pp = p.prev;
    pn = p.next;
    lp = first ? lat - b->lr_prev + lat : lat;
    phys_wheel_use(u);
    a = (u[0] + u[1]) * 0.5f;
    /* 2. Armed: not when the bend changed side (h dropped when the car is more than 0.5 m off); the bend's side. */
    if (b->lr_side != 0 && (b->lr_side >= 0 || c >= 0.015f) && (b->lr_side <= 0 || c <= -0.015f)) {
        if (fabsf(lp) > 0.5f) b->lr_armed = 0;
        armed = 0;
    } else {
        armed = b->lr_armed != 0;
    }
    if (c < -0.015f) b->lr_side = -1;
    if (c > 0.015f) b->lr_side = 1;
    /* 3. The lap's error and the run of points off the line. */
    if (fabsf(lat) <= 0.5f) {
        b->lr_run = 0;
    } else {
        b->lr_run++;
        b->lr_due = 3.4028235e38f;
        b->lr_err += fabsf(lat) - 0.5f;
    }
    n = b->lr_run < 10 ? b->lr_run : 10;
    f = 1.0f - (float)n * 0.1f;
    alp = fabsf(lp);
    if (alp <= 0.15000001f && first) {
        /* 4. On the line: more speed at the point before in a bend left with grip to spare; armed after 1 s. */
        if (a < 0.80000001f && ((c < 0 && lat < 0.1f) || (c > 0 && lat > -0.1f))) g_lrn_spd[pp] += 0.25f * (0.80000001f - a);
        if (g_ai_clock <= b->lr_due) {
            if (b->lr_due == 3.4028235e38f) b->lr_due = g_ai_clock + 1.0f;
        } else {
            b->lr_armed = 1;
            b->lr_side = 0;
            b->lr_due = 3.4028235e38f;
        }
    } else if (armed) {
        if (a > 1.0f) {
            /* 5. The front tyres past their limit: less speed here, and where the offsets end behind. */
            if (g_lrn_spd[w] > 0) g_lrn_spd[w] = 0;
            if (g_lrn_spd[w] < -4.0f || fabsf(g_lrn_lat[w]) > 1.0f) {
                TrackPoint qp;
                int qw = w, k = 0;
                float d = a - 1.0f > 1.0f ? 1.0f : a - 1.0f;
                q = 0.3f;
                while (fabsf(g_lrn_lat[qw]) > 0.1f) {
                    if (++k > 50 || !wp_line(qw, &qp) || qp.prev < 0 || qp.prev >= g_lrn_n) break;
                    qw = qp.prev;
                }
                if (wp_line(qw, &qp) && qp.prev >= 0 && qp.next >= 0 && qp.prev < g_lrn_n && qp.next < g_lrn_n) {
                    g_lrn_spd[qw] -= d;
                    lrn_smooth(g_lrn_spd, qp.prev, qw, qp.next, 0);
                }
            }
            if ((c < 0 && lat > 0) || (c > 0 && lat < 0)) g_lrn_spd[w] -= (a - 1.0f) * q * f;
        } else if (first && a < 0.80000001f && ((c < 0 && lat < 0) || (c > 0 && lat > 0))) {
            g_lrn_spd[pp] += (0.80000001f - a) * 0.25f;
        }
        if (fabsf(b->lr_prev) < alp || !first) {
            /* The lateral correction, the offset beyond 6 m moved to the point before. */
            float *d = g_lrn_lat, x;
            int deep = lp <= 0 ? d[w] > 6.0f : d[w] < -6.0f;
            if ((lp <= 0 && d[w] < 0) || (lp > 0 && d[w] > 0)) f *= 2.0f;
            x = lp * f;
            if (deep) {
                if (depth < g_lrn_n) lrn_step(b, pp, lp, 0, depth + 1);
            } else if (lp <= 0 ? d[w] > 4.0f : d[w] < -4.0f) {
                d[w] -= 0.1f * x > q ? q : 0.1f * x;
                d[pp] -= 0.15000001f * x > q ? q : 0.15000001f * x;
            } else if (lp <= 0 ? d[w] > 2.0f : d[w] < -2.0f) {
                d[w] -= 0.1f * x > q ? q : 0.1f * x;
                d[pp] -= 0.1f * x > q ? q : 0.1f * x;
            } else {
                d[w] -= 0.2f * x > q ? q : 0.2f * x;
            }
        }
    }
    if (first) b->lr_prev = lat;
    /* 6. The three points smoothed (lateral: before, after, here; speed: after, before, here), the speed offsets held
       to 15 m/s. */
    lrn_smooth(g_lrn_lat, pp, pn, w, 0);
    lrn_smooth(g_lrn_spd, pn, pp, w, 1);
}

/* The learning car's lap (2 s after its line): better than the tolerance ends the learning (the file written), else the
   tolerance opens 2 cm. */
void lrn_lap(Bot *b) {
    if (!g_learning || b->slot != 1 || field_vehicles() != 2) return;
    /* (test log) the lap's error, the tolerance and the steps' cost, before the game's test */
    lrn_say(8, 0);
    g_lrn_steps = 0;
    g_lrn_us = 0;
    if (b->lr_err >= b->lr_tol) {
        lrn_say(2, b->lr_err);
        b->lr_tol += 0.02f;
        b->lr_err = 0;
    } else {
        lrn_say(3, 0);
        lrn_write(b);
        g_learning = 0;
        lrn_say(7, 0);
        lrn_say(4, b->lr_err);
    }
}

/* The chat's line to the cars the AI drives, while learning: "status" and "finish", then the game's draws of a reply
   that goes nowhere. */
static int name_at(const char *line, const char *name) {
    size_t n = strlen(name);
    return strncasecmp(line, name, n) == 0;
}

static int name_in(const char *line, const char *name) {
    size_t n = strlen(name), i;
    if (!n) return 1;
    for (i = 0; line[i]; i++)
        if (strncasecmp(line + i, name, n) == 0) return 1;
    return 0;
}

void ai_chat(const char *line) {
    int i, value = field_vehicles();
    if (!g_learning) return;
    for (i = 0; i < g_count; i++) {
        Bot *b = &g_bot[i];
        if (b->booted || name_at(line, b->name)) continue;
        if (name_in(line, "status")) {
            lrn_say(5, b->lr_tol);
        } else if (name_in(line, "finish")) {
            b->lr_tol = 10000000.0f;
            lrn_say(6, 0);
        }
        if (name_in(line, b->name)) continue;
        if (game_rand() % (b->chat_k + 20) == 0 && value > 0 && game_rand() % value == 0) {
            b->chat_k += 20;
            if (!strchr(line, '!') && !strchr(line, '?')) (void)(game_rand() % 4);
        }
    }
}

/* The test day's start of the learning (the car's first tick in its phase 5): the key, two vehicles, the field's first
   car; its garage left at once. */
void lrn_begin(Bot *b) {
    b->lr_seen = 1;
    if (g_race.kind != 0 || settings_value("Autocalibrate AI Mode", 0) == 0 || field_vehicles() != 2 || b->slot != 1) return;
    b->lr_tol = 0;
    lrn_say(1, 0);
    g_learning = 1;
    b->lr_go = 1;
}

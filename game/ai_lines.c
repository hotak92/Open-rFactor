/* SPDX-License-Identifier: MPL-2.0 */
/* Copyright (c) 2026 retromodding90 and the Open-rFactor contributors */
/* The AI's lines (spec_ai_lignes): the geometry of the AIW's waypoints and branches, the AIW's own reading, the
   lines' curvature, their smoothing and build, the wet line and the marks along them. */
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

void yaw_rot(float yaw, float rot[9]) {
    memset(rot, 0, sizeof(float) * 9);
    rot[0] = sim_cosf(yaw);
    rot[2] = -sim_sinf(yaw);
    rot[4] = 1.0f;
    rot[6] = sim_sinf(yaw);
    rot[8] = sim_cosf(yaw);
}

/* Local -Z is the nose. yaw 0 looks down world -Z, the same axes as phys_place. */
void heading_fwd(float yaw, float *fx, float *fz) {
    *fx = -sim_sinf(yaw);
    *fz = -sim_cosf(yaw);
}

/* Car axes from yaw and the road normal. Flat ground matches yaw_rot. */
static void axes_of(float yaw, const float nrm[3], float rot[9]) {
    float up[3], f[3], s[3], z[3];
    float ul, fl, sl, dot, hx, hz;
    up[0] = nrm[0];
    up[1] = nrm[1];
    up[2] = nrm[2];
    ul = sqrtf(up[0] * up[0] + up[1] * up[1] + up[2] * up[2]);
    if (ul < 0.2f) {
        yaw_rot(yaw, rot);
        return;
    }
    up[0] /= ul;
    up[1] /= ul;
    up[2] /= ul;
    hx = -sim_sinf(yaw);
    hz = -sim_cosf(yaw);
    dot = hx * up[0] + hz * up[2];
    f[0] = hx - up[0] * dot;
    f[1] = -up[1] * dot;
    f[2] = hz - up[2] * dot;
    fl = sqrtf(f[0] * f[0] + f[1] * f[1] + f[2] * f[2]);
    if (fl < 0.2f) {
        yaw_rot(yaw, rot);
        return;
    }
    f[0] /= fl;
    f[1] /= fl;
    f[2] /= fl;
    s[0] = f[1] * up[2] - f[2] * up[1];
    s[1] = f[2] * up[0] - f[0] * up[2];
    s[2] = f[0] * up[1] - f[1] * up[0];
    sl = sqrtf(s[0] * s[0] + s[1] * s[1] + s[2] * s[2]);
    if (sl < 0.2f) {
        yaw_rot(yaw, rot);
        return;
    }
    s[0] /= sl;
    s[1] /= sl;
    s[2] /= sl;
    z[0] = s[1] * up[2] - s[2] * up[1];
    z[1] = s[2] * up[0] - s[0] * up[2];
    z[2] = s[0] * up[1] - s[1] * up[0];
    rot[0] = s[0];
    rot[1] = s[1];
    rot[2] = s[2];
    rot[3] = up[0];
    rot[4] = up[1];
    rot[5] = up[2];
    rot[6] = z[0];
    rot[7] = z[1];
    rot[8] = z[2];
}

static void sit(Bot *b) {
    axes_of(b->yaw, b->nrm, b->rot);
}

void snap(Bot *b, float hint) {
    float y = hint;
    float n[3];
    /* Same probe as the player's phys_place (+2 m). A hit far above the AIW point is a roof, not the floor. */
    n[0] = 0;
    n[1] = 1;
    n[2] = 0;
    if (!track_height(b->pos[0], b->pos[2], hint + 2.0f, &y, n) || y > hint + 1.5f || y < hint - 2.0f) {
        y = hint;
        n[0] = 0;
        n[1] = 1;
        n[2] = 0;
    }
    b->pos[1] = y + spin_ground_lift();
    b->nrm[0] = n[0];
    b->nrm[1] = n[1];
    b->nrm[2] = n[2];
    sit(b);
}

static int wp_xz(int index, float *x, float *z, int *branch);

int nearest_branch(float x, float z, int branch) {
    int i, best = -1, n = track_line_count();
    float bd = 1e12f;
    for (i = 0; i < n; i++) {
        float d, px, pz;
        int pb;
        if (!wp_xz(i, &px, &pz, &pb)) continue;
        if (branch >= 0 && pb != branch) continue;
        d = (px - x) * (px - x) + (pz - z) * (pz - z);
        if (d < bd) {
            bd = d;
            best = i;
        }
    }
    return best;
}

int branch_near(float x, float z) {
    int i, n = track_line_count(), best = 1;
    float bd = 1e12f;
    for (i = 0; i < n; i++) {
        float d, px, pz;
        int pb;
        if (!wp_xz(i, &px, &pz, &pb) || pb == 0) continue;
        d = (px - x) * (px - x) + (pz - z) * (pz - z);
        if (d < bd) {
            bd = d;
            best = pb;
        }
    }
    return best;
}

int nearest_any(float x, float z) {
    int i, n = track_line_count(), best = -1;
    float bd = 1e12f;
    for (i = 0; i < n; i++) {
        TrackPoint p;
        float d;
        if (!wp_line(i, &p)) continue;
        d = (p.x - x) * (p.x - x) + (p.z - z) * (p.z - z);
        if (d < bd) {
            bd = d;
            best = i;
        }
    }
    return best;
}

/* Dot of the step from->to with a unit heading. 0 when the step does not exist. */
static int step_dot(int from, int to, float fx, float fz, float *dot) {
    TrackPoint a, b;
    float dx, dz, len;
    if (to < 0 || !wp_line(from, &a) || !wp_line(to, &b)) return 0;
    dx = b.x - a.x;
    dz = b.z - a.z;
    len = sqrtf(dx * dx + dz * dz);
    if (!(len > 0.05f)) return 0;
    *dot = (dx * fx + dz * fz) / len;
    return 1;
}

/* The stall waypoint is a stub. Its wp_ptrs link is the pit lane. Return the
   waypoint whose next step follows PitOri, so the steer aims down the lane. */
int lane_join(const Bot *b, int *branch_out) {
    TrackPoint spot, link;
    float fx, fz, dot, best;
    int spot_i, from, aim;
    spot_i = nearest_any(b->stall[0], b->stall[2]);
    if (spot_i < 0 || !wp_line(spot_i, &spot)) return -1;
    from = spot_i;
    if (spot.link >= 0 && wp_line(spot.link, &link) && link.branch != spot.branch) from = spot.link;
    if (!wp_line(from, &link)) return -1;
    heading_fwd(b->stall_yaw, &fx, &fz);
    if (branch_out) *branch_out = link.branch ? link.branch : b->branch;
    aim = -1;
    best = 0;
    if (step_dot(from, link.next, fx, fz, &dot) && dot > best) {
        best = dot;
        aim = from;
    }
    if (link.prev >= 0 && step_dot(link.prev, from, fx, fz, &dot) && dot > best) aim = link.prev;
    if (aim < 0 && from != spot_i) aim = from;
    return aim;
}

int ahead_of(const Bot *b, int branch) {
    TrackPoint p;
    float dx, dz, fx, fz;
    int i = nearest_branch(b->pos[0], b->pos[2], branch);
    if (i < 0 || !wp_line(i, &p)) return i;
    heading_fwd(b->yaw, &fx, &fz);
    dx = p.x - b->pos[0];
    dz = p.z - b->pos[2];
    if (dx * fx + dz * fz < 0 && p.next >= 0) return p.next;
    return i;
}

/* wp_pos, before the dry latitude is applied. */
void wp_center(const TrackPoint *p, float out[3]) {
    out[0] = p->x - p->px * p->dry;
    out[1] = p->y - p->py * p->dry;
    out[2] = p->z - p->pz * p->dry;
}

int at_lat(int index, float lat, float out[3]) {
    TrackPoint p;
    float d;
    if (!wp_line(index, &p)) return 0;
    d = lat - p.dry;
    out[0] = p.x + p.px * d;
    out[1] = p.y + p.py * d;
    out[2] = p.z + p.pz * d;
    return 1;
}

/* The AIW keys the AI reads itself (aiw_lines): wp_score (lap distance and AIW sector), wp_dwidth and the header keys.
   The inside and outside lines are track.c's (spec_safetycar 3.1, from the line point E, locked values kept where the
   file put them, the others from the widths). */
float *g_aw_score, *g_aw_dl, *g_aw_dr;
unsigned char *g_aw_sec;
int g_aw_n, g_aw_ok;
float g_aw_L;                    /* the AIW's lap_length */
float g_tline_s[3] = {-1.0f, -1.0f, -1.0f}; /* AIW lap distance of the line, of sector 1 and of sector 2 */
int g_ucy;                       /* ultracarefulyellow: the safety car's line 12 is the dry line */
float g_sc_rel[2] = {0.85f, 0.95f}; /* SafetyCarReleaseDist */
float g_draft_stick = 4.0f;      /* AIDraftStickiness */

int track_lines_n(void) {
    TrackAi ta;
    track_ai(&ta);
    return ta.lines;
}

/* The wet line (spec_meteo 6.2): the line point of each waypoint at lambda = dry + (1 - k) (wet - dry), k = 1 - w (w
   the mean wetness, held to [0, 1]), wp_path[1] being the wet latitude; worked out for the whole lap at the session's
   start, then again 20 waypoints a frame in passes (latitudes, geometry, free road, then the speed profile of one
   vehicle a frame) whenever k has moved by more than 0.05 from the k they were made with. Every AIW installed has
   wp_path[1] = 0: in the rain the line slides toward wp_pos. */
static float *g_wlam;
int g_wlam_n, g_wlam_on, g_wpass, g_wpass_i;
float g_wk = 1.0f;
/* ~Dry Line (water.h): each waypoint's k from the surface where its two lines run (g_wki, the line built with it;
   g_wkn the last reading), read again once a second of the session (g_wk_t) */
static float *g_wki, *g_wkn;
static float g_wk_t = -1.0e30f;

int wp_line(int index, TrackPoint *out) {
    if (g_wlam_on && index >= 0 && index < g_wlam_n) return track_line_at(index, g_wlam[index], out);
    return track_line(index, out);
}

/* x, z and branch of wp_line(i) (the wet line's point when it moved), without the rest of the point: the scans over
   every waypoint (nearest_branch, branch_near) read only these. */
static int wp_xz(int index, float *x, float *z, int *branch) {
    if (g_wlam_on && index >= 0 && index < g_wlam_n) return track_line_xz(index, 1, g_wlam[index], x, z, branch);
    return track_line_xz(index, 0, 0, x, z, branch);
}

static float wet_k(void) {
    float w = 0.5f * (weather_wet_on() + weather_wet_off());
    return 1.0f - (w < 0 ? 0 : w > 1.0f ? 1.0f : w);
}

/* ~Dry Line: the game's k = 1 - (w_on + w_off) / 2 at waypoint i, its w_on the surface's wetness where its dry line
   runs and its w_off where its wet line runs (the game's wetnesses of the path and off it, read where the two lines
   are); the game's k where the map has neither. */
static float wet_k_at(int i) {
    TrackPoint p;
    float x, z, a, b;
    int br;
    if (!water_surface_present() || !track_line(i, &p)) return g_wk;
    if (!track_line_xz(i, 1, p.dry, &x, &z, &br)) return g_wk;
    a = water_surface_wet(x, z);
    if (!track_line_xz(i, 1, p.wet, &x, &z, &br)) return g_wk;
    b = water_surface_wet(x, z);
    if (a < 0.0f || b < 0.0f) return wet_k();
    a = 0.5f * (a + b);
    return 1.0f - (a > 1.0f ? 1.0f : a);
}

static void wet_lat_point(int i) {
    TrackPoint p;
    float k = g_wki && i < g_wlam_n ? g_wki[i] : g_wk;
    if (track_line(i, &p)) g_wlam[i] = p.dry + (1.0f - k) * (p.wet - p.dry);
}

/* The session's start: the whole lap with the current k. */
void wet_line_start(void) {
    int n = track_line_count(), i;
    free(g_wlam);
    free(g_wki);
    free(g_wkn);
    g_wlam = g_wki = g_wkn = 0;
    g_wlam_n = g_wlam_on = g_wpass = g_wpass_i = 0;
    g_wk_t = -1.0e30f;
    g_wk = wet_k();
    if (n <= 0) return;
    g_wlam = xmalloc(sizeof(float) * (size_t)n);
    g_wlam_n = n;
    if (water_surface_present()) {
        g_wki = xmalloc(sizeof(float) * (size_t)n);
        g_wkn = xmalloc(sizeof(float) * (size_t)n);
        for (i = 0; i < n; i++) g_wki[i] = g_wkn[i] = wet_k_at(i);
    }
    g_wlam_on = 0;
    for (i = 0; i < n; i++) {
        wet_lat_point(i);
        if ((g_wki ? g_wki[i] : g_wk) < 1.0f) g_wlam_on = 1;
    }
}

static void aiw_free(void) {
    free(g_aw_score);
    free(g_aw_sec);
    free(g_aw_dl);
    free(g_aw_dr);
    g_aw_score = g_aw_dl = g_aw_dr = 0;
    g_aw_sec = 0;
    g_aw_n = 0;
    g_aw_ok = 0;
}

static int key_at(const char *line, const char *key, const char **val) {
    size_t n = strlen(key);
    while (*line == ' ' || *line == '\t') line++;
    if (strncasecmp(line, key, n) != 0) return 0;
    *val = line + n;
    return 1;
}

int floats_in(const char *p, float *out, int max) {
    int n = 0;
    while (*p && *p != '(' && *p != '-' && (*p < '0' || *p > '9') && *p != '.') p++;
    if (*p == '(') p++;
    while (n < max && *p) {
        char *end;
        float f = strtof(p, &end);
        if (end == p) break;
        out[n++] = f;
        p = end;
        while (*p == ' ' || *p == '\t' || *p == ',') p++;
        if (*p == ')') break;
    }
    return n;
}

/* The AIW beside the GDB: per waypoint (each wp_pos opens one, as track.c counts them) wp_dwidth and wp_score; header
   keys ultracarefulyellow, SafetyCarReleaseDist, AIDraftStickiness, lap_length, and [Features] pitlanes. */
int g_aw_pitlanes = 1;
void aiw_lines(void) {
    char path[PATH_CAP], dir[PATH_CAP], name[96];
    uint8_t *text = 0;
    size_t size = 0;
    const char *p, *slash;
    char *dot;
    int n = track_line_count(), count = 0, cap, in_wp = 0;
    aiw_free();
    g_aw_L = 0;
    g_ucy = 0;
    g_sc_rel[0] = 0.85f;
    g_sc_rel[1] = 0.95f;
    g_draft_stick = 4.0f;
    g_aw_pitlanes = 1;
    if (n <= 0 || !g_gdb_path[0]) return;
    parent_of(g_gdb_path, dir, sizeof(dir));
    slash = strrchr(g_gdb_path, '/');
    str_copy(name, sizeof(name), slash ? slash + 1 : g_gdb_path);
    dot = strrchr(name, '.');
    if (dot) *dot = 0;
    if (strlen(name) + 5 >= sizeof(name)) return;
    strcat(name, ".aiw");
    if (!find_ci(dir, name, path, sizeof(path)) || !read_file(path, &text, &size) || !text) return;
    text = xrealloc(text, size + 1);
    {
        /* NUL bytes in the header comment (twelve installed AIW) read as blanks, as track.c reads them. */
        size_t k;
        for (k = 0; k < size; k++) {
            if (!text[k]) text[k] = ' ';
        }
    }
    text[size] = 0;
    cap = n + 1;
    g_aw_score = calloc((size_t)cap, sizeof(float));
    g_aw_sec = calloc((size_t)cap, 1);
    g_aw_dl = calloc((size_t)cap, sizeof(float));
    g_aw_dr = calloc((size_t)cap, sizeof(float));
    if (!g_aw_score || !g_aw_sec || !g_aw_dl || !g_aw_dr) {
        free(text);
        aiw_free();
        return;
    }
    p = (const char *)text;
    while (*p) {
        char line[256];
        const char *v;
        float f[4];
        size_t k = 0;
        int cur = count - 1;
        while (*p && *p != '\n' && *p != '\r') {
            if (k + 1 < sizeof(line)) line[k++] = *p;
            p++;
        }
        while (*p == '\n' || *p == '\r') p++;
        line[k] = 0;
        if (line[0] == '[') {
            in_wp = strncasecmp(line, "[Waypoint]", 10) == 0;
            continue;
        }
        if (!in_wp) {
            /* [Features] pitlanes: how many pit lanes the AIW has (the second lane's branch 2 then counts beside the
               main line and the first lane where the AI reset looks for the car's place). */
            if (key_at(line, "pitlanes=", &v) && floats_in(v, f, 1) == 1) g_aw_pitlanes = file_ftoi(f[0]);
            continue;
        }
        if (key_at(line, "wp_pos=", &v)) {
            count++;
            if (count > n) break;
            continue;
        }
        if (count == 0) {
            if (key_at(line, "ultracarefulyellow=", &v) && floats_in(v, f, 1) == 1) g_ucy = f[0] != 0;
            if (key_at(line, "SafetyCarReleaseDist=", &v) && floats_in(v, f, 2) == 2) {
                if (f[0] >= 0 && f[0] <= 1.0f && f[1] >= 0 && f[1] <= 1.0f) {
                    g_sc_rel[0] = f[0];
                    g_sc_rel[1] = f[1];
                }
            }
            if (key_at(line, "AIDraftStickiness=", &v) && floats_in(v, f, 1) == 1) g_draft_stick = f[0];
            if (key_at(line, "lap_length=", &v) && floats_in(v, f, 1) == 1) g_aw_L = f[0];
            continue;
        }
        if (cur < 0 || cur >= n) continue;
        if (key_at(line, "wp_dwidth=", &v) && floats_in(v, f, 2) == 2) {
            g_aw_dl[cur] = f[0];
            g_aw_dr[cur] = f[1];
        } else if (key_at(line, "wp_score=", &v) && floats_in(v, f, 2) == 2) {
            g_aw_sec[cur] = (unsigned char)(f[0] < 0 ? 0 : f[0] > 2 ? 2 : f[0]);
            g_aw_score[cur] = f[1];
        }
    }
    free(text);
    if (count == n) {
        g_aw_n = n;
        g_aw_ok = 1;
    }
    if (!g_aw_ok) aiw_free();
}

float line_lat(const TrackPoint *p, int mode) {
    if (mode == 1 || mode == 7) return p->in_lat;
    if (mode == 2 || mode == 9) return p->out_lat;
    if (mode == 6) return p->in_lat - 3.5f;
    if (mode == 10) return p->out_lat + 3.5f;
    if (mode == 5) return p->in_lat - 6.5f;
    if (mode == 11) return p->dry - 3.5f;
    /* 12, the safety car's: inside + 1.75 m, or the dry line with ultracarefulyellow. */
    if (mode == 12) return g_ucy ? p->dry : p->in_lat + 1.75f;
    return p->dry;
}
AiVeh g_veh0;
AiVeh *g_veh[AI_VEH_MAX] = {&g_veh0};
AiVeh *AV = &g_veh0;
/* Tables in use: the car's own once it has built them, else its vehicle's. */
PerfT *PT = &g_veh0.perf;

/* Curvature of the circle through the origin, (a1, a2) and (a3, a4): 0 when a2 is 0 or equals a4, when the three points
   are in line, or when the centre is the origin. */
static float circle_curv(double a1, double a2, double a3, double a4) {
    double e1 = a1 * a1 + a2 * a2, e2 = a3 * a3 + a4 * a4, det, h, k, r;
    if (a2 == 0 || a4 == a2) return 0;
    det = 4.0 * (a1 * a4 - a2 * a3);
    if (det == 0) return 0;
    h = 2.0 * (e1 * a4 - a2 * e2) / det;
    k = 2.0 * (a1 * e2 - a3 * e1) / det;
    r = sqrt(h * h + k * k);
    return r != 0 ? (float)(1.0 / r) : 0.0f;
}

static void curv_free(void) {
    int s;
    for (s = 0; s < 3; s++) {
        free(g_kap[s]);
        free(g_kv[s]);
        free(g_glat[s]);
        free(g_gn[s]);
        free(g_glong[s]);
        g_kap[s] = g_kv[s] = g_glat[s] = g_gn[s] = g_glong[s] = 0;
    }
    free(g_grip);
    free(g_grip_pl[0]);
    free(g_grip_pl[1]);
    free(g_ctri);
    free(g_rad);
    g_grip = g_rad = g_grip_pl[0] = g_grip_pl[1] = 0;
    g_ctri = 0;
    g_curv_n = 0;
}

/* E's latitude at waypoint j (from wp_pos): the dry line's (the builds put E there first), or the wet blend of the
   moment (blend: the geometry made when the AIW is read). */
static float curv_e(int j, int blend) {
    TrackPoint q;
    if (blend && g_wlam_on && j >= 0 && j < g_wlam_n) return g_wlam[j];
    return track_line(j, &q) ? q.dry : 0;
}

/* The point of line s at waypoint j for the geometry below: E at latitude e (from wp_pos), the inside or outside from
   it (track.c: a locked line where the file put it, an unlocked one from E). The adjustment's try: point mv's line ml
   (0 E, 1 a locked inside) at mlat. */
static int curv_line_pt(int j, int s, float e, int mv, int ml, float mlat, float out[3]) {
    TrackPoint q;
    float lat;
    if (j == mv && ml == 0) e = mlat;
    if (!track_line_at(j, e, &q)) return 0;
    lat = s == 0 ? e : s == 1 ? ((j == mv && ml == 1 && (q.locked & 1)) ? mlat : q.in_lat) : q.out_lat;
    out[0] = q.x + q.px * (lat - e);
    out[1] = q.y + q.py * (lat - e);
    out[2] = q.z + q.pz * (lat - e);
    return 1;
}

/* The corner speed's geometry of waypoint i (spec_ai_physics 15), for its first `lines` lines (1: E; 2: and the inside;
   3: and the outside). E's values are first put back to none (no curvature, gravity straight down, grip 1); the
   waypoint needs a previous and a next point (the last point of a pit lane before the track takes the track's point it
   joins as its middle). For each line, the three line points are put on the ground (the game's probe from the point, 1
   m up, each waypoint's last triangle tried first); the middle one gives the ground's normal n, unless probes 0.71 m
   away on either side of the chord (prev - next) find a normal 8 degrees or more off: then n is the sum of the two most
   upright of those two normals and the normal of the plane through the three ground points. In the frame L = n x chord
   (across), n, F = L x n (along), the circles through the three points give the lateral curvature (in the plane across,
   > 0 toward L when the neighbours lie on L's side) and the vertical one (in the plane along n, > 0 for a crest), and
   gravity's three components; the grip is that of the middle point's ground, the last line's. A line whose probe finds
   no ground is left as it was. blend, mv, ml, mlat: curv_e and curv_line_pt. */
static void curv_point(int i, int lines, int blend, int mv, int ml, float mlat) {
    TrackPoint p, q;
    int ip, in, cen = i, s;
    if (i < 0 || i >= g_curv_n || !track_line(i, &p)) return;
    g_kap[0][i] = 0;
    g_kv[0][i] = 0;
    g_glat[0][i] = 0;
    g_gn[0][i] = -9.81f;
    g_glong[0][i] = 0;
    g_grip[i] = g_grip_pl[0][i] = g_grip_pl[1][i] = 1.0f;
    if (g_geo_stamp && i < g_geo_n) g_geo_stamp[i] = ++g_geo_clock;
    ip = p.prev;
    in = p.next;
    if (ip < 0 || in < 0 || ip >= g_curv_n || in >= g_curv_n) return;
    if (p.branch == 1 && track_line(in, &q) && q.branch == 0) {
        ip = i;
        cen = in;
        in = q.next;
        if (in < 0 || in >= g_curv_n) return;
    }
    for (s = 0; s < lines && s < 3; s++) {
        float P0[3], P1[3], P2[3], n[3], c[3], L[3], F[3], d0[3], d2[3], h, cc, ll, hq, hx, hz, u, w;
        float lat0, nrm0, lon0, lat2, nrm2, lon2, kv, kl;
        const TrackTerrain *ter = 0;
        if (!curv_line_pt(ip, s, curv_e(ip, blend), mv, ml, mlat, P0) || !curv_line_pt(cen, s, curv_e(cen, blend), mv, ml, mlat, P1) ||
            !curv_line_pt(in, s, curv_e(in, blend), mv, ml, mlat, P2))
            continue;
        if (!track_ground_mt(P0[0], P0[1], P0[2], 1.0f, &g_ctri[ip], &h, 0, 0)) continue;
        P0[1] = h;
        if (!track_ground_mt(P1[0], P1[1], P1[2], 1.0f, &g_ctri[cen], &h, n, &ter)) continue;
        P1[1] = h;
        if (!track_ground_mt(P2[0], P2[1], P2[2], 1.0f, &g_ctri[in], &h, 0, 0)) continue;
        P2[1] = h;
        c[0] = P0[0] - P2[0];
        c[1] = P0[1] - P2[1];
        c[2] = P0[2] - P2[2];
        cc = c[1] * c[1] + c[2] * c[2] + c[0] * c[0];
        if (cc == 0) continue;
        hq = 0.5f / sqrtf(cc);
        hx = c[0] * hq;
        hz = c[2] * hq;
        u = hz + hx;
        w = hx - hz;
        {
            float A[3], B[3], nA[3], nB[3], ha, hb;
            int ta = g_ctri[cen], tb = g_ctri[cen];
            A[0] = P1[0] - w;
            A[1] = P1[1];
            A[2] = P1[2] - u;
            B[0] = P1[0] - u;
            B[1] = P1[1];
            B[2] = P1[2] + w;
            if (track_ground_mt(A[0], A[1], A[2], 1.0f, &ta, &ha, nA, 0) && track_ground_mt(B[0], B[1], B[2], 1.0f, &tb, &hb, nB, 0) &&
                (nA[0] * n[0] + nA[1] * n[1] + nA[2] * n[2] < 0.99f || nB[1] * n[1] + nB[2] * n[2] + nB[0] * n[0] < 0.99f)) {
                float a[3], b[3], v[3][3], pl, t;
                int x, y, z;
                a[0] = A[0] - P1[0];
                a[1] = ha - P1[1];
                a[2] = A[2] - P1[2];
                b[0] = B[0] - P1[0];
                b[1] = hb - P1[1];
                b[2] = B[2] - P1[2];
                v[2][0] = a[1] * b[2] - a[2] * b[1];
                v[2][1] = a[2] * b[0] - a[0] * b[2];
                v[2][2] = a[0] * b[1] - a[1] * b[0];
                pl = sqrtf(v[2][2] * v[2][2] + v[2][1] * v[2][1] + v[2][0] * v[2][0]);
                if (pl > 0) {
                    pl = 1.0f / pl;
                    v[2][0] *= pl;
                    v[2][1] *= pl;
                    v[2][2] *= pl;
                    for (z = 0; z < 3; z++) {
                        v[0][z] = nA[z];
                        v[1][z] = nB[z];
                    }
                    /* The three normals by their upward part, smallest first; the two most upright are summed. */
                    for (x = 0; x < 2; x++)
                        for (y = x + 1; y < 3; y++)
                            if (v[y][1] < v[x][1])
                                for (z = 0; z < 3; z++) {
                                    t = v[x][z];
                                    v[x][z] = v[y][z];
                                    v[y][z] = t;
                                }
                    for (z = 0; z < 3; z++) n[z] = v[2][z] + v[1][z];
                    pl = 1.0f / sqrtf(n[1] * n[1] + n[2] * n[2] + n[0] * n[0]);
                    n[0] *= pl;
                    n[1] *= pl;
                    n[2] *= pl;
                }
            }
        }
        L[0] = n[1] * c[2] - n[2] * c[1];
        L[1] = n[2] * c[0] - n[0] * c[2];
        L[2] = n[0] * c[1] - n[1] * c[0];
        ll = L[0] * L[0] + L[1] * L[1] + L[2] * L[2];
        if (ll == 0) continue;
        ll = 1.0f / sqrtf(ll);
        L[0] *= ll;
        L[1] *= ll;
        L[2] *= ll;
        F[0] = L[1] * n[2] - L[2] * n[1];
        F[1] = L[2] * n[0] - L[0] * n[2];
        F[2] = L[0] * n[1] - L[1] * n[0];
        g_grip[i] = ter ? 0.65f * ter->dry + 0.35f : 1.0f;
        g_grip_pl[0][i] = ter ? ter->dry : 1.0f;
        g_grip_pl[1][i] = ter ? ter->wet : 1.0f;
        d0[0] = P0[0] - P1[0];
        d0[1] = P0[1] - P1[1];
        d0[2] = P0[2] - P1[2];
        d2[0] = P2[0] - P1[0];
        d2[1] = P2[1] - P1[1];
        d2[2] = P2[2] - P1[2];
        lat0 = L[2] * d0[2] + L[1] * d0[1] + L[0] * d0[0];
        nrm0 = n[2] * d0[2] + n[1] * d0[1] + n[0] * d0[0];
        lon0 = F[0] * d0[0] + F[1] * d0[1] + F[2] * d0[2];
        lat2 = L[2] * d2[2] + L[1] * d2[1] + L[0] * d2[0];
        nrm2 = n[2] * d2[2] + n[1] * d2[1] + n[0] * d2[0];
        lon2 = F[0] * d2[0] + F[1] * d2[1] + F[2] * d2[2];
        kv = circle_curv(nrm0, lon0, nrm2, lon2);
        if (nrm0 + nrm2 > 0) kv = -kv;
        kl = circle_curv(lat0, lon0, lat2, lon2);
        if (lat0 + lat2 < 0) kl = -kl;
        g_kap[s][i] = -kl;
        g_kv[s][i] = kv;
        g_glat[s][i] = 9.81f * L[1];
        g_gn[s][i] = -9.81f * n[1];
        g_glong[s][i] = -9.81f * F[1];
    }
}

/* The racing line's turning radius at point i (spec_ai_physics 13): the lines through the line points E of i and of its
   next point, each across that point's direction (+0xF0, horizontal), meet at P; the radius is the shorter of P's
   distances to the two points. 999999 when the lines are parallel, 0 when the point is its own next. */
static float line_radius(int i, const TrackPoint *p) {
    TrackPoint q;
    float ui[3], uj[3], n1x, n1z, n2x, n2z, cr, t, s, px, pz, a, b;
    if (p->next < 0 || !wp_line(p->next, &q)) return 999999.0f;
    if (p->next == i) return 0;
    wp_dir(i, p, ui);
    wp_dir(p->next, &q, uj);
    n1x = -ui[2];
    n1z = ui[0];
    n2x = -uj[2];
    n2z = uj[0];
    cr = uj[2] * ui[0] + uj[0] * n1x;
    if (cr > -0.00001f && cr < 0.00001f) return 999999.0f;
    if (n2x == 0) n2x = 0.0000099999997f;
    s = n2z / n2x;
    t = (s * q.x + p->z - q.z - s * p->x) / (s * n1x - n1z);
    px = n1x * t + p->x;
    pz = n1z * t + p->z;
    a = sqrtf((px - q.x) * (px - q.x) + (pz - q.z) * (pz - q.z));
    b = sqrtf((px - p->x) * (px - p->x) + (pz - p->z) * (pz - p->z));
    return b < a ? b : a;
}

/* When the AIW has been read: the geometry of the three lines of every point and the third pass, on the line of the
   moment; no lap estimate yet. Kept as long as the AIW. */
static void curv_room(int n) {
    unsigned serial = track_lines_serial();
    int s, i;
    if (g_curv_n == n && g_curv_serial == serial && g_kap[0]) return;
    curv_free();
    if (n <= 0) return;
    for (s = 0; s < 3; s++) {
        g_kap[s] = xmalloc(sizeof(float) * (size_t)n);
        g_kv[s] = xmalloc(sizeof(float) * (size_t)n);
        g_glat[s] = xmalloc(sizeof(float) * (size_t)n);
        g_gn[s] = xmalloc(sizeof(float) * (size_t)n);
        g_glong[s] = xmalloc(sizeof(float) * (size_t)n);
        for (i = 0; i < n; i++) {
            g_kap[s][i] = g_kv[s][i] = g_glat[s][i] = g_glong[s][i] = 0;
            g_gn[s][i] = -9.81f;
        }
    }
    g_grip = xmalloc(sizeof(float) * (size_t)n);
    g_grip_pl[0] = xmalloc(sizeof(float) * (size_t)n);
    g_grip_pl[1] = xmalloc(sizeof(float) * (size_t)n);
    g_rad = xmalloc(sizeof(float) * (size_t)n);
    g_ctri = xmalloc(sizeof(int) * (size_t)n);
    memset(g_ctri, 0, sizeof(int) * (size_t)n);
    g_curv_n = n;
    g_curv_serial = serial;
    g_lap_known = 0;
    for (i = 0; i < n; i++) {
        TrackPoint p;
        g_grip[i] = g_grip_pl[0][i] = g_grip_pl[1][i] = 1.0f;
        g_rad[i] = wp_line(i, &p) ? line_radius(i, &p) : 999999.0f;
    }
    for (i = 0; i < n; i++) curv_point(i, 3, 1, -1, 0, 0);
}

/* A waypoint's line segment: its 3D length to the next point, and a new stamp. */
static void geo_lens(int i) {
    TrackPoint p, c;
    if (g_geo_stamp) g_geo_stamp[i] = ++g_geo_clock;
    g_len3[i] = 0;
    if (wp_line(i, &p) && p.next >= 0 && wp_line(p.next, &c)) {
        float dx = c.x - p.x, dy = c.y - p.y, dz = c.z - p.z;
        g_len3[i] = sqrtf(dx * dx + dy * dy + dz * dz);
    }
}

/* One waypoint of the wet line's second pass (spec_meteo 6.2, 20 points a frame): its segment and the third pass's
   radius. Its corner geometry stays (the game does not make it again for the wet line). */
static void geo_point(int i) {
    TrackPoint p;
    geo_lens(i);
    if (g_rad && i < g_curv_n) g_rad[i] = wp_line(i, &p) ? line_radius(i, &p) : 999999.0f;
}

/* Each waypoint's distance along its pit lane (the game's waypoint +0x8C, set once after the AIW's load): 0 on the main
   loop; on a lane (a branch 1 to pitlanes that a main point links to) 0 at that linked first point, then the previous
   point's plus its line segment, point after point while the next one's previous is this one (the lane's last point,
   whose next is back on the main loop, keeps 0). The game gives a stall stub the mean of the two lane points around it;
   the port reads the distance only for a stall waypoint without a link (approach_stall), never a stub's. The stall's
   approach takes the difference of the stall waypoint's and the car's waypoint's. */
float *g_lane_d;

static void lane_dist_build(int n) {
    int i, lanes = track_pitlanes();
    free(g_lane_d);
    g_lane_d = n > 0 ? xmalloc(sizeof(float) * (size_t)n) : 0;
    if (!g_lane_d) return;
    for (i = 0; i < n; i++) g_lane_d[i] = 0;
    for (i = 0; i < n; i++) {
        TrackPoint p, l, v, q;
        int first, cur, guard = 0;
        if (!wp_line(i, &p) || p.branch != 0 || p.link < 0 || p.link >= n || !wp_line(p.link, &l)) continue;
        if (l.branch < 1 || l.branch > lanes) continue;
        first = p.link;
        g_lane_d[first] = 0;
        for (cur = l.next; cur >= 0 && cur < n && cur != first && guard++ < n && wp_line(cur, &v);) {
            if (v.next < 0 || v.next >= n || !wp_line(v.next, &q) || q.prev != cur || v.prev < 0 || v.prev >= n) break;
            g_lane_d[cur] = g_lane_d[v.prev] + g_len3[v.prev];
            cur = v.next;
        }
    }
}

float lane_d(int w) {
    return g_lane_d && w >= 0 && w < g_geo_n ? g_lane_d[w] : 0;
}

/* The session's segments, and the corner geometry when the AIW is new. */
void geo_build(int n) {
    int i;
    free(g_len3);
    free(g_geo_stamp);
    g_len3 = 0;
    g_geo_stamp = 0;
    g_geo_n = 0;
    if (n <= 0) {
        curv_free();
        return;
    }
    g_len3 = xmalloc(sizeof(float) * (size_t)n);
    g_geo_stamp = xmalloc(sizeof(unsigned) * (size_t)n);
    g_geo_n = n;
    curv_room(n);
    for (i = 0; i < n; i++) geo_lens(i);
    lane_dist_build(n);
}

/* The line adjustment (spec_ai_physics 15) with the tables PT of the vehicle being built: for each pass Auto Line
   Smooth asks (bit 1 the dry line, bit 2 the inside), the main loop's points that have a previous and a next point,
   slowest first (the point's corner speed on that line), each tried from -4.5 to +4.5 cm around where it is, by 1 cm; a
   try is kept when the lowest corner speed of the point and its two neighbours beats the best so far (the point as it
   is first). An unlocked inside cannot move (the game rebuilds it from E at each try). The moves stay while the AIW is
   loaded (track_line_move). Returns the number of points moved. */
static int line_smooth(void) {
    int bits = (int)settings_value("Auto Line Smooth", 1.0f), n = g_curv_n, pass, moved = 0;
    float *key;
    int *ord;
    if (n <= 0 || !(bits & 3)) return 0;
    key = xmalloc(sizeof(float) * (size_t)n);
    ord = xmalloc(sizeof(int) * (size_t)n);
    for (pass = 1; pass <= 2; pass++) {
        int sl = pass - 1, cnt = 0, i, k;
        if (!(bits & pass)) continue;
        for (i = 0; i < n; i++) {
            TrackPoint p;
            float v;
            if (!track_line(i, &p) || p.branch != 0 || p.prev < 0 || p.next < 0) continue;
            /* (the game makes the two neighbours' geometry again too; nothing of theirs is read here) */
            curv_point(i, pass, 0, -1, 0, 0);
            v = corner_v(g_kap[sl][i], i, sl);
            for (k = 0; k < cnt && v > key[k]; k++) {
            }
            memmove(key + k + 1, key + k, sizeof(float) * (size_t)(cnt - k));
            memmove(ord + k + 1, ord + k, sizeof(int) * (size_t)(cnt - k));
            key[k] = v;
            ord[k] = i;
            cnt++;
        }
        for (k = 0; k < cnt; k++) {
            TrackPoint p;
            int i = ord[k], ip, in;
            float m0, lat0, best, t, hi, va, vb, vc;
            if (!track_line(i, &p) || (sl == 1 && !(p.locked & 1))) continue;
            ip = p.prev;
            in = p.next;
            curv_point(i, pass, 0, -1, 0, 0);
            curv_point(ip, pass, 0, -1, 0, 0);
            curv_point(in, pass, 0, -1, 0, 0);
            va = corner_v(g_kap[sl][i], i, sl);
            vb = corner_v(g_kap[sl][ip], ip, sl);
            vc = corner_v(g_kap[sl][in], in, sl);
            m0 = vb < vc ? vb : vc;
            if (va < m0) m0 = va;
            lat0 = sl ? p.in_lat : p.dry;
            best = lat0;
            t = (float)((double)lat0 - (double)0.045f);
            hi = (float)((double)lat0 + (double)0.05f);
            if (hi > t) {
                for (;;) {
                    float m;
                    double nx;
                    curv_point(i, pass, 0, i, sl, t);
                    curv_point(ip, pass, 0, i, sl, t);
                    curv_point(in, pass, 0, i, sl, t);
                    va = corner_v(g_kap[sl][i], i, sl);
                    vb = corner_v(g_kap[sl][ip], ip, sl);
                    vc = corner_v(g_kap[sl][in], in, sl);
                    m = vb < vc ? vb : vc;
                    if (va < m) m = va;
                    if (m0 < m) {
                        m0 = m;
                        best = t;
                    }
                    nx = (double)t + (double)0.01f;
                    if ((double)hi <= nx) break;
                    t = (float)nx;
                }
            }
            if (best != lat0 && track_line_move(i, sl, best)) moved++;
        }
    }
    free(key);
    free(ord);
    return moved;
}

/* The lines' part of a build of a speed profile, with the tables PT: the line adjustment, then every point's corner
   geometry on the dry line (its three lines while the game has no lap estimate), then the wet blend, the segments and
   the free road on the moved lines. The third pass's radius stays. */
unsigned g_ls_builds, g_ls_moved;
uint64_t g_ls_us;

void lines_build(void) {
    uint64_t t0 = prof_now();
    int n = g_curv_n, i;
    if (n <= 0 || n != track_line_count()) return;
    g_ls_moved += (unsigned)line_smooth();
    for (i = 0; i < n; i++) curv_point(i, g_lap_known ? 1 : 3, 0, -1, 0, 0);
    g_lap_known = 1;
    if (g_wlam && g_wlam_n == n)
        for (i = 0; i < n; i++) wet_lat_point(i);
    if (g_len3 && g_geo_n == n)
        for (i = 0; i < n; i++) geo_lens(i);
    if (g_ai_free && g_free_n == n)
        for (i = 0; i < n; i++) free_point(i);
    g_ls_builds++;
    g_ls_us += prof_now() - t0;
}

/* The profile's backward pass (spec_speed 3.2, step 2) on the speeds v of the n waypoints: from every waypoint back
   over the previous ones, Heun steps over the 3D segment with the deceleration of the earlier point on its dry-line
   curvature; it stops where the speed reached is not lower than the one the earlier point holds. */
void brake_back(float *v_wp, int n) {
    int i;
    for (i = 0; i < n; i++) {
        int cur = i, guard = 0;
        while (guard++ < n) {
            TrackPoint p, q;
            int prev;
            float v, ds, d0, vm, d1, vn;
            if (!wp_line(cur, &p) || p.prev < 0 || p.prev >= n) break;
            prev = p.prev;
            if (!wp_line(prev, &q) || q.next != cur) break;
            v = v_wp[cur];
            ds = g_len3[prev];
            if (!(v > 0.1f) || !(ds > 0.01f)) break;
            d0 = decel_at(v, g_kap[0][prev], prev);
            vm = v + 0.5f * d0 * ds / v;
            if (!(vm > 0.1f)) break;
            d1 = decel_at(vm, g_kap[0][prev], prev);
            vn = v + d1 * ds / vm;
            if (!(vn > 0) || vn > v_wp[prev]) break;
            v_wp[prev] = vn;
            cur = prev;
        }
    }
}

/* Waypoint profile (dry line): each point's corner speed, then braking back from every point and
   accelerating forward from every point (Heun steps over the 3D segment), the lower kept. The slowest
   corner of the main line is V_min. */
static void bake_profile(void);

/* While the session loads its vehicles (ai_start), each vehicle's build moves the lines first, as the game builds a
   profile for each vehicle type of the session (its static flag allows one pass a load). */
int g_build_lines;

void bake_speeds(void) {
    int n = track_line_count();
    free(AV->lim);
    free(g_lim_in);
    free(g_lim_out);
    AV->lim = g_lim_in = g_lim_out = 0;
    AV->lim_n = 0;
    if (n <= 0) return;
    perf_build(&AV->perf);
    if (g_geo_n != n) geo_build(n);
    if (g_build_lines) lines_build();
    bake_profile();
}

/* The profile of the current vehicle from its tables and the line's geometry (bake_speeds, and again once the wet
   line has moved). */
static void bake_profile(void) {
    int n = track_line_count(), i;
    free(AV->lim);
    free(g_lim_in);
    free(g_lim_out);
    AV->lim = g_lim_in = g_lim_out = 0;
    AV->lim_n = 0;
    if (n <= 0 || g_geo_n != n) return;
    AV->lim = xmalloc(sizeof(float) * (size_t)n);
    AV->lim_n = n;
    free(AV->walk_v);
    AV->walk_v = xmalloc(sizeof(float) * (size_t)n);
    AV->vmin = 1.0e9f;
    for (i = 0; i < n; i++) {
        TrackPoint p;
        AV->lim[i] = corner_v(g_kap[0][i], i, 0);
        if (wp_line(i, &p) && p.branch == 0 && AV->lim[i] < AV->vmin) AV->vmin = AV->lim[i];
    }
    if (!(AV->vmin < 1.0e8f)) AV->vmin = 10.0f;
    for (i = 0; i < n; i++) AV->walk_v[i] = AV->lim[i];
    brake_back(AV->lim, n);
    for (i = 0; i < n; i++) {
        int cur = i, guard = 0;
        while (guard++ < n) {
            TrackPoint p, q;
            int nxt;
            float v, ds, a0, vm, a1, vn;
            if (!wp_line(cur, &p) || p.next < 0 || p.next >= n) break;
            nxt = p.next;
            if (!wp_line(nxt, &q) || q.prev != cur) break;
            v = AV->lim[cur];
            ds = g_len3[cur];
            if (!(v > 0.1f) || !(ds > 0.01f)) break;
            a0 = accel_at(v, g_kap[0][cur], cur);
            vm = v + 0.5f * a0 * ds / v;
            if (!(vm > 0.1f)) break;
            a1 = accel_at(vm, g_kap[0][cur], cur);
            vn = v + a1 * ds / vm;
            if (!(vn > 0) || vn >= AV->lim[nxt]) break;
            AV->lim[nxt] = vn;
            cur = nxt;
        }
    }
}

/* Once a frame: the next 20 waypoints of a recomputation in progress, or a new one when k moved by over 0.05. */
void wet_line_step(void) {
    uint64_t t0;
    int i, end;
    if (!g_wlam || g_wlam_n != track_line_count()) return;
    if (!g_wpass && g_wki) {
        /* ~Dry Line: once a second, every waypoint's k from the surface; a new line when they moved by over 0.05 on
           average (the game's step on its one k: the four passes, a speed profile a frame, as often as the game's
           whole-track k would), from the readings of that second */
        double moved = 0.0;
        if (g_ai_clock >= g_wk_t && g_ai_clock < g_wk_t + 1.0f) return;
        g_wk_t = g_ai_clock;
        g_wk = wet_k();
        for (i = 0; i < g_wlam_n; i++) {
            g_wkn[i] = wet_k_at(i);
            moved += (double)fabsf(g_wkn[i] - g_wki[i]);
        }
        if (!(g_wlam_n > 0 && moved > 0.05 * (double)g_wlam_n)) return;
        memcpy(g_wki, g_wkn, sizeof(float) * (size_t)g_wlam_n);
        g_wpass = 1;
        g_wpass_i = 0;
        g_wlam_on = 1;
    } else if (!g_wpass) {
        float k = wet_k();
        if (!(fabsf(k - g_wk) > 0.05f)) return;
        g_wk = k;
        g_wpass = 1;
        g_wpass_i = 0;
        g_wlam_on = 1;
    }
    t0 = prof_now();
    end = g_wpass_i + 20;
    if (g_wpass <= 3 && end > g_wlam_n) end = g_wlam_n;
    if (g_wpass == 1) {
        for (i = g_wpass_i; i < end; i++) wet_lat_point(i);
    } else if (g_wpass == 2) {
        if (g_geo_n == g_wlam_n)
            for (i = g_wpass_i; i < end; i++) geo_point(i);
    } else if (g_wpass == 3) {
        for (i = g_wpass_i; i < end; i++) free_point(i);
    } else {
        /* The speed profile of one vehicle a frame, from its tables and the new geometry. */
        AiVeh *was = AV;
        PerfT *pt = PT;
        while (g_wpass_i < AI_VEH_MAX && (!g_veh[g_wpass_i] || !g_veh[g_wpass_i]->on)) g_wpass_i++;
        if (g_wpass_i < AI_VEH_MAX) {
            av_set(g_veh[g_wpass_i]);
            bake_profile();
            AV = was;
            PT = pt;
        }
        end = g_wpass_i + 1;
    }
    g_wpass_i = end;
    if ((g_wpass <= 3 && g_wpass_i >= g_wlam_n) || (g_wpass == 4 && g_wpass_i >= AI_VEH_MAX)) {
        if (g_wpass == 1) {
            g_wlam_on = g_wk < 1.0f;
            for (i = 0; g_wki && i < g_wlam_n; i++) {
                if (g_wki[i] < 1.0f) g_wlam_on = 1;
            }
        }
        g_wpass = g_wpass == 4 ? 0 : g_wpass + 1;
        g_wpass_i = 0;
    }
    prof_add(PROF_AI_LINE, prof_now() - t0);
}

/* Marks left on waypoints by slow or stranded cars: a latitude band, the slowest marker's speed,
   who left it, and an expiry 0.25 s ahead that each new mark pushes back. */
float *g_mk_lo, *g_mk_hi, *g_mk_v, *g_mk_until;
int *g_mk_who;
int g_mk_n;

void marks_reset(void) {
    int n = track_line_count(), i;
    if (n != g_mk_n) {
        free(g_mk_lo); free(g_mk_hi); free(g_mk_v); free(g_mk_until); free(g_mk_who);
        g_mk_lo = g_mk_hi = g_mk_v = g_mk_until = 0;
        g_mk_who = 0;
        g_mk_n = 0;
        if (n <= 0) return;
        g_mk_lo = xmalloc(sizeof(float) * (size_t)n);
        g_mk_hi = xmalloc(sizeof(float) * (size_t)n);
        g_mk_v = xmalloc(sizeof(float) * (size_t)n);
        g_mk_until = xmalloc(sizeof(float) * (size_t)n);
        g_mk_who = xmalloc(sizeof(int) * (size_t)n);
        g_mk_n = n;
    }
    for (i = 0; i < g_mk_n; i++) {
        g_mk_until[i] = -1.0f;
        g_mk_gen++;
        g_mk_who[i] = -1;
    }
}

/* Half-band of a mark: the larger of the car's length and width. The length is the wheelbase plus
   overhangs (estimated, the body size is not exposed). */
float car_span(void) {
    float len = AV->wb > 0.5f ? AV->wb + 1.6f : 4.5f;
    return len > 2.0f ? len : 2.0f;
}

/* A waypoint that can take a mark: not the wp_wpse point, whose speed pointer is the lane's Vp with an infinite
   deadline; the game's posting leaves such a point alone, whoever marks it. */
int mark_open(int k) {
    TrackPoint p;
    return !(wp_line(k, &p) && p.wpse);
}

/* Mark the waypoint the car last passed (its current waypoint's previous, +0x194) with its latitude band and speed: the
   latitude of its CG (+0x2898) on its current waypoint, from that waypoint's line point (here taken to the marked
   waypoint's frame). A live mark from a faster car is widened and taken over; a live mark from a slower car keeps its
   speed. */
void post_mark(const Bot *b, int self) {
    TrackPoint p, n;
    float lc, w, v;
    int k;
    if (g_mk_n <= 0 || b->wp < 0 || !wp_line(b->wp, &p) || p.prev < 0 || p.prev >= g_mk_n || !wp_line(p.prev, &n) || n.wpse) return;
    k = p.prev;
    lc = point_lat(&p, b->cgw) - p.dry + n.dry;
    w = car_span();
    v = b->speed > 0 ? b->speed : 0;
    /* The poster reads the session's double: a mark is live while the clock is at or below its deadline, the new
       deadline the clock + 0.25 at 53 bits; the walk reads it with the controller's float. */
    if (g_mk_until[k] >= g_clock_s) {
        if (v <= g_mk_v[k]) {
            /* A full-width mark (band inverted) stays full width. */
            if (g_mk_lo[k] <= g_mk_hi[k]) {
                if (lc - w < g_mk_lo[k]) g_mk_lo[k] = lc - w;
                if (lc + w > g_mk_hi[k]) g_mk_hi[k] = lc + w;
            }
            g_mk_v[k] = v;
            g_mk_who[k] = self;
        }
    } else {
        g_mk_lo[k] = lc - w;
        g_mk_hi[k] = lc + w;
        g_mk_v[k] = v;
        g_mk_who[k] = self;
    }
    g_mk_until[k] = g_clock_s + 0.25f;
    g_mk_gen++;
}

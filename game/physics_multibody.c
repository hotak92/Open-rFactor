/* SPDX-License-Identifier: MPL-2.0 */
/* Copyright (c) 2026 retromodding90 and the Open-rFactor contributors */
/* The player's multibody model in motion (spec_multicorps): the tyres' contact on the ground's lattice, the efforts
   on the bodies (tyres, legs, aquaplaning), the solve of a step, the static pose and what the rest of the port reads of
   it. */
#include "physics.h"
#include "gamerand.h"

#include "common.h"
#include "deform.h"
#include "mbody.h"
#include "fsutil.h"
#include "garage.h"
#include "port.h"
#include "settings.h"
#include "spin.h"
#include "track.h"
#include "upfile.h"
#include "vehrefs.h"
#include "water.h"

#ifndef PHYS_HARNESS
#include "prof.h"
#endif

#include <float.h>
#include <math.h>
#include <stdarg.h>
#include <strings.h>

#include "simmath.h" /* last: the C library's transcendental functions are poisoned after it */
#include "simreal.h"

/* The simulation's evaluation at 53 bits on the PC, its exact and transcendental functions on the value as evaluated
   (simeval.h, PORT_AI_FLOAT_EVAL). */
#include "simeval.h"
#include "simvec.h"

#include "physics_internal.h"

MbCar g_mb;

/* ---------- the model of each car ----------
   An AI car on the player's model (physics_ai_full.c) has a model of its own, found from its mb_id: 1 is the player's
   (g_mb), 2 and above one of g_mb_models. A slot reused takes another generation (2048 of them) in its id, so a Car
   copied elsewhere and loaded again with an old id finds no model. The models are made and freed between steps. */
MbCar **g_mb_models;
int g_mb_made, g_mb_freed;
int g_mb_room;
unsigned short *g_mb_gen;

MbCar *mb_of(const Car *c) {
    int id = c ? c->mb_id : 0, slot;
    MbCar *m;
    if (id == 1) return &g_mb;
    slot = (id - 2) & 0xfffff;
    if (id < 2 || slot >= g_mb_room || !g_mb_models) return 0;
    m = g_mb_models[slot];
    return m && m->id == id ? m : 0;
}

int mb_on(const Car *c) {
    const MbCar *m = mb_of(c);
    return c->mb && !c->ai_body && m != 0 && m->on;
}

/* ---------- the multibody model in motion ---------- */

void mbr3(const mbreal a[3], float o[3]) {
    o[0] = (float)a[0];
    o[1] = (float)a[1];
    o[2] = (float)a[2];
}

/* The Car's pose from the body (after every stage): pos the model's origin, the axes, the angular velocity, vel the
   velocity of the body's point at Car.cg. */
void mb_sync_out(Car *c) {
    MbCar *m = mb_of(c);
    const MbBody *b = &m->s.b[m->body];
    preal bm_w[3], cg_rel[3], arm[3], wv[3];
    int k;
    for (k = 0; k < 9; k++) c->pl_rot[k] = (preal)b->r[k];
    PTO_WORLD(c->pl_rot, m->bm, bm_w);
    for (k = 0; k < 3; k++) {
        c->pl_pos[k] = (preal)b->x[k] - bm_w[k];
        c->pl_avel[k] = (preal)b->w[k];
        cg_rel[k] = c->pl_cg[k] - m->bm[k];
    }
    PTO_WORLD(c->pl_rot, cg_rel, arm);
    PCROSS3(c->pl_avel, arm, wv);
    for (k = 0; k < 3; k++) c->pl_vel[k] = (preal)b->v[k] + wv[k];
    pl_publish_pose(c);
    PMEMCPY(m->last, c->pos, sizeof(c->pos));
    PMEMCPY(m->last + 3, c->rot, sizeof(c->rot));
    PMEMCPY(m->last + 12, c->vel, sizeof(c->vel));
    PMEMCPY(m->last + 15, c->avel, sizeof(c->avel));
}

void wheel40(const Car *c, int i, float hub[3]) {
    memcpy(hub, c->w[i].hub, 3 * sizeof(float));
    if (mb_on(c) && i >= 0 && i < 4) {
        const MbBody *w = &mb_of(c)->s.b[mb_of(c)->wheel[i]];
        float d[3];
        int k;
        if (!w->on) return;
        for (k = 0; k < 3; k++) d[k] = (float)w->x[k] - c->pos[k];
        hub[1] = sim_dot3(d, c->rot + 3);
    }
}

/* Each wheel on its carrier at the end of every stage (spec 6.5): its axes the carrier's turned by the wheel's own
   (camber and toe of an axle wheel, a bend) and by its spin angle about x; its angular velocity the carrier's plus the
   spin (the port's omega > 0 rolls forward, about -x); its position and velocity left to the ball joint. */
void mb_repose(Car *c) {
    MbCar *m = mb_of(c);
    MbSys *s = &m->s;
    int i, k;
    for (i = 0; i < 4; i++) {
        MbBody *w = &s->b[m->wheel[i]];
        const MbBody *cb = &s->b[m->carrier[i]];
        const mbreal *rl = m->rel[i];
        mbreal cp = 1, sp = 0, ax[3], om[3], ry[3], rz[3];
        if (!w->on) continue;
        if (!m->spin_axi[i]) {
            cp = (mbreal)PR_COS(c->w[i].spin_angle);
            sp = (mbreal)PR_SIN(c->w[i].spin_angle);
        }
        for (k = 0; k < 3; k++) {
            ry[k] = cp * rl[3 + k] + sp * rl[6 + k];
            rz[k] = -sp * rl[3 + k] + cp * rl[6 + k];
        }
        mb_to_world(cb->r, rl, w->r);
        mb_to_world(cb->r, ry, w->r + 3);
        mb_to_world(cb->r, rz, w->r + 6);
        PMEMCPY(ax, w->r, sizeof(ax));
        for (k = 0; k < 3; k++) om[k] = cb->w[k] - (mbreal)c->w[i].pl_omega * ax[k];
        mb_set_w(w, om);
    }
}

static void mb_place_pose(Car *c, const mbreal (*px)[3], const mbreal (*pr)[9]);
static void mb_hub_place(Car *c, int i);

/* Every body at the static pose around the Car's body pose, all moving with the body (placement, setup change). */
void mb_place(Car *c) {
    mb_place_pose(c, (const mbreal (*)[3])mb_of(c)->px, (const mbreal (*)[9])mb_of(c)->pr);
}

/* Every body at the given pose (relative to the body's CG, in its axes) around the Car's body pose. */
static void mb_place_pose(Car *c, const mbreal (*px)[3], const mbreal (*pr)[9]) {
    MbCar *m = mb_of(c);
    MbSys *s = &m->s;
    mbreal xb[3], rb[9], vb[3], wb[3];
    preal bm_w[3], cg_rel[3], arm[3], wv[3];
    int i, k;
    pl_take(c);
    PTO_WORLD(c->pl_rot, m->bm, bm_w);
    for (k = 0; k < 3; k++) cg_rel[k] = c->pl_cg[k] - m->bm[k];
    PTO_WORLD(c->pl_rot, cg_rel, arm);
    PCROSS3(c->pl_avel, arm, wv);
    for (k = 0; k < 9; k++) rb[k] = (mbreal)c->pl_rot[k];
    for (k = 0; k < 3; k++) {
        xb[k] = (mbreal)(c->pl_pos[k] + bm_w[k]);
        vb[k] = (mbreal)(c->pl_vel[k] - wv[k]);
        wb[k] = (mbreal)c->pl_avel[k];
    }
    for (i = 0; i < s->nb; i++) {
        MbBody *b = &s->b[i];
        mbreal p[3], d[3];
        mb_to_world(rb, px[i], p);
        for (k = 0; k < 3; k++) b->x[k] = xb[k] + p[k];
        for (k = 0; k < 3; k++) mb_to_world(rb, pr[i] + 3 * k, b->r + 3 * k);
        d[0] = wb[1] * p[2] - wb[2] * p[1];
        d[1] = wb[2] * p[0] - wb[0] * p[2];
        d[2] = wb[0] * p[1] - wb[1] * p[0];
        for (k = 0; k < 3; k++) b->v[k] = vb[k] + d[k];
        mb_set_w(b, wb);
        b->on = 1;
    }
    for (i = 0; i < 4; i++) {
        if (c->dmg.wheel_off[i]) s->b[m->wheel[i]].on = 0;
        else mb_hub_place(c, i);
        memset(m->grid[i], 0, sizeof(m->grid[i]));
        memset(m->corner[i], 0, sizeof(m->corner[i]));
    }
    mb_repose(c);
    mb_sync_out(c);
}

/* What moved the Car since the model wrote it (a placement of the port's, the collision pass's correction, the harness)
   moves every body the same way: the pose as one rigid move, the velocities as one rigid change of the body's. */
void mb_sync_in(Car *c) {
    MbCar *m = mb_of(c);
    MbSys *s = &m->s;
    MbBody *bd = &s->b[m->body];
    int i, k;
    if (memcmp(m->last, c->pos, sizeof(c->pos)) && !memcmp(m->last + 3, c->rot, sizeof(c->rot))) {
        /* Moved without turning (the collision pass's correction): every body translated. */
        for (k = 0; k < 3; k++) {
            mbreal d = (mbreal)(c->pos[k] - m->last[k]);
            for (i = 0; i < s->nb; i++) s->b[i].x[k] += d;
        }
    } else if (memcmp(m->last + 3, c->rot, sizeof(c->rot))) {
        /* Turned (a placement of the port's, the harness): one rotation, made orthonormal, about the body's CG. */
        mbreal q9[9], xo[3], xn[3];
        preal bo[3], bn[3];
        int a, b2;
        /* Q = R_new R_old^T as a world matrix (rows), then Gram-Schmidt. */
        for (a = 0; a < 3; a++) {
            for (b2 = 0; b2 < 3; b2++) {
                q9[3 * a + b2] = (mbreal)(c->rot[a] * m->last[3 + b2] + c->rot[3 + a] * m->last[6 + b2] + c->rot[6 + a] * m->last[9 + b2]);
            }
        }
        {
            mbreal *x = q9, *y = q9 + 3, *z = q9 + 6, l, d;
            l = (mbreal)PR_SQRT((preal)(x[0] * x[0] + x[1] * x[1] + x[2] * x[2]));
            for (k = 0; k < 3; k++) x[k] /= l;
            d = x[0] * y[0] + x[1] * y[1] + x[2] * y[2];
            for (k = 0; k < 3; k++) y[k] -= d * x[k];
            l = (mbreal)PR_SQRT((preal)(y[0] * y[0] + y[1] * y[1] + y[2] * y[2]));
            for (k = 0; k < 3; k++) y[k] /= l;
            z[0] = x[1] * y[2] - x[2] * y[1];
            z[1] = x[2] * y[0] - x[0] * y[2];
            z[2] = x[0] * y[1] - x[1] * y[0];
        }
        PTO_WORLD(m->last + 3, m->bm, bo);
        PTO_WORLD(c->rot, m->bm, bn);
        for (k = 0; k < 3; k++) {
            xo[k] = m->last[k] + bo[k];
            xn[k] = c->pos[k] + bn[k];
        }
        for (i = 0; i < s->nb; i++) {
            MbBody *b = &s->b[i];
            mbreal d[3];
            int j;
#define MB_QMUL(v) do { mbreal t0_ = q9[0] * (v)[0] + q9[1] * (v)[1] + q9[2] * (v)[2], t1_ = q9[3] * (v)[0] + q9[4] * (v)[1] + q9[5] * (v)[2]; \
                         (v)[2] = q9[6] * (v)[0] + q9[7] * (v)[1] + q9[8] * (v)[2]; (v)[0] = t0_; (v)[1] = t1_; } while (0)
            for (k = 0; k < 3; k++) d[k] = b->x[k] - xo[k];
            MB_QMUL(d);
            for (k = 0; k < 3; k++) b->x[k] = xn[k] + d[k];
            if (i == m->body) {
                for (k = 0; k < 9; k++) b->r[k] = c->rot[k];
            } else {
                for (j = 0; j < 3; j++) MB_QMUL(b->r + 3 * j);
            }
            MB_QMUL(b->v);
            MB_QMUL(b->l);
#undef MB_QMUL
            mb_derive(b);
        }
    }
    if (memcmp(m->last + 12, c->vel, sizeof(c->vel)) || memcmp(m->last + 15, c->avel, sizeof(c->avel))) {
        preal cg_rel[3], arm[3], wv[3];
        mbreal dv[3], dw[3];
        for (k = 0; k < 3; k++) cg_rel[k] = c->pl_cg[k] - m->bm[k];
        PTO_WORLD(c->rot, cg_rel, arm);
        PCROSS3(c->avel, arm, wv);
        for (k = 0; k < 3; k++) {
            dv[k] = (c->vel[k] - wv[k]) - bd->v[k];
            dw[k] = c->avel[k] - bd->w[k];
        }
        for (i = 0; i < s->nb; i++) {
            MbBody *b = &s->b[i];
            mbreal d[3], w[3];
            for (k = 0; k < 3; k++) d[k] = b->x[k] - bd->x[k];
            b->v[0] += dv[0] + dw[1] * d[2] - dw[2] * d[1];
            b->v[1] += dv[1] + dw[2] * d[0] - dw[0] * d[2];
            b->v[2] += dv[2] + dw[0] * d[1] - dw[1] * d[0];
            for (k = 0; k < 3; k++) w[k] = b->w[k] + dw[k];
            mb_set_w(b, w);
        }
    }
    mb_repose(c);
    mb_sync_out(c);
}

/* The rack (spec 9.2), once per step: the body end of each steering bar moves along x by G_i f, f = u1 L(v) / L_max;
   the wheels' angles follow from the links. */
static void mb_rack(Car *c) {
    MbCar *m = mb_of(c);
    preal f = c->steer_max > PR(1e-4) ? c->pl_steer / c->steer_max : 0;
    int i;
    for (i = 0; i < 2; i++) {
        MbCon *b;
        if (m->steer[i] < 0) continue;
        b = &m->s.c[m->steer[i]];
        if (m->steer_side[i]) b->ln[0] = (mbreal)(m->rack_x0[i] + m->rack_g[i] * f);
        else b->lp[0] = (mbreal)(m->rack_x0[i] + m->rack_g[i] * f);
    }
}

/* A bent wheel (spec 6.5, spec_annexes_physique 7.5): its axes in its carrier's turned by the bend's rotation vector
   (0, toe, camber) in the carrier's own axes, the same on both sides (the carrier's matrix times the rotation; the
   carriers' axes are not mirrored, the toe's sign of each wheel is the bend's own, + for wheels 0 and 3), and its
   hinge's carrier side axis with them, so the hinge holds the bent wheel. */
/* ~Hub Damage (HubRule): the hub's shift as built into wheel i's ball joint (shift, the car's axes), in its carrier's
   axes at their static pose. */
static void mb_hub_local(const MbCar *m, int i, const preal shift[3], mbreal out[3]) {
    mbreal sh[3];
    int k;
    for (k = 0; k < 3; k++) sh[k] = (mbreal)shift[k];
    mb_to_local(m->pr[m->carrier[i]], sh, out);
}

/* ~Hub Damage: a wheel placed at its static pose about its carrier taken to its ball joint's point as the hub's shift set
   it (a placement, mb_place_pose). */
static void mb_hub_place(Car *c, int i) {
    MbCar *m = mb_of(c);
    MbBody *wb = &m->s.b[m->wheel[i]];
    const MbBody *cb = &m->s.b[m->carrier[i]];
    mbreal dl[3], dw[3];
    int k;
    if (m->hub_at[i][0] == 0 && m->hub_at[i][1] == 0 && m->hub_at[i][2] == 0) return;
    mb_hub_local(m, i, m->hub_at[i], dl);
    mb_to_world(cb->r, dl, dw);
    for (k = 0; k < 3; k++) wb->x[k] += dw[k];
}

static void mb_bend(Car *c, int i) {
    MbCar *m = mb_of(c);
    MbCon *h = &m->s.c[m->jhinge[i]];
    const Damage *dm = &c->dmg;
    preal toe = dm->bend[i], cam = dm->bend_camber[i];
    double q[9];
    const mbreal *wl;
    mbreal *cl;
    int k, j;
    /* ~Hub Damage (port choice): the hub's shift moves the wheel's ball joint's point on its carrier, and the wheel to it
       at once (its velocity kept), so that the joint's return does not jerk it there; the hub's turn adds to the bend's. */
    if (dm->hub_shift[i][0] != m->hub_at[i][0] || dm->hub_shift[i][1] != m->hub_at[i][1] || dm->hub_shift[i][2] != m->hub_at[i][2]) {
        MbCon *bj = &m->s.c[m->jball[i]];
        MbBody *wb = &m->s.b[m->wheel[i]];
        const MbBody *cb = &m->s.b[m->carrier[i]];
        mbreal *cp = bj->p == m->carrier[i] ? bj->lp : bj->ln, dn[3], dl[3], mv[3], dw[3];
        mb_hub_local(m, i, dm->hub_shift[i], dn);
        mb_hub_local(m, i, m->hub_at[i], dl);
        for (k = 0; k < 3; k++) {
            cp[k] = m->ball0[i][k] + dn[k];
            mv[k] = dn[k] - dl[k];
            m->hub_at[i][k] = dm->hub_shift[i][k];
        }
        if (wb->on) {
            mb_to_world(cb->r, mv, dw);
            for (k = 0; k < 3; k++) wb->x[k] += dw[k];
        }
    }
    if (dm->hub_turn[i][0] != 0 || dm->hub_turn[i][1] != 0) {
        toe += dm->hub_turn[i][0];
        cam += dm->hub_turn[i][1];
    }
    if (m->bend_at[i][0] == toe && m->bend_at[i][1] == cam) return;
    m->bend_at[i][0] = toe;
    m->bend_at[i][1] = cam;
    m3_rotvec((double[3]){0, toe, cam}, q);
    for (k = 0; k < 3; k++) {
        for (j = 0; j < 3; j++) {
            m->rel[i][3 * k + j] = (mbreal)(q[k] * m->rel0[i][j] + q[3 + k] * m->rel0[i][3 + j] + q[6 + k] * m->rel0[i][6 + j]);
        }
    }
    wl = h->p == m->wheel[i] ? h->hp : h->hn;
    cl = h->p == m->carrier[i] ? h->hp : h->hn;
    for (j = 0; j < 3; j++) cl[j] = wl[0] * m->rel[i][j] + wl[1] * m->rel[i][3 + j] + wl[2] * m->rel[i][6 + j];
}

/* ---------- the tyre's contact: lens and ground lattice (spec 8.3, spec_pneu_joueur 6) ---------- */

/* One of the game's probes for a tyre (spec_sol_hat 4.3): from (ix p, top, iz p) down, the highest surface at or under
   top (no reach upwards), the triangle `hint` tried first and kept while the point is in it and its surface is not
   above top. corner: a corner of the 3p mesh (the game's rule: a hint that lies over or under another triangle is not
   kept); else a lattice point (any hint is kept). Remembered (the port's cache; the answers are the game's): the probe
   is made from 0.2 m higher, and made again from top itself when the surface found is above top; it then holds for the
   same hint and any start between the surface found and the start it was made from (any start above the surface when
   the hint was kept: the hint is kept again). */
/* The ground of a tyre's probe: the steps' thread asks track.c by name (its counters), the worker the probes that write
   nothing (the same answers). */
/* The track's queries take and give floats (its triangles are); the height is written only when one is found, as
   the query does. */
static int tyre_ground(int lane, preal x, preal y, preal z, int *tri, preal *gy, const TrackTerrain **ter) {
    float g = 0;
    int r = lane ? g_tl_fn.ground(x, y, z, 0.0f, tri, &g, 0, ter) : track_ground(x, y, z, 0.0f, tri, &g, 0, ter);
    if (r) *gy = g;
    return r;
}

static int tyre_ground_any(int lane, preal x, preal y, preal z, int *tri, preal *gy, const TrackTerrain **ter) {
    float g = 0;
    int r = lane ? g_tl_fn.ground_any(x, y, z, 0.0f, tri, &g, ter) : track_ground_any(x, y, z, 0.0f, tri, &g, ter);
    if (r) *gy = g;
    return r;
}

static MbGridPt *mb_probe(MbCar *m, int wheel, int corner, int ix, int iz, preal top, int hint, int lane) {
    MbGridPt *g = corner ? &m->corner[wheel][(((unsigned)(ix + 0x30000000) / 3u) & 3u) + 4u * (((unsigned)(iz + 0x30000000) / 3u) & 3u)]
                         : &m->grid[wheel][(ix & 7) + 8 * (iz & 7)];
    if (!(g->ok && g->ix == ix && g->iz == iz && g->hint == hint && (!g->tri || g->base <= top) && (g->kept || top <= g->top))) {
        preal p = m->grid_p[wheel], x = (preal)ix * p, z = (preal)iz * p, gy = 0, probe = top + PR(0.2);
        const TrackTerrain *ter = 0;
        int tri = hint, hit;
        g->ix = ix;
        g->iz = iz;
        g->ok = 1;
        g->hint = hint;
        g_tlc[lane].probes++;
        hit = corner ? tyre_ground(lane, x, probe, z, &tri, &gy, &ter) : tyre_ground_any(lane, x, probe, z, &tri, &gy, &ter);
        if (hit && gy > top) {
            /* A surface between the start and the probe's margin: probe again from the start itself. */
            probe = top;
            tri = hint;
            g_tlc[lane].probes++;
            hit = corner ? tyre_ground(lane, x, probe, z, &tri, &gy, &ter) : tyre_ground_any(lane, x, probe, z, &tri, &gy, &ter);
        }
        if (hit && ter) {
            g->tri = tri;
            g->kept = tri == hint && !(corner && track_ground_flagged(hint));
            g->base = gy;
            g->ter = ter;
        } else {
            g->tri = 0;
            g->kept = 0;
            g->base = -PR(1.0e30);
            g->ter = 0;
        }
        g->form = 0;
        g->top = probe;
    }
    return g;
}

/* A lattice point's height with its material's relief (spec_pneu_joueur 3.14), in the game's two forms: for the
   material of the first corner's triangle the two terms are each scaled, then added; for another material the two
   sines are added, then scaled. */
static preal mb_point_y(const MbCar *m, int wheel, MbGridPt *g, const TrackTerrain *first) {
    int form = first && g->ter == first ? 1 : 2;
    if (g->form != form) {
        const TrackTerrain *t = g->ter;
        preal p = m->grid_p[wheel], x = (preal)g->ix * p, z = (preal)g->iz * p, k = relief_k(t), a = PR(0.25) * t->bump_amp;
        if (a == 0) g->y = g->base;
        else if (form == 1) g->y = PR_SIN(k * z) * a + PR_SIN(k * x) * a + g->base;
        else g->y = (PR_SIN(z * k) + PR_SIN(x * k)) * a + g->base;
        g->form = form;
    }
    return g->y;
}

/* Closest point of triangle abc to p (Ericson's regions). */
static void tri_closest(const preal p[3], const preal a[3], const preal b[3], const preal c[3], preal q[3]) {
    preal ab[3], ac[3], ap[3], bp[3], cp[3], d1, d2, d3, d4, d5, d6, va, vb, vc, v, w, den;
    int k;
    for (k = 0; k < 3; k++) {
        ab[k] = b[k] - a[k];
        ac[k] = c[k] - a[k];
        ap[k] = p[k] - a[k];
    }
    d1 = PDOT3(ab, ap);
    d2 = PDOT3(ac, ap);
    if (d1 <= 0 && d2 <= 0) {
        PMEMCPY(q, a, 3 * sizeof(preal));
        return;
    }
    for (k = 0; k < 3; k++) bp[k] = p[k] - b[k];
    d3 = PDOT3(ab, bp);
    d4 = PDOT3(ac, bp);
    if (d3 >= 0 && d4 <= d3) {
        PMEMCPY(q, b, 3 * sizeof(preal));
        return;
    }
    vc = d1 * d4 - d3 * d2;
    if (vc <= 0 && d1 >= 0 && d3 <= 0) {
        v = d1 / (d1 - d3);
        for (k = 0; k < 3; k++) q[k] = a[k] + v * ab[k];
        return;
    }
    for (k = 0; k < 3; k++) cp[k] = p[k] - c[k];
    d5 = PDOT3(ab, cp);
    d6 = PDOT3(ac, cp);
    if (d6 >= 0 && d5 <= d6) {
        PMEMCPY(q, c, 3 * sizeof(preal));
        return;
    }
    vb = d5 * d2 - d1 * d6;
    if (vb <= 0 && d2 >= 0 && d6 <= 0) {
        w = d2 / (d2 - d6);
        for (k = 0; k < 3; k++) q[k] = a[k] + w * ac[k];
        return;
    }
    va = d3 * d6 - d5 * d4;
    if (va <= 0 && (d4 - d3) >= 0 && (d5 - d6) >= 0) {
        w = (d4 - d3) / ((d4 - d3) + (d5 - d6));
        for (k = 0; k < 3; k++) q[k] = b[k] + w * (c[k] - b[k]);
        return;
    }
    den = PR(1.0) / (va + vb + vc);
    v = vb * den;
    w = vc * den;
    for (k = 0; k < 3; k++) q[k] = a[k] + ab[k] * v + ac[k] * w;
}

/* The wheel's lens (mb_contact): the sphere of radius r1 about s1, cut (cut) by the sphere of radius r2 about s2. */
typedef struct {
    preal s1[3], s2[3], r1, r2;
    int cut;
} MbLens;

/* The lens's deepest point in the 18 triangles of the lattice pts (mb_contact): its depth, 0 without one,
   and the point P. */
static preal mb_lens_deepest(Car *c, int lane, int i, const MbLens *lens, preal pts[4][4][3], const preal low[3], preal p,
                             int col0, int row0, preal P[3]) {
    MbCar *m = mb_of(c);
    preal best = 0;
    int k;
    static const unsigned char order[9][2] = {{1, 1}, {0, 1}, {2, 1}, {1, 0}, {1, 2}, {0, 0}, {2, 0}, {0, 2}, {2, 2}};
    /* Which of the game's six tests each half answers to (0: always tried), by cell (u + 3 v) and half. */
    static const unsigned char when[9][2] = {{1, 2}, {2, 0}, {3, 3}, {2, 0}, {0, 0}, {0, 5}, {4, 4}, {0, 5}, {5, 6}};
    const preal *tA[18], *tB[18], *tC[18];
    preal tln[18], tdist[18], pend = 0, S = low[0] + low[2], D = low[0] - low[2], f1 = PR(1.4142135623730951) * p, f2 = PR(2.414213562373095) * p;
    int cidx, t, x, tried[7];
    tried[0] = 1;
    tried[1] = pts[0][0][0] + pts[0][0][2] >= S - f2;
    tried[2] = pts[1][1][0] + pts[1][1][2] >= S - f1;
    tried[3] = pts[2][1][0] - pts[2][1][2] <= D + f1;
    tried[4] = pts[1][2][0] - pts[1][2][2] >= D - f1;
    tried[5] = pts[2][2][0] + pts[2][2][2] <= S + f1;
    tried[6] = pts[3][3][0] + pts[3][3][2] <= S + f2;
    for (x = 0; x < 18; x++) {
        const int cu = order[x >> 1][0], cv = order[x >> 1][1];
        const preal *A = (x & 1) ? pts[cu + 1][cv] : pts[cu][cv], *Bp = (x & 1) ? pts[cu + 1][cv + 1] : pts[cu + 1][cv], *Cp = pts[cu][cv + 1];
        preal e1[3], e2[3], nt[3], ln, dq[3];
        MbTri *tc = &m->tri[i][((col0 + cu) & 3) * 8 + ((row0 + cv) & 3) * 2 + (x & 1)];
        g_tlc[lane].tris++;
        if (tc->on && tc->ix == col0 + cu && tc->iz == row0 + cv && !memcmp(&tc->y[0], &A[1], sizeof(preal)) &&
            !memcmp(&tc->y[1], &Bp[1], sizeof(preal)) && !memcmp(&tc->y[2], &Cp[1], sizeof(preal))) {
            PCOPY(nt, tc->nt, 3);
            ln = tc->ln;
        } else {
            for (k = 0; k < 3; k++) {
                e1[k] = Bp[k] - A[k];
                e2[k] = Cp[k] - A[k];
            }
            PCROSS3(e1, e2, nt);
            ln = PR_SQRT(PDOT3(nt, nt));
            tc->on = 1;
            tc->ix = col0 + cu;
            tc->iz = row0 + cv;
            memcpy(&tc->y[0], &A[1], sizeof(preal));
            memcpy(&tc->y[1], &Bp[1], sizeof(preal));
            memcpy(&tc->y[2], &Cp[1], sizeof(preal));
            PCOPY(tc->nt, nt, 3);
            tc->ln = ln;
            g_tlc[lane].trimiss++;
        }
        for (k = 0; k < 3; k++) dq[k] = lens->s1[k] - A[k];
        tA[x] = A;
        tB[x] = Bp;
        tC[x] = Cp;
        tln[x] = ln;
        if (x > 0) tdist[x - 1] = pend; /* the previous division, done meanwhile */
        pend = PR_FABS(PDOT3(dq, nt)) / ln;
    }
    tdist[17] = pend;
    for (cidx = 0; cidx < 9; cidx++) {
        for (t = 0; t < 2; t++) {
            const preal *A = tA[2 * cidx + t], *Bp = tB[2 * cidx + t], *Cp = tC[2 * cidx + t];
            preal q1[3], pen1, dq[3], pen;
            if (!(tln[2 * cidx + t] > 0)) continue;
            if (!tried[when[order[cidx][0] + 3 * order[cidx][1]][t]]) continue;
            if (lens->r1 - tdist[2 * cidx + t] <= best) continue;
            tri_closest(lens->s1, A, Bp, Cp, q1);
            for (k = 0; k < 3; k++) dq[k] = lens->s1[k] - q1[k];
            pen1 = lens->r1 - PR_SQRT(PDOT3(dq, dq));
            if (pen1 <= best) continue;
            pen = pen1;
            PMEMCPY(dq, q1, sizeof(dq));
            if (lens->cut) {
                preal q2[3], d2[3], pen2;
                tri_closest(lens->s2, A, Bp, Cp, q2);
                for (k = 0; k < 3; k++) d2[k] = lens->s2[k] - q2[k];
                pen2 = lens->r2 - PR_SQRT(PDOT3(d2, d2));
                if (pen2 < pen) {
                    pen = pen2;
                    PMEMCPY(dq, q2, sizeof(dq));
                }
            }
            if (pen > best) {
                best = pen;
                PMEMCPY(P, dq, 3 * sizeof(preal));
            }
        }
    }
    return best;
}

/* The deepest ground point in the wheel's lens (spec_pneu_joueur 6): a sphere of the tyre's radius r about the centre,
   cut by a second sphere on the side where the axle goes down when r > h_w = 0.45 Width (centre + a (h_w + 1), radius
   sqrt(r^2 - h_w^2 + (2 h_w + 1)^2), a oriented up), else a sphere of h_w raised by h_w - r. The ground: a 4 x 4 lattice
   of step p about the lens's low point, fixed in the world, its 9 cells as 18 triangles, each probed from the centre's
   height + 0.1 m. The penetration of a triangle is the smaller of the two spheres'. Returns 0 without contact. */
static int mb_contact(int lane, Car *c, int i, const preal cw[3], const preal axis[3], preal r, preal *depth, preal P[3], preal n[3],
                      const TrackTerrain **ter) {
    MbCar *m = mb_of(c);
    MbLens lens = {.r1 = r, .r2 = 0, .cut = 0};
    preal p = m->grid_p[i], hw = PR(0.45) * c->tyre[i].pl_width, a[3], e[3], low[3], top, best;
    preal pts[4][4][3];
    const TrackTerrain *tt[4][4], *first;
    int ttri[4][4], col0, row0, k, u, v, found = 0, mx, mz, t00, t10, t01, t11;
    long n0;
    for (k = 0; k < 3; k++) a[k] = axis[1] >= 0 ? axis[k] : -axis[k];
    e[0] = -a[0] * a[1];
    e[1] = PR(1.0) - a[1] * a[1];
    e[2] = -a[2] * a[1];
    {
        preal l = PR_SQRT(PDOT3(e, e));
        if (l > PR(1e-6)) {
            for (k = 0; k < 3; k++) e[k] /= l;
        } else {
            e[0] = e[2] = 0;
            e[1] = PR(1.0);
        }
    }
    PMEMCPY(lens.s1, cw, sizeof(lens.s1));
    {
        /* The second sphere is always there in the game: for a tyre wider than it is tall (r <= h_w) the first one is
           raised and the second, of radius 2 h_w + 1, still cuts the side where the axle goes down. */
        preal in2 = 0;
        if (r > hw) {
            in2 = r * r - hw * hw;
        } else {
            for (k = 0; k < 3; k++) lens.s1[k] = cw[k] + e[k] * (hw - r);
            lens.r1 = hw;
        }
        lens.cut = 1;
        for (k = 0; k < 3; k++) lens.s2[k] = cw[k] + a[k] * (hw + PR(1.0));
        lens.r2 = PR_SQRT(in2 + (PR(2.0) * hw + PR(1.0)) * (PR(2.0) * hw + PR(1.0)));
    }
    for (k = 0; k < 3; k++) low[k] = lens.s1[k] - e[k] * lens.r1;
    /* Columns and rows: the 3p mesh holding the low point, the four lattice lines keeping it in the middle cell. */
    n0 = (long)PR_FLOOR(low[0] / (PR(3.0) * p)) * 3;
    mx = (int)n0;
    {
        preal x0 = (preal)n0 * p;
        col0 = low[0] < x0 + p ? (int)n0 - 1 : low[0] >= x0 + PR(2.0) * p ? (int)n0 + 1 : (int)n0;
    }
    n0 = (long)PR_FLOOR(low[2] / (PR(3.0) * p)) * 3;
    mz = (int)n0;
    {
        preal z0 = (preal)n0 * p;
        row0 = low[2] < z0 + p ? (int)n0 - 1 : low[2] >= z0 + PR(2.0) * p ? (int)n0 + 1 : (int)n0;
    }
    top = cw[1] + PR(0.1);
    /* The four corners of the 3p mesh first (spec_sol_hat 4.3): the first tries the tyre's triangle of the evaluation
       before, the second and the third the first's, the fourth the third's. Their triangles are what the lattice's
       points try first, each the corner's on its side of the mesh; the first corner's becomes the tyre's. */
    {
        const MbGridPt *c0 = mb_probe(m, i, 1, mx, mz, top, m->wheel_tri[i], lane);
        t00 = c0->tri;
        first = c0->ter;
    }
    t10 = mb_probe(m, i, 1, mx + 3, mz, top, t00, lane)->tri;
    t01 = mb_probe(m, i, 1, mx, mz + 3, top, t00, lane)->tri;
    t11 = mb_probe(m, i, 1, mx + 3, mz + 3, top, t01, lane)->tri;
    m->wheel_tri[i] = t00;
    m->wheel_ter[i] = t00 ? first : 0;
    for (u = 0; u < 4; u++) {
        for (v = 0; v < 4; v++) {
            int far_x = col0 + u - mx >= 2, far_z = row0 + v - mz >= 2;
            MbGridPt *g = mb_probe(m, i, 0, col0 + u, row0 + v, top, far_x ? (far_z ? t11 : t10) : (far_z ? t01 : t00), lane);
            pts[u][v][0] = (preal)(col0 + u) * p;
            pts[u][v][1] = g->tri ? mb_point_y(m, i, g, first) : top - PR(100.0);
            pts[u][v][2] = (preal)(row0 + v) * p;
            tt[u][v] = g->ter;
            ttri[u][v] = g->tri;
            if (g->tri) found = 1;
        }
    }
    if (!found) return 0;
    /* The 18 triangles, the middle cell first; each cell cut as the game cuts it (spec_sol_hat 4.3), along the diagonal
       from its (u + 1, v) corner to its (u, v + 1) corner: the half at (u, v) and the half at (u + 1, v + 1). The game
       leaves out the halves far from the lens's low point (low): with S = x + z and D = x - z of the low point, the far
       half of the cell (0, 0) unless the lattice's first point has x + z >= S - 2.414 p; the three halves around the
       point (1, 1) on its far side unless that point has x + z >= S - 1.414 p; the cell (2, 0) unless the point (2, 1)
       has x - z <= D + 1.414 p; the cell (0, 2) unless the point (1, 2) has x - z >= D - 1.414 p; the three halves
       around the point (2, 2) on its far side unless it has x + z <= S + 1.414 p; the far half of the cell (2, 2)
       unless the last point has x + z <= S + 2.414 p. The six halves around the middle are always tried. A triangle is
       tried only when its plane comes close enough to the main sphere to beat the best so far. Each triangle's normal
       (its cache: no two of the 18 share a slot) and the distance of its plane are worked out first, all 18 (port: the
       Cortex-A9's VFP then overlaps the divisions instead of waiting for each before its test; a distance is used only
       where the triangle has a normal, as before), then the triangles are tried in the same order. */
    best = mb_lens_deepest(c, lane, i, &lens, pts, low, p, col0, row0, P);
    if (!(best > 0)) return 0;
    *depth = best;
    for (k = 0; k < 3; k++) n[k] = cw[k] - P[k];
    {
        preal l = PR_SQRT(PDOT3(n, n));
        if (l > PR(1e-6)) {
            for (k = 0; k < 3; k++) n[k] /= l;
        } else {
            n[0] = n[2] = 0;
            n[1] = PR(1.0);
        }
    }
    /* The triangle under P (spec_sol_hat 4.3): probed from the same height, the triangle of the lattice's point
       (1, 1) tried first. It becomes the tyre's triangle, and its material the contact's. Without one: the triangle
       of the point (2, 1), (3, 1) or (0, 2), else of the first point that has one. */
    {
        preal gy;
        const TrackTerrain *t2 = 0;
        int tri = ttri[1][1];
        g_tlc[lane].probes++;
        if (!tyre_ground_any(lane, P[0], top, P[2], &tri, &gy, &t2) || !t2) {
            static const unsigned char alt[3][2] = {{2, 1}, {3, 1}, {0, 2}};
            tri = 0;
            for (k = 0; k < 3 && !tri; k++) {
                tri = ttri[alt[k][0]][alt[k][1]];
                t2 = tt[alt[k][0]][alt[k][1]];
            }
            for (v = 0; v < 4 && !tri; v++) {
                for (u = 0; u < 4 && !tri; u++) {
                    tri = ttri[u][v];
                    t2 = tt[u][v];
                }
            }
            if (!tri) return 0;
        }
        m->wheel_tri[i] = tri;
        m->wheel_ter[i] = t2;
        *ter = t2;
    }
    return 1;
}

/* ---------- efforts on the bodies (spec 8) ---------- */

/* ---- ~Aquaplaning (port.h; PORTING "Standing water, puddles and aquaplaning (port choices)") ----
   Not the game's: its tyre knows the track's wetness, never a depth of water (spec_meteo 16.1, 16.4). With ~Standing
   Water's map (water.h), the water y (mm) under a wheel:
   - within the road's texture (y up to its depth MTD, 0.46 mm, water.h): it wets the wheel's ground, its wetness raised to
     y / MTD (the game's full wetness once the texture is flooded): the game's own wet laws at that wheel (the tyre's
     WetLatLong and the material's Wet, its heating);
   - above it (WFT = y - MTD, the water over the asperities: standing water), dynamic hydroplaning. The critical speed of
     PAVDRN (Anderson et al. 1998; Huebner et al. 1997; as FDOT report BE570, 2020, gives it): under 2.4 mm of WFT 26.04
     WFT^-0.259 mph (WFT in inches), above 3.09 A with A = max(10.409 / WFT^0.06 + 3.507, (28.952 / WFT^0.06 - 7.817)
     MTD^0.14), which is Gallaway's (1979) SD^0.04 P^0.3 (1 + TD)^0.06 A for a spin-down of 10 %, a tyre at 30 psi and a
     tread of 0.3 / 32 inch; the tyre's own pressure P (psi) and tread TD (32nds of an inch) by Gallaway's exponents, x
     (P / 30)^0.3 ((1 + TD) / 1.3)^0.06. The water's lift grows as the square of the speed and bears the whole load at the
     critical speed (Horne and Dreher 1963, NASA TN D-2056: the dynamic pressure 1/2 rho v^2 in front of the footprint):
     the share of the load left on the ground, 1 - (v / v_p)^2, takes the tyre's grip down with it (partial), nothing at or
     past v_p (total);
   - the water the tyre pushes away drags it: 1/2 rho v^2 C_D b WFT, C_D 0.75 for an isolated tyre (AMJ 25X1591, ESDU),
     rho 1000 kg/m3, b the tyre's Width (TBC), against the wheel's motion over the ground, at its contact. A wheel alone
     in a puddle pulls the car toward it; the side force falls with the grip, and with it the self-aligning moment (the
     steering goes light).
   A rain tyre (its compound's WetWeather=1) has the tread of a new tyre, 10/32 inch (the commonest new tread, Pirelli),
   times its tread left; every other compound is a slick (TD 0). With ~Slicks In The Wet, every compound but those
   compound_slick finds slicks (road tyres too) has that tread. v: the wheel's speed over the ground. */
#define AQ_RHO 1000.0f
#define AQ_CD 0.75f
#define AQ_TREAD_MM 7.9375f
/* (0.018 in)^0.14, the dense asphalt's MTD in PAVDRN's A */
#define AQ_MTD_IN_014 0.56982f

/* The critical speed (m/s) for WFT mm of water over the texture, PAVDRN's reference tyre; a tyre at p kPa with a tread
   of t mm: that times its factor. */
static float aqua_vp_ref(float wft) {
    float w = wft / 25.4f, v;
    if (wft < 2.4f) {
        v = 26.04f * sim_powf(w, -0.259f);
    } else {
        float k = sim_powf(w, 0.06f);
        v = 3.09f * sim_fmaxf(10.409f / k + 3.507f, (28.952f / k - 7.817f) * AQ_MTD_IN_014);
    }
    return v * 0.44704f;
}

static float aqua_tyre(float p, float t) {
    float psi = p / 6.894757f;
    if (psi < 1.0f) psi = 1.0f;
    return sim_powf(psi / 30.0f, 0.3f) * sim_powf((1.0f + t * (32.0f / 25.4f)) / 1.3f, 0.06f);
}

static float aqua_vp(float wft, float p, float t) {
    return aqua_vp_ref(wft) * aqua_tyre(p, t);
}


/* The water's effects on wheel i at y mm, moving at v m/s over the ground. */
void aqua_eval(const Car *c, int i, float y, float v, Aqua *o) {
    const Wheel *w = &c->w[i];
    const Tyre *ty = &c->tyre[i];
    o->wet = 0.0f;
    o->c = 1.0f;
    o->vp = 0.0f;
    o->drag = 0.0f;
    if (!(y > 0.0f)) return;
    o->wet = y >= WATER_MTD_MM ? 1.0f : y / WATER_MTD_MM;
    if (y > WATER_MTD_MM) {
        /* With ~Slicks In The Wet every compound but a slick has the tread (a road tyre's new tread is as deep) */
        int treaded = g_slick ? !ty->slick : ty->rain;
        float wft = y - WATER_MTD_MM, tread = treaded ? AQ_TREAD_MM * sim_fminf(1.0f, sim_fmaxf(0.0f, w->wear)) : 0.0f;
        o->vp = aqua_vp(wft, (float)w->pressure, tread);
        if (v >= o->vp) {
            o->c = 0.0f;
        } else {
            float r = v / o->vp;
            o->c = 1.0f - r * r;
        }
        o->drag = 0.5f * AQ_RHO * AQ_CD * ty->width * wft * 0.001f;
    }
}

/* The AI tyre's grip at wetness w over its grip at the track's w_on (phys_ai_second's factor, spec_ia_pneus 3.4): the
   tyre's D + (H - D) w and the track's AIDryGrip + (AIWetGrip - AIDryGrip) w, each over its value at w_on. */
float aqua_ai_wet(const Tyre *ty, float w) {
    float on = g_wx.wet_on, dsum = ty->grip_lat + ty->grip_long, hsum = ty->wet_lat + ty->wet_long, a, b;
    if (!(w > on)) return 1.0f;
    a = dsum > 1e-6f ? (dsum + (hsum - dsum) * w) / (dsum + (hsum - dsum) * on) : 1.0f;
    b = g_ai_dry_grip + (g_ai_wet_grip - g_ai_dry_grip) * on;
    b = b > 1e-6f ? (g_ai_dry_grip + (g_ai_wet_grip - g_ai_dry_grip) * w) / b : 1.0f;
    return a * b;
}

/* ~Dry Line: the AI tyre's grip at the wetness `to` over its grip at `from` (the wetness its once-a-second factor was
   set with, Wheel.ai_wet): the tyre's D + (H - D) w and the track's AIDryGrip + (AIWetGrip - AIDryGrip) w, each a
   ratio (spec_ia_pneus 3.4). */
float ai_wet_ratio(const Tyre *ty, float from, float to) {
    float dsum = ty->grip_lat + ty->grip_long, hsum = ty->wet_lat + ty->wet_long, a = 1.0f, b = 1.0f, d;
    if (to == from) return 1.0f;
    d = dsum + (hsum - dsum) * from;
    if (dsum > 1e-6f && d > 1e-6f) a = (dsum + (hsum - dsum) * to) / d;
    d = g_ai_dry_grip + (g_ai_wet_grip - g_ai_dry_grip) * from;
    if (d > 1e-6f) b = (g_ai_dry_grip + (g_ai_wet_grip - g_ai_dry_grip) * to) / d;
    return a * b;
}

/* ~Slicks In The Wet for the AI tyre: its grip at the wetness w with the slick's wet grip at v (slick_wet) over its grip
   there with its WetLatLong, the AI's blend D + (H - D) w of the sums of both axes (spec_ia_pneus 3.4); 1 when the
   WetLatLong is the lower. */
float slick_ai_ratio(const Tyre *ty, float w, float v) {
    float wl, wg, dsum = ty->grip_lat + ty->grip_long, hsum = ty->wet_lat + ty->wet_long, den;
    slick_wet(ty, v, &wl, &wg);
    den = dsum + (hsum - dsum) * w;
    return den > 1e-6f ? (dsum + (wl + wg - dsum) * w) / den : 1.0f;
}

/* The wheels of the loaded car on the ground, for the water they throw out (race.c, ai.c: water_eject_add): each
   wheel's place (x, z), its speed over the ground (m/s) and its tyre's width; the bits of the wheels on the ground. */
int phys_water_wheels(float x[4], float z[4], float speed[4], float width[4]) {
    const Car *c = &g_car;
    int i, k, mask = 0;
    for (i = 0; i < 4; i++) {
        const Wheel *w = &c->w[i];
        float p[3], v[3];
        x[i] = z[i] = speed[i] = 0.0f;
        width[i] = c->tyre[i].width;
        if (!w->contact || c->dmg.wheel_off[i]) continue;
        if (mb_on(c)) {
            const MbBody *wb = &mb_of(c)->s.b[mb_of(c)->wheel[i]];
            mbr3(wb->x, p);
            mbr3(wb->v, v);
        } else {
            float r[3], arm[3], cgw[3];
            sim_to_world(c->rot, w->hub, r);
            sim_to_world(c->rot, c->cg, cgw);
            for (k = 0; k < 3; k++) {
                p[k] = c->pos[k] + r[k];
                arm[k] = r[k] - cgw[k];
            }
            sim_cross3(c->avel, arm, v);
            for (k = 0; k < 3; k++) v[k] += c->vel[k];
        }
        x[i] = p[0];
        z[i] = p[2];
        speed[i] = sqrtf(v[0] * v[0] + v[2] * v[2]);
        mask |= 1 << i;
    }
    return mask;
}

/* ~Dry Line: the loaded car's wheels on the ground for the tyres' drying (water.h WaterDryWheel), dt the step it ran:
   each one's place, the distance it rolled (its speed over the ground x dt), its tyre's width, load, running pressure,
   sliding speed and the force its contact transmitted at its last evaluation, its tread's temperature (the player's
   tyre's zones; the AI tyre's warm-up read as the temperature it stands for: its TBC's starting temperature when cold,
   its optimum when warm, the two ends of its grip's law, spec_ia_pneus 3.1). Returns the wheels' bits. */
int phys_dry_wheels(float dt, WaterDryWheel *out) {
    const Car *c = &g_car;
    float x[4], z[4], sp[4], wd[4];
    int i, mask = phys_water_wheels(x, z, sp, wd);
    for (i = 0; i < 4; i++) {
        const Wheel *w = &c->w[i];
        const Tyre *ty = &c->tyre[i];
        WaterDryWheel *o = &out[i];
        memset(o, 0, sizeof(*o));
        if (!(mask & (1 << i))) continue;
        o->x = x[i];
        o->z = z[i];
        o->v = sp[i];
        o->ds = sp[i] * dt;
        o->dt = dt;
        o->width = wd[i];
        o->fz = w->load > 0 ? (float)w->load : 0.0f;
        o->p = (float)w->pressure;
        o->vs = (float)w->vc;
        o->f = w->dry_f;
        if (c->ai_body) {
            float th = w->ai_theta < 1.0f ? w->ai_theta : 1.0f;
            o->t_tread = ty->opt_temp > -273.0f ? ty->start_temp + th * (ty->opt_temp - ty->start_temp) : (float)g_wx.track;
        } else {
            o->t_tread = (float)w->tread_temp;
        }
    }
    return mask;
}

void phys_water_state(float y[4], float share[4], float vp[4], float drag[4]) {
    int i;
    for (i = 0; i < 4; i++) {
        const Wheel *w = &g_car.w[i];
        y[i] = w->aq_y;
        share[i] = w->aq_c;
        vp[i] = w->aq_vp;
        drag[i] = w->aq_drag;
    }
}

/* The ground's grip under a wheel of wetness w (spec_annexes_physique 6.5): DRY - w (DRY - WET) of the material, 1
   without one. */
preal ground_grip(const TrackTerrain *ter, preal w) {
    return ter ? ter->dry - w * (ter->dry - ter->wet) : PR(1.0);
}

/* The lateral table at d metres from the dry line: 16 values 0.25 m apart, interpolated, the last beyond 3.75 m. */
preal wet_lookup(const float *lat, preal d) {
    preal x = d * PR(4.0);
    int k = (int)x;
    if (!(x < (preal)(PHYS_WET_LAT - 1))) return lat[PHYS_WET_LAT - 1];
    return lat[k] + (x - (preal)k) * (lat[k + 1] - lat[k]);
}

/* The track's wetness under each wheel of the player's car at the start of an evaluation (spec_annexes_physique 6.5):
   w_on for all four when w_on = w_off; else, at the waypoint nearest the car (its own cache, looked for again past
   0.25 m), each wheel body's centre P_i at d_i = |perp . (P_i - wp_pos) - wet| from the AIW's wet line (waypoint
   + 0x3C is wp_path[1], spec_meteo 13; 0 in every installed AIW), and the lateral table at d_i. Without a line (no
   AIW): w_off for all four (a choice of the port). The AI does not see the table. */
static void wheel_wetness_lat(Car *c) {
    MbCar *m = mb_of(c);
    AidState *a = &c->aid;
    preal d[3], p[3];
    int i, k, n;
    /* An AI car on the player's model reads the path's wetness as the AI does (docs/AI_PLAYER_PHYSICS.md, "What it
       does"). */
    if (g_wx.wet_on == g_wx.wet_off || c->ai_full) {
        for (i = 0; i < 4; i++) c->w[i].wet = g_wx.wet_on;
        return;
    }
    n = line_near(c, 2);
    if (n >= 0 && n != a->wet_wp) {
        /* The waypoint changed: its wet line point (wp_pos + perp x wet) and perpendicular, kept until the next one. */
        LineWp w0;
        if (line_wp(n, &w0)) {
            for (k = 0; k < 3; k++) a->wet_e[k] = w0.wp[k] + w0.perp[k] * w0.wet;
            PMEMCPY(a->wet_perp, w0.perp, sizeof(a->wet_perp));
            a->wet_wp = n;
        } else {
            n = -1;
        }
    }
    if (n < 0) {
        for (i = 0; i < 4; i++) c->w[i].wet = g_wx.wet_off;
        return;
    }
    for (i = 0; i < 4; i++) {
        PCOPY(p, m->s.b[m->wheel[i]].x, 3);
        for (k = 0; k < 3; k++) d[k] = p[k] - a->wet_e[k];
        c->w[i].wet = wet_lookup(g_wx.lat, PR_FABS(PDOT3(d, a->wet_perp)));
    }
}

/* Then ~Aquaplaning (the port's): the standing water under each wheel body's centre (water.h), kept for the tyre
   (mb_tyre), the water filling the road's texture raising its wetness (aqua_eval). */
void wheel_wetness(Car *c) {
    MbCar *m = mb_of(c);
    int i;
    wheel_wetness_lat(c);
    if (g_dry && water_surface_present()) {
        /* ~Dry Line: each wheel body's centre reads the surface's wetness of its cells, in place of the lateral table
           (the table off the map) */
        for (i = 0; i < 4; i++) {
            float p[3], s;
            mbr3(m->s.b[m->wheel[i]].x, p);
            s = water_surface_wet(p[0], p[2]);
            if (s >= 0.0f) c->w[i].wet = (preal)s;
        }
    }
    for (i = 0; i < 4; i++) c->w[i].aq_y = 0.0f;
    if (!g_aqua || !water_present()) return;
    for (i = 0; i < 4; i++) {
        float p[3], y;
        mbr3(m->s.b[m->wheel[i]].x, p);
        y = water_depth(p[0], p[2]);
        c->w[i].aq_y = y;
        if (y > 0.0f) {
            preal wy = y >= WATER_MTD_MM ? PR(1.0) : (preal)(y / WATER_MTD_MM);
            if (wy > c->w[i].wet) c->w[i].wet = wy;
        }
    }
}

/* The contact of a player's tyre (mb_tyre): the wheel body's centre C, its speed v_C, axis a and angular velocity,
   the tyre's radius r, the lens's depth d, point P and normal n, the load Fz, the frame L, f = -L, rt = -T, the camber
   gamma and the ground's material. */
typedef struct {
    preal C[3], vC[3], ax[3], om[3], r, d, P[3], n[3], fz, L[3], f[3], rt[3], gamma;
    const TrackTerrain *ter;
} MbTyreContact;

/* The tyre's forces at its contact (mb_tyre). Slips over max(V, MinSpeed), V the hub's plane speed; the slip
   point C - n (r - d/2) on the wheel body. */
static void mb_tyre_forces(Car *c, int i, double clock, const MbTyreContact *ct) {
    MbCar *m = mb_of(c);
    Wheel *w = &c->w[i];
    const Tyre *ty = &c->tyre[i];
    MbBody *wb = &m->s.b[m->wheel[i]];
    preal rs;
    int k;
    preal ms = ty->pl_min_speed < PR(0.1) ? PR(0.1) : ty->pl_min_speed, pv[3], rel[3], uf, ut, v, den, vcf, vcr, mus, fx, fy, rr;
    preal F[3], at[3], trail, tq[3], anc_pa[2];
    int anc;
    TyreOut to;
    rs = ct->r - PR(0.5) * ct->d;
    for (k = 0; k < 3; k++) rel[k] = -ct->n[k] * rs;
    PCROSS3(ct->om, rel, pv);
    for (k = 0; k < 3; k++) pv[k] += ct->vC[k];
    uf = PDOT3(ct->vC, ct->f);
    ut = PDOT3(ct->vC, ct->rt);
    v = PR_SQRT(uf * uf + ut * ut);
    den = v > ms ? v : ms;
    vcf = PDOT3(pv, ct->f);
    vcr = PDOT3(pv, ct->rt);
    mus = ground_grip(ct->ter, w->wet);
    w->aq_c = 1.0f;
    w->aq_vp = 0.0f;
    w->aq_drag = 0.0f;
    if (g_aqua && w->aq_y > WATER_MTD_MM) {
        /* ~Aquaplaning: the share of the load the water leaves on the ground takes the grip down; its drag below */
        Aqua aq;
        aqua_eval(c, i, w->aq_y, (float)v, &aq);
        w->aq_c = aq.c;
        w->aq_vp = aq.vp;
        w->aq_drag = aq.drag * (float)(v * v);
        mus *= (preal)aq.c;
    }
    w->gamma = ct->gamma;
    w->camber_ground = ct->gamma * PR(180.0) / PR(3.14159265);
    tyre_eval(c, i, vcf / den, vcr / den, ct->fz, v, uf, ct->gamma, mus, w->phi, &to);
    fx = to.fx;
    fy = to.fy;
    if (i < 2) {
        /* Force feedback (phys_ffb): the lateral force along T (= -rt) before the anchor, the hub's speed on T and L. */
        m->ffb_lat[i] = -fy;
        m->ffb_ut[i] = -ut;
        m->ffb_ul[i] = -uf;
    }
    /* Static grip anchor (spec_pneu_joueur 3.12), at the stage's clock, measured from (C.x, P.y, C.z). */
    if (v >= ms) w->pa_on = 0;
    anc = 0;
    if (w->pa_on) {
        preal dl[3], dist, vc = PR_SQRT(vcf * vcf + vcr * vcr);
        if (w->pl_omega != 0) {
            preal adv = rs * (preal)(clock - w->pa_t) * w->pl_omega;
            w->pa[0] += ct->f[0] * adv;
            w->pa[2] += ct->f[2] * adv;
        }
        w->pa[1] = ct->P[1];
        w->pa_t = clock;
        dl[0] = w->pa[0] - ct->C[0];
        dl[1] = 0;
        dl[2] = w->pa[2] - ct->C[2];
        dist = PR_SQRT(dl[0] * dl[0] + dl[2] * dl[2]);
        if (dist >= PR(0.03) || vc >= PR(5.0)) {
            w->pa_on = 0;
        } else {
            preal fa = (PR(1.0) - PR(0.2) * vc) * (PR(1.0) - v / ms), cap_a = (PR(1.0) + PR(0.1) * fa) * to.fmax;
            /* the force feedback's derivatives take the anchor where it held (ffb_anchor) */
            anc = 1;
            anc_pa[0] = w->pa[0];
            anc_pa[1] = w->pa[2];
            preal ka = PR(75.0) * fa * to.fmax, ca, dr, df, fm;
            if (dist > PR(0.015)) ka *= PR(2.0) - dist / PR(0.015);
            ca = PR(2.0) * PR_SQRT(ka * ct->fz);
            dr = PDOT3(dl, ct->rt);
            df = PDOT3(dl, ct->f);
            fy += ka * dr - PR(0.4) * ca * vcr;
            fx += ka * df - PR(0.1) * ca * vcf;
            fm = PR_SQRT(fx * fx + fy * fy);
            if (fm > cap_a) {
                preal q = cap_a / fm;
                fx *= q;
                fy *= q;
                for (k = 0; k < 3; k += 2) w->pa[k] = ct->C[k] + (ct->rt[k] * dr + ct->f[k] * df) * q;
            }
        }
    }
    if (!w->pa_on) {
        w->pa[0] = ct->C[0];
        w->pa[1] = ct->P[1];
        w->pa[2] = ct->C[2];
        w->pa_t = clock;
        w->pa_on = 1;
    }
    w->grip_used = to.g;
    w->tyre_use = to.sp > 0 ? to.s / to.sp : 0;
    w->fmax = to.fmax;
    w->vc = PR_SQRT(vcf * vcf + vcr * vcr);
    w->dry_f = (float)PR_SQRT(fx * fx + fy * fy);
    w->t_fz = ct->fz;
    w->t_u = to.u;
    w->t_mus = mus;
    /* The forces on the wheel body: n Fz at its centre, the slip force at P + L t, the rolling resistance torque
       -(RollingResistance + Resistance) d w_b / max(|w_b|, 1). */
    trail = PR_SQRT(to.g) * ty->pl_trail * ct->fz;
    for (k = 0; k < 3; k++) {
        F[k] = ct->f[k] * fx + ct->rt[k] * fy;
        at[k] = ct->P[k] + ct->L[k] * trail;
        wb->f[k] += ct->n[k] * ct->fz;
    }
    if (i < 2 && FFB_CAR(c))
        ffb_tyre_detail(c, i, ct->P, ct->L, ct->n, ct->C, ct->f, ct->rt, fx, fy, ct->fz, trail, ct->d, ct->r, to.fmax, to.g, v, pv, ct->vC, ct->ax, ct->om, rs, den, ct->gamma, mus, anc ? anc_pa : 0, ms);
    if (i < 2 && g_pad_detail && c->mb_id == 1) {
        /* the pad's column: the slips tyre_eval read and its peak slip, the force across the tyre on the body's
           right (-x) */
        g_pad_sx[i] = (float)(vcf / den);
        g_pad_sy[i] = (float)(vcr / den);
        g_pad_sp[i] = (float)to.sp;
        g_pad_pull[i] = (float)(-fy * PDOT3(ct->rt, c->pl_rot));
    }
    {
        mbreal Fm[3] = {F[0], F[1], F[2]}, am[3] = {at[0], at[1], at[2]};
        mb_push(wb, am, Fm);
    }
    if (w->aq_drag > 0.0f && v > 0) {
        /* ~Aquaplaning: the water's drag at the contact, against the wheel's motion over the ground (uf along f,
           ut along rt) */
        preal q = (preal)w->aq_drag / v;
        mbreal Dm[3], pm[3] = {ct->P[0], ct->P[1], ct->P[2]};
        for (k = 0; k < 3; k++) Dm[k] = -q * (ct->f[k] * uf + ct->rt[k] * ut);
        mb_push(wb, pm, Dm);
    }
    rr = (ty->pl_rolling + (ct->ter ? ct->ter->resistance : 0)) * ct->d;
    {
        preal wl = PR_SQRT(PDOT3(ct->om, ct->om));
        preal q = rr / (wl > PR(1.0) ? wl : PR(1.0));
        for (k = 0; k < 3; k++) tq[k] = -q * ct->om[k];
        for (k = 0; k < 3; k++) wb->t[k] += tq[k];
    }
    w->lat_force = PDOT3(F, c->pl_rot);
    {
        preal spd = PR_SQRT(PDOT3(pv, pv));
        w->slip_sin = spd > ms ? PDOT3(pv, c->pl_rot) / spd : 0;
    }
    m->rs[i] = rs;
}

/* The player's tyre on its wheel body (spec 8.2, spec_pneu_joueur 3): C, v_C and the full angular velocity of the wheel
   body; the contact of the lens; Fz = k d - Damper (v_C . n), with the rim past r - R_rim, along n at the centre; the
   frame L = a x n, T = n x L, gamma = asin(a . n); the slip forces at P + L t (t = sqrt(g) PneumaticTrail Fz), the
   self-aligning moment coming from that arm through the spindle and the steering bar; the rolling resistance as a
   torque on the wheel body, its axle's share going to the spin when the stage takes it (spec 6.4). */
static void mb_tyre(Car *c, int i, double clock, int lane) {
    MbCar *m = mb_of(c);
    MbSys *s = &m->s;
    Wheel *w = &c->w[i];
    const Tyre *ty = &c->tyre[i];
    MbBody *wb = &s->b[m->wheel[i]];
    MbTyreContact ct = {.d = 0, .P = {0, 0, 0}, .ter = 0};
    preal vn, an, T[3];
    int k;
    w->contact = 0;
    w->ground = 0;
    w->load = 0;
    if (i < 2) m->ffb_lat[i] = 0;
    if (i < 2 && FFB_CAR(c)) {
        /* the port's force feedback: no force without a contact (kept: the bar's own, set after the solve) */
        float mb = g_ffbw[i].m_bar, ma = g_ffbw[i].m_applied, ml = g_ffbw[i].m_leg, ra = g_ffbw[i].ratio;
        memset(&g_ffbw[i], 0, sizeof(g_ffbw[i]));
        g_ffbw[i].m_bar = mb;
        g_ffbw[i].m_applied = ma;
        g_ffbw[i].m_leg = ml;
        g_ffbw[i].ratio = ra;
    }
    ct.r = w->pl_roll_radius + tyre_growth(ty, w->pl_omega);
    m->rs[i] = ct.r;
    if (c->dmg.wheel_off[i] || !wb->on) {
        /* A wheel torn off has no ground triangle any more (the game zeroes it). */
        m->wheel_tri[i] = 0;
        m->wheel_ter[i] = 0;
        tyre_idle(w);
        return;
    }
    PCOPY(ct.C, wb->x, 3);
    PCOPY(ct.vC, wb->v, 3);
    PCOPY(ct.ax, wb->r, 3);
    PCOPY(ct.om, wb->w, 3);
    if (!mb_contact(lane, c, i, ct.C, ct.ax, ct.r, &ct.d, ct.P, ct.n, &ct.ter)) {
        tyre_idle(w);
        return;
    }
    w->ground = 1;
    w->terrain = ct.ter;
    vn = PDOT3(ct.vC, ct.n);
    ct.fz = w->pl_tyre_rate * ct.d - ty->pl_damper * (c->dmg.flat[i] ? PR(4.0) : PR(1.0)) * vn;
    {
        preal ej = w->rim_r - (ct.r - ct.d);
        if (ej > 0) ct.fz += ty->pl_rim[1] * ej - ty->pl_rim[2] * vn;
        if (ej > 0 && ct.ter && ct.ter->sparks) {
            /* Effects only (spec_effets_restants 1.2): the rim on a Sparks block, the point P - d n sliding faster than
               Rim[3] asks for 15 sparks, spread 10, at half its sliding velocity plus 2 m/s up; the last request of the
               steps before the collision pass wins. */
            preal arm[3], vp[3], vt[3], an2;
            for (k = 0; k < 3; k++) arm[k] = ct.P[k] - ct.d * ct.n[k] - ct.C[k];
            PCROSS3(ct.om, arm, vp);
            for (k = 0; k < 3; k++) vp[k] += ct.vC[k];
            an2 = PDOT3(vp, ct.n);
            for (k = 0; k < 3; k++) vt[k] = vp[k] - an2 * ct.n[k];
            if (PDOT3(vt, vt) > ty->pl_rim[3] * ty->pl_rim[3]) {
                g_tlc[lane].rim |= 1u << i;
                for (k = 0; k < 3; k++) {
                    c->fx_rim_p[i][k] = ct.P[k] - ct.d * ct.n[k];
                    c->fx_rim_v[i][k] = PR(0.5) * vt[k] + (k == 1 ? PR(2.0) : PR(0.0));
                }
            }
        }
    }
    w->t_d = ct.d;
    if (!(ct.fz > 0)) {
        tyre_idle(w);
        w->t_d = ct.d;
        return;
    }
    an = PDOT3(ct.ax, ct.n);
    if (PR_FABS(an) > PR(0.99609375)) {
        /* The wheel lying flat: the game takes another frame from the wheel's z axis; nothing the port needs. */
        tyre_idle(w);
        return;
    }
    PCROSS3(ct.ax, ct.n, ct.L);
    PNORM3(ct.L);
    PCROSS3(ct.n, ct.L, T);
    ct.gamma = PR_ASIN(an);
    for (k = 0; k < 3; k++) {
        ct.f[k] = -ct.L[k];
        ct.rt[k] = -T[k];
    }
    w->contact = 1;
    w->load = ct.fz;
    mb_tyre_forces(c, i, clock, &ct);
}

void tab_reset(void) {
    memset(&g_tab, 0, sizeof(g_tab));
    g_tab.kept = -1;
}

void phys_set_tyre_lanes(const PhysTyreLanes *lanes, int mode) {
    if (lanes) g_tl_fn = *lanes;
    g_tl_set = lanes && lanes->workers && lanes->open && lanes->push && lanes->wait && lanes->close && lanes->spin && lanes->ground &&
               lanes->ground_any;
    if (mode != g_tl_mode) {
        g_tl_mode = mode;
        tab_reset();
    }
}

/* A call of the player's multibody car: its workers' cycle open (the worker waits without napping), when its tyres
   may go on two threads; closed at the end of the call. A general pass (the AI's tick) closes it: opened again after. */
static PpTime g_tl_t0;

void tyre_lanes_begin(void) {
    int two;
    g_tl_open = 0;
    g_tl_ab = 0;
    if (!g_tl_set || g_tl_mode == 0 || g_tl_fn.workers() <= 0) return;
    two = g_tl_mode > 0 || (g_tab.kept < 0 ? (g_tab.block & 1) : g_tab.kept);
    g_tl_ab = g_tl_mode < 0 && g_tab.kept < 0;
    if (g_tl_ab) g_tl_t0 = PP_NOW();
    if (two) {
        g_tl_fn.open();
        g_tl_fn.spin(1);
        g_tl_open = 1;
    }
    if (g_tl_ab) g_tab.us[two] += PP_NOW() - g_tl_t0;
}

/* After the AI's tick: the cycle open again for the tyres. */
void tyre_lanes_again(void) {
    PpTime t0;
    if (!g_tl_open) return;
    t0 = g_tl_ab ? PP_NOW() : 0;
    g_tl_fn.open();
    if (g_tl_ab) g_tab.us[1] += PP_NOW() - t0;
}

void tyre_lanes_end(void) {
    int two = g_tl_open;
    PpTime t0 = g_tl_ab ? PP_NOW() : 0;
    if (g_tl_open) {
        g_tl_fn.spin(0);
        g_tl_fn.close();
        g_tl_open = 0;
    }
    if (g_tl_ab) {
        g_tab.us[two] += PP_NOW() - t0;
        g_tab.evals[two]++;
        if (++g_tab.n >= TAB_BLOCK) {
            g_tab.n = 0;
            if (++g_tab.block >= TAB_BLOCKS) g_tab.kept = g_tab.us[1] * (PpTime)g_tab.evals[0] < g_tab.us[0] * (PpTime)g_tab.evals[1];
        }
        g_tl_ab = 0;
    }
}

typedef struct TyreJob {
    Car *c;
    double clock;
} TyreJob;

static void tyre_job(void *arg, int item, int lane) {
    const TyreJob *j = arg;
    (void)item;
    (void)lane;
    mb_tyre(j->c, 2, j->clock, 1);
    mb_tyre(j->c, 3, j->clock, 1);
}

/* The four tyres of an evaluation, on one thread or two (phys_set_tyre_lanes); then each thread's counters and spark
   requests. */
static void mb_tyres(Car *c, double clock) {
    int ab = g_tl_ab, two = g_tl_open, i;
    PpTime t0 = ab ? PP_NOW() : 0;
    memset(g_tlc, 0, sizeof(g_tlc));
    if (two) {
        TyreJob job;
        job.c = c;
        job.clock = clock;
        g_tl_fn.push(0, tyre_job, &job, 0);
        mb_tyre(c, 0, clock, 0);
        mb_tyre(c, 1, clock, 0);
        g_tl_fn.wait();
    } else {
        for (i = 0; i < 4; i++) mb_tyre(c, i, clock, 0);
    }
    for (i = 0; i < 2; i++) {
        g_pp_tris += g_tlc[i].tris;
        g_pp_trimiss += g_tlc[i].trimiss;
        mb_of(c)->probes += g_tlc[i].probes;
        c->fx_rim_mask |= g_tlc[i].rim;
    }
    if (ab) g_tab.us[two] += PP_NOW() - t0;
}

/* The legs, anti-roll bars and third elements between each carrier and the body (spec 8.1, spec_suspension_coins):
   the true leg length and its rate from the two bodies' point velocities; x = L0 - L, v = -dL/dt; the bar on the leg
   lengths and half the third element on each leg of an axle whose two corners hold; +F n on the carrier at P_s, -F n
   on the body at P_b. */
static void mb_legs(Car *c) {
    MbCar *m = mb_of(c);
    MbSys *s = &m->s;
    MbBody *bd = &s->b[m->body];
    mbreal pa[4][3], pbw[4][3], nv[4][3];
    preal x[4], v[4], len[4], fl[4];
    int on[4], i, k, ax;
    for (i = 0; i < 4; i++) {
        MbBody *cb = &s->b[m->carrier[i]];
        mbreal a[3], b[3], d[3], va[3], vb[3], ln;
        on[i] = m->leg_on[i] && !c->dmg.wheel_off[i] && cb->on;
        fl[i] = 0;
        if (!on[i]) continue;
        mb_to_world(cb->r, m->leg[i].ps, a);
        mb_to_world(bd->r, m->leg[i].pb, b);
        for (k = 0; k < 3; k++) {
            d[k] = (cb->x[k] - bd->x[k]) + (a[k] - b[k]);
            pa[i][k] = cb->x[k] + a[k];
            pbw[i][k] = bd->x[k] + b[k];
        }
        ln = (mbreal)PR_SQRT((preal)(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]));
        if (!(ln > 0)) ln = 1;
        for (k = 0; k < 3; k++) nv[i][k] = d[k] / ln;
        va[0] = cb->v[0] + cb->w[1] * a[2] - cb->w[2] * a[1];
        va[1] = cb->v[1] + cb->w[2] * a[0] - cb->w[0] * a[2];
        va[2] = cb->v[2] + cb->w[0] * a[1] - cb->w[1] * a[0];
        vb[0] = bd->v[0] + bd->w[1] * b[2] - bd->w[2] * b[1];
        vb[1] = bd->v[1] + bd->w[2] * b[0] - bd->w[0] * b[2];
        vb[2] = bd->v[2] + bd->w[0] * b[1] - bd->w[1] * b[0];
        len[i] = (preal)ln;
        x[i] = m->leg[i].l0 - len[i];
        v[i] = -(preal)(nv[i][0] * (va[0] - vb[0]) + nv[i][1] * (va[1] - vb[1]) + nv[i][2] * (va[2] - vb[2]));
        {
            const Leg *g = &c->w[i].leg;
            fl[i] = g->k * x[i] + leg_damper(g, v[i]) + leg_stops(g, x[i], v[i]);
        }
        c->w[i].xs = m->leg[i].lst - len[i];
    }
    for (ax = 0; ax < 2; ax++) {
        int il = 2 * ax, ir = il + 1;
        if (!on[il] || !on[ir]) continue;
        {
            preal b = c->bar_k[ax] * (len[ir] - len[il]);
            fl[il] += b;
            fl[ir] -= b;
        }
        if (c->third_on) {
            const Leg *t = &c->third[ax];
            preal x3 = PR(0.5) * (x[il] + x[ir]), v3 = PR(0.5) * (v[il] + v[ir]);
            preal f3 = PR(0.5) * (t->k * x3 + leg_damper(t, v3) + leg_stops(t, x3, v3));
            fl[il] += f3;
            fl[ir] += f3;
        }
    }
    for (i = 0; i < 4; i++) {
        mbreal f[3];
        if (i < 2 && FFB_CAR(c)) g_ffbw[i].m_leg = 0;
        if (!on[i]) continue;
        for (k = 0; k < 3; k++) f[k] = nv[i][k] * fl[i];
        if (i < 2 && FFB_CAR(c)) {
            /* the port's force feedback: the leg's moment about the steering axis */
            double U[3], u[3], r[3], fd[3];
            if (ffb_axis(m, i, U, u)) {
                for (k = 0; k < 3; k++) {
                    r[k] = (double)pa[i][k] - U[k];
                    fd[k] = (double)f[k];
                }
                g_ffbw[i].m_leg = (float)ffb_triple(r, fd, u);
            }
        }
        mb_push(&s->b[m->carrier[i]], pa[i], f);
        for (k = 0; k < 3; k++) f[k] = -f[k];
        mb_push(bd, pbw[i], f);
    }
}

/* One evaluation of the efforts on every body at the integrator's clock (spec_integrateur 3.2): the tyres on the wheel
   bodies, the body points against the ground and the jacks, the legs, the aero, gravity on each body, the tank's
   spring, the impulses of the collision pass and of another car, the aids' efforts. The efforts on the body itself are
   summed about the Car's CG point as the port's functions give them, then moved to the body's CG. */
static void mb_eval(Car *c, const StepCtl *ctl, double clock) {
    MbCar *m = mb_of(c);
    MbSys *s = &m->s;
    MbBody *bd = &s->b[m->body];
    preal force[3] = {0, 0, 0}, torque[3] = {0, 0, 0}, cgc[3], up[3], fwd[3], arm[3], tq[3];
    int i, k;
    MBPROF_T0;
    for (i = 0; i < s->nb; i++) {
        MbBody *b = &s->b[i];
        b->f[0] = b->f[1] = b->f[2] = 0;
        b->t[0] = b->t[1] = b->t[2] = 0;
    }
    wheel_wetness(c);
    mb_tyres(c, clock);
    MBPROF_ADD(0);
    pp_lap(PP_TYRE);
    PTO_WORLD(c->pl_rot, c->pl_cg, cgc);
    for (k = 0; k < 3; k++) {
        cgc[k] += c->pl_pos[k];
        up[k] = c->pl_rot[3 + k];
        fwd[k] = -c->pl_rot[6 + k];
    }
    aero_heights(c);
    body_ground(c, cgc, force, torque);
    if (c->jacks_on) jack_forces(c, cgc, force, torque);
    MBPROF_ADD(2);
    pp_lap(PP_GROUND);
    mb_legs(c);
    MBPROF_ADD(1);
    pp_lap(PP_LEGS);
    player_aero(c, cgc, force, torque, 0);
    for (i = 0; i < s->nb; i++) {
        MbBody *b = &s->b[i];
        if (b->on) b->f[1] -= b->m * PL_GRAVITY;
    }
    /* The tank (spec 10): a 3D spring k = FuelTankMotion[0] m and damper 2 FuelTankMotion[1] sqrt(k m) to its anchor on
       the body, the body taking the opposite at the anchor. */
    if (m->tank >= 0) {
        MbBody *tb = &s->b[m->tank];
        mbreal aw[3], va[3], f[3], kk = m->tank_k * tb->m, cd = 2 * m->tank_z * (mbreal)PR_SQRT((preal)(kk * tb->m));
        mb_to_world(bd->r, m->tank_at, aw);
        for (k = 0; k < 3; k++) aw[k] += bd->x[k];
        mb_point_vel(bd, aw, va);
        for (k = 0; k < 3; k++) {
            f[k] = kk * (aw[k] - tb->x[k]) + cd * (va[k] - tb->v[k]);
            tb->f[k] += f[k];
            f[k] = -f[k];
        }
        mb_push(bd, aw, f);
    }
    for (k = 0; k < 3; k++) {
        force[k] += c->coll_f[k];
        torque[k] += c->coll_t[k];
    }
    if (c->ext_n > 0) {
        for (k = 0; k < 3; k++) {
            force[k] += c->ext_f[k];
            torque[k] += c->ext_t[k];
        }
    }
    if (ctl->spin_tau != 0) {
        for (k = 0; k < 3; k++) torque[k] += up[k] * ctl->spin_tau;
    }
    if (ctl->push != 0) {
        for (k = 0; k < 3; k++) force[k] += fwd[k] * ctl->push;
    }
    for (k = 0; k < 3; k++) arm[k] = cgc[k] - (preal)bd->x[k];
    PCROSS3(arm, force, tq);
    for (k = 0; k < 3; k++) {
        bd->f[k] += force[k];
        bd->t[k] += torque[k] + tq[k];
    }
    MBPROF_ADD(2);
    pp_lap(PP_AERO);
}

/* The transmission over a stage of a (spec 6.1 point 2, 6.4, 8.4): each wheel body's torque about its axle is taken off
   it and is the spin's tyre torque (the port's sign: > 0 rolls forward, about -a); the locks are solved and the spins
   move; then the reactions on the bodies: the wheel body takes back its spin's I alpha about its axle, its carrier
   -B (the brake: anti-dive through the arms), the housing (the axle, or the body) -q T_g of each driven wheel, the body
   z (T_e + F - T_g) of the turning parts, and on a driven rigid axle the driveshaft's torque taken off the axle about z
   and given to the body. */
static void mb_drive(Car *c, const StepCtl *ctl, preal a) {
    MbCar *m = mb_of(c);
    MbSys *s = &m->s;
    MbBody *bd = &s->b[m->body];
    TransIn ti;
    TransOut to;
    mbreal ax[4][3], z[3];
    preal mm;
    int i, k;
    for (i = 0; i < 4; i++) {
        MbBody *wb = &s->b[m->wheel[i]];
        mbreal t;
        PMEMCPY(ax[i], wb->r, sizeof(ax[i]));
        t = ax[i][0] * wb->t[0] + ax[i][1] * wb->t[1] + ax[i][2] * wb->t[2];
        for (k = 0; k < 3; k++) wb->t[k] -= ax[i][k] * t;
        ti.tau[i] = wb->on ? -(preal)t : 0;
        ti.ia[i] = c->w[i].spin_inertia;
        ti.tb[i] = ctl->tb[i];
    }
    ti.te = engine_torque(c, c->pl_eng_omega, c->gamma);
    ti.fr = trans_friction(c);
    trans_pass(c, a, &ti, &to);
    for (i = 0; i < 4; i++) {
        Wheel *w = &c->w[i];
        MbBody *wb = &s->b[m->wheel[i]], *cb = &s->b[m->carrier[i]];
        MbBody *hs = m->axle >= 0 && i >= 2 ? &s->b[m->axle] : bd;
        w->pl_roll += to.turn[i] * m->rs[i] / w->radius;
        w->brake_applied = PR_FMAX(PR(0.0), to.brake[i] - w->pl_friction);
        {
            /* A hub's rub (~Hub Damage) is not the disc's: it does not heat it. */
            float hd = hub_drag(c, i);
            if (hd > 0) w->brake_applied = PR_FMAX(PR(0.0), w->brake_applied - hd);
        }
        w->spin_angle -= to.turn[i];
        if (!wb->on) continue;
        for (k = 0; k < 3; k++) {
            wb->t[k] -= to.spin[i] * ax[i][k];
            cb->t[k] += to.react_b[i] * ax[i][k];
            hs->t[k] += to.react_q[i] * ax[i][k];
        }
    }
    PMEMCPY(z, bd->r + 6, sizeof(z));
    mm = ti.te + ti.fr - c->t.tg;
    for (k = 0; k < 3; k++) bd->t[k] += z[k] * mm;
    if (m->axle >= 0 && (c->w[2].driven || c->w[3].driven) && c->t.shaft != 0) {
        MbBody *xb = &s->b[m->axle];
        for (k = 0; k < 3; k++) {
            xb->t[k] -= z[k] * c->t.shaft;
            bd->t[k] += z[k] * c->t.shaft;
        }
    }
}

/* Torn wheels (spec 4.4, 6.5): the wheel body and its spindle parked at rest, their links disabled; a wheel back on
   (a repair) returns with its carrier to the static pose about the body. The bends, the tank's mass. */
static void mb_state(Car *c) {
    MbCar *m = mb_of(c);
    MbSys *s = &m->s;
    int i, ci, any = 0;
    for (i = 0; i < 4; i++) {
        MbBody *wb = &s->b[m->wheel[i]], *cb = &s->b[m->carrier[i]];
        int sp = m->carrier[i] != m->axle;
        if (c->dmg.wheel_off[i] && wb->on) {
            wb->on = 0;
            memset(wb->v, 0, sizeof(wb->v));
            memset(wb->l, 0, sizeof(wb->l));
            mb_derive(wb);
            if (sp) {
                cb->on = 0;
                memset(cb->v, 0, sizeof(cb->v));
                memset(cb->l, 0, sizeof(cb->l));
                mb_derive(cb);
            }
            m->leg_on[i] = 0;
        } else if (!c->dmg.wheel_off[i] && !wb->on) {
            const MbBody *bd = &s->b[m->body];
            int list[2] = {m->wheel[i], sp ? m->carrier[i] : -1}, e, k;
            for (e = 0; e < 2; e++) {
                MbBody *b = list[e] >= 0 ? &s->b[list[e]] : 0;
                mbreal p[3], d[3];
                if (!b) continue;
                mb_to_world(bd->r, m->px[list[e]], p);
                for (k = 0; k < 3; k++) b->x[k] = bd->x[k] + p[k];
                for (k = 0; k < 3; k++) mb_to_world(bd->r, m->pr[list[e]] + 3 * k, b->r + 3 * k);
                d[0] = bd->w[1] * p[2] - bd->w[2] * p[1];
                d[1] = bd->w[2] * p[0] - bd->w[0] * p[2];
                d[2] = bd->w[0] * p[1] - bd->w[1] * p[0];
                for (k = 0; k < 3; k++) b->v[k] = bd->v[k] + d[k];
                mb_set_w(b, bd->w);
                b->on = 1;
            }
            m->leg_on[i] = 1;
        }
        mb_bend(c, i);
    }
    for (ci = 0; ci < s->nc; ci++) {
        MbCon *k = &s->c[ci];
        k->off = !s->b[k->p].on || !s->b[k->n].on;
        any |= k->off;
    }
    s->any_off = any;
    if (m->tank >= 0) {
        MbBody *tb = &s->b[m->tank];
        mbreal in[3] = {tb->in[0], tb->in[1], tb->in[2]};
        mb_body_mass(tb, (mbreal)(PR(0.5) + c->tank_m), in);
    }
}

/* One trial of h from the clock t (spec 6.1, spec_integrateur 2.1): stage 1 over h/2 (transmission, links, every body
   from the start's velocities, the wheels put back on their carriers), the efforts at the middle, stage 2 over h from
   the start with the middle's. Returns the game's ratio over every body (spec_integrateur 2.2). */
static preal mb_trial(Car *c, const StepCtl *ctl, const ScalarSave *s0, double t, preal h) {
    MbCar *m = mb_of(c);
    MbSys *s = &m->s;
    mbreal r = 1;
    const MbBody *bd = &s->b[m->body];
    int i;
    MBPROF_T0;
    g_pp_low = -1;
    mb_drive(c, ctl, PR(0.5) * h);
    MBPROF_ADD(3);
    pp_lap(PP_DRIVE);
    player_solve(s);
    MBPROF_ADD(4);
#ifdef PHYS_HARNESS
    /* Read once: getenv at every trial cost the Windows harness two thirds of its time (its timers measured it). */
    static int mbres = -1;
    if (mbres < 0) mbres = getenv("MBRES") != 0;
    if (mbres) {
        /* The links' rows again with the solved efforts: their right-hand side must vanish. */
        static MbSys chk;
        int row;
        mbreal res;
        PMEMCPY(&chk, s, sizeof(chk));
        res = mb_residual(&chk, &row);
        if (res > (mbreal)atof(getenv("MBRES"))) printf("    residual t %.4f %.3g at row %d (link %d)\n", c->sim_time, (preal)res, row, row >= 0 ? s->row_con[row] : -1);
    }
#endif
    for (i = 0; i < s->nb; i++) {
        if (s->b[i].on) mb_stage1(&s->b[i], (mbreal)(PR(0.5) * h));
    }
    mb_repose(c);
    mb_sync_out(c);
    MBPROF_ADD(5);
    pp_lap(PP_STAGE);
    mb_eval(c, ctl, t + 0.5 * (double)h);
    {
        MBPROF_T0;
        scalars_load(c, s0);
        mb_drive(c, ctl, h);
        MBPROF_ADD(3);
        pp_lap(PP_DRIVE);
        /* The port's force feedback: the efforts on the steered bodies before the links' reactions join them. */
        if (FFB_CAR(c)) ffb_applied_detail();
        player_solve(s);
        MBPROF_ADD(4);
    }
    /* The port's force feedback: the steering bars' moments with this solve's multipliers, at its evaluation's poses. */
    if (FFB_CAR(c)) ffb_bar_detail();
    for (i = 0; i < s->nb; i++) {
        MbBody *b = &s->b[i];
        if (!b->on) continue;
        {
            mbreal q = mb_ratio(b);
#ifdef PHYS_HARNESS
            static int mbcut = -1;
            if (mbcut < 0) mbcut = getenv("MBCUT") != 0;
            if (q < 1 && mbcut) {
                printf("    cut t %.4f body %d ratio %.3f  F0 %.0f %.0f %.0f  Fm %.0f %.0f %.0f  T0 %.1f %.1f %.1f  Tm %.1f %.1f %.1f  v %.2f\n", c->sim_time, i,
                       (preal)q, (preal)b->f1[0], (preal)b->f1[1], (preal)b->f1[2], (preal)b->f[0], (preal)b->f[1], (preal)b->f[2], (preal)b->t1[0],
                       (preal)b->t1[1], (preal)b->t1[2], (preal)b->t[0], (preal)b->t[1], (preal)b->t[2], (preal)PR_SQRT((preal)(bd->v[0] * bd->v[0] + bd->v[2] * bd->v[2])));
            }
#endif
            if (q < r) {
                r = q;
                g_pp_low = i;
            }
        }
        mb_stage2(b, (mbreal)h);
    }
    mb_repose(c);
    mb_sync_out(c);
    pp_lap(PP_STAGE);
    g_pp_trials++;
    m->solves += 2;
    if (bd->v[0] * bd->v[0] + bd->v[1] * bd->v[1] + bd->v[2] * bd->v[2] > (mbreal)6.25) r *= (mbreal)2.5;
#ifdef PHYS_HARNESS
    g_integ_trials++;
#endif
    return (preal)r;
}

/* One step of the player's multibody car over h0 (spec_integrateur 2.1): the commands and the rack once, then trials
   until h0 is covered, each shortened once at most from the start's kept efforts. */
void mb_step(Car *c, const PhysInput *in, const PhysInput *req, preal h0, preal throttle, preal brake, int direct) {
    MbCar *m = mb_of(c);
    MbSys *s = &m->s;
    StepCtl ctl;
    double t = c->clock;
    preal left = h0;
    int i, calls = 0;
    PpTime ab_t0 = g_ab.on ? PP_NOW() : 0;
    player_controls(c, in, req, h0, throttle, brake, direct, &ctl);
    mb_sync_in(c);
    mb_state(c);
    mb_rack(c);
    pp_lap(PP_CTL);
    while (left > 0) {
        ScalarSave s0;
        preal h = left, r;
        mb_eval(c, &ctl, t);
        for (i = 0; i < s->nb; i++) {
            MbBody *b = &s->b[i];
            PMEMCPY(b->fe, b->f, sizeof(b->fe));
            PMEMCPY(b->te, b->t, sizeof(b->te));
        }
        scalars_save(c, &s0);
        r = mb_trial(c, &ctl, &s0, t, h);
        /* No bound on the trials, as in the game (spec_integrateur 2.4): the floor of 2^-18 s on a shortened trial
           bounds a step of 1/360 s at 729 trials. */
        if (r < PR(1.0)) {
            preal h1 = r <= PR(0.5) ? PR(0.999) * r * h : PR(0.5) * h;
            int low = g_pp_low, kind = 3, k;
            if (h1 < PR(3.814697265625e-6)) h1 = PR(3.814697265625e-6);
#ifdef PHYS_HARNESS
            g_integ_cuts++;
            if (getenv("INTEGLOG")) printf("  integrator: t %.4f, trial of %.6f s (ratio %.3f) done again over %.6f s\n", c->sim_time, h, r, h1);
#endif
            h = h1;
            for (i = 0; i < s->nb; i++) {
                MbBody *b = &s->b[i];
                if (!b->on) continue;
                mb_restore(b);
                PMEMCPY(b->f, b->fe, sizeof(b->f));
                PMEMCPY(b->t, b->te, sizeof(b->t));
            }
            scalars_load(c, &s0);
            mb_sync_out(c);
            mb_trial(c, &ctl, &s0, t, h);
            g_pp_cuts++;
            for (k = 0; k < 4; k++) {
                if (low == m->wheel[k]) kind = 0;
                else if (low == m->carrier[k] && kind == 3) kind = 1;
            }
            if (low == m->body) kind = 2;
            g_pp_cut_by[kind]++;
            calls++;
        }
        calls++;
        t += h;
        left = h < left ? left - h : 0;
    }
    c->clock = t;
    /* The wheel's own angle (+0xC4) as the game's call ends: fmod by its double 2 pi and nothing more, a backward angle
       staying negative (in float the port's [0, 2 pi), to the bit: the same float 2 pi); the drawn roll, the port's, in
       [0, 2 pi) with the same constant. */
    for (i = 0; i < 4; i++) {
        Wheel *w = &c->w[i];
        w->pl_roll = PR_FMOD(w->pl_roll, PL_TWO_PI);
        if (w->pl_roll < 0) w->pl_roll += PL_TWO_PI;
        w->spin_angle = PR_FMOD(w->spin_angle, PL_TWO_PI);
#if PR_FLOAT
        if (w->spin_angle < 0) w->spin_angle += PL_TWO_PI;
#endif
    }
    /* The rpm shown: the player's engine speed in double times the game's 30 / pi (in float the port's constant, the same
       float). */
    c->rpm = PR_FABS(c->pl_eng_omega) * PR_RAD_RPM;
    c->shaft_torque = c->t.shaft;
    if (c->ext_n > 0) c->ext_n--;
    if (c->coll_fric > 0) {
        c->dmg.scrape_force += c->coll_fric * h0;
        c->dmg.scrape_speed = PR_FMAX(c->dmg.scrape_speed, c->coll_slide);
    }
    /* Force feedback (spec 9.3, display only; spec_pc_entrees 5.5): the rack force from the steering bars' signed
       multipliers; the front tyres' lateral forces of the step, a quarter of their sum in the ring of 4 steps whose sum
       the force feedback reads (phys_ffb). */
    if (m->steer[0] >= 0 && m->steer[1] >= 0) m->rack_force = (preal)(s->c[m->steer[0]].lam[0] - s->c[m->steer[1]].lam[0]);
    m->lat_hist[m->lat_n++ & 3] = PR(0.25) * (m->ffb_lat[0] + m->ffb_lat[1]);
    if (g_ffb_detail && c->mb_id == 1) ffb_push(c);
    if (g_pad_detail && c->mb_id == 1) pad_push(c);
    pl_publish(c);
    pp_lap(PP_STAGE);
    g_pp_steps++;
    if (g_ab.on && s == &g_mb.s) ab_account(s, PP_NOW() - ab_t0, calls);
}

/* ---------- the multibody model and the rest of the port ---------- */

/* Kinematics of the static pose (spec_multicorps 15.4, caisse fixe, pneus rigides): a carrier moved as one rigid body so
   that its bars to the body keep their lengths while its wheel centres reach the given heights (Newton, central
   differences, in double), then the legs' lengths and the wheels' axes. carrier: a body index; wheel heights dy for the
   wheels on it (one, or the two of the axle). q: the move found, the carrier's CG moved by q[0..2] and turned about it by the
   rotation vector q[3..5] (world). Returns 0 when it does not converge. */
int kin_carrier(const Car *c, int carrier, const int *wheels, const double *dy, int nw, double len_out[4], double axis_out[4][3], double q_out[6]) {
    const MbCar *m = mb_of(c);
    const MbSys *s = &m->s;
    double x0[3], r0[9], o[6], wl[2][3], wy0[2];
    int bars[16], nb = 0, i, k, it, e;
    for (k = 0; k < 3; k++) x0[k] = m->px[carrier][k];
    for (k = 0; k < 9; k++) r0[k] = m->pr[carrier][k];
    for (i = 0; i < s->nc; i++) {
        const MbCon *c = &s->c[i];
        if (c->type != MB_BAR) continue;
        if ((c->p == carrier && c->n == m->body) || (c->n == carrier && c->p == m->body)) bars[nb++] = i;
    }
    if (nb + nw != 6) return 0;
    for (e = 0; e < nw; e++) {
        double d[3];
        for (k = 0; k < 3; k++) d[k] = m->px[m->wheel[wheels[e]]][k] - x0[k];
        for (k = 0; k < 3; k++) wl[e][k] = r0[3 * k] * d[0] + r0[3 * k + 1] * d[1] + r0[3 * k + 2] * d[2];
        wy0[e] = m->px[m->wheel[wheels[e]]][1];
    }
    memset(o, 0, sizeof(o));
    for (it = 0; it < 40; it++) {
        double res[6], jac[6][6], step[6], worst = 0;
        int a, b;
        for (a = -1; a < 6; a++) {
            double q[6], rr[9], rv[9], out[6];
            memcpy(q, o, sizeof(q));
            if (a >= 0) q[a] += 1e-7;
            m3_rotvec(q + 3, rr);
            /* rows of the carrier's axes turned in world: rv = rr R0 (columns), stored as rows. */
            for (i = 0; i < 3; i++) {
                for (k = 0; k < 3; k++) rv[3 * i + k] = rr[3 * k] * r0[3 * i] + rr[3 * k + 1] * r0[3 * i + 1] + rr[3 * k + 2] * r0[3 * i + 2];
            }
            for (i = 0; i < nb; i++) {
                const MbCon *c = &s->c[bars[i]];
                const mbreal *lc = c->p == carrier ? c->lp : c->ln, *lb = c->p == carrier ? c->ln : c->lp;
                double pc[3], d2 = 0;
                for (k = 0; k < 3; k++) {
                    pc[k] = x0[k] + q[k] + rv[k] * lc[0] + rv[3 + k] * lc[1] + rv[6 + k] * lc[2];
                    d2 += (pc[k] - lb[k]) * (pc[k] - lb[k]);
                }
                out[i] = sqrt(d2) - c->len;
            }
            for (e = 0; e < nw; e++) {
                out[nb + e] = x0[1] + q[1] + rv[1] * wl[e][0] + rv[4] * wl[e][1] + rv[7] * wl[e][2] - (wy0[e] + dy[e]);
            }
            if (a < 0) {
                memcpy(res, out, sizeof(res));
            } else {
                for (b = 0; b < 6; b++) jac[b][a] = (out[b] - res[b]) / 1e-7;
            }
        }
        for (b = 0; b < 6; b++) worst = sim_fmax(worst, fabs(res[b]));
        if (worst < 1e-12) break;
        /* Gauss elimination with partial pivoting. */
        for (b = 0; b < 6; b++) step[b] = -res[b];
        for (a = 0; a < 6; a++) {
            int piv = a;
            for (b = a + 1; b < 6; b++) if (fabs(jac[b][a]) > fabs(jac[piv][a])) piv = b;
            if (fabs(jac[piv][a]) < 1e-14) return 0;
            if (piv != a) {
                double t;
                for (k = 0; k < 6; k++) {
                    t = jac[a][k];
                    jac[a][k] = jac[piv][k];
                    jac[piv][k] = t;
                }
                t = step[a];
                step[a] = step[piv];
                step[piv] = t;
            }
            for (b = a + 1; b < 6; b++) {
                double f = jac[b][a] / jac[a][a];
                for (k = a; k < 6; k++) jac[b][k] -= f * jac[a][k];
                step[b] -= f * step[a];
            }
        }
        for (a = 5; a >= 0; a--) {
            for (k = a + 1; k < 6; k++) step[a] -= jac[a][k] * step[k];
            step[a] /= jac[a][a];
        }
        for (a = 0; a < 6; a++) o[a] += step[a];
    }
    if (q_out) memcpy(q_out, o, sizeof(o));
    {
        double rr[9], rv[9];
        m3_rotvec(o + 3, rr);
        for (i = 0; i < 3; i++) {
            for (k = 0; k < 3; k++) rv[3 * i + k] = rr[3 * k] * r0[3 * i] + rr[3 * k + 1] * r0[3 * i + 1] + rr[3 * k + 2] * r0[3 * i + 2];
        }
        for (i = 0; i < 4; i++) {
            double pa[3], d2 = 0;
            if (m->carrier[i] != carrier) continue;
            for (k = 0; k < 3; k++) {
                pa[k] = x0[k] + o[k] + rv[k] * m->leg[i].ps[0] + rv[3 + k] * m->leg[i].ps[1] + rv[6 + k] * m->leg[i].ps[2];
                d2 += (pa[k] - m->leg[i].pb[k]) * (pa[k] - m->leg[i].pb[k]);
            }
            if (len_out) len_out[i] = sqrt(d2);
            if (axis_out) {
                /* The wheel's axle (its x axis, rel0 row 0 in the carrier's axes) turned with the carrier. */
                const mbreal *ax = m->rel0[i];
                for (k = 0; k < 3; k++) axis_out[i][k] = rv[k] * ax[0] + rv[3 + k] * ax[1] + rv[6 + k] * ax[2];
            }
        }
    }
    return 1;
}

/* The car put on the track (spec_placement 3.4, 3.5): the body at the given orientation, lowered until the lowest static
   contact (each wheel's centre less its loaded radius, the reference plane less its ride height) meets its ground (the
   game's probe from that point: the surface nearest it, none more than 1.2 m above, track_ground); every body at its
   static pose, at rest, but the wheels: each goes 1 cm into its own ground, its carrier moved kinematically. The
   suspension settles in the first steps. */
void mb_place_track(Car *c, float gy) {
    MbCar *m = mb_of(c);
    float lo = 1.0e30f, dmin = 1.0e30f, ct[4][3], dl[4] = {-1.0e30f, -1.0e30f, -1.0e30f, -1.0e30f};
    int i, k, found = 0, tri;
    for (i = 0; i < 4; i++) {
        ct[i][0] = m->wc[i][0];
        ct[i][1] = m->wc[i][1] - (m->wr[i] - m->dp[i]);
        ct[i][2] = m->wc[i][2];
        if (ct[i][1] < lo) lo = ct[i][1];
    }
    c->pos[1] = gy - lo;
    for (i = 0; i < 4; i++) {
        float p[3], g;
        sim_to_world(c->rot, ct[i], p);
        for (k = 0; k < 3; k++) p[k] += c->pos[k];
        tri = 0;
        if (track_ground(p[0], p[1], p[2], GROUND_UP, &tri, &g, 0, 0)) {
            dl[i] = p[1] - g;
            if (dl[i] < dmin) dmin = dl[i];
            found = 1;
        }
    }
    if (found) c->pos[1] -= dmin;
    for (i = 0; i < 4; i++) c->w[i].spin_angle = 0;
    {
        /* Each wheel that found its ground goes 1 cm into it: its centre down by 0.01 + delta_i - delta_min from the static
           pose, its carrier moved along its bars, never past the rebound limit (the leg's x_r). */
        static mbreal px[MB_BODIES][3], pr[MB_BODIES][9];
        double drop[4];
        int done[4] = {0, 0, 0, 0};
        memcpy(px, m->px, sizeof(px));
        memcpy(pr, m->pr, sizeof(pr));
        for (i = 0; i < 4; i++) drop[i] = dl[i] > -1.0e29f ? 0.01 + dl[i] - dmin : 0;
        for (i = 0; i < 4; i++) {
            int wl[2], nw = 0, j, e, cr = m->carrier[i], it;
            double dy[2], q[6], len[4];
            if (done[i]) continue;
            for (j = 0; j < 4; j++) {
                if (m->carrier[j] == cr && nw < 2) {
                    wl[nw] = j;
                    dy[nw++] = -drop[j];
                    done[j] = 1;
                }
            }
            if (dy[0] == 0 && (nw < 2 || dy[1] == 0)) continue;
            for (it = 0; it < 4; it++) {
                double worst = 1;
                if (!kin_carrier(c, cr, wl, dy, nw, len, 0, q)) break;
                /* The rebound limit: the leg's compression x = L0 - L not under x_r. */
                for (e = 0; e < nw; e++) {
                    const MbLeg *lg = &m->leg[wl[e]];
                    double x = lg->l0 - len[wl[e]], xs = lg->l0 - lg->lst, xr = c->w[wl[e]].leg.xr;
                    if (x < xr && xs > xr) worst = sim_fmin(worst, (xs - xr) / (xs - x));
                }
                if (worst >= 1) break;
                for (e = 0; e < nw; e++) dy[e] *= worst * 0.999;
            }
            if (it == 4 || !kin_carrier(c, cr, wl, dy, nw, 0, 0, q)) continue;
            {
                /* The carrier and its wheels moved as one: p' = x0 + t + Q (p - x0). */
                double rr[9], x0[3];
                int bi, list[3] = {cr, m->wheel[wl[0]], nw > 1 ? m->wheel[wl[1]] : -1};
                m3_rotvec(q + 3, rr);
                for (j = 0; j < 3; j++) x0[j] = m->px[cr][j];
                for (bi = 0; bi < 3; bi++) {
                    int b = list[bi], k2;
                    double d[3];
                    if (b < 0) continue;
                    for (j = 0; j < 3; j++) d[j] = m->px[b][j] - x0[j];
                    for (j = 0; j < 3; j++) px[b][j] = (mbreal)(x0[j] + q[j] + rr[3 * j] * d[0] + rr[3 * j + 1] * d[1] + rr[3 * j + 2] * d[2]);
                    for (k2 = 0; k2 < 3; k2++) {
                        const mbreal *rw = m->pr[b] + 3 * k2;
                        for (j = 0; j < 3; j++) pr[b][3 * k2 + j] = (mbreal)(rr[3 * j] * rw[0] + rr[3 * j + 1] * rw[1] + rr[3 * j + 2] * rw[2]);
                    }
                }
            }
        }
        mb_place_pose(c, (const mbreal (*)[3])px, (const mbreal (*)[9])pr);
    }
}

void mb_halt(Car *c) {
    MbSys *s = &mb_of(c)->s;
    int i;
    pl_take(c);
    for (i = 0; i < s->nb; i++) {
        MbBody *b = &s->b[i];
        memset(b->v, 0, sizeof(b->v));
        memset(b->l, 0, sizeof(b->l));
        mb_derive(b);
    }
    mb_repose(c);
    mb_sync_out(c);
}

/* The body's CG in car space; the Car's CG put there for a call (its velocity then the body's). */
void mb_body_cg_of(const Car *c, float cg[3]) {
    int k;
    for (k = 0; k < 3; k++) cg[k] = (float)mb_of(c)->bm[k];
}

void mb_body_cg(Car *c) {
    int k;
    for (k = 0; k < 3; k++) {
        c->pl_cg[k] = mb_of(c)->bm[k];
        c->cg[k] = (float)mb_of(c)->bm[k];
    }
}

/* The body's mass of the player's multibody car (the game's car +0x1E28); the Car's mass without the model. */
preal mb_body_mass_of(const Car *c) {
    return mb_on(c) ? mb_of(c)->mb_body : c->mass;
}

/* The whole car's CG aimed at by the placement, car space (the body's CG + o, the game's body CG + R o); the Car's CG
   without the multibody model. */
void mb_whole_cg(const Car *c, float l[3]) {
    int k;
    for (k = 0; k < 3; k++) l[k] = mb_on(c) ? mb_of(c)->bm[k] + mb_of(c)->o[k] : c->cg[k];
}

preal mb_whole_cg_z(const Car *c) {
    return mb_on(c) ? mb_of(c)->bm[2] + mb_of(c)->o[2] : c->pl_cg[2];
}

/* The car's acceleration at the end of a call, for the wakes: the force of its last evaluation over its mass, world:
   the multibody body's efforts with the links' reactions x 1/m (the game's body +308 x +180), an AI car's last pass
   (ai_acc_l); the change of velocity over the call without either. */
void car_accel_end(Car *c, preal dt, const float v0[3]) {
    int i;
    if (c->ai_body) {
        for (i = 0; i < 3; i++) c->acc[i] = c->ai_acc_l[i];
    } else if (mb_on(c)) {
        const MbBody *b = &mb_of(c)->s.b[mb_of(c)->body];
        for (i = 0; i < 3; i++) c->acc[i] = (preal)(b->f[i] * b->im);
    } else {
        for (i = 0; i < 3; i++) c->acc[i] = (c->vel[i] - v0[i]) / dt;
    }
}

/* A call of the player's multibody car (integrate): the Car's CG the body's and the feelers the placement's, both
   relative to the body's CG as the game keeps its geometry (spec 7 point 6, spec_collisions_joueur 4.1); after the call
   the Car gives back what the AI copies and tables read (the setup's CG, the feelers of the port's placement). */
void mb_call(Car *c, int begin) {
    MbCar *m = mb_of(c);
    if (begin) {
        PMEMCPY(m->keep_pf, c->pf, sizeof(c->pf));
        m->keep_on = c->pf_on;
        m->keep_rmax = c->pf_rmax;
        m->keep_wing = c->pf_wing;
        PMEMCPY(m->keep_d, c->pf_d, sizeof(c->pf_d));
        PMEMCPY(c->pf, m->pf, sizeof(c->pf));
        c->pf_on = m->pf_on;
        c->pf_rmax = m->pf_rmax;
        c->pf_wing = m->pf_wing;
        PMEMCPY(c->pf_d, m->pf_d, sizeof(c->pf_d));
        mb_body_cg(c);
        m->in_call = 1;
    } else {
        PMEMCPY(c->pf, m->keep_pf, sizeof(c->pf));
        c->pf_on = m->keep_on;
        c->pf_rmax = m->keep_rmax;
        c->pf_wing = m->keep_wing;
        PMEMCPY(c->pf_d, m->keep_d, sizeof(c->pf_d));
        m->in_call = 0;
    }
    mb_sync_out(c);
}

/* After the step: the brakes cool with the forward speed of the wheel centre on its carrier, the tyre with the wheel
   body's 3D speed (spec 13.3). */
void mb_wheel_speeds(const Car *c, int i, preal *vf, preal *v3) {
    const MbCar *m = mb_of(c);
    const MbBody *wb = &m->s.b[m->wheel[i]], *cb = &m->s.b[m->carrier[i]];
    mbreal v[3];
    preal vv[3];
    mb_point_vel(cb, wb->x, v);
    PCOPY(vv, v, 3);
    *vf = -PDOT3(c->pl_rot + 6, vv);
    PCOPY(vv, wb->v, 3);
    *v3 = PR_SQRT(PDOT3(vv, vv));
}

/* The wheels' orientation as the game draws them on the full physics (the game draws with the wheel body's and its
   carrier's orientation in the body's frame): the axle (the wheel body's x axis) and the carrier's up axis, car space;
   the spin stays apart (roll). */
int phys_wheel_axes(float axle[4][3], float up[4][3]) {
    const Car *c = &g_car;
    const MbCar *m = mb_of(c);
    int i;
    if (!mb_on(&g_car)) return 0;
    pl_take(&g_car);
    for (i = 0; i < 4; i++) {
        preal a[3], o[3];
        PCOPY(a, m->s.b[m->wheel[i]].r, 3);
        mat_tmul_vec(c->pl_rot, a, o);
        PCOPY(axle[i], o, 3);
        PCOPY(a, m->s.b[m->carrier[i]].r + 3, 3);
        mat_tmul_vec(c->pl_rot, a, o);
        PCOPY(up[i], o, 3);
    }
    return 1;
}

/* The wheels as drawn: the wheel body's centre and its turn about the body's up axis (toe and the rack's angle). */
void mb_wheels(const Car *c, float steer[4], float offset[4][3]) {
    const MbCar *m = mb_of(c);
    int i, k;
    for (i = 0; i < 4; i++) {
        const MbBody *wb = &m->s.b[m->wheel[i]];
        preal d[3], q[3], a[3], al[3];
        for (k = 0; k < 3; k++) d[k] = (preal)wb->x[k] - c->pl_pos[k];
        mat_tmul_vec(c->pl_rot, d, q);
        PCOPY(a, wb->r, 3);
        mat_tmul_vec(c->pl_rot, a, al);
        for (k = 0; k < 3; k++) offset[i][k] = (float)(q[k] - c->w[i].visual[k]);
        steer[i] = (float)PR_ATAN2(-al[2], al[0]);
    }
}

int driven_grip_at_least(const Car *c, float thresh) {
    int i;
    for (i = 0; i < 4; i++) {
        if (c->w[i].driven && c->w[i].contact && c->w[i].grip_used < thresh) return 0;
    }
    return 1;
}

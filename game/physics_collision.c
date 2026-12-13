/* SPDX-License-Identifier: MPL-2.0 */
/* Copyright (c) 2026 retromodding90 and the Open-rFactor contributors */
/* The collision pass (spec_collisions_joueur 2-10, spec_contact 3-9, spec_annexes_physique 9): the feelers'
   segments against the other cars and the track's hulls, the impulses and the impacts' records, and the effects'
   events of a pass. */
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

/* ---------- the collision pass (spec_collisions_joueur 2-10, spec_contact 3-9, spec_annexes_physique 9) ----------
   Every 9 steps of 1/360 s, after the step: 13 segments from the CG of the last pass (S) to the feelers' ends, against
   the other cars (segments 0.025 s of that car's speed ahead) and then the track's CollTarget triangles, one-sided; one
   contact record per feeler cut, the track's winning over a car's. Each record is a plastic impulse at the point,
   with the point's effective mass, friction 0.25 on its whole speed held to 8 m/s and to the closing speed; several
   records share the strongest (J and the depth scaled by max / sum). The player's body takes each impulse as a force
   40 J at the point until the next pass, the damage of each record at once, then the car is moved out of the faces by
   their depth (a car contact: half, the other car being taken as heavy as this one), with no speed. No wall spring.
   An AI car (at the end of each of its ticks of 1/40 s) tests the track only when its filter allows (ai_track_due),
   the other AI cars only on the ticks the caller gives them (AI to AI Collision Rate), takes each impulse in its
   velocity and spin at once, and is moved by the depth times the other car's share of the two masses. */

typedef struct CollRec {
    int k;            /* feeler */
    float jraw, meff, vn; /* before the sharing: J, 1 / K, closing speed (harness log) */
    int who;          /* the other car (g_rivals), -1 the track */
    float c[3];       /* contact point C = (H + F) / 2, world */
    float n[3];       /* normal */
    float delta;      /* depth of the feeler's end behind the face, along n */
    float j, e[3];    /* the impulse's size (N s) and direction */
    float fric, slide; /* its friction part (N s) and the point's sliding speed */
    float move;       /* share of the depth this car is moved */
    float bshare;     /* share of the depth the other car of a car record is moved, along -n */
    int sound;        /* TERRAIN_SOUND_* of what was hit */
    /* Effects only (spec_effets 9, 10.1; spec_contact 16.10): the block of the track's face, the point's velocity along
       the face (relative to the other car's), the point's velocity of the body (plus the other car's), without the
       wheels. */
    const TrackTerrain *ter;
    float wt[3];
    float vpt[3];
    int sparks;       /* a car record: both cars' cockpit info has BodySparks (spec_contact 17.4) */
    int obj;          /* an object's record: its contact in the pass's list (its side, PhysObjects.react), -1 none */
    int kind;         /* the object's type (objects.h), -1 none: the tyre cut of a wing's or a part's record */
} CollRec;

static unsigned g_coll_passes, g_coll_records, g_coll_us;

/* ---- Effects (spec_effets 3, 7, 9, 10): the events of the last call, read by phys_take_fx. Nothing of the simulation
   reads them. ---- */
PhysFxEvents g_fx_ev;
/* The commands of the call being stepped (the player's, or the AI car's). */
float g_brake_in, g_throttle_in;

void fx_events_clear(void) {
    g_fx_ev.pass = g_fx_ev.backfire = 0;
    g_fx_ev.spark_mask = 0;
    g_fx_ev.aib_n[0] = g_fx_ev.aib_n[1] = 0;
    g_fx_ev.wall_n = 0;
}

/* A backfire event (spec_effets 7.1): at most one in 2.5 s per car, by the car's own clock. Posted to fx (the call's
   events: g_fx_ev, or those of a call run ahead, phys_ai_ahead). */
void fx_backfire_post_to(Car *c, PhysFxEvents *fx) {
    if (c->fx_backfire_n && c->sim_time - c->fx_backfire_t < 2.5f) return;
    c->fx_backfire_n = 1;
    c->fx_backfire_t = c->sim_time;
    fx->backfire = 1;
}

static void fx_backfire_post(Car *c) {
    fx_backfire_post_to(c, &g_fx_ev);
}

void fx_spark(int place, const float pos[3], const float vel[3], int count, int spread) {
    PhysFxSpark *s;
    if (place < 0 || place >= PHYS_FX_SPARKS) return;
    s = &g_fx_ev.spark[place];
    memcpy(s->pos, pos, sizeof(s->pos));
    memcpy(s->vel, vel, sizeof(s->vel));
    s->count = (unsigned char)count;
    s->spread = (unsigned char)spread;
    g_fx_ev.spark_mask |= 1u << place;
}

/* The pass's contacts (spec_effets 9, 10.1): a feeler's contact with a Sparks face of the track sliding faster than
   3.5 m/s asks for 8 sparks, spread 8, at half its sliding velocity plus half the normal plus 2 m/s up; a corner feeler
   (0..3) past WallSkidThresh on a WallSkids face posts a wall skid of intensity min(1, (J - T) / max(1, 2 T)). */
static void fx_contacts(const Car *c, const CollRec *rec, int n) {
    int i, k;
    for (i = 0; i < n; i++) {
        const CollRec *q = &rec[i];
        /* Sparks (spec_contact 16.10, 17.4): a sliding speed along the face above 3.5 m/s on a Sparks block, or against
           another car when both cars' cockpit info has BodySparks; at half the bodies' point speed, half the normal and
           2 m/s up. */
        if (q->who >= 0) {
            if (q->sparks && sim_dot3(q->wt, q->wt) > 12.25f) {
                float v[3];
                for (k = 0; k < 3; k++) v[k] = 0.5f * q->vpt[k] + 0.5f * q->n[k] + (k == 1 ? 2.0f : 0.0f);
                fx_spark(q->k, q->c, v, 8, 8);
            }
            continue;
        }
        if (q->who != -1 || !q->ter) continue;
        if (q->ter->sparks && sim_dot3(q->wt, q->wt) > 12.25f) {
            float v[3];
            for (k = 0; k < 3; k++) v[k] = 0.5f * q->vpt[k] + 0.5f * q->n[k] + (k == 1 ? 2.0f : 0.0f);
            fx_spark(q->k, q->c, v, 8, 8);
        }
        if (q->k >= 0 && q->k <= 3 && q->ter->wall_skids && q->jraw > c->dmg.wallskid_thresh && g_fx_ev.wall_n < 4) {
            PhysFxWall *w = &g_fx_ev.wall[g_fx_ev.wall_n++];
            float t = c->dmg.wallskid_thresh;
            memcpy(w->pos, q->c, sizeof(w->pos));
            memcpy(w->n, q->n, sizeof(w->n));
            w->amount = sim_fminf(1.0f, (q->jraw - t) / sim_fmaxf(1.0f, 2.0f * t));
            w->ter = q->ter;
        }
    }
}

/* The player's backfire (spec_effets 7.1), at every step: a downshift in progress to a forward gear, the brake command
   on, fuel left, the engine above half the limiter's setting. A broken engine does not prevent it. */
void fx_backfire_player(Car *c) {
    if (c->ai_body || c->t.dir >= 0 || c->shift_target < 1) return;
    if (g_brake_in > 0 && c->pl_fuel > 0 && c->pl_eng_omega > 0.5f * c->rev_limit / RAD_TO_RPM) fx_backfire_post(c);
}

/* The player's bottom (spec_effets 3.1, 10.1): each body point under the ground on a Sparks block, moving faster than
   5 m/s, asks for 15 sparks, spread 10, at half its velocity plus 3 m/s up; its place is 13 + the point's number
   (spec_effets_restants 1.1). The rims' requests of the steps since the last pass join the events here, as the game
   copies them at the start of its contact pass. */
void fx_bottom_sparks(Car *c) {
    const PlayerAero *a = &c->pa;
    float cgw[3];
    int j, k;
    sim_to_world(c->rot, c->cg, cgw);
    for (k = 0; k < 3; k++) cgw[k] += c->pos[k];
    for (j = 0; j < BODY_POINTS; j++) {
        float p[3], arm[3], v[3];
        int src = a->same[j];
        if (src < 0 || src >= BODY_POINTS || !(a->h[src] < 0) || !a->ter[src] || !a->ter[src]->sparks) continue;
        sim_to_world(c->rot, a->pt[j], p);
        for (k = 0; k < 3; k++) {
            p[k] += c->pos[k];
            arm[k] = p[k] - cgw[k];
        }
        sim_cross3(c->avel, arm, v);
        for (k = 0; k < 3; k++) v[k] += c->vel[k];
        if (sim_dot3(v, v) > 25.0f) {
            for (k = 0; k < 3; k++) v[k] = 0.5f * v[k] + (k == 1 ? 3.0f : 0.0f);
            fx_spark(PHYS_FX_BOTTOM + j, p, v, 15, 10);
        }
    }
    for (j = 0; j < 4; j++) {
        if (c->fx_rim_mask >> j & 1u) fx_spark(PHYS_FX_RIM + j, c->fx_rim_p[j], c->fx_rim_v[j], 15, 10);
    }
    c->fx_rim_mask = 0;
}

/* An AI car's bottom (spec_effets_restants 1.2), at each pass after its bump stops: the heights of the bottom's front
   and rear points, the rear axle's travel left plus the AI's factor (ai_uf, ai_ur) times (front - rear), without the
   floor its drag puts on them; under -3.3 mm with the body above 5 m/s, a request for the front pair when a front
   wheel's block has Sparks, for the rear pair without a test; velocity half the body's plus 3 m/s up. The game draws
   the request's side, rand() % 2, here; the port notes the request in order and draws it at the call's end
   (fx_ai_sides), so that a pass run on a worker (stage E) draws nothing. Written to the car alone; nothing of the
   simulation reads it. */
void fx_ai_bottom(Car *c, float front, float rear) {
    float d = front - rear, h[2], v2 = sim_dot3(c->vel, c->vel);
    int e, k;
    h[0] = c->ai_uf * d + rear;
    h[1] = rear + d * c->ai_ur;
    for (e = 0; e < 2; e++) {
        const TrackTerrain *l = c->w[0].terrain, *r = c->w[1].terrain;
        if (!(h[e] < -0.0033f) || !(v2 > 25.0f)) continue;
        if (e == 0 && !((l && l->sparks) || (r && r->sparks))) continue;
        if (c->fx_aib_n[e] < 255) c->fx_aib_n[e]++;
        if (c->fx_aib_nreq < sizeof(c->fx_aib_req)) c->fx_aib_req[c->fx_aib_nreq++] = (unsigned char)e;
        for (k = 0; k < 3; k++) c->fx_aib_v[e][k] = 0.5f * c->vel[k] + (k == 1 ? 3.0f : 0.0f);
    }
}

/* The sides of the bottom's requests of a car's passes (spec_effets_restants 1.2), on the steps' thread, in the order the
   passes made the requests: one rand() % 2 each, the last one kept per pair. The game draws them inside the passes.
   Nothing else of the physics draws from the game's generator (gamerand.h: the damage and preparation draws are the
   port's own sequences), so drawing them right after the car's passes, before anything else draws, gives the game's
   draws in the game's order: in the general pass (ai.c) each car's in the loop of the passes, in the cars' order, before
   the collision passes and the effects draw theirs (phys_ai_bottom_sides); in a whole call at its end (ai_call_end),
   where nothing has drawn since the passes. The passes themselves only note the requests (fx_ai_bottom), so that the
   passes run on a worker (stage E) draw nothing. */
void fx_ai_sides(Car *c) {
    int k;
    for (k = 0; k < c->fx_aib_nreq; k++) c->fx_aib_side[c->fx_aib_req[k]] = (unsigned char)(game_rand() % 2);
    c->fx_aib_nreq = 0;
}
static float g_coll_jmax;
/* The AI cars' passes since phys_ai_coll_stats: passes, those that tested the track, records, time (us); the nearest
   waypoint of the car about to step (phys_set_ai_track) and whether its damage is spared (phases 1 and 3). */
static unsigned g_aic_passes, g_aic_tests, g_aic_records, g_aic_us;
unsigned g_prof_copies, g_prof_aic_n, g_prof_aic_us; /* the "prof ai:" line's (phys_prof_copies) */
PhysAiTrack g_ai_trk;

void phys_ai_coll_stats(int *passes, int *tests, int *records, unsigned *us) {
    if (passes) *passes = (int)g_aic_passes;
    if (tests) *tests = (int)g_aic_tests;
    if (records) *records = (int)g_aic_records;
    if (us) *us = g_aic_us;
    g_aic_passes = g_aic_tests = g_aic_records = g_aic_us = 0;
}

void phys_ai_coll_count(int *tests, int *records) {
    if (tests) *tests = (int)g_car.coll_tests;
    if (records) *records = (int)g_car.coll_recs;
}

void phys_set_ai_track(const PhysAiTrack *t, int spared) {
    if (t) g_ai_trk = *t;
    else g_ai_trk.on = 0;
    g_ai_spared = spared;
}

/* Whether an AI car's pass tests the track (spec_annexes_physique 9.2). Not until it moved 3 cm since the last test;
   then (the place kept) yes with 3 wheels or more on a surface gripping under 0.985, or near a collision edge of the
   AIW: d the CG's offset from the nearest waypoint along its unit perpendicular (> 0 right), l_G and l_D the smallest
   collision widths (wp_dwidth) of that waypoint and its neighbours; on the left, when d - R_max < -l_G: yes past -l_G -
   1.75, else when a feeler's end or the segments' start lies under -l_G - d + 0.1 from the CG along the perpendicular;
   the right alike; and yes when the car is past the next or the previous waypoint. Without a waypoint the track is
   tested. */
static int ai_track_due(Car *c, const float p[3], const float (*fe)[3], int nf, const float s[3]) {
    const PhysAiTrack *t = &g_ai_trk;
    float d[3], dd, r = c->pf_rmax;
    int i, k, slick = 0;
    for (k = 0; k < 3; k++) d[k] = p[k] - c->coll_at[k];
    if (sim_dot3(d, d) < 0.0009f) return 0;
    memcpy(c->coll_at, p, sizeof(c->coll_at));
    for (i = 0; i < 4; i++) {
        if ((c->w[i].terrain ? c->w[i].terrain->dry : 1.0f) < 0.985f) slick++;
    }
    if (slick >= 3 || !t->on) return 1;
    for (k = 0; k < 3; k++) d[k] = p[k] - t->wp[k];
    dd = sim_dot3(d, t->perp);
    if (dd - r < -t->coll_l) {
        if (dd - r < -t->coll_l - 1.75f) return 1;
        for (i = 0; i <= nf; i++) {
            const float *e = i < nf ? fe[i] : s;
            float q[3];
            for (k = 0; k < 3; k++) q[k] = e[k] - p[k];
            if (sim_dot3(q, t->perp) < -t->coll_l - dd + 0.1f) return 1;
        }
    }
    if (dd + r > t->coll_r) {
        if (dd + r > t->coll_r + 1.75f) return 1;
        for (i = 0; i <= nf; i++) {
            const float *e = i < nf ? fe[i] : s;
            float q[3];
            for (k = 0; k < 3; k++) q[k] = e[k] - p[k];
            if (sim_dot3(q, t->perp) > t->coll_r - dd - 0.1f) return 1;
        }
    }
    for (i = 0; i < 2; i++) {
        float g[3];
        if (!(i ? t->has_prev : t->has_next)) continue;
        for (k = 0; k < 3; k++) g[k] = (i ? t->prev[k] : t->next[k]) - t->wp[k];
        if (sim_dot3(d, g) > sim_dot3(g, g)) return 1;
    }
    return 0;
}

/* The track's free objects (spec_circuits 4.4; spec_collisions_joueur 12.1, 12.2), 0 for none (the harness). */
const PhysObjects *g_objects;
void phys_set_objects(const PhysObjects *objects) {
    g_objects = objects;
}

/* The track query in the game's order (spec_collisions_joueur 25), 0: track_feelers (the harness). */
static PhysTrackQuery g_track_query;
void phys_set_track_query(PhysTrackQuery q) {
    g_track_query = q;
}

/* The objects' own pass around the player's when no general pass runs; the grid key of the car of the next pass. */
void (*g_obj_advance)(float t_into_call), (*g_obj_pass)(float t_into_call);
int g_self_grid = -1;
void phys_set_objects_tick(void (*advance)(float t_into_call), void (*pass)(float t_into_call)) {
    g_obj_advance = advance;
    g_obj_pass = pass;
}
void phys_set_pass_grid(int key) {
    g_self_grid = key;
    g_car.grid_key = key;
}

void phys_coll_stats(int *passes, int *records, float *j_max, unsigned *us) {
    if (passes) *passes = (int)g_coll_passes;
    if (records) *records = (int)g_coll_records;
    if (j_max) *j_max = g_coll_jmax;
    if (us) *us = g_coll_us;
    g_coll_passes = g_coll_records = g_coll_us = 0;
    g_coll_jmax = 0;
}

/* Speed of the car's point at arm r from the CG (world): v + w x r (body: that, when asked); when the point is within a
   present wheel's radius of its centre (the first such wheel), plus the tyre's surface speed there, less its part along
   n (spec_contact 16.5): a tyre turning against a wall drives the car along it. The wheel spins about the car's own
   left axis, steering not counted; omega > 0 rolls forward. */
static void coll_point_speed(const Car *c, const float vel[3], const float avel[3], const float cgw[3], const float r[3], const float n[3],
                             float u[3], float body[3]) {
    int i, k;
    sim_cross3(avel, r, u);
    for (k = 0; k < 3; k++) u[k] += vel[k];
    if (body) memcpy(body, u, 3 * sizeof(float));
    for (i = 0; i < 4; i++) {
        const Wheel *w = &c->w[i];
        float hub[3], hl[3], d[3], spin[3], s[3], sn;
        if (c->dmg.wheel_off[i]) continue;
        wheel40(c, i, hl);
        sim_to_world(c->rot, hl, hub);
        for (k = 0; k < 3; k++) d[k] = r[k] - (hub[k] + c->pos[k] - cgw[k]);
        if (!(sim_dot3(d, d) < w->ai_radius * w->ai_radius)) continue;
        for (k = 0; k < 3; k++) spin[k] = -w->omega * c->rot[k];
        sim_cross3(spin, d, s);
        sn = sim_dot3(s, n);
        for (k = 0; k < 3; k++) u[k] += s[k] - sn * n[k];
        break;
    }
}

/* The player's speed as its 40 Hz state has it (spec 9.1; spec_contact 8): the body's, plus what the impulses given to it
   still owe (the force 40 J of the last pass and another car's push, over their steps not yet run). In the game the
   other cars of the same pass meet the car with that speed; here the AI's ticks and the next pass read it. */
void coll_vel40(const Car *c, float v[3]) {
    float im = c->mass > 1.0f ? 1.0f / (COLL_RATE * (float)COLL_STEPS * c->mass) : 0;
    float own = (float)(COLL_STEPS - c->coll_steps % COLL_STEPS) * im, ext = (float)c->ext_n * im;
    int k;
    for (k = 0; k < 3; k++) v[k] = c->vel[k] + c->coll_f[k] * own + c->ext_f[k] * ext;
}

/* The same for its spin: the moments of those forces over their steps not yet run, through the HDV inertia. */
void coll_avel40(const Car *c, float w[3]) {
    float h = 1.0f / (COLL_RATE * (float)COLL_STEPS), own = (float)(COLL_STEPS - c->coll_steps % COLL_STEPS) * h, ext = (float)c->ext_n * h;
    float t[3], l[3];
    int k;
    for (k = 0; k < 3; k++) t[k] = c->coll_t[k] * own + c->ext_t[k] * ext;
    for (k = 0; k < 3; k++) l[k] = sim_dot3(c->rot + k * 3, t) / (c->inertia0[k] > 1.0e-3f ? c->inertia0[k] : 1.0e-3f);
    sim_to_world(c->rot, l, w);
    for (k = 0; k < 3; k++) w[k] += c->avel[k];
}

/* The 40 Hz state's mass (spec_contact 16.6): Mass + 0.5 kg + the aids' weight penalty (the player's) + the fuel. Its
   inertia is the HDV's, without the tank's part (inertia0). */
float coll_mass(const Car *c) {
    return c->body_mass + COLL_MASS_ADD + (c->ai_body ? c->ballast : (float)c->pen_mass) + c->fuel * FUEL_DENSITY;
}

void phys_state_rival(const void *buf, PhysRival *r) {
    const Car *c = buf ? (const Car *)buf : &g_car;
    int i, k;
    memcpy(r->pos, c->pos, sizeof(r->pos));
    memcpy(r->rot, c->rot, sizeof(r->rot));
    if (c->ai_body) {
        memcpy(r->vel, c->vel, sizeof(r->vel));
        memcpy(r->avel, c->avel, sizeof(r->avel));
    } else {
        coll_vel40(c, r->vel);
        coll_avel40(c, r->avel);
    }
    r->mass = coll_mass(c);
    memcpy(r->inertia, c->inertia0, sizeof(r->inertia));
    r->def = c->def;
    memcpy(r->cg, c->cg, sizeof(r->cg));
    r->box = feeler_extents(c, r->lo, r->hi);
    for (k = 0; k < 3; k++) r->hull_o[k] = c->cg[k] + c->pf_d[k];
    r->rmax = c->pf_rmax;
    r->won = 0;
    for (i = 0; i < 4; i++) {
        wheel40(c, i, r->wc[i]);
        r->wr[i] = c->w[i].ai_radius;
        r->wspin[i] = c->w[i].omega;
        if (!c->dmg.wheel_off[i]) r->won |= 1u << i;
    }
    r->full = 1;
}

/* H inside the triangle v0 v1 v2 of normal n (spec_contact 16.2.1): on the axis where n is largest (z first, then y
   against x), each edge's (edge x (H - its start)) times n's sign there is not positive; equalities are inside. */
static int hull_inside(const float *v, const float n[3], const float h[3]) {
    float ax = fabsf(n[0]), ay = fabsf(n[1]), az = fabsf(n[2]), sg;
    int a, b, e;
    if (ay >= ax) a = az >= ay ? 2 : 1;
    else a = az >= ax ? 2 : 0;
    sg = n[a] > 0 ? 1.0f : -1.0f;
    b = (a + 1) % 3;
    for (e = 0; e < 3; e++) {
        const float *p = v + e * 3, *q = v + ((e + 1) % 3) * 3;
        int c3 = (a + 2) % 3;
        /* (q - p) x (h - p) on axis a: its components b and c3, b = a + 1, c3 = a + 2 (cyclic). */
        float cr = (q[b] - p[b]) * (h[c3] - p[c3]) - (q[c3] - p[c3]) * (h[b] - p[b]);
        if (sg * cr > 0) return 0;
    }
    return 1;
}

/* Triangle t of a hull against the segment s -> f (the hull's frame), spec_contact 16.2: its face normal as the file
   winds it, (v2 - v0) x (v1 - v0) made unit, and its plane; a cut when s is in front of the face and f behind it, at
   t = (d - n.s) / (n.f - n.s) (0 under 1e-9), H inside the triangle. hv: the hull's vertices as they are (a dented
   car's, spec_deformation 3: the triangle's three places move, its plane's normal is the one the mesh took at its
   load, d through its first vertex as it is now), hd->hull_v at rest. */
static int hull_tri(const VehDef *hd, const float *hv, int t, const float s[3], const float f[3], float h[3], float nout[3]) {
    const int *ix = hd->hull_i + (size_t)t * 3;
    const float *a0 = hd->hull_v + (size_t)ix[0] * 3, *b0 = hd->hull_v + (size_t)ix[1] * 3, *c0 = hd->hull_v + (size_t)ix[2] * 3;
    const float *a = hv + (size_t)ix[0] * 3, *b = hv + (size_t)ix[1] * 3, *c = hv + (size_t)ix[2] * 3;
    float e1[3], e2[3], n[3], v[9], len, d, ds, df, u;
    int k;
    for (k = 0; k < 3; k++) {
        e1[k] = c0[k] - a0[k];
        e2[k] = b0[k] - a0[k];
    }
    n[0] = e1[1] * e2[2] - e1[2] * e2[1];
    n[1] = e1[2] * e2[0] - e1[0] * e2[2];
    n[2] = e1[0] * e2[1] - e1[1] * e2[0];
    len = sqrtf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
    if (!(len > 1.0e-12f)) return 0;
    for (k = 0; k < 3; k++) n[k] /= len;
    d = n[0] * a[0] + n[1] * a[1] + n[2] * a[2];
    ds = n[0] * s[0] + n[1] * s[1] + n[2] * s[2] - d;
    if (!(ds > 0)) return 0;
    df = n[0] * f[0] + n[1] * f[1] + n[2] * f[2] - d;
    if (!(df < 0)) return 0;
    u = ds - df >= 1.0e-9f ? ds / (ds - df) : 0;
    for (k = 0; k < 3; k++) h[k] = s[k] + u * (f[k] - s[k]);
    for (k = 0; k < 3; k++) {
        v[k] = a[k];
        v[3 + k] = b[k];
        v[6 + k] = c[k];
    }
    if (!hull_inside(v, n, h)) return 0;
    memcpy(nout, n, sizeof(n));
    return 1;
}
static unsigned hull_cut(const PhysRival *o, const VehDef *hd, const float st[3], const float (*fe)[3], int nf, float (*hp)[3], float (*hn)[3]) {
    float org[3], sl[3], q[3];
    unsigned mask = 0;
    int i, k;
    /* A dented car's hull (spec_deformation 3): its vertices as they are and the port's grid over them; else at rest. */
    const HullGrid *hg = &hd->hull_g;
    const float *hv = dent_hull_of(o->grid, hd, &hg);
    sim_to_world(o->rot, o->hull_o, org);
    for (k = 0; k < 3; k++) org[k] += o->pos[k];
    for (k = 0; k < 3; k++) q[k] = st[k] - org[k];
    for (k = 0; k < 3; k++) sl[k] = sim_dot3(o->rot + k * 3, q);
    for (i = 0; i < nf; i++) {
        float fl[3], d[3], t0 = 0, t1 = 1, bh[3], bn[3], h[3], n[3], tm[3], dt[3];
        int cell[3], step[3], best = -1, guard;
        for (k = 0; k < 3; k++) q[k] = fe[i][k] - org[k];
        for (k = 0; k < 3; k++) {
            fl[k] = sim_dot3(o->rot + k * 3, q);
            d[k] = fl[k] - sl[k];
        }
        /* The part of the segment inside the grid's box (slabs). */
        for (k = 0; k < 3 && t0 <= t1; k++) {
            float lo = hg->lo[k], hi = lo + hg->cell[k] * (float)hg->dim[k];
            if (fabsf(d[k]) < 1.0e-12f) {
                if (sl[k] < lo || sl[k] > hi) t0 = 2;
            } else {
                float ta = (lo - sl[k]) / d[k], tb = (hi - sl[k]) / d[k];
                if (ta > tb) {
                    float w = ta;
                    ta = tb;
                    tb = w;
                }
                if (ta > t0) t0 = ta;
                if (tb < t1) t1 = tb;
            }
        }
        if (t0 > t1) continue;
        /* The cells along it, from t0 to t1 (3-D walk). */
        for (k = 0; k < 3; k++) {
            float x = sl[k] + d[k] * t0, rel = (x - hg->lo[k]) / hg->cell[k];
            int c = (int)floorf(rel);
            cell[k] = c < 0 ? 0 : c >= hg->dim[k] ? hg->dim[k] - 1 : c;
            if (d[k] > 0) {
                step[k] = 1;
                tm[k] = (hg->lo[k] + (float)(cell[k] + 1) * hg->cell[k] - sl[k]) / d[k];
                dt[k] = hg->cell[k] / d[k];
            } else if (d[k] < 0) {
                step[k] = -1;
                tm[k] = (hg->lo[k] + (float)cell[k] * hg->cell[k] - sl[k]) / d[k];
                dt[k] = -hg->cell[k] / d[k];
            } else {
                step[k] = 0;
                tm[k] = 1.0e30f;
                dt[k] = 1.0e30f;
            }
        }
        for (guard = hg->dim[0] + hg->dim[1] + hg->dim[2] + 3; guard > 0; guard--) {
            int c = (cell[0] * hg->dim[1] + cell[1]) * hg->dim[2] + cell[2], j, a;
            for (j = hg->start[c + 1] - 1; j >= hg->start[c]; j--) {
                int t = hg->items[j];
                if (t <= best) break;
                if (hull_tri(hd, hv, t, sl, fl, h, n)) {
                    best = t;
                    memcpy(bh, h, sizeof(bh));
                    memcpy(bn, n, sizeof(bn));
                    break;
                }
            }
            a = tm[0] <= tm[1] ? (tm[0] <= tm[2] ? 0 : 2) : (tm[1] <= tm[2] ? 1 : 2);
            if (tm[a] > t1) break;
            cell[a] += step[a];
            if (cell[a] < 0 || cell[a] >= hg->dim[a]) break;
            tm[a] += dt[a];
        }
        if (best < 0) continue;
        sim_to_world(o->rot, bh, hp[i]);
        for (k = 0; k < 3; k++) hp[i][k] += org[k];
        sim_to_world(o->rot, bn, hn[i]);
        mask |= 1u << i;
    }
    return mask;
}

/* The car moved by mv without speed (spec_contact 16.8): the body, the tyres' grip anchors (and, for the player's
   multibody car, every body at its next step: mb_sync_in). */
static void coll_move(Car *c, const float mv[3]) {
    int i, k;
    for (k = 0; k < 3; k++) c->pos[k] += mv[k];
    /* A sleeping AI car wakes when the collision pass moves it. */
    c->ai_wake = 1;
    for (i = 0; i < 4; i++) {
        Wheel *wh = &c->w[i];
        if (c->ai_body) {
            /* The AI tyre's hold point moves with the car. The compression its damper keeps does not: the game's
               correction moves the body and nothing else. */
            wh->anchor[0] += mv[0];
            wh->anchor[2] += mv[2];
        } else {
            wh->pa[0] += mv[0];
            wh->pa[2] += mv[2];
        }
    }
}

/* The last impact (spec_contact 16.7): replaced by a larger size (signed: the struck car's is negative) or after 0.25 s;
   pt is the point in the car's axes from its CG. */
static void coll_last_impact(Car *c, float j, const float pt[3]) {
    if (c->li_on && !(c->li_j < j) && c->coll_steps - c->li_steps <= COLL_IMPACT_STEPS) return;
    c->li_on = 1;
    c->li_steps = c->coll_steps;
    c->li_j = j;
    memcpy(c->li_p, pt, sizeof(c->li_p));
}

int phys_scrape_sound(float *vol, float *pitch, float pt[3]) {
    const Car *c = &g_car;
    if (vol) *vol = c->scr_vol;
    if (pitch) *pitch = c->scr_pitch;
    if (pt) memcpy(pt, c->scr_pt, sizeof(c->scr_pt));
    return c->scr_vol > 0;
}

int phys_take_hit(float *j, int *surface, float pt[3]) {
    Car *c = &g_car;
    int on = c->snd_j > 0;
    if (j) *j = c->snd_j;
    if (surface) *surface = c->snd_surf;
    if (pt) memcpy(pt, c->snd_pt, sizeof(c->snd_pt));
    c->snd_j = 0;
    return on;
}

void phys_last_impact(float *age, float *j, float pt[3]) {
    const Car *c = &g_car;
    if (age) *age = c->li_on ? (float)(c->coll_steps - c->li_steps) / (COLL_RATE * (float)COLL_STEPS) : -1.0f;
    if (j) *j = c->li_on ? c->li_j : 0;
    if (pt) {
        if (c->li_on) memcpy(pt, c->li_p, sizeof(c->li_p));
        else memset(pt, 0, 3 * sizeof(float));
    }
}

/* The struck car B of a car record takes its side at once (spec_contact 16.7): the record's impulse changed in sign, at
   C; its last impact with that negative size; the damage of |J| in its own axes; an AI car's reaction. imp is -J e
   (world). The player's car takes it as the force 40 J over the next 9 steps; an AI car in its speed and spin. */
static void kick_state(Car *b, int id, const float imp[3], float j, const float cpt[3], int sound) {
    VehDef *was = D;
    float cgw[3], ra[3], tq[3], tl[3], loc[3], dl[3], pl[3];
    int k;
    if (!(j > 0)) return;
    D = b->def > 0 && b->def < g_def_n && g_defs[b->def] ? g_defs[b->def] : &g_def0;
    sim_to_world(b->rot, b->cg, cgw);
    for (k = 0; k < 3; k++) ra[k] = cpt[k] - (cgw[k] + b->pos[k]);
    if (!b->ai_body) {
        float left = (float)b->ext_n / (float)COLL_STEPS, f[3];
        for (k = 0; k < 3; k++) f[k] = COLL_RATE * imp[k];
        sim_cross3(ra, f, tq);
        for (k = 0; k < 3; k++) {
            b->ext_f[k] = (b->ext_n > 0 ? b->ext_f[k] * left : 0) + f[k];
            b->ext_t[k] = (b->ext_n > 0 ? b->ext_t[k] * left : 0) + tq[k];
        }
        b->ext_n = COLL_STEPS;
    } else {
        float m = coll_mass(b), aw[3];
        for (k = 0; k < 3; k++) b->vel[k] += imp[k] / m;
        sim_cross3(ra, imp, tq);
        for (k = 0; k < 3; k++) tl[k] = sim_dot3(b->rot + k * 3, tq)
            / (b->inertia0[k] > 1.0e-3f ? b->inertia0[k] : 1.0e-3f);
        sim_to_world(b->rot, tl, aw);
        for (k = 0; k < 3; k++) b->avel[k] += aw[k];
    }
    for (k = 0; k < 3; k++) {
        loc[k] = cpt[k] - b->pos[k];
        pl[k] = sim_dot3(b->rot + k * 3, ra);
    }
    for (k = 0; k < 3; k++) {
        tl[k] = sim_dot3(b->rot + k * 3, loc);
        dl[k] = sim_dot3(b->rot + k * 3, imp) / j;
    }
    coll_last_impact(b, -j, pl);
    if ((b->ai_body || b->ai_full) && g_contact_hook) g_contact_hook(id, pl[2], b->ai_mech);
    /* The human's: reported to the results' Incident stream. An AI car on the player's model is spared as an AI car. */
    if (!b->ai_body && !b->ai_full) impact_damage(b, j, tl, dl, sound, 1);
    else if (!g_ai_spared || b->pl_car) impact_damage(b, j, tl, dl, sound, 0);
    D = was;
}

/* The vehicle definition of a rival (its hull). */
static const VehDef *rival_def(const PhysRival *o) {
    return o->def > 0 && o->def < g_def_n && g_defs[o->def] ? g_defs[o->def] : &g_def0;
}

/* Speed of a rival's point at C (world), as coll_point_speed for the loaded car: its 40 Hz velocity and spin, and the
   surface speed of its first present wheel whose radius holds the point, about its own left axis (spec_contact 16.5). */
static void rival_point_speed(const PhysRival *o, const float c[3], const float n[3], float u[3], float body[3]) {
    float cgw[3], r[3];
    int i, k;
    sim_to_world(o->rot, o->cg, cgw);
    for (k = 0; k < 3; k++) r[k] = c[k] - (cgw[k] + o->pos[k]);
    sim_cross3(o->avel, r, u);
    for (k = 0; k < 3; k++) u[k] += o->vel[k];
    if (body) memcpy(body, u, 3 * sizeof(float));
    for (i = 0; i < 4; i++) {
        float hub[3], d[3], spin[3], s[3], sn;
        if (!(o->won >> i & 1u)) continue;
        sim_to_world(o->rot, o->wc[i], hub);
        for (k = 0; k < 3; k++) d[k] = c[k] - (hub[k] + o->pos[k]);
        if (!(sim_dot3(d, d) < o->wr[i] * o->wr[i])) continue;
        for (k = 0; k < 3; k++) spin[k] = -o->wspin[i] * o->rot[k];
        sim_cross3(spin, d, s);
        sn = sim_dot3(s, n);
        for (k = 0; k < 3; k++) u[k] += s[k] - sn * n[k];
        break;
    }
}

/* A rival's hull against the pass's segments (spec_contact 16.2): within the query's reach plus its grid radius, the
   segments from S + 0.025 s of its speed; each segment cut keeps this car (the last met). */
static void coll_rival_cut(int i, const float p[3], const float s[3], float rq, const float (*fe)[3], int nf, float (*hp)[3], float (*hn)[3],
                           int *who, int *sound) {
    const PhysRival *o = &g_rivals[i];
    const VehDef *hd = rival_def(o);
    float ocg[3], d[3], rr, st[3], chp[FEELER_MAX][3], chn[FEELER_MAX][3];
    unsigned cut;
    int j, k;
    if (!o->full || hd->hull_n <= 0) return;
    sim_to_world(o->rot, o->cg, ocg);
    for (k = 0; k < 3; k++) d[k] = o->pos[k] + ocg[k] - p[k];
    rr = rq + o->rmax + 0.1f;
    if (sim_dot3(d, d) > rr * rr) return;
    for (k = 0; k < 3; k++) st[k] = s[k] + COLL_LEAD * o->vel[k];
    cut = hull_cut(o, hd, st, fe, nf, chp, chn);
    for (j = 0; j < nf; j++) {
        if (!(cut >> j & 1u)) continue;
        memcpy(hp[j], chp[j], sizeof(hp[j]));
        memcpy(hn[j], chn[j], sizeof(hn[j]));
        who[j] = i;
        sound[j] = TERRAIN_SOUND_CAR;
    }
}
static double trig_part_of(const Car *c, const float p[3], const float v40[3], const float w40[3], const float end[3],
                           const TrackTriggerCut *cut) {
    const float *n = cut->n;
    float d = (n[1] * cut->p[1] + n[2] * cut->p[2]) + n[0] * cut->p[0], q[3], x[3], r[3], u[3], v[3], ts, den;
    double tr, t;
    int k;
    /* The segment's end. */
    for (k = 0; k < 3; k++) r[k] = end[k] - p[k];
    sim_cross3(w40, r, u);
    for (k = 0; k < 3; k++) v[k] = v40[k] + u[k];
    den = (n[0] * v[0] + n[1] * v[1]) + n[2] * v[2];
    ts = den == 0 ? 0.0f : (((n[0] * end[0] + n[1] * end[1]) + n[2] * end[2]) - d) / den;
    /* R. */
    ref_q(c, g_pass_fz, q);
    sim_to_world(c->rot, q, x);
    for (k = 0; k < 3; k++) {
        x[k] += c->pos[k];
        r[k] = x[k] - p[k];
    }
    sim_cross3(w40, r, u);
    for (k = 0; k < 3; k++) v[k] = v40[k] + u[k];
    den = (n[0] * v[0] + n[1] * v[1]) + n[2] * v[2];
    tr = den == 0 ? 0.0 : (double)((((n[0] * x[0] + n[1] * x[1]) + n[2] * x[2]) - d) / den);
    t = ts > tr ? (double)ts : tr;
    if (t < 0) return 0;
    return t <= 0.025f ? t : (double)0.025f;
}

/* What the steps of coll_pass share: the car's state at 40 Hz, its feelers' segments, what they met (the track's
   answers, the objects' contacts) and the records with their sums. */
typedef struct {
    PhysFeelerHit th[FEELER_MAX];
    CollRec rec[FEELER_MAX + PHYS_OBJ_RECS];
    PhysObjContact ocon[FEELER_MAX + PHYS_OBJ_RECS];
    float p[3], s[3], v40[3], w40[3], fe[FEELER_MAX][3], hp[FEELER_MAX][3], hn[FEELER_MAX][3];
    float jmax, jsum, dmax, dsum, m40;
    int who[FEELER_MAX], sound[FEELER_MAX], fk[FEELER_MAX], nf, nrec, nocon, ai;
    int self_id, self_fixed, self_grid;
    unsigned dropped;
} CollPass;

/* The pass's CG, its last CG S and the car's speeds at 40 Hz, and the ends of the feelers it has. */
static void coll_feelers(Car *c, CollPass *pass) {
    int i, k;
    sim_to_world(c->rot, c->cg, pass->p);
    for (k = 0; k < 3; k++) pass->p[k] += c->pos[k];
    memcpy(pass->s, c->coll_s, sizeof(pass->s));
    if (pass->ai) {
        /* An AI car's 40 Hz state is its body (spec_annexes_physique 9.4). */
        memcpy(pass->v40, c->vel, sizeof(pass->v40));
        memcpy(pass->w40, c->avel, sizeof(pass->w40));
    } else {
        /* The impulses of the last pass have been given (spec 9: the buffer is emptied at the next pass). */
        memset(c->coll_f, 0, sizeof(c->coll_f));
        memset(c->coll_t, 0, sizeof(c->coll_t));
        c->coll_fric = c->coll_slide = 0;
        coll_vel40(c, pass->v40);
        coll_avel40(c, pass->w40);
    }
    for (k = 0; k < FEELER_MAX; k++) {
        if (!(c->pf_on >> k & 1)) continue;
        sim_to_world(c->rot, c->pf[k], pass->fe[pass->nf]);
        for (i = 0; i < 3; i++) pass->fe[pass->nf][i] += pass->p[i];
        pass->who[pass->nf] = -2;
        pass->fk[pass->nf] = k;
        pass->nf++;
    }
}

/* What the pass meets (spec_contact 16.2, 16.3; spec_collisions_joueur 12, 25): the query about the CG, its reach
   |S - p| + 3.2 m (at least R_max). With the session's search grid, the cars and the objects in its order: a car
   within the reach plus its own grid radius (its R_max + 0.1 m), its hull against the segments from S + 0.025 s of
   its speed; a sign, the segments against its triangles; a feeler keeps the last cut met. A cone, post, wheel, wing
   or part: its vertices in the box, a record at once (before the feelers'). Without the grid (the harness), the
   rivals in their order. A car without hull, or without its state (full), cannot be struck. */
static void coll_meet_rivals_and_objects(Car *c, CollPass *pass) {
    PhysObjCar oc;
    float rq;
    int i, k;
    rq = sqrtf((pass->s[0] - pass->p[0]) * (pass->s[0] - pass->p[0]) + (pass->s[1] - pass->p[1]) * (pass->s[1] - pass->p[1]) + (pass->s[2] - pass->p[2]) * (pass->s[2] - pass->p[2])) + 3.2f;
    if (rq < c->pf_rmax) rq = c->pf_rmax;
    memset(&oc, 0, sizeof(oc));
    memcpy(oc.cg, pass->p, sizeof(pass->p));
    memcpy(oc.rot, c->rot, sizeof(oc.rot));
    memcpy(oc.vel, pass->v40, sizeof(pass->v40));
    memcpy(oc.avel, pass->w40, sizeof(oc.avel));
    memcpy(oc.inertia, c->inertia0, sizeof(oc.inertia));
    oc.mass = pass->m40;
    oc.rmax = c->pf_rmax;
    for (i = 0; i < pass->nf; i++) {
        for (k = 0; k < 3; k++) {
            float x = c->pf[pass->fk[i]][k];
            oc.lo[k] = i ? sim_fminf(oc.lo[k], x) : x;
            oc.hi[k] = i ? sim_fmaxf(oc.hi[k], x) : x;
        }
    }
    oc.s = pass->s;
    oc.ends = (const float (*)[3])pass->fe;
    oc.feeler = pass->fk;
    oc.n = pass->nf;
    if (pass->nf > 0 && g_objects && g_objects->candidates) {
        int cand[256], ncand = g_objects->candidates(pass->self_grid, pass->p, rq, cand, 256), ci;
        for (ci = 0; ci < ncand; ci++) {
            int e = cand[ci];
            if (e <= -2) {
                int r;
                for (r = 0; r < g_rival_n && g_rivals[r].grid != -2 - e; r++) {
                }
                if (r < g_rival_n) coll_rival_cut(r, pass->p, pass->s, rq, (const float (*)[3])pass->fe, pass->nf, pass->hp, pass->hn, pass->who, pass->sound);
            } else {
                int kind = g_objects->kind(e);
                if (kind == PHYS_OBJ_SIGN) {
                    float chp[FEELER_MAX][3], chn[FEELER_MAX][3];
                    unsigned cut = g_objects->cut(&oc, e, chp, chn);
                    int j;
                    for (j = 0; j < pass->nf; j++) {
                        if (!(cut >> j & 1u)) continue;
                        memcpy(pass->hp[j], chp[j], sizeof(pass->hp[j]));
                        memcpy(pass->hn[j], chn[j], sizeof(pass->hn[j]));
                        pass->who[j] = -3 - e;
                        pass->sound[j] = TERRAIN_SOUND_OBJECT;
                    }
                } else if (kind >= 0 && pass->nocon < PHYS_OBJ_RECS && g_objects->vertex(&oc, e, &pass->ocon[pass->nocon])) {
                    pass->nocon++;
                }
            }
        }
    } else {
        for (i = 0; i < g_rival_n && pass->nf > 0; i++) coll_rival_cut(i, pass->p, pass->s, rq, (const float (*)[3])pass->fe, pass->nf, pass->hp, pass->hn, pass->who, pass->sound);
    }
}

/* Then the track, which keeps the feeler when both are cut (spec 2.2, 5). An AI car tests the track only when its
   filter allows (spec_annexes_physique 9.2). */
static void coll_meet_track(Car *c, CollPass *pass) {
    int i, k, mask = 0;
    if (pass->nf > 0 && (!pass->ai || ai_track_due(c, pass->p, (const float (*)[3])pass->fe, pass->nf, pass->s))) {
        if (g_track_query) {
            /* The game's order (spec_collisions_joueur 25): the query about the CG, radius max(|S - p|, R_max). */
            float d[3], rt;
            for (k = 0; k < 3; k++) d[k] = pass->s[k] - pass->p[k];
            rt = sqrtf(sim_dot3(d, d));
            if (rt < c->pf_rmax) rt = c->pf_rmax;
            mask = g_track_query(pass->p, rt, pass->s, (const float (*)[3])pass->fe, pass->nf, pass->th);
        } else {
            mask = track_feelers(pass->s, (const float (*)[3])pass->fe, pass->nf, pass->th);
        }
        if (pass->ai) {
            g_aic_tests++;
            c->coll_tests++;
        }
    }
    for (i = 0; i < pass->nf; i++) {
        if (!(mask >> i & 1)) continue;
        for (k = 0; k < 3; k++) {
            pass->hp[i][k] = pass->s[k] + pass->th[i].t * (pass->fe[i][k] - pass->s[k]);
            pass->hn[i][k] = pass->th[i].n[k];
        }
        pass->who[i] = -1;
        pass->sound[i] = pass->th[i].terrain ? pass->th[i].terrain->hit_sound : TERRAIN_SOUND_SOLIDWALL;
    }
}

/* The track's trigger instances (XPITIN, XPITOUT, XFINISH, XSECTOR1, XSECTOR2: type 7 of the search grid,
   spec_collisions_joueur 3.1, 12.4, 26): the pass's segments, from S to each feeler's end with no shift (with
   no velocity), against their triangles, whatever the AI's track filter; a cut sends the instance's response
   (Response=VEHICLE,TIMING or PITSTOP of the SCN), at every pass that cuts it. The car meets a line with the
   end of its foremost feeler, its nose, then with the segments to its rear feelers until S is past it. */
static void coll_triggers(Car *c, const CollPass *pass) {
    int i, k;
    int tb = 0, edge;
    for (i = 0; i < pass->nf; i++) tb |= track_triggers(pass->s, pass->fe[i]);
    edge = tb & ~c->trig;
    if (edge) {
        /* The time of each line met within this pass's tick (trig_part_of), from its first cut in the game's order;
           for the player's car the time into its call of this pass too (the instant of its step). */
        TrackTriggerCut cut[TRIGGER_N];
        int found = track_trigger_cuts(pass->s, (const float (*)[3])pass->fe, pass->nf, edge, cut);
        for (k = 0; k < TRIGGER_N; k++) {
            if (!(edge >> k & 1)) continue;
            c->trig_part[k] = found >> k & 1 ? trig_part_of(c, pass->p, pass->v40, pass->w40, pass->fe[cut[k].seg], &cut[k]) : 0;
            if (!(c->trig_seen >> k & 1)) {
                c->seen_part[k] = c->trig_part[k];
                c->seen_tin[k] = (double)g_pass_tin;
            }
        }
    }
    c->trig_edge = edge;
    c->trig = tb;
    c->trig_seen |= c->trig_edge;
}

/* The objects' vertex records come first, in the order the query met them (during the query); they join the
   sharing, the damage and the correction. */
static void coll_object_records(CollPass *pass) {
    int i;
    for (i = 0; i < pass->nocon; i++) {
        CollRec *q = &pass->rec[pass->nrec++];
        const PhysObjContact *o = &pass->ocon[i];
        memset(q, 0, sizeof(*q));
        memcpy(q->c, o->c, sizeof(q->c));
        memcpy(q->n, o->n, sizeof(q->n));
        memcpy(q->e, o->e, sizeof(q->e));
        q->k = -1;
        q->delta = o->delta;
        q->j = q->jraw = o->j;
        q->fric = o->fric;
        q->slide = o->slide;
        q->move = o->share;
        q->meff = o->meff;
        q->vn = o->vn;
        q->who = -1;
        q->obj = i;
        q->kind = o->kind;
        q->sound = TERRAIN_SOUND_OBJECT;
        pass->jmax = sim_fmaxf(pass->jmax, q->j);
        pass->jsum += q->j;
        pass->dmax = sim_fmaxf(pass->dmax, q->delta);
        pass->dsum += q->delta;
    }
}

static void coll_wheel_against_wheels(const Car *c, const CollPass *pass, int i, const PhysRival *o, CollRec *q,
                                      float *mu) {
    int k;
    if (o && o->field && pass->fk[i] <= 3) {
        /* Wheel against wheel (spec_contact 16.4): this corner's wheel against each of the other car's four, the
           last one met gives the point between the two centres and the friction 0.35. */
        float wa[3], hl[3];
        int j;
        wheel40(c, pass->fk[i], hl);
        sim_to_world(c->rot, hl, wa);
        for (k = 0; k < 3; k++) wa[k] += c->pos[k];
        for (j = 0; j < 4; j++) {
            float wb[3], dd[3], rs = c->w[pass->fk[i]].ai_radius + o->wr[j];
            sim_to_world(o->rot, o->wc[j], wb);
            for (k = 0; k < 3; k++) {
                wb[k] += o->pos[k];
                dd[k] = wa[k] - wb[k];
            }
            if (rs * rs > sim_dot3(dd, dd)) {
                for (k = 0; k < 3; k++) q->c[k] = 0.5f * (wa[k] + wb[k]);
                *mu = COLL_MU_WHEEL;
            }
        }
    }
}

/* One record per feeler cut, every impulse from the state before the pass (spec 6, 7; spec_contact 16.4, 16.5). */
static void coll_feeler_records(Car *c, CollPass *pass) {
    int i, k;
    for (i = 0; i < pass->nf; i++) {
        CollRec *q = &pass->rec[pass->nrec];
        const PhysRival *o = pass->who[i] >= 0 ? &g_rivals[pass->who[i]] : 0;
        int sign = pass->who[i] <= -3 ? -3 - pass->who[i] : -1;
        PhysObjBody sb;
        float n[3], u[3], ub[3], body[3], r[3], w[3], pv[3], vn, kk, jn, sp, cap, len, mu = COLL_MU;
        if (pass->who[i] == -2 || (pass->dropped >> pass->fk[i] & 1u)) continue;
        if (sign >= 0 && !(g_objects && g_objects->body && g_objects->body(sign, &sb))) continue;
        memset(q, 0, sizeof(*q));
        q->obj = -1;
        q->kind = -1;
        memcpy(n, pass->hn[i], sizeof(n));
        if (o) {
            /* Against a car: the face's normal plus 6 times the direction from its CG to this one (spec_contact 5.2). */
            float ocg[3], dir[3];
            sim_to_world(o->rot, o->cg, ocg);
            for (k = 0; k < 3; k++) dir[k] = pass->p[k] - (o->pos[k] + ocg[k]);
            len = sqrtf(sim_dot3(dir, dir));
            if (len > 0) {
                for (k = 0; k < 3; k++) n[k] += COLL_CENTRES * dir[k] / len;
                len = sqrtf(sim_dot3(n, n));
                if (len > 0) {
                    for (k = 0; k < 3; k++) n[k] /= len;
                } else {
                    memcpy(n, dir, sizeof(n));
                }
            }
        }
        for (k = 0; k < 3; k++) {
            q->c[k] = 0.5f * (pass->hp[i][k] + pass->fe[i][k]);
            q->n[k] = n[k];
            pv[k] = pass->hp[i][k] - pass->fe[i][k];
        }
        q->delta = sim_fmaxf(0.0f, sim_dot3(pv, n));
        coll_wheel_against_wheels(c, pass, i, o, q, &mu);
        for (k = 0; k < 3; k++) r[k] = q->c[k] - pass->p[k];
        coll_point_speed(c, pass->v40, pass->w40, pass->p, r, n, u, body);
        kk = point_inv_mass(pass->m40, c->inertia0, c->rot, r, n);
        vn = sim_dot3(u, n);
        /* The point's speed along the face: its whole speed less the part along n; against a car, relative to it. */
        for (k = 0; k < 3; k++) w[k] = u[k] - vn * n[k];
        memcpy(q->vpt, body, sizeof(q->vpt));
        if (o) {
            float obody[3], ocg[3], rb[3], ovn, kb;
            rival_point_speed(o, q->c, n, ub, obody);
            ovn = sim_dot3(ub, n);
            for (k = 0; k < 3; k++) {
                w[k] -= ub[k] - ovn * n[k];
                q->vpt[k] += obody[k];
            }
            vn -= ovn;
            sim_to_world(o->rot, o->cg, ocg);
            for (k = 0; k < 3; k++) rb[k] = q->c[k] - (o->pos[k] + ocg[k]);
            kb = point_inv_mass(o->mass > 1.0f ? o->mass : pass->m40, o->inertia[0] > 0 ? o->inertia : c->inertia0, o->rot, rb, n);
            /* K: both cars', the other car's alone when this one is the safety car, this one's when the other is
               (spec_contact 6.2). */
            kk = pass->self_fixed ? kb : o->fixed ? kk : kk + kb;
        } else if (sign >= 0) {
            /* A sign (type 2): its whole point speed comes off the car's speed along the face, its normal part off the
               closing speed; both effective masses. */
            float rb[3], wb[3];
            for (k = 0; k < 3; k++) rb[k] = q->c[k] - sb.pos[k];
            sim_cross3(sb.avel, rb, wb);
            for (k = 0; k < 3; k++) wb[k] += sb.vel[k];
            for (k = 0; k < 3; k++) w[k] -= wb[k];
            vn -= sim_dot3(wb, n);
            kk += point_inv_mass(sb.mass, sb.inertia, sb.rot, rb, n);
        }
        jn = vn < 0 && kk > 1.0e-8f ? -vn / kk : 0;
        /* A remote car (multiplayer, spec_contact 6.2): the impulse fades with its state's age. */
        if (o && o->fade_cut > 0) jn *= o->fade_cut < 1.0f ? 1.0f - o->fade_cut : 0.0f;
        memcpy(q->wt, w, sizeof(q->wt));
        sp = sqrtf(sim_dot3(w, w));
        q->slide = sp;
        cap = vn < 0 ? sim_fminf(1.0f, sim_fminf(sp, COLL_SLIDE_MAX) / -vn) : 0;
        if (cap < sp) {
            for (k = 0; k < 3; k++) w[k] *= cap / sp;
        }
        for (k = 0; k < 3; k++) pv[k] = jn * n[k] - mu * jn * w[k];
        q->j = sqrtf(sim_dot3(pv, pv));
        for (k = 0; k < 3; k++) q->e[k] = q->j > 0 ? pv[k] / q->j : 0;
        q->fric = mu * jn * sqrtf(sim_dot3(w, w));
        q->ter = !o && sign < 0 ? pass->th[i].terrain : 0;
        q->who = o ? pass->who[i] : -1;
        q->sparks = o && D->body_sparks && rival_def(o)->body_sparks;
        if (sign >= 0) {
            /* Its side, after the sharing (PhysObjects.react): the depth by the masses. */
            PhysObjContact *oq = &pass->ocon[pass->nocon];
            memset(oq, 0, sizeof(*oq));
            oq->obj = sign;
            oq->feeler = pass->fk[i];
            oq->kind = PHYS_OBJ_SIGN;
            memcpy(oq->c, q->c, sizeof(oq->c));
            memcpy(oq->n, q->n, sizeof(oq->n));
            memcpy(oq->e, q->e, sizeof(oq->e));
            oq->share = sb.mass / (pass->m40 + sb.mass);
            q->move = oq->share;
            q->bshare = 0;
            q->obj = pass->nocon++;
            q->kind = PHYS_OBJ_SIGN;
        } else if (!o) {
            q->move = 1.0f;
            q->bshare = 0;
        } else {
            /* The depth shared by the masses, the safety car's with its own: s = delta m_A / (m_A + m_B) goes to the
               other car, the rest to this one; the safety car is never moved (spec_contact 16.8). */
            float mb = o->mass > 1.0f ? o->mass : pass->m40, sh = pass->m40 / (pass->m40 + mb);
            q->move = pass->self_fixed ? 0.0f : 1.0f - sh;
            q->bshare = o->fixed ? 0.0f : sh;
        }
        q->sound = pass->sound[i];
        q->k = pass->fk[i];
        q->jraw = q->j;
        q->meff = kk > 1.0e-8f ? 1.0f / kk : 0;
        q->vn = vn;
        pass->jmax = sim_fmaxf(pass->jmax, q->j);
        pass->jsum += q->j;
        pass->dmax = sim_fmaxf(pass->dmax, q->delta);
        pass->dsum += q->delta;
        pass->nrec++;
    }
}

/* The impulses, in feeler order (spec 9; spec_contact 16.7): this car's (+J e at C), unless it is the safety car
   against a car; its last impact; its damage; then the other car's side at once (-J e, its last impact, its damage),
   unless it is the safety car. */
static void coll_impulses(Car *c, const CollPass *pass) {
    int i, k;
    for (i = 0; i < pass->nrec; i++) {
        const CollRec *q = &pass->rec[i];
        const PhysRival *o = q->who >= 0 ? &g_rivals[q->who] : 0;
        float f[3], t[3], arm[3], loc[3], dl[3], pl[3];
        if (!(q->j > 0)) continue;
        if (!(o && pass->self_fixed)) {
            for (k = 0; k < 3; k++) arm[k] = q->c[k] - pass->p[k];
            if (pass->ai) {
                /* Dv = J e / m, Dw = I^-1 (r x J e) on the body's diagonal (spec_contact 8 point 1). */
                float tl[3], aw[3];
                for (k = 0; k < 3; k++) {
                    f[k] = q->j * q->e[k];
                    c->vel[k] += f[k] / pass->m40;
                }
                sim_cross3(arm, f, t);
                for (k = 0; k < 3; k++) tl[k] = sim_dot3(c->rot + k * 3, t)
                    / (c->inertia0[k] > 1.0e-3f ? c->inertia0[k] : 1.0e-3f);
                sim_to_world(c->rot, tl, aw);
                for (k = 0; k < 3; k++) c->avel[k] += aw[k];
                c->dmg.scrape_force += q->fric;
                c->dmg.scrape_speed = sim_fmaxf(c->dmg.scrape_speed, q->slide);
            } else {
                for (k = 0; k < 3; k++) {
                    f[k] = COLL_RATE * q->j * q->e[k];
                    c->coll_f[k] += f[k];
                    /* The same force goes to the force feedback's jolt, summed until phys_ffb (the human's car only). */
                    if (!c->ai_full) g_ffb_jolt[k] += (double)f[k];
                }
                sim_cross3(arm, f, t);
                for (k = 0; k < 3; k++) c->coll_t[k] += t[k];
                c->coll_fric += COLL_RATE * q->fric;
                c->coll_slide = sim_fmaxf(c->coll_slide, q->slide);
            }
            for (k = 0; k < 3; k++) {
                pl[k] = sim_dot3(c->rot + k * 3, arm);
                f[k] = q->c[k] - c->pos[k];
            }
            coll_last_impact(c, q->j, pl);
            for (k = 0; k < 3; k++) {
                loc[k] = sim_dot3(c->rot + k * 3, f);
                dl[k] = sim_dot3(c->rot + k * 3, q->e);
            }
            {
                /* The record heard is the loudest by the game's laws (spec_son 13): (J - 1000) / 4000, a free object's
                   (J sqrt(1/m) - 4) / 40 (m its mass) kept as the impulse that gives it under the first law. */
                float js = q->j;
                if (q->obj >= 0 && g_objects && g_objects->body) {
                    PhysObjBody ob;
                    if (g_objects->body(pass->ocon[q->obj].obj, &ob) && ob.mass > 0) js = 1000.0f + 100.0f * (q->j / sqrtf(ob.mass) - 4.0f);
                }
                if (js > c->snd_j) {
                    c->snd_j = js;
                    c->snd_surf = q->sound;
                    memcpy(c->snd_pt, loc, sizeof(c->snd_pt));
                }
            }
            if (o || (q->obj < 0 && q->ter && q->ter->scraping)) {
                float sv = q->slide * (1.0f / 128.0f) + q->jraw * (1.0f / 2048.0f) - 0.1f;
                if (sv > 1.0f) sv = 1.0f;
                if (sv > 0 && sv > c->scr_vol) {
                    c->scr_vol = sv;
                    c->scr_pitch = q->slide * (1.0f / 256.0f) + 0.875f;
                    memcpy(c->scr_pt, loc, sizeof(c->scr_pt));
                }
            }
            /* An AI car touched by a car reacts, before the damage of the record (spec_contact 16.7, 16.9). */
            if (o && (pass->ai || c->ai_full) && g_contact_hook) g_contact_hook(pass->self_id, pl[2], c->ai_mech);
            /* A wing's or a part's record cuts a tyre by TireCutSharp. */
            g_dmg_kind = q->kind;
            g_dmg_grid = pass->self_grid;
            /* An AI car on the player's model: the AI's damage rule (spared as an AI car), no record of the human's. */
            if (!pass->ai && !c->ai_full) {
                /* What the record met, for the results' Incident stream (the player's own records): the other car, the
                   object, or the track (113 when its block grips, Dry > 0; else 114, Immovable). */
                g_imp_kind = o ? PHYS_REC_CAR : q->obj >= 0 ? PHYS_REC_OBJECT : (q->ter && q->ter->dry > 0) ? PHYS_REC_TRACK : PHYS_REC_IMMOVABLE;
                g_imp_id = o ? o->id : q->obj >= 0 ? pass->ocon[q->obj].obj : -1;
                impact_damage(c, q->j, loc, dl, q->sound, 1);
                g_imp_kind = PHYS_REC_NONE;
                g_imp_id = -1;
                g_coll_jmax = sim_fmaxf(g_coll_jmax, q->j);
            } else if (!g_ai_spared || c->pl_car) {
                impact_damage(c, q->j, loc, dl, q->sound, 0);
            }
            g_dmg_kind = -1;
        }
        if (o && !o->fixed) {
            float nj[3];
            for (k = 0; k < 3; k++) nj[k] = -q->j * q->e[k];
            g_dmg_grid = o->grid;
            if (o->state) kick_state((Car *)o->state, o->id, nj, q->j, q->c, q->sound);
            else owe_reaction(o->id, nj, q->c);
        }
    }
}

/* The objects' sides of the records, then the cars moved out of the faces (coll_pass). */
static void coll_depth_moves(Car *c, const CollPass *pass) {
    /* Each object takes the opposite impulse and its part of the depth, shared as the car's. */
    float mv[3] = {0, 0, 0};
    int i, k;
    for (i = 0; i < pass->nrec; i++) {
        if (pass->rec[i].obj >= 0 && g_objects && g_objects->react) g_objects->react(&pass->ocon[pass->rec[i].obj], pass->rec[i].j, pass->rec[i].delta);
    }
    /* Out of the faces by the depth, without speed (spec 10; spec_contact 16.8): this car by its share, the other car of a
       car record by the rest along -n, at once. The tyres' grip anchors move with each, so the step after sees no motion
       of their own. */
    for (i = 0; i < pass->nrec; i++) {
        const CollRec *q = &pass->rec[i];
        for (k = 0; k < 3; k++) mv[k] += q->n[k] * q->delta * q->move;
        if (q->who >= 0 && q->bshare > 0 && g_rivals[q->who].state) {
            float bm[3];
            for (k = 0; k < 3; k++) bm[k] = -q->n[k] * q->delta * q->bshare;
            coll_move((Car *)g_rivals[q->who].state, bm);
        } else if (q->who >= 0 && q->bshare > 0 && !g_rivals[q->who].fixed) {
            /* A remote car (no state here): its share owed with its impulse, 75 % of it to the shown car (net.c). */
            float bm[3];
            for (k = 0; k < 3; k++) bm[k] = -q->n[k] * q->delta * q->bshare;
            owe_move(g_rivals[q->who].id, bm);
        }
    }
    if (sim_dot3(mv, mv) > 0) coll_move(c, mv);
}

void coll_pass(Car *c) {
    CollPass pass;
    int nfeel, i;
    pass.jmax = 0;
    pass.jsum = 0;
    pass.dmax = 0;
    pass.dsum = 0;
    pass.m40 = coll_mass(c);
    pass.nf = 0;
    pass.nrec = 0;
    pass.nocon = 0;
    pass.ai = c->ai_body;
    pass.self_id = g_self_id;
    pass.self_fixed = g_self_fixed;
    pass.self_grid = g_self_grid;
    pass.dropped = 0;
#ifndef PHYS_HARNESS
    uint64_t t_start = prof_now();
#endif
    /* The car of this pass, used up (phys_set_pass_self). */
    g_self_id = -1;
    g_self_fixed = 0;
    /* The body scraping heard is this pass's own: the treatment of a car's records starts by putting it back to 0, its
       pitch to 1 (called by the general pass for every vehicle at each tick of 40 Hz; spec_son 13.2). Sound only. */
    c->scr_vol = 0;
    c->scr_pitch = 1.0f;
    coll_feelers(c, &pass);
    coll_meet_rivals_and_objects(c, &pass);
    coll_meet_track(c, &pass);
    coll_triggers(c, &pass);
    /* The next segments start from here, before the answers move the car (spec 2.2 step 4). */
    memcpy(c->coll_s, pass.p, sizeof(pass.p));
    /* Top rear feelers generated on the rear wing: once it has fallen, what they meet makes no record (spec_contact
       3.1). */
    if (c->pf_wing && c->dmg.wing_off[1]) pass.dropped = 1u << 10 | 1u << 11;
    coll_object_records(&pass);
    nfeel = pass.nrec;
    coll_feeler_records(c, &pass);
    fx_contacts(c, pass.rec + nfeel, pass.nrec - nfeel);
    /* Several records share the strongest (spec 8). */
    if (pass.nrec >= 2) {
        for (i = 0; i < pass.nrec; i++) {
            if (pass.jsum > 0) {
                float f = pass.jmax / pass.jsum;
                pass.rec[i].j *= f;
                pass.rec[i].fric *= f;
            }
            if (pass.dsum > 0) pass.rec[i].delta *= pass.dmax / pass.dsum;
        }
    }
#ifdef PHYS_HARNESS
    if (g_coll_print) {
        int k;
        for (i = 0; i < pass.nrec; i++) {
            const CollRec *q = &pass.rec[i];
            float el[3];
            for (k = 0; k < 3; k++) el[k] = sim_dot3(c->rot + k * 3, q->e);
            printf("  pass %u feeler %2d %s  vn %+6.2f m/s  m_eff %5.0f kg  J %6.0f -> %6.0f N s  depth %.3f m  e (%+.2f %+.2f %+.2f)\n",
                   c->coll_steps / COLL_STEPS, q->k, q->who >= 0 ? "car  " : "track", q->vn, q->meff, q->jraw, q->j, q->delta, el[0],
                   el[1], el[2]);
        }
    }
#endif
    coll_impulses(c, &pass);
    coll_depth_moves(c, &pass);
    /* ~Part Half Torn Off (port choice): its hanging pieces' ends on the ground. */
    g_dmg_grid = pass.self_grid;
    semi_drag(c, pass.p, pass.v40, pass.w40);
    if (pass.ai) {
        g_aic_passes++;
        g_aic_records += (unsigned)pass.nrec;
        c->coll_recs += (unsigned)pass.nrec;
#ifndef PHYS_HARNESS
        {
            unsigned us = (unsigned)(prof_now() - t_start);
            g_aic_us += us;
            g_prof_aic_us += us;
            g_prof_aic_n++;
        }
#endif
        return;
    }
    g_coll_passes++;
    g_coll_records += (unsigned)pass.nrec;
#ifndef PHYS_HARNESS
    g_coll_us += (unsigned)(prof_now() - t_start);
#endif
}

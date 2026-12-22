/* Gestures from tilt and shake: picked up, face down, left alone. The sensor driver counts the shakes.
 * Shared by the badge and the desktop tests. */
#pragma once
#include "tilt.h"
#include <stdint.h>

#define REST_S 3.0f           /* must lie still this long before moving counts as "picked up" */
#define FACE_DOWN_S 1.0f
#define DIM_S 120.0f

typedef struct { float rest, down, up, quiet; bool rested, face_down, seen; uint32_t shakes; } gest_t;
typedef struct { bool shake, pickup; } gest_ev_t;

static inline gest_ev_t gest_update(gest_t *g, const tilt_t *t, uint32_t shakes, float dt) {
    gest_ev_t e = {false, false};
    if (!g->seen) { g->shakes = shakes; g->seen = true; }
    if (shakes != g->shakes) {
        g->shakes = shakes;
        e.shake = true;
        g->quiet = g->rest = 0;
        g->rested = false;
    }
    bool still = t->gyro_var < .7f * .7f && t->acc_var < .012f * .012f && t->speed < 3;   /* steadier than any hand */
    g->rest = still ? g->rest + dt : 0;
    if (g->rest > REST_S) g->rested = true;
    if (g->rested && !still && t->speed > 12) { e.pickup = true; g->rested = false; }
    g->quiet = t->speed > 6 ? 0 : g->quiet + dt;
    if (t->ready) {
        g->down = t->up.z < -.8f ? g->down + dt : 0;
        g->up = t->up.z > -.6f ? g->up + dt : 0;
        if (g->down > FACE_DOWN_S) g->face_down = true;
        if (g->up > .15f) g->face_down = false;
    }
    return e;
}

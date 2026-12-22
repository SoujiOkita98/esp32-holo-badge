/* Shake: the flakes fly off, fall with real gravity, pile up along the lower edge, fade out and return home.
 * Shared by the badge and the desktop preview. */
#pragma once
#include "glitter.h"
#include <math.h>
#include <stdbool.h>

#define BURST_WALL 157.0f     /* radius of the round wall, pixels */
#define BURST_FALL 230.0f     /* gravity, pixels per second squared */
#define BURST_DRAG 1.6f

typedef struct { float x, y, vx, vy, age, life; uint16_t spin, sway; } fly_t;
typedef struct { bool on; float t; uint32_t seed; } burst_t;

static inline float burst_rnd(burst_t *b) {
    b->seed ^= b->seed << 13;
    b->seed ^= b->seed >> 17;
    b->seed ^= b->seed << 5;
    return (b->seed >> 8) * (1.0f / 16777216.0f);
}

/* Shaking again sends flakes off from wherever they are */
static inline void burst_kick(burst_t *b, fly_t *fly, const flake_t *home, int n) {
    if (!b->seed) b->seed = 2463534242u;
    for (int i = 0; i < n; i++) {
        fly_t *p = fly + i;
        if (!b->on || p->age >= p->life) { p->x = home[i].x; p->y = home[i].y; p->vx = p->vy = 0; }
        float c = burst_rnd(b) * 2 - 1, s = burst_rnd(b) * 2 - 1, v = 90 + 330 * burst_rnd(b);
        p->vx += c * v;
        p->vy += s * v;
        p->age = 0;
        p->life = 2.2f + 2.4f * burst_rnd(b);
        p->sway = (uint16_t)(burst_rnd(b) * 65535);
        p->spin = (uint16_t)(16000 + burst_rnd(b) * 49000);
    }
    b->on = true;
    b->t = 0;
}

/* One time step. Writes the flakes sorted by row into out, and the first flake of each row into row[rows + 1].
 * gx, gy: gravity on screen, right and down, in g. Returns whether anything still moves. rows must be at most 360. */
static inline bool burst_step(burst_t *b, fly_t *fly, const flake_t *home, flake_t *out, uint16_t *row, int n, int rows, float gx, float gy, float dt) {
    static uint8_t fade[MAX_FLAKES];
    static uint16_t at[361];
    bool busy = false;
    b->t += dt;
    float keep = 1 / (1 + BURST_DRAG * dt), fx = gx * BURST_FALL, fy = gy * BURST_FALL;
    uint32_t tick = (uint32_t)(b->t * 65536 * .6f);
    for (int y = 0; y <= rows; y++) at[y] = 0;
    for (int i = 0; i < n; i++) {
        fly_t *p = fly + i;
        float f;
        int y;
        p->age += dt;
        if (p->age < p->life) {
            busy = true;
            int32_t q = (int16_t)(uint16_t)(p->sway + tick);
            float sway = ((q < 0 ? -q : q) - 16384) * (70.0f / 16384), mass = .55f + p->sway * (.7f / 65536);
            p->vx = (p->vx + (fx * mass - gy * sway) * dt) * keep;
            p->vy = (p->vy + (fy * mass + gx * sway) * dt) * keep;
            p->x += p->vx * dt;
            p->y += p->vy * dt;
            float dx = p->x - 179.5f, dy = p->y - 179.5f, r2 = dx * dx + dy * dy;
            if (r2 > BURST_WALL * BURST_WALL) {              /* at the wall: stay inside, keep sliding along it */
                float r = 1 / sqrtf(r2), ux = dx * r, uy = dy * r, outward = p->vx * ux + p->vy * uy;
                p->x = 179.5f + ux * BURST_WALL;
                p->y = 179.5f + uy * BURST_WALL;
                if (outward > 0) { p->vx -= outward * 1.25f * ux; p->vy -= outward * 1.25f * uy; }
            }
            f = (p->life - p->age) * 2;
            y = (int)p->y;
        } else {                                             /* back home, fading in */
            f = (p->age - p->life) * 1.6f;
            if (f < 1) busy = true;
            y = home[i].y;
        }
        fade[i] = f >= 1 ? 255 : f < .05f ? 0 : (uint8_t)(f * 255);
        if (fade[i]) at[y]++;
    }
    int sum = 0;
    for (int y = 0; y <= rows; y++) { int c = y < rows ? at[y] : 0; at[y] = row[y] = sum; sum += c; }
    for (int i = 0; i < n; i++) {
        if (!fade[i]) continue;
        const fly_t *p = fly + i;
        bool flying = p->age < p->life;
        int y = flying ? (int)p->y : home[i].y;
        flake_t *o = out + at[y]++;
        *o = home[i];
        o->amp = home[i].amp * fade[i] >> 8;
        if (flying) {
            o->x = (uint16_t)p->x;
            o->y = y;
            o->phase += (uint16_t)(int32_t)(p->age * 2.2f * p->spin);
            o->u = (int16_t)(p->x * 19.57f + p->y * 11.38f - 5310);
        }
    }
    b->on = busy;
    return busy;
}

/* The badge's own C code, compiled for the desktop. Used by tools/preview.py and the tests. */
#include "blend.h"
#include "burst.h"
#include "gesture.h"
#include <string.h>

#define N 360
static flake_t home[MAX_FLAKES], air[MAX_FLAKES];
static uint16_t home_row[N + 1], air_row[N + 1];
static fly_t fly[MAX_FLAKES];
static burst_t burst;
static int count;
static tilt_t tilt;
static gest_t gest;

int sim_init(const flake_t *f, int n) {
    if (n > MAX_FLAKES || sizeof(flake_t) != 12) return -1;
    count = n;
    memcpy(home, f, n * sizeof *f);
    for (int y = 0, i = 0; y <= N; y++) { while (i < n && home[i].y < y) i++; home_row[y] = i; }
    memset(&burst, 0, sizeof burst);
    memset(fly, 0, sizeof fly);
    return 0;
}
void sim_kick(void) { burst_kick(&burst, fly, home, count); }

/* 1 = still moving, 0 = all home, negative = something is wrong */
int sim_burst(float gx, float gy, float dt) {
    int moving = burst_step(&burst, fly, home, air, air_row, count, N, gx, gy, dt);
    if (air_row[N] > count) return -1;
    for (int y = 0; y < N; y++)
        for (int i = air_row[y]; i < air_row[y + 1]; i++) {
            int dx = air[i].x * 2 - 359, dy = air[i].y * 2 - 359;
            if (air[i].y != y || dx * dx + dy * dy > 4 * 161 * 161) return -2;
        }
    return moving;
}
int sim_flying(void) { return air_row[N]; }

void sim_blend(const uint32_t *a, const uint32_t *b, const uint32_t *c, const uint32_t *w, int n, int x, int y, uint16_t *out) {
    const uint32_t *p[3] = {a, b, c};
    blend_row(out, p, w, n, x, y);
}

/* One full frame at grid position gx, gy, the way render.c draws it. band above 1.5 = no streak of light */
void sim_frame(const uint8_t *views, int nx, int ny, int stride, float sx, float sy, float gx, float gy, float band, uint16_t *out) {
    int ix = (int)lroundf(gx * 32), iy = (int)lroundf(gy * 32), cx = ix >> 5, cy = iy >> 5;
    if (cx > nx - 2) cx = nx - 2;
    if (cy > ny - 2) cy = ny - 2;
    int fx = ix - cx * 32, fy = iy - cy * 32, a = cy * nx + cx, id[3] = {a, fx > fy ? a + 1 : a + nx, a + nx + 1}, at = 0;
    uint32_t w[3];
    blend_weights(fx, fy, w);
    glitter_t g = glitter_at((gx - (nx - 1) * .5f) * sx, (gy - (ny - 1) * .5f) * sy);
    const flake_t *f = burst.on ? air : home;
    const uint16_t *row = burst.on ? air_row : home_row;
    if (burst.on) g.boost = (int32_t)(9000 * expf(-burst.t * .8f));
    if (band < 1.5f) { g.sweep = (int32_t)(band * 4096); g.boost += 2500; }
    memset(out, 0, N * N * 2);
    for (int y = 0; y < N; y++) {
        int x = 0, c = 2 * y - N + 1;
        while ((2 * x - N + 1) * (2 * x - N + 1) + c * c > (N + 1) * (N + 1)) x++;
        const uint32_t *p[3];
        for (int i = 0; i < 3; i++) p[i] = (const uint32_t *)(views + (size_t)id[i] * stride) + at / 2;
        blend_row(out + y * N + x, p, w, N - 2 * x, x, y);
        at += N - 2 * x;
    }
    for (int y = 0; y < N; y += 12) {
        int from = y - GLITTER_REACH, to = y + 12 + GLITTER_REACH;
        if (band < 1.5f) band_strip(out + y * N, N, y, 12, band);
        glitter_strip(out + y * N, N, y, 12, f + row[from < 0 ? 0 : from], f + row[to > N ? N : to], &g);
    }
}

void sim_motion_reset(void) { tilt = (tilt_t){0}; gest = (gest_t){0}; }
/* out: degrees left-right, up-down. Result bits: 1 picked up, 2 face down, 4 dimmed */
int sim_motion(const float *gyro, const float *acc, float dt, float *out) {
    tilt_update(&tilt, (v3){gyro[0], gyro[1], gyro[2]}, (v3){acc[0], acc[1], acc[2]}, dt, 17.6f, 11.88f, out, out + 1);
    gest_ev_t e = gest_update(&gest, &tilt, 0, dt);
    return e.pickup | gest.face_down << 1 | (gest.quiet > DIM_S) << 2;
}

/* Live glitter. Every flake faces its own way and lights up only at the right tilt; more of them light up near the
 * moving highlight. Shared by the badge and the desktop preview. */
#pragma once
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#ifndef GLITTER_ATTR
#define GLITTER_ATTR
#endif

#define MAX_FLAKES 2400
#define GLITTER_REACH 6       /* longest ray of a star, in pixels */

/* 12 bytes, written by pipeline/glitter.py */
typedef struct {
    uint16_t x, y, phase;
    int16_t u;                /* position along the highlight's direction */
    int8_t gx, gy;            /* which way it faces */
    uint8_t hue, amp;         /* hue: 0..5, +8 = big star */
} flake_t;

typedef struct { int32_t tx, ty, sweep, boost; } glitter_t;   /* boost: light up more flakes at once */

#define GL_MASK 0x07E0F81Fu
#define GL_RGB(r, g, b) ((((uint32_t)(g) >> 2) << 21) | (((uint32_t)(r) >> 3) << 11) | ((uint32_t)(b) >> 3))
static const uint32_t glitter_hue[8] = {
    GL_RGB(255, 70, 170), GL_RGB(255, 190, 40), GL_RGB(60, 230, 150), GL_RGB(40, 190, 255), GL_RGB(140, 100, 255),
    GL_RGB(255, 250, 255), GL_RGB(255, 250, 255), GL_RGB(255, 250, 255)};

/* tx, ty: tilt, 1 = 22 degrees. The sweep follows the same line as the highlight in pipeline/light.py. */
static inline glitter_t glitter_at(float tx, float ty) {
    return (glitter_t){(int32_t)(tx * 2048), (int32_t)(ty * 2048), (int32_t)((tx * 1.05f + ty * .42f) * 4096), 0};
}

/* Move a big-endian pixel towards colour c by a/32 */
static inline void __attribute__((always_inline)) glitter_px(uint16_t *p, uint32_t c, uint32_t a) {
    uint32_t v = __builtin_bswap16(*p);
    v = (v | v << 16) & GL_MASK;
    v = ((v * (32 - a) + c * a) >> 5) & GL_MASK;
    *p = __builtin_bswap16((uint16_t)(v | v >> 16));
}

/* Draw flakes [f, end) onto a strip of `rows` rows starting at row y0, w pixels wide */
static inline void GLITTER_ATTR glitter_strip(uint16_t *o, int w, int y0, int rows, const flake_t *f, const flake_t *end, const glitter_t *g) {
    for (; f < end; f++) {
        int32_t p = (int16_t)(uint16_t)(f->phase + g->tx * f->gx + g->ty * f->gy);
        if (p < 0) p = -p;
        if (p > 9700 + g->boost) continue;
        int32_t d = abs(f->u - g->sweep), near = d < 2048 ? 2048 - d : 0;   /* 0..2048, closeness to the highlight */
        int32_t width = 3000 + (near * 13 >> 2) + g->boost;
        if (p >= width) continue;
        int32_t b = ((width - p) << 8) / width;                             /* 0..256 */
        b = b * (512 - b) >> 8;                                             /* quick to light up, quick to go out */
        b = b * f->amp >> 8;
        b = b * (185 + (near * 71 >> 11)) >> 8;
        int a = b >> 3, y = f->y - y0;
        if (a > 32) a = 32;
        if (!a) continue;
        uint32_t c = glitter_hue[f->hue & 7], hot = a > 16 ? GL_MASK : c;   /* GL_MASK = white */
        uint16_t *q = o + y * w + f->x;
#define ROW(k) ((unsigned)(y + (k)) < (unsigned)rows)
        int s = a * 6 >> 3;
        if (ROW(0)) { glitter_px(q, hot, a); glitter_px(q - 1, c, s); glitter_px(q + 1, c, s); }
        if (ROW(-1)) glitter_px(q - w, c, s);
        if (ROW(1)) glitter_px(q + w, c, s);
        if (f->hue & 8 && a > 7) {                                          /* big star: bright core, halo, long rays */
            for (int j = -2; j <= 2; j++) {
                if (!ROW(j)) continue;
                for (int i = -2; i <= 2; i++) {
                    int m = abs(i) + abs(j);
                    if (m && m < 4) glitter_px(q + j * w + i, m == 1 ? hot : c, m == 1 ? a * 7 >> 3 : m == 2 ? a >> 1 : a >> 2);
                }
            }
            for (int i = 2; i <= 6; i++) {
                int t = a * (8 - i) >> 3;
                if (ROW(0)) { glitter_px(q - i, hot, t); glitter_px(q + i, hot, t); }
                if (ROW(-i)) glitter_px(q - i * w, hot, t);
                if (ROW(i)) glitter_px(q + i * w, hot, t);
            }
        } else if (a > 17) {                                                /* small flake at its brightest: short rays */
            int t = a * 3 >> 3, e = a >> 3;
            if (ROW(0)) { glitter_px(q - 2, hot, t); glitter_px(q + 2, hot, t); glitter_px(q - 3, hot, e); glitter_px(q + 3, hot, e); }
            if (ROW(-2)) glitter_px(q - 2 * w, hot, t);
            if (ROW(2)) glitter_px(q + 2 * w, hot, t);
            if (ROW(-3)) glitter_px(q - 3 * w, hot, e);
            if (ROW(3)) glitter_px(q + 3 * w, hot, e);
        }
#undef ROW
    }
}

/* The streak of light that crosses the badge when it is picked up. c = -1.4 .. 1.4 */
#define BAND 30
static inline void GLITTER_ATTR band_strip(uint16_t *o, int w, int y0, int rows, float c) {
    for (int r = 0; r < rows; r++) {
        float dy = y0 + r - 179.5f, in = 164.0f * 164.0f - dy * dy;
        if (in <= 0) continue;
        int half = (int)sqrtf(in), mid = (int)(179.5f + (c * 180 - dy * .5f) * (1 / .86f)), a = mid - BAND, b = mid + BAND;
        if (a < 180 - half) a = 180 - half;
        if (b > 179 + half) b = 179 + half;
        for (int x = a; x <= b; x++) {
            int d = BAND - abs(x - mid);
            glitter_px(o + r * w + x, GL_MASK, (uint32_t)(d * d * 24 / (BAND * BAND)));
        }
    }
}

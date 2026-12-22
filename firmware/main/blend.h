/* Blend three pre-rendered views. Shared by the badge and the desktop preview.
 * An RGB565 pixel is spread over 32 bits with 5 spare bits per colour, so one multiply handles all three colours. */
#pragma once
#include <stdint.h>
#ifndef BLEND_ATTR
#define BLEND_ATTR
#endif

static const uint8_t blend_dither[4][4] = {{0, 16, 4, 20}, {24, 8, 28, 12}, {6, 22, 2, 18}, {30, 14, 26, 10}};

/* fx, fy: 0..32, the position inside one grid cell. The cell is cut along its diagonal, so three corners are enough:
 * 0 = top left, 1 = top right (fx > fy) or bottom left, 2 = bottom right. The weights always add up to 32. */
static inline void blend_weights(int fx, int fy, uint32_t w[3]) {
    int hi = fx > fy ? fx : fy, lo = fx > fy ? fy : fx;
    w[0] = 32 - hi;
    w[1] = hi - lo;
    w[2] = lo;
}

/* Views are little-endian RGB565, output is big-endian (what the panel wants).
 * n must be even and p[] 4-byte aligned. Two pixels at a time:
 * s = red + blue of the low pixel and green of the high one, t = the other three channels.
 * out may start on an odd pixel: the ESP32-S3 handles unaligned 32-bit stores in hardware, and so do desktop CPUs. */
static inline void BLEND_ATTR blend_row(uint16_t *restrict out, const uint32_t *const p[3], const uint32_t w[3], int n, int x, int y) {
    const uint32_t M1 = 0x07E0F81F, M2 = 0x07C0F83F, SWAP = 0x00ff00ff;
    const uint32_t *a = p[0], *b = p[1], *c = p[2];
    const uint32_t w0 = w[0], w1 = w[1], w2 = w[2];
    uint32_t *o = (uint32_t *)out;
    uint32_t k1[2], k2[2];
    for (int i = 0; i < 2; i++) {
        uint32_t lo = blend_dither[y & 3][(x + 2 * i) & 3], hi = blend_dither[y & 3][(x + 2 * i + 1) & 3];
        k1[i] = lo | lo << 11 | hi << 21;
        k2[i] = lo | hi << 11 | hi << 22;
    }
#define PAIR(K) do { \
        uint32_t A = *a++, B = *b++, C = *c++; \
        uint32_t s = (A & M1) * w0 + (B & M1) * w1 + (C & M1) * w2 + k1[K]; \
        uint32_t t = ((A >> 5) & M2) * w0 + ((B >> 5) & M2) * w1 + ((C >> 5) & M2) * w2 + k2[K]; \
        uint32_t v = ((s >> 5) & M1) | (t & ~M1); \
        *o++ = ((v & SWAP) << 8) | ((v >> 8) & SWAP); \
    } while (0)
    for (int i = n >> 2; i; i--) { PAIR(0); PAIR(1); }
    if (n & 2) PAIR(0);
#undef PAIR
}

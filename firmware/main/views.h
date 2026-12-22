/* The pre-rendered pictures: one per tilt angle, stored in flash, streamed into PSRAM.
 * File layout is written by pipeline/render.py: header, views from byte 4096, then the glitter table. */
#pragma once
#include "glitter.h"
#include <stdbool.h>
#include <stdint.h>

typedef struct {
    char magic[4];            /* "HBV2" */
    uint32_t nx, ny;          /* grid of tilt angles, both odd */
    uint32_t raw, stride;     /* bytes used / reserved per view */
    float step_x, step_y;     /* tilt between neighbouring views */
    uint32_t flakes, flakes_at;
} views_head_t;

extern views_head_t views;

void views_open(void);                                   /* map the flash and check the header */
const flake_t *views_flakes(void);
void views_load_fixed(void (*first)(const uint32_t *));  /* every 2nd row and column stays in PSRAM */
void views_start_streaming(void);
void views_aim(float gx, float gy);                      /* where the badge is about to point */
/* Choose the three views around (gx, gy) and their weights. step 1 = full grid, 2 = fixed views only.
 * Returns false if a view is not in memory yet. */
bool views_pick(float gx, float gy, int step, const uint32_t *src[3], uint32_t wt[3]);
void views_stats(uint32_t *loads, float *ms_each);       /* since the last call */

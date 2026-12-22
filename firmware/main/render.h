/* Draws one frame on both cores in 12-row strips and sends it to the screen. */
#pragma once
#include "glitter.h"
#include <stdint.h>

typedef struct {
    const uint32_t *src[3];   /* the three views to blend */
    uint32_t wt[3];           /* weights, sum 32 */
    const flake_t *flakes;    /* sorted by row */
    const uint16_t *rows;     /* rows[y] = first flake on row y, N + 1 entries */
    glitter_t glitter;
    float band;               /* centre of the light sweep, above 1.5 = none */
} frame_t;

uint32_t render_init(void);             /* returns how many bytes one view must have */
void render_frame(const frame_t *f);    /* returns once the frame is on its way to the screen */
float render_core_ms(void);             /* drawing time of the last frame, average of both cores */

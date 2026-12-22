#pragma once
#include <stdint.h>

#define N 360                 /* screen is N x N */
#define TAG "badge"

static inline int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
static inline float clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }

/* Log the reason, wait long enough to read it, restart. */
void fatal(const char *why);

/* Which way is the badge tilted? The gyroscope is fast, gravity (accelerometer) is accurate; this combines them.
 * Axes: x right, y up, z out of the screen. Shared by the badge and the desktop tests.
 *
 * Tilt that gravity can see stays where you hold it. Turning about the gravity axis (say, turning around while the badge
 * hangs upright) is visible to the gyroscope only, so that part drifts back to the centre. */
#pragma once
#include <math.h>
#include <stdbool.h>

#define TILT_YAW_RETURN_S 3.5f     /* how fast the gyroscope-only part returns to the centre */
#define TILT_RECENTER_S 20.0f      /* while moving, the centre slowly follows how you hold it; never while still */
#define TILT_TRUST_S 0.5f          /* how fast gravity corrects the gyroscope */
#define TILT_DEG 57.29578f
/* Rotation this gyroscope reports while lying still (deg/s). It differs at every power-up, so this is only a first guess. */
#define TILT_BIAS0 ((v3){18, 41, 1})
#define TILT_BIAS_MAX 60.0f

typedef struct { float x, y, z; } v3;
typedef struct {                   /* all zero = start over with a new centre */
    bool ready, biased, learned;
    v3 up, ref, bias, gyro_avg, acc_avg;
    float yaw, wait, calm, speed, gyro_var, acc_var;
} tilt_t;

static inline v3 v3_cross(v3 a, v3 b) { return (v3){a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
static inline float v3_dot(v3 a, v3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static inline v3 v3_add(v3 a, v3 b, float k) { return (v3){a.x + b.x * k, a.y + b.y * k, a.z + b.z * k}; }   /* a + b * k */
static inline v3 v3_unit(v3 a) { float n = sqrtf(v3_dot(a, a)); return n > 1e-6f ? (v3){a.x / n, a.y / n, a.z / n} : (v3){0, 0, 1}; }
static inline float tilt_limit(float v, float m) { return fminf(fmaxf(v, -m), m); }

/* Move the centre by d degrees, so the tilt becomes d degrees smaller */
static inline void tilt_shift(tilt_t *t, v3 d) {
    v3 r = {d.x / TILT_DEG, d.y / TILT_DEG, d.z / TILT_DEG};
    t->ref = v3_unit(v3_add(t->ref, v3_cross(t->ref, r), 1));
    t->yaw -= v3_dot(d, t->up);
}
static inline v3 tilt_now(const tilt_t *t) {
    v3 c = v3_cross(t->up, t->ref);
    float s = sqrtf(v3_dot(c, c)), k = s > 1e-5f ? atan2f(s, v3_dot(t->up, t->ref)) / s : 1;
    return v3_add((v3){c.x * k * TILT_DEG, c.y * k * TILT_DEG, c.z * k * TILT_DEG}, t->up, t->yaw);
}

/* After about 0.8 s of stillness, whatever the gyroscope reports is its error. Returns the corrected reading. */
static inline v3 tilt_unbias(tilt_t *t, v3 raw, v3 acc, float dt) {
    if (!t->biased) { t->bias = TILT_BIAS0; t->gyro_avg = raw; t->acc_avg = acc; t->biased = true; }
    v3 dg = v3_add(raw, t->gyro_avg, -1), da = v3_add(acc, t->acc_avg, -1);
    float k = fminf(dt / .4f, 1);
    t->gyro_avg = v3_add(t->gyro_avg, dg, k);
    t->acc_avg = v3_add(t->acc_avg, da, k);
    t->gyro_var += (v3_dot(dg, dg) - t->gyro_var) * k;       /* average jitter, so one twitch does not count as moving */
    t->acc_var += (v3_dot(da, da) - t->acc_var) * k;
    t->calm = t->gyro_var < 3.5f * 3.5f && t->acc_var < .035f * .035f ? t->calm + dt : 0;
    if (t->calm > .8f && !t->learned) { t->bias = t->gyro_avg; t->yaw = 0; t->learned = true; }
    if (t->calm > .8f) t->bias = v3_add(t->bias, v3_add(t->gyro_avg, t->bias, -1), fminf(dt / .5f, 1));
    v3 b0 = TILT_BIAS0, d = v3_add(t->bias, b0, -1);
    float n = sqrtf(v3_dot(d, d));
    if (n > TILT_BIAS_MAX) t->bias = v3_add(b0, d, TILT_BIAS_MAX / n);
    if (!t->learned) { t->speed = sqrtf(t->gyro_var); return (v3){0, 0, 0}; }   /* error unknown: use gravity alone */
    v3 g = v3_add(raw, t->bias, -1);
    t->speed = sqrtf(v3_dot(g, g));
    return g;
}

/* raw: uncorrected gyroscope in deg/s. acc: in g. max_x, max_y: largest useful tilt.
 * Result: degrees turned left-right (lr) and up-down (ud). */
static inline void tilt_update(tilt_t *t, v3 raw, v3 acc, float dt, float max_x, float max_y, float *lr, float *ud) {
    v3 gyro = tilt_unbias(t, raw, acc, dt);
    float g = sqrtf(v3_dot(acc, acc)), speed = t->speed;
    if (!t->ready) {
        *lr = *ud = 0;
        if (g < .7f || g > 1.3f) return;
        t->up = v3_add(t->up, acc, 1);
        if ((t->wait += dt) < .3f) return;                   /* average 0.3 s, so a shaky hand does not set a crooked centre */
        t->up = t->ref = v3_unit(t->up);
        t->yaw = 0;
        t->ready = true;
    }
    v3 w = {gyro.x / TILT_DEG, gyro.y / TILT_DEG, gyro.z / TILT_DEG};
    t->up = v3_unit(v3_add(t->up, v3_cross(t->up, w), dt));
    if (g > .85f && g < 1.15f) {                             /* only gravity is acting: let it correct the gyroscope */
        v3 m = v3_unit(acc), e = v3_cross(m, t->up);
        float k = t->learned ? fminf(dt / TILT_TRUST_S, 1) / (1 + speed / 60) : fminf(dt / .45f, 1);
        if (t->learned) t->bias = v3_add(t->bias, e, TILT_DEG * k * .05f);   /* always off to one side = wrong bias */
        t->up = v3_unit(v3_add(t->up, v3_add(m, t->up, -1), k));
    }
    t->yaw = (t->yaw + v3_dot(gyro, t->up) * dt) * expf(-dt / TILT_YAW_RETURN_S);
    v3 a = tilt_now(t);
    float ex = a.x - tilt_limit(a.x, max_y), ey = a.y - tilt_limit(a.y, max_x);   /* past the end: drag the centre along */
    float k = speed > 6 ? fminf(dt / TILT_RECENTER_S, 1) : 0;
    tilt_shift(t, (v3){ex + (a.x - ex) * k, ey + (a.y - ey) * k, 0});
    a = tilt_now(t);
    *lr = tilt_limit(a.y, max_x);
    *ud = tilt_limit(a.x, max_y);
}

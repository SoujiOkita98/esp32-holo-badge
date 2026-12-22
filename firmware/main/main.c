/* Holographic pin badge: pre-rendered lighting, blended live by tilt.
 *
 * Power button: short press = screen on/off, hold 3 s and release = power off.
 * Shake = glitter flies. Pick up after resting = a streak of light. Face down = screen off. Two idle minutes = dim.
 * USB serial, one letter: s shake, p pick up, f face down on/off, d idle for two minutes, R restart. */
#include "board_pins.h"
#include "burst.h"
#include "common.h"
#include "driver/i2c.h"
#include "esp_log.h"
#include "esp_sleep.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "gesture.h"
#include "hal/usb_serial_jtag_ll.h"
#include "lcd.h"
#include "render.h"
#include "sugarat_imu.h"
#include "views.h"
#include <math.h>
#include <string.h>

#define FULL_TILT_DEG 22.0f   /* this many degrees = tilt 1 in the pipeline */
#define SMOOTH_S 0.04f
#define LIGHT 60              /* brightness, percent */
#define LIGHT_DIM 12
#define SWEEP_S 0.9f          /* length of the pick-up streak */
#define NO_BAND 9.0f

static flake_t flakes[MAX_FLAKES], air[MAX_FLAKES];   /* at home, and while flying. In internal memory for speed */
static uint16_t flake_row[N + 1], air_row[N + 1];
static fly_t fly[MAX_FLAKES];
static burst_t burst;
static int flake_count;
static frame_t frame;
static bool key_off;                                  /* screen switched off with the button */
static char command;

void fatal(const char *why) {
    ESP_LOGE(TAG, "%s", why);
    vTaskDelay(pdMS_TO_TICKS(3000));
    esp_restart();
}

static void power_off(void) {
    lcd_backlight(0);
    while (gpio_get_level(BOARD_KEY_GPIO) == BOARD_KEY_ACTIVE_LEVEL) vTaskDelay(pdMS_TO_TICKS(20));
    gpio_set_level(BOARD_BAT_CONTROL_GPIO, !BOARD_BAT_CONTROL_LATCH_LEVEL);
    vTaskDelay(pdMS_TO_TICKS(300));
    esp_sleep_enable_ext0_wakeup(BOARD_KEY_GPIO, BOARD_KEY_ACTIVE_LEVEL);   /* still here = running from USB */
    esp_deep_sleep_start();
}

static void read_button(void) {
    static int64_t down;
    static bool armed;                                /* ignore the press that switched the badge on */
    int64_t now = esp_timer_get_time();
    bool pressed = gpio_get_level(BOARD_KEY_GPIO) == BOARD_KEY_ACTIVE_LEVEL;
    if (!pressed) armed = true;
    if (pressed && armed && !down) down = now;
    if (down && pressed && now - down > 3000000) power_off();
    if (down && !pressed) {
        if (now - down > 30000) key_off = !key_off;
        down = 0;
    }
}
static void read_usb(void) {
    uint8_t c;
    if (!usb_serial_jtag_ll_rxfifo_data_available() || !usb_serial_jtag_ll_read_rxfifo(&c, 1)) return;
    if (c == 'R') esp_restart();
    command = c;
}

static void init_power_and_button(void) {
    gpio_config_t bat = {.pin_bit_mask = 1ULL << BOARD_BAT_CONTROL_GPIO, .mode = GPIO_MODE_OUTPUT};
    gpio_config(&bat);
    gpio_set_level(BOARD_BAT_CONTROL_GPIO, BOARD_BAT_CONTROL_LATCH_LEVEL);  /* keep the battery connected */
    gpio_config_t key = {.pin_bit_mask = 1ULL << BOARD_KEY_GPIO, .mode = GPIO_MODE_INPUT, .pull_up_en = 1};
    gpio_config(&key);
}
static void init_flakes(void) {
    flake_count = views.flakes;
    if (flake_count > MAX_FLAKES) fatal("too many flakes");
    memcpy(flakes, views_flakes(), flake_count * sizeof(flake_t));
    for (int i = 0; i < flake_count; i++)
        if (flakes[i].x < GLITTER_REACH || flakes[i].x >= N - GLITTER_REACH || flakes[i].y >= N || (i && flakes[i].y < flakes[i - 1].y)) fatal("bad flakes");
    for (int y = 0, i = 0; y <= N; y++) {
        while (i < flake_count && flakes[i].y < y) i++;
        flake_row[y] = i;
    }
}
static void init_motion(void) {
    i2c_config_t bus = {.mode = I2C_MODE_MASTER, .sda_io_num = BOARD_I2C_SDA, .scl_io_num = BOARD_I2C_SCL,
                        .sda_pullup_en = 1, .scl_pullup_en = 1, .master.clk_speed = BOARD_I2C_FREQ_HZ};
    ESP_ERROR_CHECK_WITHOUT_ABORT(i2c_param_config(BOARD_I2C_PORT, &bus));
    ESP_ERROR_CHECK_WITHOUT_ABORT(i2c_driver_install(BOARD_I2C_PORT, I2C_MODE_MASTER, 0, 0, 0));
    sugarat_imu_config_t c = sugarat_imu_default_config();
    c.step_detection = false;
    c.shake_threshold_g = .8f;
    c.shake_peaks = 3;
    c.shake_cooldown_ms = 600;
    ESP_ERROR_CHECK_WITHOUT_ABORT(sugarat_imu_start(&c));
}
static void show_first_view(const uint32_t *view) {
    for (int i = 0; i < 3; i++) frame.src[i] = view;
    frame.wt[0] = 32;
    render_frame(&frame);
    lcd_backlight(LIGHT);
}

/* Logged every five seconds */
static struct { int64_t since, sum, worst; int frames, fine; float core_ms, burst_ms; const char *last; } stat = {.last = "none"};
static void stat_reset(int64_t now) { const char *last = stat.last; memset(&stat, 0, sizeof stat); stat.since = now; stat.last = last; }
static void stat_log(int64_t now, float x, float y, const tilt_t *t, const sugarat_imu_state_t *s, int light) {
    uint32_t loads;
    float load_ms;
    views_stats(&loads, &load_ms);
    ESP_LOGI(TAG, "fps=%.1f frame_ms=%.1f max_ms=%.1f core_ms=%.1f burst_ms=%.1f fine=%d%% loads=%lu load_ms=%.1f tilt=%.2f,%.2f "
             "up=%.2f,%.2f,%.2f speed=%.1f bias=%.1f,%.1f,%.1f imu=%d err=%lu light=%d last=%s",
             stat.frames * 1e6 / (now - stat.since), stat.sum / 1e3 / stat.frames, stat.worst / 1e3, stat.core_ms / stat.frames, stat.burst_ms,
             stat.fine * 100 / stat.frames, (unsigned long)loads, load_ms, x, y, t->up.x, t->up.y, t->up.z, t->speed,
             t->bias.x, t->bias.y, t->bias.z, s->sensor_ok, (unsigned long)s->read_errors, light, stat.last);
    stat_reset(now);
}

void app_main(void) {
    init_power_and_button();
    lcd_init();
    ESP_LOGI(TAG, "panel refresh %.1f Hz", lcd_refresh_us() ? 1e6 / lcd_refresh_us() : 0.0);
    views_open();
    if (render_init() != views.raw) fatal("views were made for another screen shape");
    init_flakes();
    frame.flakes = flakes;
    frame.rows = flake_row;
    frame.band = NO_BAND;
    vTaskPrioritySet(NULL, 3);
    views_load_fixed(show_first_view);
    views_start_streaming();
    init_motion();

    static tilt_t tilt;
    static gest_t gest;
    const float mid_x = (views.nx - 1) * .5f, mid_y = (views.ny - 1) * .5f;
    const float max_x = mid_x * views.step_x * FULL_TILT_DEG, max_y = mid_y * views.step_y * FULL_TILT_DEG;
    bool dark = false, fake_down = false;
    float light = LIGHT, sweep = SWEEP_S + 1;
    int shown = LIGHT;
    float want_x = 0, want_y = 0, x = 0, y = 0, idle = 0, was_x = mid_x, was_y = mid_y;
    int64_t last = esp_timer_get_time(), moved = last;
    stat_reset(last);

    for (;;) {
        read_button();
        read_usb();
        if (dark) vTaskDelay(pdMS_TO_TICKS(40)); else lcd_wait_refresh();
        int64_t now = esp_timer_get_time();
        float dt = fminf((now - last) * 1e-6f, .3f);
        last = now;

        /* 1. Motion */
        sugarat_imu_state_t s;
        sugarat_imu_get_state(&s);
        gest_ev_t ev = {0};
        if (s.running && s.sensor_ok) {
            v3 raw = {s.gyro_dps.x + s.gyro_bias_dps.x, s.gyro_dps.y + s.gyro_bias_dps.y, s.gyro_dps.z + s.gyro_bias_dps.z};
            float lr, ud;
            tilt_update(&tilt, raw, (v3){s.accel_g.x, s.accel_g.y, s.accel_g.z}, dt, max_x, max_y, &lr, &ud);
            if (tilt.speed > 6) moved = now;
            want_x = lr / FULL_TILT_DEG;
            want_y = ud / FULL_TILT_DEG;
            ev = gest_update(&gest, &tilt, s.shake_count, dt);
        }
        switch (command) {
            case 's': ev.shake = true; break;
            case 'p': ev.pickup = true; break;
            case 'f': fake_down = !fake_down; break;
            case 'd': gest.quiet = DIM_S; break;
        }
        command = 0;

        /* 2. Screen on, off, dim */
        bool want_dark = key_off || gest.face_down || fake_down;
        if (want_dark != dark) {
            dark = want_dark;
            ESP_LOGI(TAG, "screen %s", dark ? "off" : "on");
            if (dark) lcd_backlight(0);
            else {                                    /* waking up: new centre, fade in, one streak of light */
                tilt.ready = false;
                tilt.wait = 0;
                tilt.up = (v3){0};
                gest.quiet = 0;
                light = shown = 0;
                ev.pickup = true;
                stat_reset(now);
            }
        }
        if (dark) continue;
        float goal = gest.quiet > DIM_S ? LIGHT_DIM : LIGHT;
        light += (goal - light) * fminf(dt * (goal > light ? 8 : 1.5f), 1);
        if ((int)(light + .5f) != shown) lcd_backlight(shown = (int)(light + .5f));

        /* 3. Where to look. After three still seconds the light drifts gently on its own */
        idle += ((now - moved > 3000000 ? 1 : 0) - idle) * fminf(dt * .8f, 1);
        float t = (now % 600000000LL) * 1e-6f, k = 1 - expf(-dt / SMOOTH_S);
        x += (want_x + idle * .34f * sinf(t * .6283185f) - x) * k;
        y += (want_y + idle * .24f * cosf(t * .4188790f) - y) * k;
        float gx = clampf(x / views.step_x + mid_x, 0, views.nx - 1), gy = clampf(y / views.step_y + mid_y, 0, views.ny - 1);
        float ahead = dt > .001f ? .10f / dt : 0;     /* fetch views for where it will be in 0.1 s */
        views_aim(gx + (gx - was_x) * ahead, gy + (gy - was_y) * ahead);
        was_x = gx;
        was_y = gy;
        if (views_pick(gx, gy, 1, frame.src, frame.wt)) stat.fine++;
        else views_pick(gx, gy, 2, frame.src, frame.wt);
        frame.glitter = glitter_at(x, y);

        /* 4. Shake and pick-up effects */
        int64_t start = esp_timer_get_time();
        if (ev.shake) { burst_kick(&burst, fly, flakes, flake_count); stat.last = "shake"; ESP_LOGI(TAG, "shake"); }
        if (ev.pickup && sweep > SWEEP_S) { sweep = 0; stat.last = "pickup"; ESP_LOGI(TAG, "pickup"); }
        frame.flakes = flakes;
        frame.rows = flake_row;
        if (burst.on) {                               /* at rest the accelerometer points up, so gravity is its opposite */
            burst_step(&burst, fly, flakes, air, air_row, flake_count, N, clampf(-s.accel_g.x, -1, 1), clampf(s.accel_g.y, -1, 1), dt);
            frame.flakes = air;
            frame.rows = air_row;
            frame.glitter.boost = (int32_t)(9000 * expf(-burst.t * .8f));
            stat.burst_ms = fmaxf(stat.burst_ms, (esp_timer_get_time() - start) / 1e3f);
        }
        sweep += dt;
        frame.band = NO_BAND;
        if (sweep < SWEEP_S) {
            float q = sweep / SWEEP_S;
            frame.band = -1.45f + 2.9f * q * q * (3 - 2 * q);
            frame.glitter.sweep = (int32_t)(frame.band * 4096);
            frame.glitter.boost += 2500;
        }

        /* 5. Draw */
        render_frame(&frame);
        int64_t took = esp_timer_get_time() - start;
        stat.frames++;
        stat.sum += took;
        stat.core_ms += render_core_ms();
        if (took > stat.worst) stat.worst = took;
        if (now - stat.since > 5000000) stat_log(now, x, y, &tilt, &s, shown);
        if (!lcd_refresh_us()) vTaskDelay(1);
    }
}

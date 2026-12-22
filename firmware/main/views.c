#include "views.h"
#include "blend.h"
#include "common.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "spi_flash_mmap.h"
#include <math.h>
#include <string.h>

/* Read by address, not by partition: the stock bootloader protects its partition table, so we leave it alone. */
#define VIEWS_AT 0x80000
#define VIEWS_MAX 0xc90000
#define MAX_VIEWS 128
#define MAX_SLOTS 64

views_head_t views;
static const uint8_t *flash;
static uint8_t *in_ram[MAX_VIEWS];                       /* view -> memory, NULL = only in flash */
static struct { uint8_t *mem; int id; } slot[MAX_SLOTS]; /* rotating views */
static int slots, using_now[3] = {-1, -1, -1};
static portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;
static volatile float aim_x, aim_y;
static uint32_t loads, load_us;

void views_open(void) {
    spi_flash_mmap_handle_t handle;
    const void *map;
    if (spi_flash_mmap(VIEWS_AT, VIEWS_MAX, SPI_FLASH_MMAP_DATA, &map, &handle) != ESP_OK) fatal("cannot map views");
    flash = map;
    memcpy(&views, flash, sizeof views);
    size_t count = (size_t)views.nx * views.ny;
    if (memcmp(views.magic, "HBV2", 4) || views.nx < 3 || views.ny < 3 || !(views.nx & 1) || !(views.ny & 1) || count > MAX_VIEWS ||
        views.raw > views.stride || 4096 + count * views.stride > views.flakes_at ||
        views.flakes_at + views.flakes * sizeof(flake_t) > VIEWS_MAX) fatal("bad views file, flash it again");
}

const flake_t *views_flakes(void) { return (const flake_t *)(flash + views.flakes_at); }

static void copy_in(uint8_t *mem, int id) { memcpy(mem, flash + 4096 + (size_t)id * views.stride, views.raw); }

void views_load_fixed(void (*first)(const uint32_t *)) {
    int n = 0;
    for (int y = 0; y < (int)views.ny; y += 2)
        for (int x = 0; x < (int)views.nx; x += 2) {
            int id = y * views.nx + x;
            uint8_t *m = heap_caps_aligned_alloc(64, views.stride, MALLOC_CAP_SPIRAM);
            if (!m) fatal("not enough PSRAM");
            copy_in(m, id);
            in_ram[id] = m;
            if (!n++) first((const uint32_t *)m);        /* light the screen as soon as there is something to show */
        }
    while (slots < MAX_SLOTS && slots < (int)(views.nx * views.ny) - n &&
           (slot[slots].mem = heap_caps_aligned_alloc(64, views.stride, MALLOC_CAP_SPIRAM))) slot[slots++].id = -1;
    aim_x = (views.nx - 1) * .5f;
    aim_y = (views.ny - 1) * .5f;
    ESP_LOGI(TAG, "%dx%d views: %d fixed, %d rotating", (int)views.nx, (int)views.ny, n, slots);
}

void views_aim(float gx, float gy) {
    aim_x = clampf(gx, 0, views.nx - 1);
    aim_y = clampf(gy, 0, views.ny - 1);
}

static float dist2(int id, float x, float y) {
    float dx = id % (int)views.nx - x, dy = id / (int)views.nx - y;
    return dx * dx + dy * dy;
}

/* Background task: bring in the nearest missing view, replacing the farthest one that is not on screen. */
static void stream(void *arg) {
    for (;;) {
        float x = aim_x, y = aim_y, best = 1e9f, worst = -1;
        int id = -1, s = -1;
        for (int i = 0; i < (int)(views.nx * views.ny); i++)
            if (!in_ram[i] && dist2(i, x, y) < best) { best = dist2(i, x, y); id = i; }
        portENTER_CRITICAL(&mux);
        for (int k = 0; k < slots; k++) {
            int v = slot[k].id;
            if (v < 0) { s = k; worst = 1e9f; break; }
            if (v == using_now[0] || v == using_now[1] || v == using_now[2]) continue;
            if (dist2(v, x, y) > worst) { worst = dist2(v, x, y); s = k; }
        }
        bool swap = id >= 0 && s >= 0 && best + .5f < worst;   /* the margin stops two views trading places forever */
        if (swap && slot[s].id >= 0) in_ram[slot[s].id] = NULL;
        if (swap) slot[s].id = -1;
        portEXIT_CRITICAL(&mux);
        if (!swap) { vTaskDelay(pdMS_TO_TICKS(4)); continue; }
        int64_t t = esp_timer_get_time();
        copy_in(slot[s].mem, id);
        load_us += esp_timer_get_time() - t;
        loads++;
        portENTER_CRITICAL(&mux);
        slot[s].id = id;
        in_ram[id] = slot[s].mem;
        portEXIT_CRITICAL(&mux);
    }
}
void views_start_streaming(void) { xTaskCreatePinnedToCore(stream, "stream", 4096, NULL, 1, NULL, tskNO_AFFINITY); }

bool views_pick(float gx, float gy, int step, const uint32_t *src[3], uint32_t wt[3]) {
    int nx = views.nx, ix = (int)lroundf(gx / step * 32), iy = (int)lroundf(gy / step * 32);
    int cx = clampi(ix >> 5, 0, (nx - 1) / step - 1), cy = clampi(iy >> 5, 0, ((int)views.ny - 1) / step - 1);
    int fx = ix - cx * 32, fy = iy - cy * 32;
    uint32_t w[3];
    blend_weights(fx, fy, w);
    int a = (cy * nx + cx) * step, id[3] = {a, fx > fy ? a + step : a + step * nx, a + step * nx + step};
    int spare = w[0] ? 0 : w[2] ? 2 : 1;
    bool ok = true;
    for (int i = 0; i < 3; i++) if (!w[i]) id[i] = id[spare];  /* do not wait for a view that has no weight */
    portENTER_CRITICAL(&mux);
    for (int i = 0; i < 3; i++) ok &= in_ram[id[i]] != NULL;
    if (ok) for (int i = 0; i < 3; i++) { using_now[i] = id[i]; src[i] = (const uint32_t *)in_ram[id[i]]; wt[i] = w[i]; }
    portEXIT_CRITICAL(&mux);
    return ok;
}

void views_stats(uint32_t *n, float *ms_each) {
    *n = loads;
    *ms_each = loads ? load_us / 1e3f / loads : 0;
    loads = load_us = 0;
}

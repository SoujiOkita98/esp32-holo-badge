#include "render.h"
#include "esp_attr.h"
#define BLEND_ATTR IRAM_ATTR __attribute__((always_inline))
#include "blend.h"
#include "common.h"
#include "esp_heap_caps.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "lcd.h"
#include <stdatomic.h>

#define ROWS 12
#define STRIPS (N / ROWS)
#define BUFS 6

static struct { int16_t x0, n; int32_t at; } row[N];   /* the visible part of each row, and where it starts in a view */
typedef struct { uint16_t *px; int y; } strip_t;
static QueueHandle_t free_q, ready_q;
static SemaphoreHandle_t go, done, sent;
static atomic_int next_strip;
static int64_t core_us[2];
static frame_t cur;

static void IRAM_ATTR draw(int core) {
    int64_t busy = 0;
    int s;
    while ((s = atomic_fetch_add(&next_strip, 1)) < STRIPS) {
        uint16_t *o;
        xQueueReceive(free_q, &o, portMAX_DELAY);
        int64_t t = esp_timer_get_time();
        for (int r = 0; r < ROWS; r++) {
            int y = s * ROWS + r, x0 = row[y].x0;
            uint16_t *line = o + r * N;
            for (int x = 0; x < x0; x++) line[x] = line[N - 1 - x] = 0;
            const uint32_t *p[3];
            for (int i = 0; i < 3; i++) p[i] = cur.src[i] + row[y].at / 2;
            blend_row(line + x0, p, cur.wt, row[y].n, x0, y);
        }
        if (cur.band < 1.5f) band_strip(o, N, s * ROWS, ROWS, cur.band);
        int from = clampi(s * ROWS - GLITTER_REACH, 0, N), to = clampi((s + 1) * ROWS + GLITTER_REACH, 0, N);
        glitter_strip(o, N, s * ROWS, ROWS, cur.flakes + cur.rows[from], cur.flakes + cur.rows[to], &cur.glitter);
        busy += esp_timer_get_time() - t;
        strip_t it = {o, s * ROWS};
        xQueueSend(ready_q, &it, portMAX_DELAY);
    }
    core_us[core] = busy;
}

/* The only task that talks to the screen. It must run on core 0: see lcd_send(). */
static void sender(void *arg) {
    uint16_t *prev = NULL;
    strip_t it;
    for (int n = 0;;) {
        xQueueReceive(ready_q, &it, portMAX_DELAY);
        lcd_send(it.y, ROWS, it.px);
        if (prev) xQueueSend(free_q, &prev, portMAX_DELAY);   /* the strip before this one has left the buffer by now */
        prev = it.px;
        if (++n == STRIPS) { n = 0; xSemaphoreGive(sent); }
    }
}
static void helper(void *arg) {
    for (;;) { xSemaphoreTake(go, portMAX_DELAY); draw(1); xSemaphoreGive(done); }
}

uint32_t render_init(void) {
    int at = 0;
    for (int y = 0; y < N; y++) {
        int cy = 2 * y - N + 1, x = 0;
        while ((2 * x - N + 1) * (2 * x - N + 1) + cy * cy > (N + 1) * (N + 1)) x++;
        row[y].x0 = x;
        row[y].n = N - 2 * x;
        row[y].at = at;
        at += row[y].n;
    }
    free_q = xQueueCreate(BUFS, sizeof(uint16_t *));
    ready_q = xQueueCreate(BUFS, sizeof(strip_t));
    go = xSemaphoreCreateBinary();
    done = xSemaphoreCreateBinary();
    sent = xSemaphoreCreateBinary();
    for (int i = 0; i < BUFS; i++) {
        uint16_t *b = heap_caps_aligned_calloc(64, N * ROWS, 2, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
        if (!b) fatal("no memory for strips");
        xQueueSend(free_q, &b, 0);
    }
    xTaskCreatePinnedToCore(sender, "sender", 4096, NULL, 6, NULL, 0);
    xTaskCreatePinnedToCore(helper, "draw1", 4096, NULL, 5, NULL, 1);
    return at * 2;
}

void render_frame(const frame_t *f) {
    cur = *f;
    atomic_store(&next_strip, 0);
    xSemaphoreGive(go);
    draw(0);
    if (!xSemaphoreTake(done, pdMS_TO_TICKS(1000)) || !xSemaphoreTake(sent, pdMS_TO_TICKS(1000))) fatal("frame stuck");
}
float render_core_ms(void) { return (core_us[0] + core_us[1]) / 2e3f; }

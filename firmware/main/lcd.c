/* ST77916 screen. The start-up sequence comes from the SDGOODS board support package
 * (Copyright (c) 2026 SDGOODS, Apache-2.0, https://github.com/SDGOODS/SDGOODS-ESP32S3).
 * Modified: LVGL removed, refresh timing measured, sending limited to one core. */
#include "lcd.h"
#include "board_pins.h"
#include "driver/ledc.h"
#include "driver/spi_master.h"
#include "esp_attr.h"
#include "esp_check.h"
#include "esp_heap_caps.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_panel_ops.h"
#include "esp_lcd_st77916.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "st77916_vendor_init.inc"

#define W 360
#define ROWS 12

static esp_lcd_panel_handle_t panel;
static SemaphoreHandle_t edge;
static uint32_t period;
static volatile int64_t last_edge;
static volatile uint32_t edges;

static void IRAM_ATTR on_refresh(void *arg) {
    BaseType_t wake = pdFALSE;
    last_edge = esp_timer_get_time();
    edges++;
    xSemaphoreGiveFromISR(edge, &wake);
    if (wake) portYIELD_FROM_ISR();
}

void lcd_send(int y, int rows, const uint16_t *px) {
    /* The SPI interrupt lives on core 0. If core 1 asks for the bus at the moment that interrupt finishes, the bus lock in
     * ESP-IDF 5.5.4 can miss the wake-up and wait forever. Caught on a real badge; see docs/lessons.md. */
    configASSERT(xPortGetCoreID() == 0);
    esp_lcd_panel_draw_bitmap(panel, 0, y, W, y + rows, px);
}

void lcd_backlight(int percent) {
    ledc_set_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0, 8191 * percent / 100);
    ledc_update_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0);
}

uint32_t lcd_refresh_us(void) { return period; }

void lcd_wait_refresh(void) {
    if (!period) return;
    xSemaphoreTake(edge, 0);                            /* drop an old signal, wait for the next one */
    xSemaphoreTake(edge, pdMS_TO_TICKS(40));
}

static void init_backlight(void) {
    ledc_timer_config_t t = {.duty_resolution = LEDC_TIMER_13_BIT, .freq_hz = 5000, .speed_mode = LEDC_LOW_SPEED_MODE,
                             .timer_num = LEDC_TIMER_0, .clk_cfg = LEDC_AUTO_CLK};
    ESP_ERROR_CHECK(ledc_timer_config(&t));
    ledc_channel_config_t c = {.gpio_num = BOARD_LCD_GPIO_BACKLIGHT, .speed_mode = LEDC_LOW_SPEED_MODE,
                               .channel = LEDC_CHANNEL_0, .timer_sel = LEDC_TIMER_0};
    ESP_ERROR_CHECK(ledc_channel_config(&c));
}

static esp_lcd_panel_io_handle_t init_panel(void) {
    const int pins[] = {BOARD_LCD_SPI_IO_SCK, BOARD_LCD_SPI_IO_DATA0, BOARD_LCD_SPI_IO_DATA1,
                        BOARD_LCD_SPI_IO_DATA2, BOARD_LCD_SPI_IO_DATA3, BOARD_LCD_SPI_IO_CS};
    for (int i = 0; i < 6; i++) gpio_reset_pin(pins[i]);
    spi_bus_config_t bus = {
        .sclk_io_num = BOARD_LCD_SPI_IO_SCK, .data0_io_num = BOARD_LCD_SPI_IO_DATA0, .data1_io_num = BOARD_LCD_SPI_IO_DATA1,
        .data2_io_num = BOARD_LCD_SPI_IO_DATA2, .data3_io_num = BOARD_LCD_SPI_IO_DATA3,
        .data4_io_num = -1, .data5_io_num = -1, .data6_io_num = -1, .data7_io_num = -1,
        .max_transfer_sz = W * ROWS * 2 + 16, .flags = SPICOMMON_BUSFLAG_MASTER};
    ESP_ERROR_CHECK(spi_bus_initialize(SPI2_HOST, &bus, SPI_DMA_CH_AUTO));
    esp_lcd_panel_io_spi_config_t ioc = {
        .cs_gpio_num = BOARD_LCD_SPI_IO_CS, .dc_gpio_num = -1, .spi_mode = 0, .pclk_hz = BOARD_LCD_SPI_PCLK_HZ,
        .trans_queue_depth = 4, .lcd_cmd_bits = 32, .lcd_param_bits = 8, .flags = {.quad_mode = 1}};
    esp_lcd_panel_io_handle_t io;
    ESP_ERROR_CHECK(esp_lcd_new_panel_io_spi((esp_lcd_spi_bus_handle_t)SPI2_HOST, &ioc, &io));
    st77916_vendor_config_t vendor = {
        .init_cmds = vendor_specific_init_vendor, .init_cmds_size = sizeof vendor_specific_init_vendor / sizeof vendor_specific_init_vendor[0],
        .flags = {.use_qspi_interface = 1, .init_madctl_valid = 1}, .init_madctl = BOARD_ST77916_VENDOR_MADCTL};
    esp_lcd_panel_dev_config_t dev = {
        .reset_gpio_num = BOARD_LCD_GPIO_RST, .rgb_ele_order = LCD_RGB_ELEMENT_ORDER_RGB, .bits_per_pixel = 16, .vendor_config = &vendor};
    ESP_ERROR_CHECK(esp_lcd_new_panel_st77916(io, &dev, &panel));
    ESP_ERROR_CHECK(esp_lcd_panel_reset(panel));
    ESP_ERROR_CHECK(esp_lcd_panel_init(panel));
    esp_lcd_panel_st77916_set_madctl(panel, BOARD_ST77916_VENDOR_MADCTL);
    return io;
}

/* Command 0x35 makes the panel signal every refresh. Count half a second of them. */
static void measure_refresh(esp_lcd_panel_io_handle_t io) {
    esp_lcd_panel_io_tx_param(io, 0x02 << 24 | 0x35 << 8, (uint8_t[]){0}, 1);
    gpio_config_t te = {.pin_bit_mask = 1ULL << BOARD_LCD_SPI_IO_TE, .mode = GPIO_MODE_INPUT, .pull_up_en = 1, .intr_type = GPIO_INTR_POSEDGE};
    gpio_config(&te);
    gpio_install_isr_service(0);
    gpio_isr_handler_add(BOARD_LCD_SPI_IO_TE, on_refresh, NULL);
    vTaskDelay(pdMS_TO_TICKS(40));
    uint32_t e0 = edges;
    int64_t t0 = last_edge;
    vTaskDelay(pdMS_TO_TICKS(500));
    uint32_t n = edges - e0;
    int64_t t1 = last_edge;
    if (n >= 10 && n <= 100) period = (uint32_t)((t1 - t0) / n);
    else gpio_isr_handler_remove(BOARD_LCD_SPI_IO_TE);
}

void lcd_init(void) {
    edge = xSemaphoreCreateBinary();
    gpio_config_t out = {.pin_bit_mask = 1ULL << BOARD_LCD_POW_EN_GPIO | 1ULL << BOARD_LCD_GPIO_RST, .mode = GPIO_MODE_OUTPUT};
    gpio_config(&out);
    gpio_set_level(BOARD_LCD_POW_EN_GPIO, 0);
    vTaskDelay(pdMS_TO_TICKS(10));
    gpio_set_level(BOARD_LCD_GPIO_RST, 0);
    vTaskDelay(pdMS_TO_TICKS(10));
    gpio_set_level(BOARD_LCD_GPIO_RST, 1);
    vTaskDelay(pdMS_TO_TICKS(50));
    init_backlight();
    esp_lcd_panel_io_handle_t io = init_panel();
    uint16_t *black = heap_caps_calloc(W * ROWS, 2, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
    ESP_ERROR_CHECK(black ? ESP_OK : ESP_ERR_NO_MEM);
    for (int y = 0; y < W; y += ROWS) lcd_send(y, ROWS, black);
    esp_lcd_panel_disp_on_off(panel, true);
    measure_refresh(io);
    heap_caps_free(black);
}

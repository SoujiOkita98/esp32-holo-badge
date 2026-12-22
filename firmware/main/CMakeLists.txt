idf_component_register(SRCS "main.c" "views.c" "render.c" "lcd.c" INCLUDE_DIRS "."
    REQUIRES st77916 sugarat_imu driver esp_lcd esp_timer esp_rom hal heap spi_flash)

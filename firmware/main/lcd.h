#pragma once
#include <stdint.h>

void lcd_init(void);                                    /* leaves the backlight off */
void lcd_backlight(int percent);
void lcd_send(int y, int rows, const uint16_t *px);     /* full 360-pixel rows from internal DMA memory. Core 0 only.
                                                           When it returns, the previous call's pixels have been sent */
uint32_t lcd_refresh_us(void);                          /* measured refresh period, 0 = the panel gives no sync signal */
void lcd_wait_refresh(void);

#pragma once
#include <stdint.h>
#include <stdbool.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Cardputer ADV 1.14" ST7789V2 240x135 SPI display (landscape). */
esp_err_t display_init(void);
/* Queue a partial-frame RGB565 draw (async; calls on_done from SPI done ISR). */
void display_draw(int x1, int y1, int x2, int y2, const uint16_t *data, void (*on_done)(void));
void display_backlight(uint8_t percent);

#ifdef __cplusplus
}
#endif

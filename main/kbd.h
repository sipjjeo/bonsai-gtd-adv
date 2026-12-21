#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Logical key symbols produced by the keyboard driver.
 * Printable ASCII characters are reported as their char code directly. */
enum {
    K_NONE = 0,
    K_UP = 0x100, K_DOWN, K_LEFT, K_RIGHT,
    K_ENTER, K_ESC, K_TAB, K_BS, K_DEL,
    K_F1, K_F2, K_F3, K_F4, K_F5, K_F6, K_F7, K_F8, K_F9, K_F10, K_F11, K_F12,
};

#define KMOD_SHIFT 0x01
#define KMOD_CTRL  0x02
#define KMOD_ALT   0x04
#define KMOD_OPT   0x08
#define KMOD_FN    0x10

typedef struct {
    uint16_t sym;   /* ASCII char or K_* */
    uint8_t mods;   /* modifier state at press time (new modifiers included) */
} KeyEvent;

esp_err_t kbd_init(void);
/* Poll the TCA8418 FIFO and enqueue logical key presses. Call periodically. */
void kbd_poll(void);
bool kbd_next(KeyEvent *out);
uint8_t kbd_mods(void);
void kbd_flush(void);
/* USB-serial diagnostics: dump TCA8418 registers/counters, or probe the I2C bus. */
void kbd_dump_info(void);
void kbd_i2c_scan(void);

#ifdef __cplusplus
}
#endif

#include "kbd.h"
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/i2c_master.h"
#include "esp_log.h"

static const char *TAG = "kbd";

/* Cardputer ADV keyboard: TCA8418 on I2C SDA=G8, SCL=G9, INT=G11, addr 0x34 */
#define KBD_SDA 8
#define KBD_SCL 9
#define KBD_ADDR 0x34

static i2c_master_bus_handle_t s_bus = NULL;
static i2c_master_dev_handle_t s_dev = NULL;
static bool s_ready = false;

/* Physical key map: 4 rows x 14 cols, {normal, shifted, fn-layer} */
enum {
    KEYMOD_FN = 0x100, KEYMOD_SHIFT, KEYMOD_CTRL, KEYMOD_ALT, KEYMOD_OPT, KEYMOD_NONE = 0,
};
#define KS(s) ((uint16_t)(s) | 0x200) /* special physical key marker */

static const uint16_t kmap[4][14][3] = {
    { {'`', '~', K_ESC}, {'1','!',K_F1}, {'2','@',K_F2}, {'3','#',K_F3}, {'4','$',K_F4}, {'5','%',K_F5},
      {'6','^',K_F6}, {'7','&',K_F7}, {'8','*',K_F8}, {'9','(',K_F9}, {'0',')',K_F10}, {'-','_',K_F11},
      {'=','+',K_F12}, {K_BS, K_BS, K_DEL} },
    { {K_TAB, K_TAB, K_NONE}, {'q','Q',K_NONE}, {'w','W',K_NONE}, {'e','E',K_NONE}, {'r','R',K_NONE},
      {'t','T',K_NONE}, {'y','Y',K_NONE}, {'u','U',K_NONE}, {'i','I',K_NONE}, {'o','O',K_NONE},
      {'p','P',K_NONE}, {'[','{',K_NONE}, {']','}',K_NONE}, {'\\','|',K_NONE} },
    { {KEYMOD_FN, KEYMOD_FN, KEYMOD_NONE}, {KEYMOD_SHIFT, KEYMOD_SHIFT, KEYMOD_NONE},
      {'a','A',K_NONE}, {'s','S',K_NONE}, {'d','D',K_NONE}, {'f','F',K_NONE}, {'g','G',K_NONE},
      {'h','H',K_NONE}, {'j','J',K_NONE}, {'k','K',K_NONE}, {'l','L',K_NONE}, {';',':',K_UP},
      {'\'','"',K_NONE}, {K_ENTER, K_ENTER, K_NONE} },
    { {KEYMOD_CTRL, KEYMOD_CTRL, KEYMOD_NONE}, {KEYMOD_OPT, KEYMOD_OPT, KEYMOD_NONE},
      {KEYMOD_ALT, KEYMOD_ALT, KEYMOD_NONE}, {'z','Z',K_NONE}, {'x','X',K_NONE}, {'c','C',K_NONE},
      {'v','V',K_NONE}, {'b','B',K_NONE}, {'n','N',K_NONE}, {'m','M',K_NONE}, {',','<',K_LEFT},
      {'.','>',K_DOWN}, {'/','?',K_RIGHT}, {' ',' ',K_NONE} },
};

static bool s_fn = false, s_shift = false, s_ctrl = false, s_alt = false, s_opt = false;
static bool s_pressed[4][14];

#define QLEN 32
static KeyEvent s_q[QLEN];
static int s_qh = 0, s_qt = 0;

static void q_push(KeyEvent e) {
    int n = (s_qt + 1) % QLEN;
    if (n == s_qh) return; /* drop when full */
    s_q[s_qt] = e;
    s_qt = n;
}

static void q_clear(void) { s_qh = s_qt = 0; }

bool kbd_next(KeyEvent *out) {
    if (s_qh == s_qt) return false;
    *out = s_q[s_qh];
    s_qh = (s_qh + 1) % QLEN;
    return true;
}

uint8_t kbd_mods(void) {
    return (s_shift ? KMOD_SHIFT : 0) | (s_ctrl ? KMOD_CTRL : 0) | (s_alt ? KMOD_ALT : 0) |
           (s_opt ? KMOD_OPT : 0) | (s_fn ? KMOD_FN : 0);
}

static esp_err_t reg_write(uint8_t reg, uint8_t val) {
    uint8_t b[2] = {reg, val};
    return i2c_master_transmit(s_dev, b, 2, 50);
}
static uint8_t reg_read(uint8_t reg) {
    uint8_t v = 0;
    if (i2c_master_transmit_receive(s_dev, &reg, 1, &v, 1, 50) != ESP_OK) return 0;
    return v;
}

esp_err_t kbd_init(void) {
    i2c_master_bus_config_t bus_cfg = {
        .i2c_port = I2C_NUM_0,
        .sda_io_num = KBD_SDA,
        .scl_io_num = KBD_SCL,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = true,
    };
    esp_err_t err = i2c_new_master_bus(&bus_cfg, &s_bus);
    if (err != ESP_OK) { ESP_LOGE(TAG, "i2c bus init failed: %d", err); return err; }
    i2c_device_config_t dev_cfg = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = KBD_ADDR,
        .scl_speed_hz = 100000,
    };
    err = i2c_master_bus_add_device(s_bus, &dev_cfg, &s_dev);
    if (err != ESP_OK) { ESP_LOGE(TAG, "i2c add device failed: %d", err); return err; }

    /* Same register sequence as Adafruit_TCA8418 (used by M5Cardputer ADV) */
    reg_write(0x23, 0x00); reg_write(0x24, 0x00); reg_write(0x25, 0x00); /* GPIO_DIR all input */
    reg_write(0x20, 0xFF); reg_write(0x21, 0xFF); reg_write(0x22, 0xFF); /* GPI event mode */
    reg_write(0x26, 0x00); reg_write(0x27, 0x00); reg_write(0x28, 0x00); /* falling edge */
    reg_write(0x1A, 0xFF); reg_write(0x1B, 0xFF); reg_write(0x1C, 0xFF); /* GPIO int enable */
    /* matrix(7, 8) */
    reg_write(0x1D, 0x7F); reg_write(0x1E, 0x7F);
    /* flush stale events */
    for (int i = 0; i < 20 && reg_read(0x03) & 0x0F; i++) (void)reg_read(0x04);
    (void)reg_read(0x11); (void)reg_read(0x12); (void)reg_read(0x13);
    reg_write(0x02, 0x03);
    /* enable key + GPIO interrupts (polling the FIFO still works) */
    reg_write(0x01, reg_read(0x01) | 0x03);

    uint8_t id = reg_read(0x03);
    ESP_LOGI(TAG, "TCA8418 init done, KEY_LCK_EC=0x%02x", id);
    s_ready = true;
    return ESP_OK;
}

static void handle_phys(int row, int col, bool press) {
    if (row < 0 || row > 3 || col < 0 || col > 13) return;
    if (!press) {
        if (s_pressed[row][col]) {
            s_pressed[row][col] = false;
            uint16_t k = kmap[row][col][0];
            if (k == KEYMOD_FN) s_fn = false;
            else if (k == KEYMOD_SHIFT) s_shift = false;
            else if (k == KEYMOD_CTRL) s_ctrl = false;
            else if (k == KEYMOD_ALT) s_alt = false;
            else if (k == KEYMOD_OPT) s_opt = false;
        }
        return;
    }
    if (s_pressed[row][col]) return;
    s_pressed[row][col] = true;
    uint16_t k0 = kmap[row][col][0];
    if (k0 == KEYMOD_FN) { s_fn = true; return; }
    if (k0 == KEYMOD_SHIFT) { s_shift = true; return; }
    if (k0 == KEYMOD_CTRL) { s_ctrl = true; return; }
    if (k0 == KEYMOD_ALT) { s_alt = true; return; }
    if (k0 == KEYMOD_OPT) { s_opt = true; return; }

    KeyEvent ev = {0, kbd_mods()};
    if (s_fn) {
        uint16_t k3 = kmap[row][col][2];
        if (k3 == K_NONE) return;
        ev.sym = k3;
    } else {
        uint16_t k1 = kmap[row][col][1];
        uint16_t k = (s_shift) ? k1 : k0;
        if (k == K_NONE) return;
        ev.sym = k;
    }
    q_push(ev);
}

void kbd_poll(void) {
    if (!s_ready) return;
    uint8_t cnt = reg_read(0x03) & 0x0F;
    if (cnt == 0) return;
    if (cnt == 15) cnt = 10;
    for (int i = 0; i < cnt; i++) {
        uint8_t raw = reg_read(0x04);
        if (raw == 0) break;
        bool press = (raw & 0x80) != 0;
        int num = (int)(raw & 0x7F) - 1;
        if (num < 0) continue;
        int rawRow = num / 10;
        int rawCol = num % 10;
        /* remap from TCA8418 matrix to Cardputer 4x14 layout */
        int col = rawRow * 2 + (rawCol > 3 ? 1 : 0);
        int row = (rawCol + 4) % 4;
        handle_phys(row, col, press);
    }
}

void kbd_flush(void) {
    q_clear();
    if (!s_ready) return;
    for (int i = 0; i < 20 && (reg_read(0x03) & 0x0F); i++) (void)reg_read(0x04);
}
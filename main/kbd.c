#include "kbd.h"
#include <stdio.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/i2c_master.h"
#include "driver/gpio.h"
#include "esp_log.h"

static const char *TAG = "kbd";

/* Cardputer ADV keyboard: TCA8418 on the internal I2C bus
 * SDA=G8, SCL=G9, INT=G11 (active low, open drain), 7-bit addr 0x34.
 * Shared bus with ES8311 (0x18) and BMI270 (0x68). */
#define KBD_SDA 8
#define KBD_SCL 9
#define KBD_INT_GPIO 11
#define KBD_ADDR 0x34
#define KBD_I2C_HZ 100000

/* TCA8418 registers */
#define REG_CFG        0x01
#define REG_INT_STAT   0x02
#define REG_KEY_LCK_EC 0x03
#define REG_KEY_EVENTA 0x04
#define REG_KP_GPIO1   0x1D
#define REG_KP_GPIO2   0x1E
#define REG_KP_GPIO3   0x1F

#define CFG_KE_IEN 0x01
#define INT_FLAGS  0x1F /* K_INT | GPI_INT | K_LCK_INT | OVR_FLOW_INT | CAD_INT */

#define KBD_INIT_TRIES 10
#define KBD_RETRY_DELAY_MS 30

static i2c_master_bus_handle_t s_bus = NULL;
static i2c_master_dev_handle_t s_dev = NULL;
static bool s_ready = false;
static uint32_t s_raw_events = 0;
static uint32_t s_i2c_errors = 0;
static uint8_t s_last_ec = 0;

/* Physical key map: 4 rows x 14 cols, {normal, shifted, fn-layer}.
 * Modifier keys carry a PK_* marker in the "normal" slot.
 * Fn layer follows the printed orange legends on the Cardputer ADV keycaps:
 *   Fn + `          -> Esc
 *   Fn + ;          -> Up
 *   Fn + ,          -> Left
 *   Fn + .          -> Down
 *   Fn + /          -> Right
 *   Fn + Backspace  -> Delete   (and Fn + \ as in the upstream Rust crate)
 */
enum { PK_FN = 0x300, PK_SHIFT, PK_CTRL, PK_OPT, PK_ALT };

static const uint16_t kmap[4][14][3] = {
    { {'`','~',K_ESC}, {'1','!',K_NONE}, {'2','@',K_NONE}, {'3','#',K_NONE},
      {'4','$',K_NONE}, {'5','%',K_NONE}, {'6','^',K_NONE}, {'7','&',K_NONE},
      {'8','*',K_NONE}, {'9','(',K_NONE}, {'0',')',K_NONE}, {'-','_',K_NONE},
      {'=','+',K_NONE}, {K_BS, K_BS, K_DEL} },
    { {K_TAB, K_TAB, K_NONE}, {'q','Q',K_NONE}, {'w','W',K_NONE}, {'e','E',K_NONE},
      {'r','R',K_NONE}, {'t','T',K_NONE}, {'y','Y',K_NONE}, {'u','U',K_NONE},
      {'i','I',K_NONE}, {'o','O',K_NONE}, {'p','P',K_NONE}, {'[','{',K_NONE},
      {']','}',K_NONE}, {'\\','|',K_DEL} },
    { {PK_FN, PK_FN, K_NONE}, {PK_SHIFT, PK_SHIFT, K_NONE},
      {'a','A',K_NONE}, {'s','S',K_NONE}, {'d','D',K_NONE}, {'f','F',K_NONE},
      {'g','G',K_NONE}, {'h','H',K_NONE}, {'j','J',K_NONE}, {'k','K',K_NONE},
      {'l','L',K_NONE}, {';',':',K_UP}, {'\'','"',K_NONE}, {K_ENTER, K_ENTER, K_NONE} },
    { {PK_CTRL, PK_CTRL, K_NONE}, {PK_OPT, PK_OPT, K_NONE}, {PK_ALT, PK_ALT, K_NONE},
      {'z','Z',K_NONE}, {'x','X',K_NONE}, {'c','C',K_NONE}, {'v','V',K_NONE},
      {'b','B',K_NONE}, {'n','N',K_NONE}, {'m','M',K_NONE}, {',','<',K_LEFT},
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

static esp_err_t reg_read(uint8_t reg, uint8_t *val) {
    return i2c_master_transmit_receive(s_dev, &reg, 1, val, 1, 50);
}

/* Configure the keypad controller. Same sequence that the upstream
 * cardputer-adv Rust crate uses on this board:
 *   KP_GPIO1..3 = 7 rows x 8 columns matrix (0x7F, 0xFF, 0x00)
 *   drain the FIFO, clear all interrupt flags, enable key interrupts.
 * NOTE: this controller shares the bus with the codec and IMU and can miss
 * its very first transfer right after an ESP reset, so callers must retry. */
static esp_err_t controller_setup(void) {
    /* Bring the controller to a clean, known state first.
     * TCA8418 registers survive an ESP reset (only a full power cycle resets
     * them), and its 10-entry FIFO is shared by keypad keys and "GPI events".
     * If leftover config has GPI event mode / GPIO interrupts enabled on pins
     * that are not part of the key matrix (e.g. from another driver), stray
     * edges on those pins fill the FIFO with non-key events and real key
     * presses get lost. So: disable GPI event mode + GPIO interrupts, disable
     * all CFG bits, only then configure the 7x8 key matrix. */
    static const uint8_t cleanup[][2] = {
        {0x20, 0x00}, {0x21, 0x00}, {0x22, 0x00}, /* GPI_EM1..3: no GPIO events in the FIFO */
        {0x1A, 0x00}, {0x1B, 0x00}, {0x1C, 0x00}, /* GPIO_INT_EN1..3 off */
        {0x26, 0x00}, {0x27, 0x00}, {0x28, 0x00}, /* GPIO_INT_LVL1..3 */
        {REG_CFG, 0x00},                          /* all interrupts off while configuring */
    };
    static const uint8_t matrix[][2] = {
        {REG_KP_GPIO1, 0x7F}, /* ROW0..6 = keypad, ROW7 = GPIO */
        {REG_KP_GPIO2, 0xFF}, /* COL0..7 = keypad */
        {REG_KP_GPIO3, 0x00}, /* COL8, COL9 = GPIO */
    };
    esp_err_t err;
    for (size_t i = 0; i < sizeof cleanup / sizeof cleanup[0]; i++) {
        err = reg_write(cleanup[i][0], cleanup[i][1]);
        if (err != ESP_OK) return err;
    }
    for (size_t i = 0; i < sizeof matrix / sizeof matrix[0]; i++) {
        err = reg_write(matrix[i][0], matrix[i][1]);
        if (err != ESP_OK) return err;
    }
    /* Clear any pending GPIO interrupt status, then drain whatever is left in the FIFO. */
    uint8_t dummy = 0;
    (void)reg_read(0x11, &dummy); (void)reg_read(0x12, &dummy); (void)reg_read(0x13, &dummy);
    err = reg_write(REG_INT_STAT, INT_FLAGS);
    if (err != ESP_OK) return err;
    uint8_t ec = 0;
    err = reg_read(REG_KEY_LCK_EC, &ec);
    if (err != ESP_OK) return err;
    int stale = ec & 0x0F;
    if (stale > 10) stale = 10;
    for (int i = 0; i < stale; i++) {
        uint8_t ev = 0;
        err = reg_read(REG_KEY_EVENTA, &ev);
        if (err != ESP_OK) return err;
        if (ev == 0) break;
    }
    /* Enable ONLY the key-event interrupt (KE_IEN), then clear all flags. */
    err = reg_write(REG_CFG, CFG_KE_IEN);
    if (err != ESP_OK) return err;
    return reg_write(REG_INT_STAT, INT_FLAGS);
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
    if (err != ESP_OK) { ESP_LOGE(TAG, "i2c bus init failed: %s", esp_err_to_name(err)); return err; }
    i2c_device_config_t dev_cfg = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = KBD_ADDR,
        .scl_speed_hz = KBD_I2C_HZ,
    };
    err = i2c_master_bus_add_device(s_bus, &dev_cfg, &s_dev);
    if (err != ESP_OK) { ESP_LOGE(TAG, "i2c add device failed: %s", esp_err_to_name(err)); return err; }

    /* INT line: open-drain input, just observed for diagnostics (we poll the FIFO). */
    gpio_config_t int_cfg = {
        .pin_bit_mask = 1ULL << KBD_INT_GPIO,
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    gpio_config(&int_cfg);

    err = i2c_master_probe(s_bus, KBD_ADDR, 100);
    ESP_LOGI(TAG, "probe 0x%02x: %s", KBD_ADDR, esp_err_to_name(err));

    s_ready = false;
    for (int attempt = 1; attempt <= KBD_INIT_TRIES; attempt++) {
        err = controller_setup();
        if (err == ESP_OK) {
            s_ready = true;
            break;
        }
        s_i2c_errors++;
        ESP_LOGW(TAG, "TCA8418 setup attempt %d/%d failed: %s", attempt, KBD_INIT_TRIES, esp_err_to_name(err));
        vTaskDelay(pdMS_TO_TICKS(KBD_RETRY_DELAY_MS));
    }
    if (s_ready) {
        uint8_t ec = 0, cfg = 0, kp1 = 0, kp2 = 0, kp3 = 0, st = 0;
        reg_read(REG_KEY_LCK_EC, &ec); reg_read(REG_CFG, &cfg); reg_read(REG_INT_STAT, &st);
        reg_read(REG_KP_GPIO1, &kp1); reg_read(REG_KP_GPIO2, &kp2); reg_read(REG_KP_GPIO3, &kp3);
        ESP_LOGI(TAG, "TCA8418 ready: CFG=0x%02x INT_STAT=0x%02x EC=0x%02x KP=[0x%02x 0x%02x 0x%02x] INT_pin=%d",
                 cfg, st, ec, kp1, kp2, kp3, gpio_get_level(KBD_INT_GPIO));
        return ESP_OK;
    }
    ESP_LOGE(TAG, "TCA8418 not responding (SDA=%d SCL=%d addr=0x%02x); will retry in background",
             KBD_SDA, KBD_SCL, KBD_ADDR);
    return ESP_FAIL;
}

static void handle_phys(int row, int col, bool press) {
    if (row < 0 || row > 3 || col < 0 || col > 13) return;
    if (!press) {
        if (s_pressed[row][col]) {
            s_pressed[row][col] = false;
            uint16_t k = kmap[row][col][0];
            if (k == PK_FN) s_fn = false;
            else if (k == PK_SHIFT) s_shift = false;
            else if (k == PK_CTRL) s_ctrl = false;
            else if (k == PK_ALT) s_alt = false;
            else if (k == PK_OPT) s_opt = false;
        }
        return;
    }
    if (s_pressed[row][col]) return;
    s_pressed[row][col] = true;
    uint16_t k0 = kmap[row][col][0];
    if (k0 == PK_FN) { s_fn = true; return; }
    if (k0 == PK_SHIFT) { s_shift = true; return; }
    if (k0 == PK_CTRL) { s_ctrl = true; return; }
    if (k0 == PK_ALT) { s_alt = true; return; }
    if (k0 == PK_OPT) { s_opt = true; return; }

    KeyEvent ev = {0, kbd_mods()};
    uint16_t kfn = kmap[row][col][2];
    if (s_fn && kfn != K_NONE) {
        ev.sym = kfn; /* Fn layer wins over Shift, like the printed legends */
    } else {
        uint16_t k1 = kmap[row][col][1];
        uint16_t k = s_shift ? k1 : k0;
        if (k == K_NONE) return;
        ev.sym = k;
    }
    ESP_LOGI(TAG, "press r%d c%d sym=0x%x mods=0x%x", row, col, (unsigned)ev.sym, (unsigned)ev.mods);
    q_push(ev);
}

/* Decode one TCA8418 KEY_EVENT byte:
 *   bit7: 1 = press, 0 = release
 *   bits6..0: key number 1..80 (matrix row*10 + matrix col + 1)
 * The ADV wires the TCA8418 as 7 matrix rows x 8 matrix columns into a
 * physical 4-row x 14-col keyboard: each matrix row covers two adjacent
 * physical columns (even = matrix cols 0..3, odd = matrix cols 4..7), and
 * matrix col % 4 is the physical row. */
static void handle_event(uint8_t raw) {
    bool press = (raw & 0x80) != 0;
    uint8_t num = raw & 0x7F;
    if (num < 1 || num > 80) return; /* not a keypad key (e.g. GPI event) */
    int idx = (int)num - 1;
    int mrow = idx / 10, mcol = idx % 10;
    if (mcol >= 8) return; /* matrix has only COL0..COL7 */
    int row = mcol % 4;
    int col = mrow * 2 + (mcol >= 4 ? 1 : 0);
    if (col > 13) return;
    handle_phys(row, col, press);
}

void kbd_poll(void) {
    static int retry_tick = 0;
    if (!s_ready) {
        /* Controller wasn't reachable at boot: keep trying quietly (~every 500 ms). */
        if (++retry_tick < 50) return;
        retry_tick = 0;
        if (controller_setup() == ESP_OK) {
            s_ready = true;
            ESP_LOGI(TAG, "TCA8418 recovered");
        }
        return;
    }
    uint8_t ec = 0;
    esp_err_t err = reg_read(REG_KEY_LCK_EC, &ec);
    if (err != ESP_OK) {
        s_i2c_errors++;
        if (s_i2c_errors == 1 || (s_i2c_errors % 200) == 0)
            ESP_LOGW(TAG, "I2C read failed (%lu): %s", (unsigned long)s_i2c_errors, esp_err_to_name(err));
        return;
    }
    s_last_ec = ec;
    int cnt = ec & 0x0F;
    if (cnt == 0) return;
    if (cnt > 10) cnt = 10; /* FIFO is 10 deep */
    for (int i = 0; i < cnt; i++) {
        uint8_t raw = 0;
        if (reg_read(REG_KEY_EVENTA, &raw) != ESP_OK) { s_i2c_errors++; break; }
        if (raw == 0) break;
        s_raw_events++;
        ESP_LOGD(TAG, "raw=0x%02x", raw);
        handle_event(raw);
    }
    /* Clear interrupt flags so the INT line releases (harmless while polling). */
    (void)reg_write(REG_INT_STAT, INT_FLAGS);
}

void kbd_flush(void) {
    q_clear();
    if (!s_ready || !s_dev) return;
    uint8_t ec = 0;
    if (reg_read(REG_KEY_LCK_EC, &ec) == ESP_OK) {
        int n = ec & 0x0F;
        if (n > 10) n = 10;
        for (int i = 0; i < n; i++) { uint8_t ev; if (reg_read(REG_KEY_EVENTA, &ev) != ESP_OK || ev == 0) break; }
    }
    (void)reg_write(REG_INT_STAT, INT_FLAGS);
}

/* ---------------- diagnostics (USB serial) ---------------- */
void kbd_dump_info(void) {
    ESP_LOGI(TAG, "kbdinfo: ready=%d raw_events=%lu i2c_errors=%lu last_ec=0x%02x INT_pin=%d mods=0x%02x",
             s_ready ? 1 : 0, (unsigned long)s_raw_events, (unsigned long)s_i2c_errors,
             s_last_ec, gpio_get_level(KBD_INT_GPIO), kbd_mods());
    if (!s_dev) return;
    static const uint8_t regs[] = {0x01, 0x02, 0x03, 0x1D, 0x1E, 0x1F, 0x20, 0x21, 0x22,
                                   0x23, 0x24, 0x25, 0x1A, 0x1B, 0x1C, 0x2C, 0x2D, 0x2E};
    char line[128];
    int n = snprintf(line, sizeof line, "regs:");
    for (size_t i = 0; i < sizeof regs; i++) {
        uint8_t v = 0;
        esp_err_t e = reg_read(regs[i], &v);
        if (e == ESP_OK) n += snprintf(line + n, sizeof line - n, " %02x=%02x", regs[i], v);
        else n += snprintf(line + n, sizeof line - n, " %02x=ERR(%s)", regs[i], esp_err_to_name(e));
        if (n > 100) { ESP_LOGI(TAG, "%s", line); n = snprintf(line, sizeof line, "regs:"); }
    }
    if (n > 5) ESP_LOGI(TAG, "%s", line);
}

void kbd_i2c_scan(void) {
    if (!s_bus) { ESP_LOGI(TAG, "i2cscan: bus not created"); return; }
    char line[128];
    int n = snprintf(line, sizeof line, "i2cscan:");
    int found = 0;
    for (uint16_t a = 0x08; a <= 0x77; a++) {
        if (i2c_master_probe(s_bus, a, 20) == ESP_OK) {
            found++;
            n += snprintf(line + n, sizeof line - n, " 0x%02x", a);
            if (n > 100) { ESP_LOGI(TAG, "%s", line); n = snprintf(line, sizeof line, "i2cscan:"); }
        }
    }
    if (found == 0) snprintf(line, sizeof line, "i2cscan: no devices found");
    ESP_LOGI(TAG, "%s", line);
}
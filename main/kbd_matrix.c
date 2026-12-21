#include "kbd.h"
#include <stdio.h>
#include <string.h>
#include "driver/gpio.h"
#include "esp_rom_sys.h"
#include "esp_log.h"

static const char *TAG = "kbd";

/* M5Stack Cardputer v1.0 / v1.1 keyboard: passive 4x14 key matrix scanned
 * through an IO expander-less "IO Matrix" design (same scheme as the official
 * M5Cardputer Arduino library, IOMatrixKeyboardReader):
 *   3 select outputs -> 74HC138 3-to-8 decoder: GPIO 8 (A), 9 (B), 11 (C)
 *   7 sense inputs (internal pull-up, active low): GPIO 13, 15, 3, 4, 5, 6, 7
 * The 8 decoder phases x 7 inputs cover the 4 rows x 14 columns:
 *   phase i = 0..7:  row = 3 - (i & 3),  col = 2*j + (i > 3 ? 0 : 1)
 * (Cardputer ADV instead uses an I2C TCA8418 controller, see kbd.c.)
 *
 * The logical key layout (4x14, normal / shifted / Fn layer) is identical to
 * the ADV keyboard, so the physical (row, col) -> symbol table below is the
 * same as kbd.c. The firmware's direct-key optimisations (;,./ as arrows,
 * Esc, Backspace etc.) keep working unchanged on this board. */
#define KBD_OUT_A 8
#define KBD_OUT_B 9
#define KBD_OUT_C 11
static const int s_out_pins[3] = {KBD_OUT_A, KBD_OUT_B, KBD_OUT_C};
static const int s_in_pins[7] = {13, 15, 3, 4, 5, 6, 7};

/* Settle time between driving the select lines and sampling the columns. */
#define KBD_SETTLE_US 10

#define KBD_INIT_TRIES 3
#define KBD_RETRY_DELAY_MS 30

static bool s_ready = false;
static uint32_t s_raw_events = 0;
static uint32_t s_scan_count = 0;

/* Physical key map: 4 rows x 14 cols, {normal, shifted, fn-layer}.
 * Modifier keys carry a PK_* marker in the "normal" slot. */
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
    s_raw_events++;
    ESP_LOGI(TAG, "press r%d c%d sym=0x%x mods=0x%x", row, col, (unsigned)ev.sym, (unsigned)ev.mods);
    q_push(ev);
}

static void set_select(uint8_t phase) {
    gpio_set_level(s_out_pins[0], (phase & 0x01) ? 1 : 0);
    gpio_set_level(s_out_pins[1], (phase & 0x02) ? 1 : 0);
    gpio_set_level(s_out_pins[2], (phase & 0x04) ? 1 : 0);
}

esp_err_t kbd_init(void) {
    esp_err_t err = gpio_reset_pin((gpio_num_t)KBD_OUT_A);
    if (err == ESP_OK) err = gpio_reset_pin((gpio_num_t)KBD_OUT_B);
    if (err == ESP_OK) err = gpio_reset_pin((gpio_num_t)KBD_OUT_C);
    if (err != ESP_OK) { ESP_LOGE(TAG, "reset select pins failed: %s", esp_err_to_name(err)); return err; }

    uint64_t out_mask = (1ULL << KBD_OUT_A) | (1ULL << KBD_OUT_B) | (1ULL << KBD_OUT_C);
    gpio_config_t out_cfg = {
        .pin_bit_mask = out_mask,
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    err = gpio_config(&out_cfg);
    if (err != ESP_OK) { ESP_LOGE(TAG, "select config failed: %s", esp_err_to_name(err)); return err; }
    set_select(0);

    uint64_t in_mask = 0;
    for (int j = 0; j < 7; j++) {
        gpio_reset_pin((gpio_num_t)s_in_pins[j]);
        in_mask |= (1ULL << s_in_pins[j]);
    }
    gpio_config_t in_cfg = {
        .pin_bit_mask = in_mask,
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    err = gpio_config(&in_cfg);
    if (err != ESP_OK) { ESP_LOGE(TAG, "sense config failed: %s", esp_err_to_name(err)); return err; }
    esp_rom_delay_us(100);

    memset(s_pressed, 0, sizeof s_pressed);
    s_fn = s_shift = s_ctrl = s_alt = s_opt = false;
    q_clear();
    s_ready = true;
    ESP_LOGI(TAG, "Cardputer v1.1 IO-matrix keyboard ready (OUT=8/9/11 IN=13/15/3/4/5/6/7)");
    return ESP_OK;
}

void kbd_poll(void) {
    if (!s_ready) return;
    static bool now[4][14];
    memset(now, 0, sizeof now);

    for (uint8_t phase = 0; phase < 8; phase++) {
        set_select(phase);
        esp_rom_delay_us(KBD_SETTLE_US);
        int row = 3 - (int)(phase & 3);
        for (int j = 0; j < 7; j++) {
            if (gpio_get_level((gpio_num_t)s_in_pins[j]) == 0) {
                int col = 2 * j + ((phase > 3) ? 0 : 1);
                now[row][col] = true;
            }
        }
    }
    set_select(0);
    s_scan_count++;

    /* Emit release events first so modifier state is updated correctly. */
    for (int r = 0; r < 4; r++)
        for (int c = 0; c < 14; c++)
            if (s_pressed[r][c] && !now[r][c]) handle_phys(r, c, false);
    for (int r = 0; r < 4; r++)
        for (int c = 0; c < 14; c++)
            if (!s_pressed[r][c] && now[r][c]) handle_phys(r, c, true);
}

void kbd_flush(void) {
    q_clear();
}

/* ---------------- diagnostics (USB serial) ---------------- */
void kbd_dump_info(void) {
    int held = 0;
    for (int r = 0; r < 4; r++)
        for (int c = 0; c < 14; c++)
            if (s_pressed[r][c]) held++;
    ESP_LOGI(TAG, "kbdinfo(v1.1 IO-matrix): ready=%d scans=%lu presses=%lu held=%d mods=0x%02x",
             s_ready ? 1 : 0, (unsigned long)s_scan_count, (unsigned long)s_raw_events, held, kbd_mods());
}

void kbd_i2c_scan(void) {
    ESP_LOGI(TAG, "i2cscan: Cardputer v1.1 has an IO-matrix keyboard (no I2C controller to probe)");
}
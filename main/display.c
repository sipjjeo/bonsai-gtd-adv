#include "display.h"
#include "esp_log.h"
#include "driver/spi_master.h"
#include "driver/ledc.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_io_spi.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "display";

/* Cardputer ADV LCD wiring (from M5GFX board init for Cardputer/ADV) */
#define PIN_LCD_MOSI 35
#define PIN_LCD_SCLK 36
#define PIN_LCD_CS   37
#define PIN_LCD_DC   34
#define PIN_LCD_RST  33
#define PIN_LCD_BL   38

/* Panel geometry (M5GFX Panel_ST7789 config: 135x240 visible in 240x320 RAM,
 * offset_x=52 offset_y=40, rotation=1 -> colstart=40, rowstart=53, MADCTL 0x6C) */
#define PANEL_COL_OFF 40
#define PANEL_ROW_OFF 53

static esp_lcd_panel_io_handle_t s_io = NULL;
static volatile void (*s_done_cb)(void) = NULL;

static void lcd_cmd(uint8_t cmd, const uint8_t *data, size_t len) {
    esp_lcd_panel_io_tx_param(s_io, cmd, data, len);
}

static bool color_done_cb(esp_lcd_panel_io_handle_t io, esp_lcd_panel_io_event_data_t *edata, void *user_ctx) {
    (void)io; (void)edata; (void)user_ctx;
    void (*cb)(void) = (void (*)(void))s_done_cb;
    if (cb) cb();
    return false;
}

/* M5GFX drives this panel's backlight at 256 Hz: the LED driver/boost on
 * DISP_BL (G38) cannot follow fast PWM (a 5 kHz signal left the backlight
 * dark).  256 Hz x 10-bit needs a divider of 80MHz/(256*1024)=305, which
 * LEDC can produce (8-bit would need 1220 > 1023). */
#define BL_DUTY_MAX 1023u

void display_backlight(uint8_t percent) {
    if (percent > 100) percent = 100;
    /* 100% = constant on: the 256 Hz LED driver ripple is what made the panel
     * look like it was flickering at partial duty, so full duty is the steady state. */
    uint32_t duty = (percent >= 100) ? BL_DUTY_MAX : (BL_DUTY_MAX * percent) / 100u;
    if (duty < 32 && percent > 0) duty = 32;
    ledc_set_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0, duty);
    ledc_update_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0);
}

esp_err_t display_init(void) {
    /* Backlight PWM on G38 (also RGB LED power enable) */
    ledc_timer_config_t tcfg = {
        .speed_mode = LEDC_LOW_SPEED_MODE,
        .duty_resolution = LEDC_TIMER_10_BIT,
        .timer_num = LEDC_TIMER_0,
        .freq_hz = 256,
        .clk_cfg = LEDC_APB_CLK,
    };
    ledc_timer_config(&tcfg);
    ledc_channel_config_t ccfg = {
        .gpio_num = PIN_LCD_BL,
        .speed_mode = LEDC_LOW_SPEED_MODE,
        .channel = LEDC_CHANNEL_0,
        .timer_sel = LEDC_TIMER_0,
        .duty = 0,
        .hpoint = 0,
        .intr_type = LEDC_INTR_DISABLE,
    };
    ledc_channel_config(&ccfg);
    display_backlight(0); /* keep the panel dark until the first clean frame */

    /* Reset pulse */
    gpio_config_t rst_cfg = {
        .pin_bit_mask = 1ULL << PIN_LCD_RST,
        .mode = GPIO_MODE_OUTPUT,
    };
    gpio_config(&rst_cfg);
    gpio_set_level(PIN_LCD_RST, 1);
    vTaskDelay(pdMS_TO_TICKS(10));
    gpio_set_level(PIN_LCD_RST, 0);
    vTaskDelay(pdMS_TO_TICKS(20));
    gpio_set_level(PIN_LCD_RST, 1);
    vTaskDelay(pdMS_TO_TICKS(120));

    spi_bus_config_t bus = {
        .mosi_io_num = PIN_LCD_MOSI,
        .miso_io_num = -1,
        .sclk_io_num = PIN_LCD_SCLK,
        .quadwp_io_num = -1,
        .quadhd_io_num = -1,
        .max_transfer_sz = 240 * 32 * 2,
    };
    ESP_ERROR_CHECK(spi_bus_initialize(SPI3_HOST, &bus, SPI_DMA_CH_AUTO));

    esp_lcd_panel_io_spi_config_t io_cfg = {
        .cs_gpio_num = PIN_LCD_CS,
        .dc_gpio_num = PIN_LCD_DC,
        .spi_mode = 0,
        .pclk_hz = 40 * 1000 * 1000,
        .trans_queue_depth = 6,
        .on_color_trans_done = color_done_cb,
        .user_ctx = NULL,
        .lcd_cmd_bits = 8,
        .lcd_param_bits = 8,
    };
    ESP_ERROR_CHECK(esp_lcd_new_panel_io_spi((esp_lcd_spi_bus_handle_t)SPI3_HOST, &io_cfg, &s_io));

    /* Init sequence from M5GFX Panel_ST7789 */
    lcd_cmd(0x01, NULL, 0); /* SWRESET */
    vTaskDelay(pdMS_TO_TICKS(150));
    lcd_cmd(0x11, NULL, 0); /* SLPOUT */
    vTaskDelay(pdMS_TO_TICKS(120));

    const uint8_t porctrl[] = {0x0c, 0x0c, 0x00, 0x33, 0x33};
    lcd_cmd(0xB2, porctrl, sizeof porctrl);
    const uint8_t gctrl[] = {0x35};
    lcd_cmd(0xB7, gctrl, 1);
    const uint8_t vcoms[] = {0x28};
    lcd_cmd(0xBB, vcoms, 1);
    const uint8_t lcmctrl[] = {0x0C};
    lcd_cmd(0xC0, lcmctrl, 1);
    const uint8_t vdv[] = {0x01, 0xFF};
    lcd_cmd(0xC2, vdv, 2);
    const uint8_t vrhs[] = {0x10};
    lcd_cmd(0xC3, vrhs, 1);
    const uint8_t vdvs[] = {0x20};
    lcd_cmd(0xC4, vdvs, 1);
    const uint8_t fr[] = {0x0F};
    lcd_cmd(0xC6, fr, 1);
    const uint8_t pwctrl[] = {0xA4, 0xA1};
    lcd_cmd(0xD0, pwctrl, 2);
    /* RAMCTRL: little-endian pixel data (0xC8) so LVGL RGB565 buffers go out as-is */
    const uint8_t ramctrl[] = {0x00, 0xC8};
    lcd_cmd(0xB0, ramctrl, 2);
    const uint8_t pvga[] = {0xd0, 0x00, 0x02, 0x07, 0x0a, 0x28, 0x32, 0x44, 0x42, 0x06, 0x0e, 0x12, 0x14, 0x17};
    lcd_cmd(0xE0, pvga, sizeof pvga);
    const uint8_t nvga[] = {0xd0, 0x00, 0x02, 0x07, 0x0a, 0x28, 0x31, 0x54, 0x47, 0x0e, 0x1c, 0x17, 0x1b, 0x1e};
    lcd_cmd(0xE1, nvga, sizeof nvga);

    const uint8_t colmod[] = {0x55}; /* RGB565 */
    lcd_cmd(0x3A, colmod, 1);
    const uint8_t madctl[] = {0x6C}; /* MV|MX|MH|BGR (M5GFX rotation 1) */
    lcd_cmd(0x36, madctl, 1);
    lcd_cmd(0x21, NULL, 0); /* INVON (panel invert=true in M5GFX) */
    lcd_cmd(0x13, NULL, 0); /* NORON */
    vTaskDelay(pdMS_TO_TICKS(20));
    lcd_cmd(0x29, NULL, 0); /* DISPON */
    /* clear GRAM to black so no power-on noise is ever shown, then light it up
     * at 100% (constant DC, zero PWM ripple) */
    {
        static const uint16_t black_line[240] = {0};
        uint16_t xs = PANEL_COL_OFF, xe = PANEL_COL_OFF + 239;
        uint16_t ys = PANEL_ROW_OFF, ye = PANEL_ROW_OFF + 134;
        uint8_t ca[4] = {(uint8_t)(xs >> 8), (uint8_t)xs, (uint8_t)(xe >> 8), (uint8_t)xe};
        uint8_t ra[4] = {(uint8_t)(ys >> 8), (uint8_t)ys, (uint8_t)(ye >> 8), (uint8_t)ye};
        s_done_cb = NULL;
        esp_lcd_panel_io_tx_param(s_io, 0x2A, ca, 4);
        esp_lcd_panel_io_tx_param(s_io, 0x2B, ra, 4);
        esp_lcd_panel_io_tx_color(s_io, 0x2C, black_line, sizeof black_line);
        for (int r = 1; r < 135; r++)
            esp_lcd_panel_io_tx_color(s_io, -1, black_line, sizeof black_line);
        vTaskDelay(pdMS_TO_TICKS(40));
    }
    display_backlight(100);
    ESP_LOGI(TAG, "ST7789V2 240x135 initialized");
    return ESP_OK;
}

void display_draw(int x1, int y1, int x2, int y2, const uint16_t *data, void (*on_done)(void)) {
    if (!s_io) return;
    if (x1 < 0) x1 = 0;
    if (y1 < 0) y1 = 0;
    if (x2 > 240) x2 = 240;
    if (y2 > 135) y2 = 135;
    if (x2 <= x1 || y2 <= y1) { if (on_done) on_done(); return; }

    uint16_t xs = (uint16_t)(PANEL_COL_OFF + x1);
    uint16_t xe = (uint16_t)(PANEL_COL_OFF + x2 - 1);
    uint16_t ys = (uint16_t)(PANEL_ROW_OFF + y1);
    uint16_t ye = (uint16_t)(PANEL_ROW_OFF + y2 - 1);
    uint8_t ca[4] = {(uint8_t)(xs >> 8), (uint8_t)xs, (uint8_t)(xe >> 8), (uint8_t)xe};
    uint8_t ra[4] = {(uint8_t)(ys >> 8), (uint8_t)ys, (uint8_t)(ye >> 8), (uint8_t)ye};
    s_done_cb = on_done;
    /* tx_param is queued; clear callback only when not used */
    esp_lcd_panel_io_tx_param(s_io, 0x2A, ca, 4);
    esp_lcd_panel_io_tx_param(s_io, 0x2B, ra, 4);
    size_t len = (size_t)(x2 - x1) * (size_t)(y2 - y1) * 2u;
    esp_lcd_panel_io_tx_color(s_io, 0x2C, data, len);
}
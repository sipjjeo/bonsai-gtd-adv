#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "esp_err.h"
#include "nvs_flash.h"
#include "esp_vfs_fat.h"
#include "wear_levelling.h"

extern void app_init(void);
extern void app_loop_once(void);

static const char *TAG = "main";

static void mount_storage(void) {
    const esp_vfs_fat_mount_config_t cfg = {
        .format_if_mount_failed = true,
        .max_files = 6,
        .allocation_unit_size = 4096,
        .disk_status_check_enable = false,
        .use_one_fat = false,
    };
    wl_handle_t wl = WL_INVALID_HANDLE;
    esp_err_t err = esp_vfs_fat_spiflash_mount_rw_wl("/data", "storage", &cfg, &wl);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "storage mount failed: %s", esp_err_to_name(err));
    } else {
        ESP_LOGI(TAG, "storage mounted at /data");
    }
}

extern "C" void app_main(void) {
    mount_storage();
    app_init();
    while (1) {
        app_loop_once();
    }
}
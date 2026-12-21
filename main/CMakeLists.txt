idf_component_register(
    SRCS "main.cpp"
         "app.cpp"
         "display.c"
         "kbd.c"
         "store.cpp"
         "json.cpp"
         "util.cpp"
         "theme.cpp"
         "dict.cpp"
         "ai.cpp"
         "kb.cpp"
         "kb_http.cpp"
         "fonts/font_cn_10.c"
         "fonts/font_cn_11.c"
         "fonts/font_cn_12.c"
         "fonts/font_cn_14.c"
    INCLUDE_DIRS "."
    REQUIRES lvgl__lvgl
             esp_driver_spi esp_driver_ledc esp_driver_gpio esp_driver_i2c
             esp_lcd esp_timer esp_adc
             esp_wifi esp_netif esp_event esp_http_client esp-tls mbedtls
             nvs_flash fatfs wear_levelling esp_http_server
)
target_add_binary_data(${COMPONENT_LIB} "assets/pinyin.bin" BINARY)
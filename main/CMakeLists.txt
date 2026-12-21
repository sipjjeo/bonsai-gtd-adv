# Board variant selector (pass -DKB_BOARD=v11 to idf.py for M5Stack Cardputer v1.0/v1.1):
#   adv (default) -> Cardputer ADV, TCA8418 I2C keyboard (kbd.c)
#   v11           -> original Cardputer v1.0/v1.1, 3x7 IO-matrix keyboard (kbd_matrix.c)
set(KB_BOARD "adv" CACHE STRING "Target board: adv (Cardputer ADV) or v11 (Cardputer v1.0/v1.1)")
if(KB_BOARD STREQUAL "v11")
    set(KBD_SRC "kbd_matrix.c")
else()
    set(KBD_SRC "kbd.c")
endif()
message(STATUS "Bonsai GTD board variant: ${KB_BOARD} (keyboard source: ${KBD_SRC})")

idf_component_register(
    SRCS "main.cpp"
         "app.cpp"
         "display.c"
         ${KBD_SRC}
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
if(KB_BOARD STREQUAL "v11")
    target_compile_definitions(${COMPONENT_LIB} PRIVATE KB_BOARD_V11=1)
endif()
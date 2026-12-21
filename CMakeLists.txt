cmake_minimum_required(VERSION 3.16)

# Use a hand-written lv_conf.h instead of LVGL's Kconfig defaults (keeps flash/RAM small).
add_compile_definitions(LV_CONF_PATH="${CMAKE_CURRENT_LIST_DIR}/main/lv_conf.h")

include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(bonsaigt_adv)
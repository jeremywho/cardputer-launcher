idf_component_register(
    SRCS "gpschat_main.cpp" "gps.cpp" "sx1262.c"
    INCLUDE_DIRS "."
    REQUIRES M5Cardputer M5GFX M5Unified board_cardputer_adv nvs_flash app_update esp_partition esp_driver_uart esp_driver_gpio esp_driver_i2c
)
# Status lines are intentionally truncated to the screen width.
target_compile_options(${COMPONENT_LIB} PRIVATE -Wno-format-truncation)

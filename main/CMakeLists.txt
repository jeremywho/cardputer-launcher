idf_component_register(
    SRCS "launcher_main.cpp"
    INCLUDE_DIRS "."
    REQUIRES M5Cardputer M5GFX M5Unified board_cardputer_adv app_update spi_flash nvs_flash
)

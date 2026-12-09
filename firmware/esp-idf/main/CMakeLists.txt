idf_component_register(SRCS "watch_app.c" "watch_board.c" "watch_ble.c" "EPD_1in69e.c"
    INCLUDE_DIRS "." REQUIRES watch_core bt nvs_flash esp_driver_gpio esp_driver_i2c esp_timer esp_system)
target_compile_features(${COMPONENT_LIB} PRIVATE c_std_17)

#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"
esp_err_t watch_board_init(void);
bool watch_board_epaper_power(bool enabled);
bool watch_board_rtc_read(uint32_t *epoch);
bool watch_board_rtc_write(uint32_t epoch);
bool watch_board_key_down(void);
uint32_t watch_millis(void);
void watch_delay_ms(uint32_t ms);
void watch_spi_write(uint8_t byte);
uint8_t watch_spi_read(void);

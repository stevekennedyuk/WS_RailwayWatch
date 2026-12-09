#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "driver/gpio.h"
#include "watch_board.h"
#include "esp_rom_sys.h"
typedef uint8_t UBYTE;
typedef uint16_t UWORD;
typedef uint32_t UDOUBLE;
#define EPD_SCLK_PIN 11
#define EPD_MOSI_PIN 12
#define EPD_CS0_PIN 9
#define EPD_CS1_PIN 10
#define EPD_DC_PIN 8
#define EPD_RST_PIN 7
#define EPD_BUSY_PIN 6
#define EPD_MS_PIN 13
#define DEV_Digital_Write gpio_set_level
#define DEV_Digital_Read gpio_get_level
#define DEV_Delay_ms watch_delay_ms
#define DEV_EpaperPower watch_board_epaper_power
#define DEV_SPI_SendData watch_spi_write
#define DEV_SPI_ReadData watch_spi_read

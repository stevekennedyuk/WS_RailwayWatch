#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
typedef struct {uint8_t size;uint8_t data[20];} watch_packet_t;
esp_err_t watch_ble_start(QueueHandle_t commands);
void watch_ble_update_status(const uint8_t status[20]);
bool watch_ble_connected(void);
bool watch_ble_pairing_open(void);
void watch_ble_open_pairing(void);
uint32_t watch_ble_pairing_code(void);
bool watch_ble_take_overflow(void);

// Benewake TF-Luna ToF LiDAR over UART.
// Own driver: the protocol is a fixed 9-byte frame
// (0x59 0x59 DistL DistH AmpL AmpH TempL TempH Checksum), so no library is needed.
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "driver/gpio.h"
#include "driver/uart.h"
#include "esp_err.h"

typedef struct {
    uart_port_t uart;
    gpio_num_t tx_pin;  // ESP32 TX -> TF-Luna RXD
    gpio_num_t rx_pin;  // ESP32 RX <- TF-Luna TXD
    int baud;
} tfluna_config_t;

typedef struct {
    uint16_t distance_cm;
    uint16_t amplitude;  // signal strength; < 100 or 65535 means unreliable
    float temperature_c;
    bool reliable;
    int64_t timestamp_us;
} tfluna_reading_t;

esp_err_t tfluna_init(const tfluna_config_t *config);

// Returns the most recent valid frame. ESP_ERR_TIMEOUT if none arrived recently.
esp_err_t tfluna_read(tfluna_reading_t *out);

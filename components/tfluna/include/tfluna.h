// Benewake TF-Luna ToF LiDAR over UART.
// Own driver: the protocol is a fixed 9-byte frame
// (0x59 0x59 DistL DistH AmpL AmpH TempL TempH Checksum), so no library is needed.
//
// The sensor streams frames on its own (100 Hz by default). A background task parses them and
// keeps the latest one; tfluna_read() returns it without blocking.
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
    uint16_t amplitude;  // signal strength
    float temperature_c;
    bool reliable;       // false when the amplitude is < 100 or saturated (65535)
    int64_t timestamp_us;
} tfluna_reading_t;

typedef struct {
    uint32_t frames;           // valid frames received
    uint32_t checksum_errors;  // frames dropped because the checksum did not match
} tfluna_stats_t;

// Sets up the UART and starts the reader task. Returns ESP_OK even if no sensor answers yet
// (that is only logged), so a sensor that is plugged in late still works.
esp_err_t tfluna_init(const tfluna_config_t *config);

// Latest frame. ESP_ERR_TIMEOUT if no frame arrived in the last 200 ms,
// ESP_ERR_INVALID_STATE if tfluna_init() has not succeeded.
esp_err_t tfluna_read(tfluna_reading_t *out);

void tfluna_get_stats(tfluna_stats_t *out);

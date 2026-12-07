#include "tfluna.h"

#include "esp_check.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "tfluna";

#define FRAME_LEN         9
#define FRAME_HEADER      0x59
#define RX_BUFFER_SIZE    256
#define STALE_AFTER_US    (200 * 1000)
#define MIN_AMPLITUDE     100
#define SATURATED_AMP     65535

static uart_port_t s_uart;
static bool s_running;

static portMUX_TYPE s_lock = portMUX_INITIALIZER_UNLOCKED;
static tfluna_reading_t s_latest;  // guarded by s_lock
static bool s_has_reading;         // guarded by s_lock
static tfluna_stats_t s_stats;     // guarded by s_lock

// Frame parser state (reader task only).
static uint8_t s_frame[FRAME_LEN];
static int s_frame_len;

static void handle_frame(const uint8_t *f)
{
    uint8_t sum = 0;
    for (int i = 0; i < FRAME_LEN - 1; i++) {
        sum += f[i];
    }
    if (sum != f[FRAME_LEN - 1]) {
        taskENTER_CRITICAL(&s_lock);
        s_stats.checksum_errors++;
        taskEXIT_CRITICAL(&s_lock);
        return;
    }

    tfluna_reading_t r = {
        .distance_cm = (uint16_t)(f[2] | (f[3] << 8)),
        .amplitude = (uint16_t)(f[4] | (f[5] << 8)),
        .temperature_c = (uint16_t)(f[6] | (f[7] << 8)) / 8.0f - 256.0f,
        .timestamp_us = esp_timer_get_time(),
    };
    r.reliable = r.amplitude >= MIN_AMPLITUDE && r.amplitude != SATURATED_AMP;

    taskENTER_CRITICAL(&s_lock);
    s_latest = r;
    s_has_reading = true;
    s_stats.frames++;
    taskEXIT_CRITICAL(&s_lock);
}

static void parse_byte(uint8_t b)
{
    // Resynchronise on the two header bytes; anything else before them is dropped.
    if (s_frame_len < 2 && b != FRAME_HEADER) {
        s_frame_len = 0;
        return;
    }
    s_frame[s_frame_len++] = b;
    if (s_frame_len == FRAME_LEN) {
        handle_frame(s_frame);
        s_frame_len = 0;
    }
}

static void reader_task(void *arg)
{
    (void)arg;
    uint8_t buf[64];
    while (true) {
        const int n = uart_read_bytes(s_uart, buf, sizeof(buf), pdMS_TO_TICKS(20));
        for (int i = 0; i < n; i++) {
            parse_byte(buf[i]);
        }
    }
}

esp_err_t tfluna_init(const tfluna_config_t *config)
{
    if (s_running) {
        return ESP_ERR_INVALID_STATE;
    }

    const uart_config_t uart_config = {
        .baud_rate = config->baud,
        .data_bits = UART_DATA_8_BITS,
        .parity = UART_PARITY_DISABLE,
        .stop_bits = UART_STOP_BITS_1,
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
        .source_clk = UART_SCLK_DEFAULT,
    };

    s_uart = config->uart;
    ESP_RETURN_ON_ERROR(uart_param_config(s_uart, &uart_config), TAG, "uart_param_config");
    ESP_RETURN_ON_ERROR(uart_set_pin(s_uart, config->tx_pin, config->rx_pin,
                                         UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE),
                            TAG, "uart_set_pin");
    ESP_RETURN_ON_ERROR(uart_driver_install(s_uart, RX_BUFFER_SIZE, 0, 0, NULL, 0),
                            TAG, "uart_driver_install");

    if (xTaskCreate(reader_task, "tfluna", 3072, NULL, 6, NULL) != pdPASS) {
        uart_driver_delete(s_uart);
        return ESP_ERR_NO_MEM;
    }
    s_running = true;

    // Give the sensor a moment, then report whether it is talking.
    vTaskDelay(pdMS_TO_TICKS(150));
    tfluna_stats_t stats;
    tfluna_get_stats(&stats);
    if (stats.frames == 0) {
        ESP_LOGW(TAG, "no frames yet (%lu checksum errors): check power, TX/RX wiring and baud rate",
                 (unsigned long)stats.checksum_errors);
    } else {
        ESP_LOGI(TAG, "receiving frames");
    }
    return ESP_OK;
}

esp_err_t tfluna_read(tfluna_reading_t *out)
{
    if (!s_running) {
        return ESP_ERR_INVALID_STATE;
    }

    taskENTER_CRITICAL(&s_lock);
    const bool has = s_has_reading;
    *out = s_latest;
    taskEXIT_CRITICAL(&s_lock);

    if (!has || esp_timer_get_time() - out->timestamp_us > STALE_AFTER_US) {
        return ESP_ERR_TIMEOUT;
    }
    return ESP_OK;
}

void tfluna_get_stats(tfluna_stats_t *out)
{
    taskENTER_CRITICAL(&s_lock);
    *out = s_stats;
    taskEXIT_CRITICAL(&s_lock);
}

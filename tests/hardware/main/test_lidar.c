/*
 * test_lidar.c — implémentation du test lidar TF-Luna (voir test_lidar.h).
 *
 * Le TF-Luna envoie en continu des trames de 9 octets à 115200 bauds :
 *   [0] 0x59  [1] 0x59             en-tête
 *   [2] Dist_L  [3] Dist_H         distance en cm
 *   [4] Amp_L   [5] Amp_H          force du signal
 *   [6] Temp_L  [7] Temp_H         température puce : valeur / 8 - 256 (°C)
 *   [8] Checksum                   octet bas de la somme des octets 0 à 7
 * Mesure non fiable si Amp < 100 (signal trop faible) ou Amp = 65535
 * (surexposition, ex. plein soleil ou cible très réfléchissante).
 *
 * Point d'entrée : test_lidar_run() (ne rend pas la main).
 */

#include "test_lidar.h"

#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>
#include <inttypes.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/uart.h"
#include "driver/gpio.h"
#include "esp_timer.h"
#include "esp_log.h"

/* ---------- Paramètres ---------- */

#define LIDAR_UART          UART_NUM_1
#define LIDAR_TX_GPIO       GPIO_NUM_43     /* D6 -> RXD du TF-Luna */
#define LIDAR_RX_GPIO       GPIO_NUM_44     /* D7 <- TXD du TF-Luna */
#define LIDAR_BAUD          115200
#define RX_BUF_SIZE         1024

#define LED_GPIO            GPIO_NUM_21     /* LED utilisateur, active à 0 */

#define FRAME_LEN           9
#define FRAME_HEADER        0x59
#define MIN_STRENGTH        100
#define STRENGTH_SATURATED  0xFFFF

#define LOG_PERIOD_MS       200     /* fréquence d'affichage (pas de mesure) */
#define NO_DATA_TIMEOUT_MS  500     /* au-delà : « aucune trame » */
#define ALERT_DISTANCE_CM   50

static const char *TAG = "test_lidar";

typedef struct {
    uint16_t dist_cm;
    uint16_t strength;
    float    temp_c;
    bool     reliable;
} lidar_frame_t;

/* ---------- Driver lidar ---------- */

static void lidar_uart_init(void)
{
    uart_config_t cfg = {
        .baud_rate  = LIDAR_BAUD,
        .data_bits  = UART_DATA_8_BITS,
        .parity     = UART_PARITY_DISABLE,
        .stop_bits  = UART_STOP_BITS_1,
        .flow_ctrl  = UART_HW_FLOWCTRL_DISABLE,
        .source_clk = UART_SCLK_DEFAULT,
    };
    ESP_ERROR_CHECK(uart_driver_install(LIDAR_UART, RX_BUF_SIZE, 0, 0, NULL, 0));
    ESP_ERROR_CHECK(uart_param_config(LIDAR_UART, &cfg));
    ESP_ERROR_CHECK(uart_set_pin(LIDAR_UART, LIDAR_TX_GPIO, LIDAR_RX_GPIO,
                                 UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE));
}

/*
 * Machine à états : reçoit le flux octet par octet, se resynchronise sur
 * l'en-tête 0x59 0x59 et vérifie le checksum.
 * Renvoie true quand une trame complète et valide est dans *out.
 */
static bool lidar_parse_byte(uint8_t b, lidar_frame_t *out, uint32_t *checksum_errors)
{
    static uint8_t buf[FRAME_LEN];
    static int idx = 0;

    if (idx < 2) {                      /* recherche de l'en-tête */
        if (b == FRAME_HEADER) {
            buf[idx++] = b;
        } else {
            idx = 0;
        }
        return false;
    }

    buf[idx++] = b;
    if (idx < FRAME_LEN) {
        return false;
    }
    idx = 0;

    uint8_t sum = 0;
    for (int i = 0; i < FRAME_LEN - 1; i++) {
        sum += buf[i];
    }
    if (sum != buf[FRAME_LEN - 1]) {
        (*checksum_errors)++;
        return false;
    }

    out->dist_cm  = (uint16_t)(buf[2] | (buf[3] << 8));
    out->strength = (uint16_t)(buf[4] | (buf[5] << 8));
    out->temp_c   = (float)(uint16_t)(buf[6] | (buf[7] << 8)) / 8.0f - 256.0f;
    out->reliable = out->strength >= MIN_STRENGTH &&
                    out->strength != STRENGTH_SATURATED;
    return true;
}

/* ---------- Test ---------- */

static void led_init(void)
{
    gpio_config_t io_conf = {
        .pin_bit_mask = 1ULL << LED_GPIO,
        .mode         = GPIO_MODE_OUTPUT,
        .pull_up_en   = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type    = GPIO_INTR_DISABLE,
    };
    ESP_ERROR_CHECK(gpio_config(&io_conf));
    gpio_set_level(LED_GPIO, 1);
}

static void led_set(bool on)
{
    gpio_set_level(LED_GPIO, on ? 0 : 1);
}

void test_lidar_run(void)
{
    led_init();
    lidar_uart_init();
    ESP_LOGI(TAG, "UART%d : TX=GPIO%d, RX=GPIO%d, %d bauds",
             LIDAR_UART, LIDAR_TX_GPIO, LIDAR_RX_GPIO, LIDAR_BAUD);

    uint8_t rx[128];
    lidar_frame_t frame;
    lidar_frame_t last = {0};
    bool have_frame = false;
    uint32_t frames_in_period = 0;
    uint32_t checksum_errors = 0;
    int64_t last_frame_us = 0;
    int64_t last_log_us = esp_timer_get_time();

    while (1) {
        int n = uart_read_bytes(LIDAR_UART, rx, sizeof(rx), pdMS_TO_TICKS(20));

        for (int i = 0; i < n; i++) {
            if (lidar_parse_byte(rx[i], &frame, &checksum_errors)) {
                last = frame;
                have_frame = true;
                frames_in_period++;
                last_frame_us = esp_timer_get_time();
                led_set(frame.reliable && frame.dist_cm < ALERT_DISTANCE_CM);
            }
        }

        int64_t now = esp_timer_get_time();
        if (now - last_log_us < (int64_t)LOG_PERIOD_MS * 1000) {
            continue;
        }
        float fps = frames_in_period * 1e6f / (float)(now - last_log_us);
        frames_in_period = 0;
        last_log_us = now;

        if (!have_frame || now - last_frame_us > (int64_t)NO_DATA_TIMEOUT_MS * 1000) {
            led_set(false);
            ESP_LOGW(TAG, "Aucune trame (TX/RX inversés ? alim 5 V ? broche 5 flottante ?)");
        } else if (last.reliable) {
            ESP_LOGI(TAG, "Distance : %4u cm | signal %5u | %5.1f °C | %3.0f trames/s | CRC KO %" PRIu32,
                     last.dist_cm, last.strength, last.temp_c, fps, checksum_errors);
        } else {
            ESP_LOGW(TAG, "Mesure non fiable : signal %u (%s) | %3.0f trames/s",
                     last.strength,
                     last.strength == STRENGTH_SATURATED ? "surexposition" : "trop faible",
                     fps);
        }
    }
}

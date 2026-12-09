/*
 * test_sonar.c — implémentation du test sonar JSN-SR04T (voir test_sonar.h).
 *
 * Mesure la distance toutes les 100 ms, filtre avec une médiane glissante
 * sur 3 mesures, affiche le résultat dans le moniteur série et allume la
 * LED utilisateur (GPIO21, active à l'état bas) sous ALERT_DISTANCE_CM.
 *
 * Câblage :
 *   Capteur alimenté en 3V3 :  5V -> 3V3, Echo -> D1 directement
 *   Capteur alimenté en 5 V :  5V -> 5V,  Echo -> 1 kΩ -> D1, 2 kΩ D1 -> GND
 *   GND  -> GND
 *   Trig -> D0 (GPIO1)
 *
 * Point d'entrée : test_sonar_run() (ne rend pas la main).
 */

#include "test_sonar.h"

#include <stddef.h>
#include <stdbool.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "driver/gpio.h"
#include "esp_timer.h"
#include "esp_rom_sys.h"
#include "esp_log.h"

/* ---------- Paramètres ---------- */

#define SONAR_TRIG_GPIO     GPIO_NUM_1      /* D0 */
#define SONAR_ECHO_GPIO     GPIO_NUM_2      /* D1 */
#define LED_GPIO            GPIO_NUM_21     /* LED utilisateur, active à 0 */

#define TRIG_PULSE_US       20      /* >= 10 µs ; 20 µs plus fiable sur certains JSN */
#define ECHO_WAIT_MS        60      /* > 38 ms d'écho « rien devant » + marge */
#define MIN_DISTANCE_CM     25.0f   /* zone morte du JSN-SR04T */
#define MAX_DISTANCE_CM     450.0f
#define AIR_TEMP_C          20.0f   /* pour la vitesse du son */

#define MEASURE_PERIOD_MS   100     /* >= 60 ms entre deux mesures */
#define ALERT_DISTANCE_CM   50.0f

static const char *TAG = "test_sonar";

/* ---------- Driver sonar ---------- */

static SemaphoreHandle_t s_echo_done;
static volatile int64_t s_rise_us;
static volatile int64_t s_fall_us;

/* ISR sur les deux fronts de ECHO : horodate le front montant puis le front
 * descendant, et réveille la tâche qui attend la mesure. */
static void echo_isr(void *arg)
{
    (void)arg;
    int64_t now = esp_timer_get_time();

    if (gpio_get_level(SONAR_ECHO_GPIO)) {
        s_rise_us = now;
    } else if (s_rise_us != 0) {
        s_fall_us = now;
        BaseType_t woken = pdFALSE;
        xSemaphoreGiveFromISR(s_echo_done, &woken);
        if (woken) {
            portYIELD_FROM_ISR();
        }
    }
}

static void sonar_init(void)
{
    s_echo_done = xSemaphoreCreateBinary();
    configASSERT(s_echo_done);

    gpio_config_t trig_conf = {
        .pin_bit_mask = 1ULL << SONAR_TRIG_GPIO,
        .mode         = GPIO_MODE_OUTPUT,
        .pull_up_en   = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type    = GPIO_INTR_DISABLE,
    };
    ESP_ERROR_CHECK(gpio_config(&trig_conf));
    gpio_set_level(SONAR_TRIG_GPIO, 0);

    gpio_config_t echo_conf = {
        .pin_bit_mask = 1ULL << SONAR_ECHO_GPIO,
        .mode         = GPIO_MODE_INPUT,
        .pull_up_en   = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_ENABLE,   /* ECHO bas si capteur débranché */
        .intr_type    = GPIO_INTR_ANYEDGE,
    };
    ESP_ERROR_CHECK(gpio_config(&echo_conf));

    /* Le service ISR peut déjà être installé par un autre test. */
    esp_err_t err = gpio_install_isr_service(0);
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) {
        ESP_ERROR_CHECK(err);
    }
    ESP_ERROR_CHECK(gpio_isr_handler_add(SONAR_ECHO_GPIO, echo_isr, NULL));
}

/*
 * Lance une mesure, bloque au plus ECHO_WAIT_MS.
 *   ESP_OK                distance valide dans *distance_cm
 *   ESP_ERR_TIMEOUT       pas d'écho (câblage, alimentation, mauvais mode)
 *   ESP_ERR_INVALID_SIZE  hors plage (zone morte ou rien devant)
 *   ESP_ERR_INVALID_STATE ECHO encore haut (mesure précédente en cours)
 */
static esp_err_t sonar_measure_cm(float *distance_cm)
{
    if (gpio_get_level(SONAR_ECHO_GPIO)) {
        return ESP_ERR_INVALID_STATE;
    }

    xSemaphoreTake(s_echo_done, 0);     /* repart d'un état propre */
    s_rise_us = 0;
    s_fall_us = 0;

    gpio_set_level(SONAR_TRIG_GPIO, 1);
    esp_rom_delay_us(TRIG_PULSE_US);
    gpio_set_level(SONAR_TRIG_GPIO, 0);

    if (xSemaphoreTake(s_echo_done, pdMS_TO_TICKS(ECHO_WAIT_MS)) != pdTRUE) {
        return ESP_ERR_TIMEOUT;
    }

    int64_t pulse_us = s_fall_us - s_rise_us;
    if (pulse_us <= 0) {
        return ESP_ERR_TIMEOUT;
    }

    /* distance = durée × vitesse / 2  ->  en cm : pulse_us × v / 20000 */
    float speed_m_s = 331.3f + 0.606f * AIR_TEMP_C;
    float d = (float)pulse_us * speed_m_s / 20000.0f;

    if (d < MIN_DISTANCE_CM || d > MAX_DISTANCE_CM) {
        return ESP_ERR_INVALID_SIZE;
    }
    *distance_cm = d;
    return ESP_OK;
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

/* Médiane de 3 : supprime un écho parasite isolé (faisceau large du JSN). */
static float median3(float a, float b, float c)
{
    if (a > b) { float t = a; a = b; b = t; }
    if (b > c) { float t = b; b = c; c = t; }
    if (a > b) { float t = a; a = b; b = t; }
    return b;
}

void test_sonar_run(void)
{
    led_init();
    sonar_init();
    ESP_LOGI(TAG, "TRIG=GPIO%d, ECHO=GPIO%d, période %d ms",
             SONAR_TRIG_GPIO, SONAR_ECHO_GPIO, MEASURE_PERIOD_MS);

    float history[3] = {0};
    int valid_count = 0;
    TickType_t last_wake = xTaskGetTickCount();

    while (1) {
        float raw_cm = 0.0f;
        esp_err_t err = sonar_measure_cm(&raw_cm);

        if (err == ESP_OK) {
            history[0] = history[1];
            history[1] = history[2];
            history[2] = raw_cm;
            if (valid_count < 3) {
                valid_count++;
            }
            float cm = (valid_count == 3)
                ? median3(history[0], history[1], history[2])
                : raw_cm;

            ESP_LOGI(TAG, "Distance : %6.1f cm (brut %6.1f)", cm, raw_cm);
            led_set(cm < ALERT_DISTANCE_CM);
        } else {
            valid_count = 0;
            led_set(false);
            if (err == ESP_ERR_INVALID_SIZE) {
                ESP_LOGW(TAG, "Hors plage (< 25 cm ou rien devant)");
            } else if (err == ESP_ERR_TIMEOUT) {
                ESP_LOGW(TAG, "Pas d'écho (câblage / alimentation / mode R27)");
            } else {
                ESP_LOGE(TAG, "Erreur : %s", esp_err_to_name(err));
            }
        }

        vTaskDelayUntil(&last_wake, pdMS_TO_TICKS(MEASURE_PERIOD_MS));
    }
}

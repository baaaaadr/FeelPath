#include "jsn_sr04t.h"

#include <stdbool.h>

#include "esp_check.h"
#include "esp_log.h"
#include "esp_rom_sys.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

static const char *TAG = "jsn_sr04t";

#define TRIG_PULSE_US       20      // >= 10 us; 20 us is more reliable on some JSN boards
#define ECHO_WAIT_MS        60      // > 38 ms "nothing in front" echo, plus margin
#define MEASURE_PERIOD_MS   100     // >= 60 ms between pings, or the next one hears the last
#define MIN_DISTANCE_CM     25.0f   // dead zone
#define MAX_DISTANCE_CM     450.0f
#define AIR_TEMP_C          20.0f   // for the speed of sound
#define STALE_AFTER_US      (300 * 1000)

static gpio_num_t s_trig;
static gpio_num_t s_echo;
static bool s_running;

static SemaphoreHandle_t s_echo_done;
static volatile int64_t s_rise_us;
static volatile int64_t s_fall_us;

static portMUX_TYPE s_lock = portMUX_INITIALIZER_UNLOCKED;
static jsn_sr04t_reading_t s_latest;  // guarded by s_lock
static jsn_sr04t_stats_t s_stats;     // guarded by s_lock

// Both edges of ECHO: timestamp the rising edge, then the falling edge, and wake the task.
static void echo_isr(void *arg)
{
    (void)arg;
    const int64_t now = esp_timer_get_time();
    if (gpio_get_level(s_echo)) {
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

static jsn_sr04t_status_t measure_once(float *distance_cm)
{
    if (gpio_get_level(s_echo)) {
        return JSN_SR04T_NO_ECHO;  // still busy with an earlier echo
    }

    xSemaphoreTake(s_echo_done, 0);  // start from a clean state
    s_rise_us = 0;
    s_fall_us = 0;

    gpio_set_level(s_trig, 1);
    esp_rom_delay_us(TRIG_PULSE_US);
    gpio_set_level(s_trig, 0);

    if (xSemaphoreTake(s_echo_done, pdMS_TO_TICKS(ECHO_WAIT_MS)) != pdTRUE) {
        return JSN_SR04T_NO_ECHO;
    }
    const int64_t pulse_us = s_fall_us - s_rise_us;
    if (pulse_us <= 0) {
        return JSN_SR04T_NO_ECHO;
    }

    // distance = time x speed / 2 (there and back); in cm: pulse_us x speed_m_s / 20000
    const float speed_m_s = 331.3f + 0.606f * AIR_TEMP_C;
    const float d = (float)pulse_us * speed_m_s / 20000.0f;
    if (d < MIN_DISTANCE_CM || d > MAX_DISTANCE_CM) {
        return JSN_SR04T_OUT_OF_RANGE;
    }
    *distance_cm = d;
    return JSN_SR04T_OK;
}

static float median3(float a, float b, float c)
{
    if (a > b) { const float t = a; a = b; b = t; }
    if (b > c) { const float t = b; b = c; c = t; }
    if (a > b) { const float t = a; a = b; b = t; }
    return b;
}

static void measure_task(void *arg)
{
    (void)arg;
    float history[3] = {0};
    int valid_count = 0;
    TickType_t last_wake = xTaskGetTickCount();

    while (true) {
        jsn_sr04t_reading_t r = {0};
        r.status = measure_once(&r.raw_cm);
        r.timestamp_us = esp_timer_get_time();

        if (r.status == JSN_SR04T_OK) {
            history[0] = history[1];
            history[1] = history[2];
            history[2] = r.raw_cm;
            if (valid_count < 3) {
                valid_count++;
            }
            r.distance_cm = valid_count == 3 ? median3(history[0], history[1], history[2]) : r.raw_cm;
        } else {
            valid_count = 0;  // the median restarts after a gap
        }

        taskENTER_CRITICAL(&s_lock);
        s_latest = r;
        s_stats.measurements++;
        if (r.status == JSN_SR04T_OUT_OF_RANGE) {
            s_stats.out_of_range++;
        } else if (r.status == JSN_SR04T_NO_ECHO) {
            s_stats.no_echo++;
        }
        taskEXIT_CRITICAL(&s_lock);

        vTaskDelayUntil(&last_wake, pdMS_TO_TICKS(MEASURE_PERIOD_MS));
    }
}

esp_err_t jsn_sr04t_init(const jsn_sr04t_config_t *config)
{
    if (s_running) {
        return ESP_ERR_INVALID_STATE;
    }
    s_trig = config->trig_pin;
    s_echo = config->echo_pin;

    s_echo_done = xSemaphoreCreateBinary();
    if (!s_echo_done) {
        return ESP_ERR_NO_MEM;
    }

    const gpio_config_t trig_conf = {
        .pin_bit_mask = 1ULL << s_trig,
        .mode = GPIO_MODE_OUTPUT,
        .intr_type = GPIO_INTR_DISABLE,
    };
    ESP_RETURN_ON_ERROR(gpio_config(&trig_conf), TAG, "TRIG pin");
    gpio_set_level(s_trig, 0);

    const gpio_config_t echo_conf = {
        .pin_bit_mask = 1ULL << s_echo,
        .mode = GPIO_MODE_INPUT,
        .pull_down_en = GPIO_PULLDOWN_ENABLE,  // ECHO stays low if the sensor is unplugged
        .intr_type = GPIO_INTR_ANYEDGE,
    };
    ESP_RETURN_ON_ERROR(gpio_config(&echo_conf), TAG, "ECHO pin");

    // The ISR service may already be installed by another component.
    const esp_err_t err = gpio_install_isr_service(0);
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) {
        ESP_RETURN_ON_ERROR(err, TAG, "ISR service");
    }
    ESP_RETURN_ON_ERROR(gpio_isr_handler_add(s_echo, echo_isr, NULL), TAG, "ISR handler");

    s_latest.status = JSN_SR04T_NO_ECHO;
    if (xTaskCreate(measure_task, "jsn_sr04t", 3072, NULL, 5, NULL) != pdPASS) {
        gpio_isr_handler_remove(s_echo);
        return ESP_ERR_NO_MEM;
    }
    s_running = true;

    // Report whether the sensor answers after a couple of pings.
    vTaskDelay(pdMS_TO_TICKS(250));
    jsn_sr04t_stats_t stats;
    jsn_sr04t_get_stats(&stats);
    if (stats.no_echo == stats.measurements) {
        ESP_LOGW(TAG, "no echo: check 5 V power, TRIG/ECHO wiring and the echo divider");
    } else {
        ESP_LOGI(TAG, "receiving echoes");
    }
    return ESP_OK;
}

esp_err_t jsn_sr04t_read(jsn_sr04t_reading_t *out)
{
    if (!s_running) {
        return ESP_ERR_INVALID_STATE;
    }
    taskENTER_CRITICAL(&s_lock);
    *out = s_latest;
    taskEXIT_CRITICAL(&s_lock);

    if (esp_timer_get_time() - out->timestamp_us > STALE_AFTER_US) {
        return ESP_ERR_TIMEOUT;
    }
    switch (out->status) {
    case JSN_SR04T_OK: return ESP_OK;
    case JSN_SR04T_OUT_OF_RANGE: return ESP_ERR_NOT_FOUND;
    default: return ESP_ERR_TIMEOUT;
    }
}

void jsn_sr04t_get_stats(jsn_sr04t_stats_t *out)
{
    taskENTER_CRITICAL(&s_lock);
    *out = s_stats;
    taskEXIT_CRITICAL(&s_lock);
}

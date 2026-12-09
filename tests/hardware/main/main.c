/*
 * main.c — FeelPath, module XIAO ESP32-S3.
 *
 * Chaque test a son couple test_<nom>.h / test_<nom>.c ;
 * main.c inclut l'en-tête du test à lancer et appelle test_<nom>_run().
 */

#include "esp_log.h"
#include "test_sonar.h"
#include "test_lidar.h"
#include "test_haptic.h"

static const char *TAG = "main";

void app_main(void)
{
    ESP_LOGI(TAG, "Lancement du test : sonar");
    //test_sonar_run();
    //test_lidar_run();
    test_haptic_run();
}

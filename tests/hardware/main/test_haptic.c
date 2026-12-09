/*
 * test_haptic.c — implémentation du test DRV2605L + LRA (voir test_haptic.h).
 *
 * Un LRA (Linear Resonant Actuator) ne vibre fort qu'à sa fréquence de
 * résonance. Le DRV2605L la suit en boucle fermée (mesure de la back-EMF),
 * mais il faut d'abord le calibrer : il mesure alors le moteur et règle ses
 * gains. Calibre le moteur fixé sur son support final (poignée), car la
 * résonance dépend de la masse autour du moteur.
 *
 * Point d'entrée : test_haptic_run() (ne rend pas la main).
 */

#include "test_haptic.h"

#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>
#include <math.h>
#include <stdio.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/i2c_master.h"
#include "driver/gpio.h"
#include "esp_log.h"

/* ---------- Paramètres matériels ---------- */

/* >>> Moteur à tester : 1 ou 2 <<< */
#define HAPTIC_MOTOR        2

#if HAPTIC_MOTOR == 1
#define I2C_PORT            I2C_NUM_0
#define I2C_SDA_GPIO        GPIO_NUM_5      /* D4 */
#define I2C_SCL_GPIO        GPIO_NUM_6      /* D5 */
#elif HAPTIC_MOTOR == 2
#define I2C_PORT            I2C_NUM_1
#define I2C_SDA_GPIO        GPIO_NUM_8      /* D9 */
#define I2C_SCL_GPIO        GPIO_NUM_9      /* D10 */
#else
#error "HAPTIC_MOTOR doit valoir 1 ou 2"
#endif

#define I2C_FREQ_HZ         100000  /* 100 kHz : fiable même avec des pull-up faibles */
#define I2C_TIMEOUT_MS      50
#define I2C_RETRIES         3

#define LED_GPIO            GPIO_NUM_21     /* LED utilisateur, active à 0 */

/* ---------- Caractéristiques du moteur LRA (à lire sur sa fiche) ---------- */

#define LRA_RATED_VRMS      2.0f    /* tension nominale (V efficaces) */
#define LRA_OD_VPEAK        2.8f    /* tension max d'overdrive (V crête) ≈ Vrms × 1,4 */
#define LRA_FREQ_HZ         205.0f  /* fréquence de résonance nominale */

/* 0 = boucle fermée (suit la résonance, nécessite la calibration)
 * 1 = boucle ouverte (fréquence fixe LRA_FREQ_HZ, sans mesure du moteur) */
#define LRA_OPEN_LOOP       0

/* ---------- Registres du DRV2605L ---------- */

#define DRV_ADDR            0x5A

#define REG_STATUS          0x00
#define REG_MODE            0x01
#define REG_RTP_INPUT       0x02
#define REG_LIBRARY_SEL     0x03
#define REG_WAVESEQ1        0x04
#define REG_WAVESEQ2        0x05
#define REG_GO              0x0C
#define REG_RATED_VOLTAGE   0x16
#define REG_OD_CLAMP        0x17
#define REG_A_CAL_COMP      0x18
#define REG_A_CAL_BEMF      0x19
#define REG_FEEDBACK        0x1A
#define REG_CONTROL1        0x1B
#define REG_CONTROL3        0x1D
#define REG_CONTROL4        0x1E
#define REG_OL_LRA_PERIOD   0x20
#define REG_LRA_PERIOD      0x22

#define MODE_INTERNAL_TRIG  0x00
#define MODE_RTP            0x05
#define MODE_DIAGNOSTICS    0x06
#define MODE_AUTO_CAL       0x07
#define MODE_DEV_RESET      0x80
#define MODE_STANDBY        0x40

#define LIBRARY_LRA         6
#define SAMPLE_TIME_S       300e-6f /* SAMPLE_TIME par défaut (CONTROL2) */

static const char *TAG = "test_haptic";

static i2c_master_bus_handle_t s_bus;
static i2c_master_dev_handle_t s_dev;

/* ---------- Accès registres ---------- */

/* Écriture / lecture d'un registre, avec quelques nouvelles tentatives :
 * un échange I2C isolé peut échouer (parasites du moteur, pull-up faibles). */
static esp_err_t drv_write(uint8_t reg, uint8_t val)
{
    uint8_t buf[2] = { reg, val };
    esp_err_t err = ESP_FAIL;
    for (int i = 0; i < I2C_RETRIES && err != ESP_OK; i++) {
        err = i2c_master_transmit(s_dev, buf, sizeof(buf), I2C_TIMEOUT_MS);
        if (err != ESP_OK) {
            vTaskDelay(pdMS_TO_TICKS(2));
        }
    }
    return err;
}

static esp_err_t drv_read(uint8_t reg, uint8_t *val)
{
    esp_err_t err = ESP_FAIL;
    for (int i = 0; i < I2C_RETRIES && err != ESP_OK; i++) {
        err = i2c_master_transmit_receive(s_dev, &reg, 1, val, 1, I2C_TIMEOUT_MS);
        if (err != ESP_OK) {
            vTaskDelay(pdMS_TO_TICKS(2));
        }
    }
    return err;
}

/* Attend que le bit GO retombe (fin d'effet ou de calibration).
 * Une lecture ratée n'est pas fatale : on réessaie au tour suivant. */
static esp_err_t drv_wait_go_clear(int timeout_ms)
{
    uint8_t go = 1;
    int read_errors = 0;
    for (int t = 0; t < timeout_ms; t += 10) {
        vTaskDelay(pdMS_TO_TICKS(10));
        if (drv_read(REG_GO, &go) != ESP_OK) {
            read_errors++;
            continue;
        }
        if ((go & 0x01) == 0) {
            if (read_errors > 0) {
                ESP_LOGW(TAG, "%d lecture(s) I2C ratée(s) pendant l'attente", read_errors);
            }
            return ESP_OK;
        }
    }
    ESP_LOGW(TAG, "Attente GO : délai dépassé (%d lecture(s) ratée(s))", read_errors);
    return ESP_ERR_TIMEOUT;
}

static void led_set(bool on)
{
    gpio_set_level(LED_GPIO, on ? 0 : 1);
}

/* ---------- Initialisation ---------- */

static void i2c_scan(void)
{
    ESP_LOGW(TAG, "Scan du bus I2C :");
    int found = 0;
    for (uint8_t addr = 0x08; addr < 0x78; addr++) {
        if (i2c_master_probe(s_bus, addr, I2C_TIMEOUT_MS) == ESP_OK) {
            ESP_LOGW(TAG, "    périphérique trouvé en 0x%02X", addr);
            found++;
        }
    }
    if (found == 0) {
        ESP_LOGW(TAG, "    aucun (SDA/SCL inversés ? VIN/GND ? EN à 3V3 ?)");
    }
}

/* Renvoie false si le DRV2605L ne répond pas. */
static bool drv_init(void)
{
    i2c_master_bus_config_t bus_cfg = {
        .i2c_port = I2C_PORT,
        .sda_io_num = I2C_SDA_GPIO,
        .scl_io_num = I2C_SCL_GPIO,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = true,   /* en plus de celles de la carte */
    };
    ESP_ERROR_CHECK(i2c_new_master_bus(&bus_cfg, &s_bus));

    /* Le DRV2605L peut ne pas répondre tout de suite après la mise sous
     * tension : on réessaie pendant ~200 ms avant de conclure. */
    esp_err_t probe = ESP_FAIL;
    for (int attempt = 0; attempt < 20 && probe != ESP_OK; attempt++) {
        vTaskDelay(pdMS_TO_TICKS(10));
        probe = i2c_master_probe(s_bus, DRV_ADDR, I2C_TIMEOUT_MS);
    }
    if (probe != ESP_OK) {
        ESP_LOGE(TAG, "DRV2605L absent en 0x%02X", DRV_ADDR);
        i2c_scan();
        return false;
    }

    i2c_device_config_t dev_cfg = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = DRV_ADDR,
        .scl_speed_hz = I2C_FREQ_HZ,
    };
    ESP_ERROR_CHECK(i2c_master_bus_add_device(s_bus, &dev_cfg, &s_dev));

    /* Reset logiciel, puis attente de la fin du reset. */
    ESP_ERROR_CHECK(drv_write(REG_MODE, MODE_DEV_RESET));
    uint8_t mode = MODE_DEV_RESET;
    for (int i = 0; i < 20 && (mode & MODE_DEV_RESET); i++) {
        vTaskDelay(pdMS_TO_TICKS(5));
        ESP_ERROR_CHECK(drv_read(REG_MODE, &mode));
    }

    uint8_t status = 0;
    ESP_ERROR_CHECK(drv_read(REG_STATUS, &status));
    uint8_t id = status >> 5;
    ESP_LOGI(TAG, "Identifiant puce : %u (%s)", id,
             id == 7 ? "DRV2605L" : id == 3 ? "DRV2605" : "inattendu");
    return true;
}

/* ---------- Diagnostic, configuration et calibration LRA ---------- */

/* Affiche les bits d'état utiles du registre STATUS. */
static void drv_log_status(const char *context)
{
    uint8_t st = 0;
    if (drv_read(REG_STATUS, &st) != ESP_OK) {
        ESP_LOGW(TAG, "%s : lecture STATUS impossible", context);
        return;
    }
    ESP_LOGW(TAG, "%s : STATUS=0x%02X  DIAG=%u  SURCHAUFFE=%u  SURINTENSITÉ=%u",
             context, st, (st >> 3) & 1, (st >> 1) & 1, st & 1);
}

/* Écrit les registres propres au moteur (communs à tous les modes). */
static void drv_configure_lra(void)
{
    /* Formules de la fiche technique DRV2605L (LRA). */
    float rated = LRA_RATED_VRMS
                * sqrtf(1.0f - (4.0f * SAMPLE_TIME_S + 300e-6f) * LRA_FREQ_HZ)
                / 20.58e-3f;
    float od    = LRA_OD_VPEAK / 21.22e-3f;
    float drive = (0.5f * 1000.0f / LRA_FREQ_HZ - 0.5f) / 0.1f; /* demi-période */
    float olp   = 1.0f / (LRA_FREQ_HZ * 98.46e-6f);             /* période boucle ouverte */

    uint8_t rated_reg = (uint8_t)fminf(fmaxf(rated, 0.0f), 255.0f);
    uint8_t od_reg    = (uint8_t)fminf(fmaxf(od, 0.0f), 255.0f);
    uint8_t drive_reg = (uint8_t)fminf(fmaxf(drive, 0.0f), 31.0f);
    uint8_t olp_reg   = (uint8_t)fminf(fmaxf(olp, 0.0f), 127.0f);

    ESP_LOGI(TAG, "Config LRA : RATED=0x%02X OD_CLAMP=0x%02X DRIVE_TIME=%u OL_PERIOD=%u (%s)",
             rated_reg, od_reg, drive_reg, olp_reg,
             LRA_OPEN_LOOP ? "boucle ouverte" : "boucle fermée");

    ESP_ERROR_CHECK(drv_write(REG_FEEDBACK, 0xB6));                 /* LRA, frein 3, gain 1, BEMF 2 */
    ESP_ERROR_CHECK(drv_write(REG_RATED_VOLTAGE, rated_reg));
    ESP_ERROR_CHECK(drv_write(REG_OD_CLAMP, od_reg));
    ESP_ERROR_CHECK(drv_write(REG_CONTROL1, 0x80 | drive_reg));     /* startup boost */
    ESP_ERROR_CHECK(drv_write(REG_OL_LRA_PERIOD, olp_reg));

    uint8_t ctrl3 = 0;
    ESP_ERROR_CHECK(drv_read(REG_CONTROL3, &ctrl3));
    ctrl3 = LRA_OPEN_LOOP ? (ctrl3 | 0x01) : (ctrl3 & ~0x01);       /* LRA_OPEN_LOOP */
    ESP_ERROR_CHECK(drv_write(REG_CONTROL3, ctrl3));
}

/* Le DRV2605L redémarre (registres remis à zéro) si sa tension VIN chute
 * trop quand le moteur démarre. Après un tel redémarrage, le bit LRA de
 * FEEDBACK revient à 0 (mode ERM par défaut) et la puce repasse en veille. */
static int s_reset_count = 0;

static bool drv_was_reset(const char *context)
{
    uint8_t fb = 0;
    if (drv_read(REG_FEEDBACK, &fb) != ESP_OK || (fb & 0x80)) {
        return false;
    }
    s_reset_count++;
    ESP_LOGE(TAG, "%s : le DRV2605L a REDÉMARRÉ (n°%d) -> chute de tension sur VIN "
                  "quand le moteur démarre", context, s_reset_count);
    return true;
}

/* Mode diagnostic de la puce : vérifie qu'un moteur est bien présent
 * entre les bornes (ni circuit ouvert, ni court-circuit). */
static bool drv_diagnose(void)
{
    ESP_ERROR_CHECK(drv_write(REG_MODE, MODE_DIAGNOSTICS));
    ESP_ERROR_CHECK(drv_write(REG_GO, 0x01));
    esp_err_t err = drv_wait_go_clear(2000);
    if (err != ESP_OK) {
        drv_write(REG_GO, 0x00);
        drv_log_status("Diagnostic bloqué");
        return false;
    }
    if (drv_was_reset("Diagnostic")) {
        drv_configure_lra();
        return false;
    }
    uint8_t st = 0;
    ESP_ERROR_CHECK(drv_read(REG_STATUS, &st));
    if (st & 0x08) {
        ESP_LOGE(TAG, "Diagnostic : moteur ABSENT ou en COURT-CIRCUIT "
                      "(vérifie les fils sur les bornes moteur)");
        return false;
    }
    ESP_LOGI(TAG, "Diagnostic : moteur détecté");
    return true;
}

static bool drv_calibrate_lra(void)
{
    ESP_ERROR_CHECK(drv_write(REG_MODE, MODE_AUTO_CAL));            /* sort aussi de veille */
    ESP_ERROR_CHECK(drv_write(REG_CONTROL4, 0x30));                 /* calibration 1 s */

    led_set(true);
    ESP_ERROR_CHECK(drv_write(REG_GO, 0x01));
    esp_err_t err = drv_wait_go_clear(3000);
    led_set(false);
    if (err != ESP_OK) {
        drv_write(REG_GO, 0x00);
        drv_log_status("Calibration bloquée");
        return false;
    }

    if (drv_was_reset("Calibration")) {
        drv_configure_lra();
        return false;
    }

    uint8_t status = 0, comp = 0, bemf = 0, fb = 0, period = 0;
    ESP_ERROR_CHECK(drv_read(REG_STATUS, &status));
    ESP_ERROR_CHECK(drv_read(REG_A_CAL_COMP, &comp));
    ESP_ERROR_CHECK(drv_read(REG_A_CAL_BEMF, &bemf));
    ESP_ERROR_CHECK(drv_read(REG_FEEDBACK, &fb));
    ESP_ERROR_CHECK(drv_read(REG_LRA_PERIOD, &period));

    if (status & 0x08) {
        ESP_LOGE(TAG, "Calibration ÉCHOUÉE (fréquence / tensions à revoir, "
                      "ou essaie LRA_OPEN_LOOP = 1)");
        return false;
    }

    float measured_hz = period ? 1.0f / (period * 98.46e-6f) : 0.0f;
    ESP_LOGI(TAG, "Calibration OK : A_CAL_COMP=0x%02X A_CAL_BEMF=0x%02X BEMF_GAIN=%u",
             comp, bemf, fb & 0x03);
    ESP_LOGI(TAG, "Résonance mesurée : %.0f Hz (nominale %.0f Hz)",
             measured_hz, LRA_FREQ_HZ);
    return true;
}

/* ---------- Lecture d'effets ---------- */

typedef struct {
    uint8_t id;
    const char *name;
} effect_t;

/* Quelques effets de la bibliothèque intégrée (123 au total). */
static const effect_t EFFECTS[] = {
    {   1, "Strong Click 100 %"            },
    {   4, "Sharp Click 100 %"             },
    {   7, "Soft Bump 100 %"               },
    {  10, "Double Click 100 %"            },
    {  12, "Triple Click 100 %"            },
    {  14, "Strong Buzz 100 %"             },
    {  52, "Pulsing Strong 100 %"          },
    {  82, "Ramp Up Long Smooth 0->100 %"  },
    {  70, "Ramp Down Long Smooth 100->0 %"},
};

static void play_effect(uint8_t id)
{
    /* Si la puce a redémarré depuis le dernier effet, on la reconfigure. */
    if (drv_was_reset("Avant effet")) {
        drv_configure_lra();
        ESP_ERROR_CHECK(drv_write(REG_LIBRARY_SEL, LIBRARY_LRA));
        ESP_ERROR_CHECK(drv_write(REG_MODE, MODE_INTERNAL_TRIG));
    }
    ESP_ERROR_CHECK(drv_write(REG_WAVESEQ1, id));
    ESP_ERROR_CHECK(drv_write(REG_WAVESEQ2, 0));    /* fin de séquence */
    led_set(true);
    ESP_ERROR_CHECK(drv_write(REG_GO, 0x01));
    if (drv_wait_go_clear(3000) != ESP_OK) {
        drv_write(REG_GO, 0x00);    /* arrête l'effet bloqué */
        char ctx[32];
        snprintf(ctx, sizeof(ctx), "Effet %u bloqué", id);
        drv_log_status(ctx);
    }
    led_set(false);
}

static void sequence_library(void)
{
    ESP_LOGI(TAG, "1/2 Bibliothèque LRA");
    ESP_ERROR_CHECK(drv_write(REG_LIBRARY_SEL, LIBRARY_LRA));
    ESP_ERROR_CHECK(drv_write(REG_MODE, MODE_INTERNAL_TRIG));

    for (size_t i = 0; i < sizeof(EFFECTS) / sizeof(EFFECTS[0]); i++) {
        ESP_LOGI(TAG, "    effet %3u : %s", EFFECTS[i].id, EFFECTS[i].name);
        play_effect(EFFECTS[i].id);
        vTaskDelay(pdMS_TO_TICKS(800));
    }
}

/* ---------- Mode temps réel (RTP) : intensité pilotée par le code ---------- */

static void rtp_set_percent(int percent)
{
    uint8_t val = (uint8_t)(percent * 255 / 100);
    ESP_ERROR_CHECK(drv_write(REG_RTP_INPUT, val));
    led_set(percent > 0);
}

static void rtp_pulse(int percent, int on_ms, int off_ms)
{
    rtp_set_percent(percent);
    vTaskDelay(pdMS_TO_TICKS(on_ms));
    rtp_set_percent(0);
    vTaskDelay(pdMS_TO_TICKS(off_ms));
}

static void sequence_distance_patterns(void)
{
    ESP_LOGI(TAG, "2/2 Motifs distance (mode RTP)");

    uint8_t ctrl3 = 0;
    ESP_ERROR_CHECK(drv_read(REG_CONTROL3, &ctrl3));
    ESP_ERROR_CHECK(drv_write(REG_CONTROL3, ctrl3 | 0x08));    /* RTP non signé */
    ESP_ERROR_CHECK(drv_write(REG_RTP_INPUT, 0));
    ESP_ERROR_CHECK(drv_write(REG_MODE, MODE_RTP));

    ESP_LOGI(TAG, "    obstacle loin : impulsions lentes");
    for (int i = 0; i < 4; i++) {
        rtp_pulse(60, 100, 700);
    }

    ESP_LOGI(TAG, "    obstacle proche : impulsions rapides");
    for (int i = 0; i < 8; i++) {
        rtp_pulse(80, 80, 170);
    }

    ESP_LOGI(TAG, "    obstacle très proche : vibration continue");
    rtp_set_percent(100);
    vTaskDelay(pdMS_TO_TICKS(1500));
    rtp_set_percent(0);

    ESP_ERROR_CHECK(drv_write(REG_MODE, MODE_INTERNAL_TRIG));
}

/* ---------- Test ---------- */

void test_haptic_run(void)
{
    gpio_config_t led_conf = {
        .pin_bit_mask = 1ULL << LED_GPIO,
        .mode         = GPIO_MODE_OUTPUT,
        .pull_up_en   = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type    = GPIO_INTR_DISABLE,
    };
    ESP_ERROR_CHECK(gpio_config(&led_conf));
    led_set(false);

    ESP_LOGI(TAG, "Moteur n°%d : I2C%d, SDA=GPIO%d, SCL=GPIO%d",
             HAPTIC_MOTOR, I2C_PORT, I2C_SDA_GPIO, I2C_SCL_GPIO);

    if (!drv_init()) {
        ESP_LOGE(TAG, "Arrêt du test : corrige le câblage puis redémarre");
        while (1) {
            vTaskDelay(pdMS_TO_TICKS(1000));
        }
    }

    drv_configure_lra();
    drv_diagnose();
    if (LRA_OPEN_LOOP) {
        ESP_LOGI(TAG, "Boucle ouverte : calibration non nécessaire");
    } else if (!drv_calibrate_lra()) {
        ESP_LOGW(TAG, "On continue sans calibration valide (vibration possiblement faible)");
    }

    while (1) {
        sequence_library();
        vTaskDelay(pdMS_TO_TICKS(1000));
        sequence_distance_patterns();
        ESP_LOGI(TAG, "Pause 3 s avant de recommencer");
        vTaskDelay(pdMS_TO_TICKS(3000));
    }
}

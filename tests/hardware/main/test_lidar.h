/*
 * test_lidar.h — test du lidar Benewake TF-Luna en UART (mode par défaut).
 *
 * Câblage (connecteur 6 broches du TF-Luna, broche 1 côté repère) :
 *   1  +5V   -> 5V du XIAO (USB branché) ou rail 5 V du boost
 *   2  RXD   -> D6 (GPIO43, TX de l'ESP32)
 *   3  TXD   -> D7 (GPIO44, RX de l'ESP32)
 *   4  GND   -> GND
 *   5  Config-> NON connectée (flottante = mode UART ; à GND = mode I2C)
 *   6  Mux   -> non connectée
 *
 * Les signaux du TF-Luna sont en 3,3 V : pas de pont diviseur nécessaire,
 * même avec l'alimentation en 5 V.
 */
#pragma once

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Lit les trames du TF-Luna (100 par seconde par défaut), affiche toutes les
 * 200 ms la distance, la force du signal, la température et le débit de
 * trames, et allume la LED utilisateur quand un obstacle est à moins de
 * 50 cm. Ne rend pas la main.
 */
void test_lidar_run(void);

#ifdef __cplusplus
}
#endif

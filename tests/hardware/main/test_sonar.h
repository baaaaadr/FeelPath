/*
 * test_sonar.h — test du sonar JSN-SR04T (mode TRIG / ECHO par défaut).
 *
 * Câblage :
 *   Capteur alimenté en 3V3 :  5V -> 3V3, Echo -> D1 directement
 *   Capteur alimenté en 5 V :  5V -> 5V,  Echo -> 1 kΩ -> D1, 2 kΩ D1 -> GND
 *   GND  -> GND
 *   Trig -> D0 (GPIO1)
 */
#pragma once

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Mesure la distance toutes les 100 ms, l'affiche dans le moniteur série
 * (médiane glissante sur 3 mesures) et allume la LED utilisateur quand un
 * obstacle est à moins de 50 cm. Ne rend pas la main.
 */
void test_sonar_run(void);

#ifdef __cplusplus
}
#endif

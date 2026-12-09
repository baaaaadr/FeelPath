/*
 * test_haptic.h — test du driver haptique TI DRV2605L avec un moteur LRA.
 *
 * Deux systèmes haptiques identiques, chacun sur son bus I2C (le DRV2605L
 * a une adresse fixe 0x5A). Choix du moteur testé : HAPTIC_MOTOR dans
 * test_haptic.c.
 *
 *                     Moteur n°1 (I2C0)     Moteur n°2 (I2C1)
 *   DRV2605L VIN  ->  3V3                   3V3
 *   DRV2605L GND  ->  GND                   GND
 *   DRV2605L SDA  ->  D4 (GPIO5)            D9 (GPIO8)
 *   DRV2605L SCL  ->  D5 (GPIO6)            D10 (GPIO9)
 *   pull-up       ->  2 kΩ SDA->3V3 et 2 kΩ SCL->3V3, sur chaque bus
 *   DRV2605L IN   ->  non connectée
 *   Bornes moteur ->  LRA n°1               LRA n°2
 *
 * Pas de MOSFET ni de diode : le DRV2605L pilote directement le moteur.
 */
#pragma once

#ifdef __cplusplus
extern "C" {
#endif

/*
 * 1. Détecte le DRV2605L sur le bus I2C (et liste les adresses trouvées
 *    sinon), vérifie son identifiant.
 * 2. Lance l'auto-calibration LRA et affiche les résultats, dont la
 *    fréquence de résonance mesurée du moteur.
 * 3. Boucle : joue des effets de la bibliothèque LRA intégrée, puis des
 *    motifs « distance » en mode temps réel (RTP).
 * La LED utilisateur s'allume pendant les vibrations. Ne rend pas la main.
 */
void test_haptic_run(void);

#ifdef __cplusplus
}
#endif

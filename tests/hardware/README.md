# Hardware tests

A separate ESP-IDF project that tests each component of the cane on its own, to check the wiring and the parts before running the main firmware. Wiring: [hardware/feelpath_kicad.kicad_sch](../../hardware/feelpath_kicad.kicad_sch).

| Test | File | What it does |
|---|---|---|
| LiDAR | `main/test_lidar.c` | Reads TF-Luna frames, logs distance, signal strength, temperature and frame rate every 200 ms. LED on below 50 cm. |
| Sonar | `main/test_sonar.c` | JSN-SR04T measurement every 100 ms with a 3-sample median. LED on below 50 cm. |
| Haptic | `main/test_haptic.c` | DRV2605L detection, motor diagnosis, LRA auto-calibration (logs the measured resonance), then library effects and RTP distance patterns. Choose the motor with `HAPTIC_MOTOR` (1 or 2). |

Pick the test to run by uncommenting its call in `main/main.c`. The LED is the XIAO's user LED (GPIO21).

## Build and flash

Open this folder (`tests/hardware`) on its own in VS Code with the ESP-IDF extension, or in an ESP-IDF terminal:

```
idf.py set-target esp32s3
idf.py build
idf.py -p COMx flash monitor
```

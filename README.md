# FeelPath — ESP32 prototype

Firmware for the FeelPath smart cane prototype. The iPhone prototype is in [feelpath_ios](https://github.com/baaaaadr/feelpath_ios).

Built with [ESP-IDF](https://docs.espressif.com/projects/esp-idf/) in VS Code.

## Setup

1. Install [VS Code](https://code.visualstudio.com/).
2. Install the **ESP-IDF** extension (publisher: Espressif Systems).
3. Run **ESP-IDF: Configure ESP-IDF Extension** from the command palette (Ctrl+Shift+P) and choose *Express* install. This downloads ESP-IDF and its toolchain.
4. Open this folder in VS Code.

## Build and flash

From the ESP-IDF status bar in VS Code, or in an ESP-IDF terminal:

```bash
idf.py set-target esp32s3   # once, for your chip: esp32, esp32s3, esp32c3...
idf.py build
idf.py -p COM3 flash monitor   # replace COM3 with your board's port
```

## Layout

```
main/
  main.c                 Start-up and the 20 Hz sensing loop
  board_config.h         All pins and bus settings (update from the wiring diagram)
components/
  tfluna/                TF-Luna LiDAR (UART)
  jsn_sr04t/             JSN-SR04T ultrasonic
  mpu6050/               MPU6050 IMU (I2C)
  drv2605l/              DRV2605L haptic driver (I2C)
  detection/             Obstacle detection: distance -> vibration level per motor (hardware-independent)
  haptics/               Sends each motor its level (one motor per sensor)
sdkconfig.defaults       XIAO ESP32-S3 settings (8 MB flash, console on USB)
hardware/
  feelpath_kicad.kicad_sch  Wiring schematic (KiCad): source of truth for the pins
tests/hardware/          Separate ESP-IDF project: standalone test per component
tests/detection/         PC tests for the detection logic (no board needed)
docs/bring-up-checklist.md  First session with the hardware: checks and tuning measurements
```

**How it works:** one motor follows the LiDAR (aimed at the floor ahead), the other the ultrasonic sensor (aimed up). The closer an obstacle, the stronger that motor vibrates. Distances and strengths are in `DETECTION_CONFIG_DEFAULT` ([detection.h](components/detection/include/detection.h)); which motor follows which sensor is in `board_config.h`.

**Detection tests on the PC** (needs `gcc`, from the repo root):

```
gcc -std=c11 -Wall -Wextra -Icomponents/detection/include tests/detection/test_detection.c components/detection/detection.c -o build/test_detection.exe
build/test_detection.exe
```

Most components are still stubs (marked `TODO`): the firmware builds and runs, but reports every part as missing.

**Drivers:** all four are our own. Each part needs only a handful of UART frames or I2C registers, and the usual community components use ESP-IDF's legacy I2C driver, which can't run alongside the `i2c_master` driver used here.

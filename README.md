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
  detection/             Hazard detection, hardware-independent
  haptics/               Haptic patterns and the player task
sdkconfig.defaults       XIAO ESP32-S3 settings (8 MB flash, console on USB)
hardware/
  feelpath_kicad.kicad_sch  Wiring schematic (KiCad): source of truth for the pins
tests/hardware/          Separate ESP-IDF project: standalone test per component
```

Most components are still stubs (marked `TODO`): the firmware builds and runs, but reports every part as missing.

**Drivers:** all four are our own. Each part needs only a handful of UART frames or I2C registers, and the usual community components use ESP-IDF's legacy I2C driver, which can't run alongside the `i2c_master` driver used here.

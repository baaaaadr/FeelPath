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
CMakeLists.txt     Project definition
main/main.c        Entry point (app_main)
```

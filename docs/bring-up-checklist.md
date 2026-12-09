# First session with the hardware: checklist

Goal: check that every part works in the main firmware, then take the measurements needed to tune the detection. Takes about an hour. Fill in the result tables as you go, and commit this file with them.

Wiring reference: [hardware/feelpath_kicad.kicad_sch](../hardware/feelpath_kicad.kicad_sch). Pins in code: [main/board_config.h](../main/board_config.h).

## 0. Before you start

- [ ] LiPo charged, latching switch **ON**. The LiDAR and sonar get 5 V from the booster only (the XIAO's 5V pin is not connected), and charging over USB-C also needs the switch on.
- [ ] XIAO connected over USB-C. Its COM port is selected in VS Code (ESP-IDF status bar), or noted for `idf.py -p COMx`.
- [ ] Latest firmware: `git pull`, then build.
- [ ] Motors in the handle if possible: their calibration depends on how they are mounted.
- [ ] A tape measure, a flat wall, and a book or box to use as an obstacle.

## 1. Flash and read the startup log

Flash (flame icon, or `idf.py -p COMx flash monitor`) and open the monitor. Startup takes a few seconds.

- [ ] **Motor #1 buzzes ~1 s, then motor #2 buzzes ~1 s.** That is each motor's calibration.
- [ ] The summary line shows every part as `OK`:
  ```
  LiDAR OK | sonar OK | IMU OK | LiDAR motor (#1) OK | sonar motor (#2) OK
  ```

Check each part's own startup message:

| Part | Good | If not |
|---|---|---|
| TF-Luna | `tfluna: receiving frames` | `no frames yet`: check 5 V, TX/RX not swapped, CONFIG pin (5) left unconnected. Many checksum errors: loose wire. |
| JSN-SR04T | `jsn_sr04t: receiving echoes` | `no echo`: check 5 V, TRIG on D0, ECHO on D1 through the 1k/2k divider. |
| MPU6050 | `mpu6050: ready (WHO_AM_I 0x68)` | `no device at 0x68`: check SDA/SCL on D4/D5 and power. Another WHO_AM_I value is a clone chip: fine. |
| DRV2605L #1 and #2 | `drv2605l: calibrated: resonance ... Hz (nominal 205)` | `no device at 0x5A`: check SDA/SCL (#1 on D4/D5, #2 on D9/D10). `calibration failed`: check the motor wires. |

If a part fails, run its standalone test from [tests/hardware](../tests/hardware/README.md) to separate a wiring problem from a firmware problem.

**Results**

| Part | Status | Notes (resonance measured, WHO_AM_I, errors) |
|---|---|---|
| TF-Luna | | |
| JSN-SR04T | | |
| MPU6050 | | |
| DRV2605L #1 | | |
| DRV2605L #2 | | |

## 2. Each sensor on the bench

The log prints a reading every half second. Hold the cane still, sensors pointing at a wall.

**LiDAR** (`lidar ... cm  amp ...  -> motor ...`)
- [ ] Move the wall/box from 2 m to 20 cm: the distance follows, within a few cm of the tape measure.
- [ ] Signal strength (`amp`) stays above 100 (otherwise the log says `weak signal`).
- [ ] Below 120 cm the LiDAR motor starts; it gets stronger as you get closer, full at 30 cm.

**Sonar** (`sonar ... cm (raw ...)  -> motor ...`)
- [ ] Hand or book from 1.5 m to 30 cm: the distance follows.
- [ ] Below 150 cm the sonar motor starts; it gets stronger as you get closer.
- [ ] Bring the hand quickly closer than 25 cm: the log says `nothing in range` but the motor **keeps vibrating ~1 s** (dead-zone hold).
- [ ] Nothing in front: `nothing in range`, motor off.

**IMU** (`imu pitch ... roll ...`)
- [ ] Board flat and still: one acceleration value is about 1.00 g, the other two near 0; gyro values near 0.
- [ ] Tilt the cane: pitch changes. Note which direction is positive.

**Motor mapping**
- [ ] The motor that reacts to the **LiDAR** is the one meant for the floor, and the one that reacts to the **sonar** is the one meant for head height. If they are the wrong way round, swap `BOARD_LIDAR_MOTOR` and `BOARD_SONAR_MOTOR` in `board_config.h`.
- [ ] Both motors can be told apart in the hand (position, feel).

## 3. Measurements for tuning

**LiDAR floor distance.** This is the most important measurement: the LiDAR normally sees the floor, and its motor must stay silent on a clear floor. Hold the cane as when walking, on a clear floor, and note:

| Holding | LiDAR floor distance (cm) | IMU pitch (deg) |
|---|---|---|
| Normal | | |
| Cane tip raised (highest usual) | | |
| Cane tip low (lowest usual) | | |
| While sweeping left-right (min / max) | | |

- [ ] If the LiDAR motor vibrates on a clear floor, the floor distance is under 120 cm: set `lidar.far_cm` in `DETECTION_CONFIG_DEFAULT` ([detection.h](../components/detection/include/detection.h)) clearly below the **smallest** floor distance measured above (for example 80 % of it).

**Weakest vibration you can feel.** `min_level` (now 70 out of 255) is the strength when an obstacle first enters range.
- [ ] Approach the wall slowly from beyond 120 cm: is the first vibration clearly felt? Too faint: raise `min_level`. Too strong a start: lower it.

**Distances.**
- [ ] Does the LiDAR motor start early enough to react while walking? Does the sonar motor start early enough for a head-height obstacle (an open door, a shelf)? Note the distances that feel right:

| | far_cm (starts) | near_cm (full) | min_level |
|---|---|---|---|
| LiDAR, now | 120 | 30 | 70 |
| LiDAR, proposed | | | |
| Sonar, now | 150 | 30 | 70 |
| Sonar, proposed | | | |

## 4. Watch for during the session

- [ ] `drv2605l: chip reset itself (#n ...)` in the log: the supply dips when a motor starts. A few is fine (the driver recovers); a count that keeps rising points to the battery/booster wiring or the 200 µF capacitors.
- [ ] Any `failed to set motor level` from `haptics`.
- [ ] The firmware restarting by itself (the startup log reappears, motors buzz again).

Note anything unexpected here:

-

## 5. After the session

- [ ] Put the tuned values in `DETECTION_CONFIG_DEFAULT` and run the PC tests (see the README).
- [ ] Commit this file with the results filled in.

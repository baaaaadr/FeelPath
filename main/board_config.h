// Board configuration: every pin and bus setting lives here.
// Source of truth: the KiCad schematic, hardware/feelpath_kicad.kicad_sch.
//
//   XIAO pin  GPIO  Use
//   D0        1     JSN-SR04T TRIG
//   D1        2     JSN-SR04T ECHO (sensor on 5 V, echo through the 1k/2k divider)
//   D2        3     free (strapping pin)
//   D3        4     MPU6050 INT
//   D4        5     I2C bus 0 SDA -> DRV2605L #1 (0x5A) + MPU6050 (0x68)
//   D5        6     I2C bus 0 SCL
//   D6        43    UART TX -> TF-Luna RXD
//   D7        44    UART RX <- TF-Luna TXD
//   D8        7     free
//   D9        8     I2C bus 1 SDA -> DRV2605L #2 (0x5A)
//   D10       9     I2C bus 1 SCL
//   -         21    user LED (active low)
//
// The two DRV2605L drivers have the same fixed I2C address, so each one has its own bus.
// Both buses have external 2 kOhm pull-ups to 3V3.
#pragma once

#include "driver/gpio.h"
#include "driver/uart.h"

// I2C bus 0: DRV2605L #1 + MPU6050
#define BOARD_I2C0_PORT       0
#define BOARD_I2C0_SDA        GPIO_NUM_5
#define BOARD_I2C0_SCL        GPIO_NUM_6

// I2C bus 1: DRV2605L #2
#define BOARD_I2C1_PORT       1
#define BOARD_I2C1_SDA        GPIO_NUM_8
#define BOARD_I2C1_SCL        GPIO_NUM_9

// 100 kHz: plenty for our traffic, and more tolerant of motor noise on the bus
// (the hardware tests ran at this speed).
#define BOARD_I2C_FREQ_HZ     100000

// TF-Luna LiDAR (UART)
#define BOARD_LIDAR_UART      UART_NUM_1
#define BOARD_LIDAR_TX        GPIO_NUM_43
#define BOARD_LIDAR_RX        GPIO_NUM_44
#define BOARD_LIDAR_BAUD      115200

// JSN-SR04T ultrasonic
#define BOARD_SONAR_TRIG      GPIO_NUM_1
#define BOARD_SONAR_ECHO      GPIO_NUM_2

// MPU6050 interrupt output (not used yet)
#define BOARD_IMU_INT         GPIO_NUM_4

// User LED on the XIAO, active low
#define BOARD_LED             GPIO_NUM_21

// Which motor follows which sensor: DRV2605L #1 is on I2C bus 0, #2 on I2C bus 1.
// Swap these if the motors sit the other way round in the handle.
#define BOARD_LIDAR_MOTOR     1   // follows the LiDAR (floor ahead)
#define BOARD_SONAR_MOTOR     2   // follows the ultrasonic sensor (head height)

// I2C addresses
#define BOARD_MPU6050_ADDR    0x68
#define BOARD_DRV2605L_ADDR   0x5A

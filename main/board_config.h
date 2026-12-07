// Board configuration: every pin and bus setting lives here.
// Pin map agreed in November 2026. Update it to match the final wiring diagram.
//
//   XIAO pin  GPIO  Use
//   D1        2     I2C bus 1 SDA -> DRV2605L B (0x5A)
//   D3        4     I2C bus 1 SCL
//   D4        5     I2C bus 0 SDA -> MPU6050 (0x68) + DRV2605L A (0x5A)
//   D5        6     I2C bus 0 SCL
//   D6        43    UART TX -> TF-Luna RXD
//   D7        44    UART RX <- TF-Luna TXD
//   D8        7     JSN-SR04T TRIG
//   D9        8     JSN-SR04T ECHO (through the 1k/2k divider)
//
// The two DRV2605L drivers have the same fixed I2C address, so each one has its own bus.
#pragma once

#include "driver/gpio.h"
#include "driver/uart.h"

// I2C bus 0: MPU6050 + DRV2605L A
#define BOARD_I2C0_PORT       0
#define BOARD_I2C0_SDA        GPIO_NUM_5
#define BOARD_I2C0_SCL        GPIO_NUM_6

// I2C bus 1: DRV2605L B
#define BOARD_I2C1_PORT       1
#define BOARD_I2C1_SDA        GPIO_NUM_2
#define BOARD_I2C1_SCL        GPIO_NUM_4

#define BOARD_I2C_FREQ_HZ     400000

// TF-Luna LiDAR (UART)
#define BOARD_LIDAR_UART      UART_NUM_1
#define BOARD_LIDAR_TX        GPIO_NUM_43
#define BOARD_LIDAR_RX        GPIO_NUM_44
#define BOARD_LIDAR_BAUD      115200

// JSN-SR04T ultrasonic
#define BOARD_SONAR_TRIG      GPIO_NUM_7
#define BOARD_SONAR_ECHO      GPIO_NUM_8

// I2C addresses
#define BOARD_MPU6050_ADDR    0x68
#define BOARD_DRV2605L_ADDR   0x5A

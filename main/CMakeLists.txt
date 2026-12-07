idf_component_register(SRCS "main.c"
                       INCLUDE_DIRS "."
                       REQUIRES esp_driver_i2c esp_driver_uart esp_driver_gpio esp_timer
                                tfluna jsn_sr04t mpu6050 drv2605l detection haptics)

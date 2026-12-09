idf_component_register(SRCS "jsn_sr04t.c"
                       INCLUDE_DIRS "include"
                       REQUIRES esp_driver_gpio esp_timer
                       PRIV_REQUIRES esp_rom)

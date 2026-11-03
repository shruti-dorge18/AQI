idf_component_register(
    SRCS "sht20.c"
    INCLUDE_DIRS "."
    REQUIRES
        esp_driver_i2c
        freertos
        esp_common
)
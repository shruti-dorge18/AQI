idf_component_register(
    SRCS "pms5003.c"
    INCLUDE_DIRS "."
    REQUIRES
        esp_driver_uart
        esp_timer
        freertos
)
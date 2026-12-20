idf_component_register(
    SRCS
        "aqi_storage.c"
    INCLUDE_DIRS "."
    REQUIRES
        esp_common
    PRIV_REQUIRES
        littlefs
        fatfs
        sdmmc
        esp_driver_spi
        nvs_flash
        log
        freertos
)

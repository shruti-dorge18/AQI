idf_component_register(
    SRCS
        "aqi_storage.c"
        "aqi_history.c"
    INCLUDE_DIRS "."
    REQUIRES
        esp_common
    PRIV_REQUIRES
        littlefs
        nvs_flash
        log
        freertos
)
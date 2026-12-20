
idf_component_register(
    SRCS "display.c"
    INCLUDE_DIRS "include"
    REQUIRES
        aqi_data
        storage
        esp_http_server
        esp_common
        freertos
        log
)

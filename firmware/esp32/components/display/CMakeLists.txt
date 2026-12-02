
idf_component_register(
    SRCS "display.c"
    INCLUDE_DIRS "include"
    REQUIRES
        aqi_data
        esp_http_server
        esp_common
        log
)

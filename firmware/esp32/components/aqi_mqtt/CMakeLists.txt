idf_component_register(
    SRCS "aqi_mqtt.c"
    INCLUDE_DIRS "."
    REQUIRES
        mqtt
        storage
        aqi
        aqi_data
        freertos
        esp_event
        mbedtls
        log
)

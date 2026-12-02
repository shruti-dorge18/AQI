idf_component_register(
    SRCS "main.c"
    INCLUDE_DIRS "."
    REQUIRES
        sht20
        pms5003
        storage
        connectivity
        aqi
        aqi_data
        aqi_mqtt
        littlefs
        freertos
        esp_common
        log
        esp_event
        esp_netif
        esp_wifi
        lwip
        display
)
target_compile_definitions(${COMPONENT_LIB} PRIVATE
    WIFI_SSID="${WIFI_SSID}"
    WIFI_PASSWORD="${WIFI_PASSWORD}"
)
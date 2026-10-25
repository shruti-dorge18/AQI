idf_component_register(
    SRCS "main.c" "sht20.c" "pms5003.c" "aqi_storage.c"
    INCLUDE_DIRS "."
    REQUIRES esp_driver_i2c esp_driver_uart spiffs
             esp_wifi esp_event esp_netif
    PRIV_REQUIRES nvs_flash
)
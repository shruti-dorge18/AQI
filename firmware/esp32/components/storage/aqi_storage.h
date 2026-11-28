#ifndef AQI_STORAGE_H
#define AQI_STORAGE_H

#include "esp_err.h"
#include <stdint.h>

#define AQI_STORAGE_MAX_RECORDS 2880
#define AQI_STORAGE_TIMESTAMP_LENGTH 26

typedef struct {
    char timestamp[AQI_STORAGE_TIMESTAMP_LENGTH];

    uint16_t pm25;
    uint16_t pm10;
    uint16_t aqi;

    float temperature;
    float humidity;

} aqi_reading_t;

esp_err_t aqi_storage_init(void);

esp_err_t aqi_storage_save(const aqi_reading_t *reading);

esp_err_t aqi_storage_get_count(uint32_t *count);

esp_err_t aqi_storage_get(uint32_t index, aqi_reading_t *reading);

esp_err_t aqi_storage_remove_oldest(void);

esp_err_t aqi_storage_clear(void);

#endif
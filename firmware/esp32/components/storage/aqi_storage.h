#ifndef AQI_STORAGE_H
#define AQI_STORAGE_H

#include "esp_err.h"
#include <stdint.h>
#include <stdio.h>
#include <stdbool.h>

#define AQI_STORAGE_MAX_RECORDS 86400
#define AQI_STORAGE_TIMESTAMP_LENGTH 26

typedef struct {
    char timestamp[AQI_STORAGE_TIMESTAMP_LENGTH];

    uint16_t pm25;
    uint16_t pm10;
    uint16_t aqi;

    /* PM values are required; AQI and environment may be unavailable. */
    bool aqi_available;
    bool environment_available;

    float temperature;
    float humidity;

} aqi_reading_t;

esp_err_t aqi_storage_init(void);

/* Retry mounting and initializing storage after a card or I/O failure. */
esp_err_t aqi_storage_reinitialize(void);

esp_err_t aqi_storage_save(const aqi_reading_t *reading);

esp_err_t aqi_storage_get_count(uint32_t *count);

esp_err_t aqi_storage_get(uint32_t index, aqi_reading_t *reading);

/* Write a consistent CSV snapshot of all currently pending queue records. */
esp_err_t aqi_storage_export_pending_csv(FILE *stream);

esp_err_t aqi_storage_remove_oldest(void);

esp_err_t aqi_storage_clear(void);

#endif

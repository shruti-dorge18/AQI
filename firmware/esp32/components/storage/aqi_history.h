#ifndef AQI_HISTORY_H
#define AQI_HISTORY_H

#include <stdint.h>
#include "esp_err.h"

#define AQI_HISTORY_WINDOW_MINUTES 1440
#define AQI_HISTORY_MIN_VALID_MINUTES 960

typedef struct {
    uint16_t pm25_average;
    uint16_t pm10_average;
    uint16_t valid_minutes;
} aqi_history_average_t;

/* Save one timestamped PM reading. */
esp_err_t aqi_history_save(
    uint32_t timestamp,
    uint16_t pm25,
    uint16_t pm10
);

/* Calculate averages from the preceding 24 hours. */
esp_err_t aqi_history_get_average(
    uint32_t current_timestamp,
    aqi_history_average_t *average
);

#endif

#ifndef AQI_DATA_H
#define AQI_DATA_H

#include <stdint.h>
#include <stdbool.h>

typedef struct {
    uint32_t timestamp;

    float pm25;
    float pm10;
    float temperature;
    float humidity;

    uint16_t pm25_average;
    uint16_t pm10_average;

    uint16_t aqi;
    uint16_t valid_minutes;

    bool particulate_available;
    bool environment_available;
    bool aqi_available;

} aqi_data_t;

/* Store the latest AQI data for other components. */
void aqi_data_publish(const aqi_data_t *data);

/* Retrieve the latest AQI data. Returns false if none is available. */
bool aqi_data_get_latest(aqi_data_t *data);

#endif

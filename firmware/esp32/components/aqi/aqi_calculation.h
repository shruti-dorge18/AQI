#ifndef AQI_CALCULATION_H
#define AQI_CALCULATION_H

#include <stdint.h>
#include "esp_err.h"

/**
 * @brief Calculate PM2.5 sub-index.
 *
 * @param pm25 PM2.5 concentration in µg/m³.
 * @param sub_index Pointer to store the calculated sub-index.
 *
 * @return ESP_OK on success, otherwise an error.
 */
esp_err_t aqi_calculate_pm25(float pm25, uint16_t *sub_index);

/**
 * @brief Calculate PM10 sub-index.
 *
 * @param pm10 PM10 concentration in µg/m³.
 * @param sub_index Pointer to store the calculated sub-index.
 *
 * @return ESP_OK on success, otherwise an error.
 */
esp_err_t aqi_calculate_pm10(float pm10, uint16_t *sub_index);

/**
 * @brief Calculate final PM-based AQI using PM2.5 and PM10.
 *
 * The final AQI is the maximum of the PM2.5 and PM10 sub-indices.
 *
 * @param pm25 PM2.5 concentration in µg/m³.
 * @param pm10 PM10 concentration in µg/m³.
 * @param aqi Pointer to store the final AQI.
 *
 * @return ESP_OK on success, otherwise an error.
 */
esp_err_t aqi_calculate(float pm25, float pm10, uint16_t *aqi);

#endif
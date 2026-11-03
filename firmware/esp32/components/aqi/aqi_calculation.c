#include "aqi_calculation.h"

#include <stddef.h>
#include <math.h>

/*
 * Structure containing pollutant concentration
 * and corresponding AQI sub-index breakpoints.
 */
typedef struct {
    uint16_t concentration_low;
    uint16_t concentration_high;
    uint16_t aqi_low;
    uint16_t aqi_high;
} aqi_breakpoint_t;


/*
 * CPCB PM2.5 breakpoints
 * Concentration unit: micrograms per cubic metre (ug/m3)
 */
static const aqi_breakpoint_t pm25_breakpoints[] = {
    {   0,  30,   0,  50 },
    {  31,  60,  51, 100 },
    {  61,  90, 101, 200 },
    {  91, 120, 201, 300 },
    { 121, 250, 301, 400 }
};


/*
 * CPCB PM10 breakpoints
 * Concentration unit: micrograms per cubic metre (ug/m3)
 */
static const aqi_breakpoint_t pm10_breakpoints[] = {
    {   0,  50,   0,  50 },
    {  51, 100,  51, 100 },
    { 101, 250, 101, 200 },
    { 251, 350, 201, 300 },
    { 351, 430, 301, 400 }
};


/*
 * Common pollutant sub-index calculation.
 *
 * For the five defined ranges, use linear interpolation.
 *
 * Severe category:
 * Continue the slope of the last defined range.
 * Cap the sub-index at 500.
 */
static esp_err_t calculate_sub_index(
    float concentration,
    const aqi_breakpoint_t *breakpoints,
    size_t count,
    uint16_t *sub_index)
{
    if (sub_index == NULL ||
        breakpoints == NULL ||
        count == 0) {
        return ESP_ERR_INVALID_ARG;
    }

    if (!isfinite(concentration) || concentration < 0.0f) {
        return ESP_ERR_INVALID_ARG;
    }

    /* Round concentration to the nearest integer. */
    float rounded = floorf(concentration + 0.5f);

    const aqi_breakpoint_t *last = &breakpoints[count - 1];

    /*
     * Severe category:
     * PM2.5 above 250 or PM10 above 430.
     *
     * Continue the last interpolation slope.
     */
    if (rounded > last->concentration_high) {

        float slope =
            (float)(last->aqi_high - last->aqi_low) /
            (float)(last->concentration_high -
                    last->concentration_low);

        float result =
            last->aqi_high +
            slope * (rounded - last->concentration_high);

        /* Maximum AQI sub-index is 500. */
        if (result > 500.0f) {
            result = 500.0f;
        }

        *sub_index = (uint16_t)floorf(result + 0.5f);

        return ESP_OK;
    }

    /* Find the applicable finite breakpoint range. */
    uint16_t value = (uint16_t)rounded;

    for (size_t i = 0; i < count; i++) {

        if (value >= breakpoints[i].concentration_low &&
            value <= breakpoints[i].concentration_high) {

            float result =
                ((float)(breakpoints[i].aqi_high -
                         breakpoints[i].aqi_low) /
                 (float)(breakpoints[i].concentration_high -
                         breakpoints[i].concentration_low)) *
                (value - breakpoints[i].concentration_low) +
                breakpoints[i].aqi_low;

            *sub_index = (uint16_t)floorf(result + 0.5f);

            return ESP_OK;
        }
    }

    return ESP_FAIL;
}


/*
 * Calculate PM2.5 sub-index.
 */
esp_err_t aqi_calculate_pm25(
    float pm25,
    uint16_t *sub_index)
{
    return calculate_sub_index(
        pm25,
        pm25_breakpoints,
        sizeof(pm25_breakpoints) / sizeof(pm25_breakpoints[0]),
        sub_index);
}


/*
 * Calculate PM10 sub-index.
 */
esp_err_t aqi_calculate_pm10(
    float pm10,
    uint16_t *sub_index)
{
    return calculate_sub_index(
        pm10,
        pm10_breakpoints,
        sizeof(pm10_breakpoints) / sizeof(pm10_breakpoints[0]),
        sub_index);
}


/*
 * Calculate final PM-based AQI.
 *
 * Final AQI = Maximum of PM2.5 and PM10 sub-indices.
 */
esp_err_t aqi_calculate(
    float pm25,
    float pm10,
    uint16_t *aqi)
{
    if (aqi == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    uint16_t pm25_sub_index;
    uint16_t pm10_sub_index;

    esp_err_t result;

    result = aqi_calculate_pm25(pm25, &pm25_sub_index);

    if (result != ESP_OK) {
        return result;
    }

    result = aqi_calculate_pm10(pm10, &pm10_sub_index);

    if (result != ESP_OK) {
        return result;
    }

    /* Final AQI is the higher pollutant sub-index. */
    *aqi = (pm25_sub_index > pm10_sub_index)
               ? pm25_sub_index
               : pm10_sub_index;

    return ESP_OK;
}
#ifndef PMS5003_H
#define PMS5003_H

#include "esp_err.h"
#include <stdint.h>

#define PMS5003_FRAME_SIZE 32

/**
 * @brief Initialize UART communication with the PMS5003 sensor.
 *
 * UART1:
 * ESP32 RX = GPIO16
 * ESP32 TX = GPIO17
 * Baud rate = 9600
 */
esp_err_t pms5003_init(void);

/**
 * @brief Read atmospheric PM2.5 and PM10 values from the sensor.
 *
 * @param pm25 Pointer to store PM2.5 concentration (ug/m3).
 * @param pm10 Pointer to store PM10 concentration (ug/m3).
 *
 * @return ESP_OK on success, otherwise an ESP-IDF error code.
 */
esp_err_t pms5003_read(uint16_t *pm25, uint16_t *pm10);

/** Read continuously for one minute and average all valid PM frames. */
esp_err_t pms5003_read_minute_average(
    uint16_t *pm25,
    uint16_t *pm10,
    uint16_t *valid_frames
);

/**
 * @brief Validate and parse a complete PMS5003 data frame.
 *
 * @param frame Pointer to the 32-byte sensor frame.
 * @param pm25 Pointer to store atmospheric PM2.5.
 * @param pm10 Pointer to store atmospheric PM10.
 *
 * @return ESP_OK if the frame is valid, otherwise an error code.
 */
esp_err_t pms5003_parse_frame(
    const uint8_t *frame,
    uint16_t *pm25,
    uint16_t *pm10
);

#endif

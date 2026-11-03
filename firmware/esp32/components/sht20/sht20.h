#ifndef SHT20_H
#define SHT20_H

#include "esp_err.h"
#include <stdint.h>

/**
 * @brief Initialize I2C communication with the SHT20 sensor.
 *
 * I2C Configuration:
 * SDA = GPIO21
 * SCL = GPIO22
 * Address = 0x40
 * Frequency = 100 kHz
 *
 * @return ESP_OK on success, otherwise an ESP-IDF error code.
 */
esp_err_t sht20_init(void);


/**
 * @brief Read temperature and relative humidity from SHT20.
 *
 * @param temperature_c Pointer to store temperature in Celsius.
 * @param humidity_rh Pointer to store relative humidity in percentage.
 *
 * @return ESP_OK on success, otherwise an ESP-IDF error code.
 */
esp_err_t sht20_read(float *temperature_c, float *humidity_rh);

#endif
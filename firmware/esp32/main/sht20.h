#ifndef SHT20_H
#define SHT20_H

#include "esp_err.h"

esp_err_t sht20_init(void);
esp_err_t sht20_read(float *temperature_c, float *humidity_rh);

#endif
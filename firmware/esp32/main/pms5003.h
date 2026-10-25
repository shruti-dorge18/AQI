#ifndef PMS5003_H
#define PMS5003_H

#include "esp_err.h"
#include <stdint.h>

esp_err_t pms5003_init(void);
esp_err_t pms5003_read(uint16_t *pm25, uint16_t *pm10);

#endif
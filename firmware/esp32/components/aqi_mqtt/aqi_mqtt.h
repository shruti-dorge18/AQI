#ifndef AQI_MQTT_H
#define AQI_MQTT_H

#include "esp_err.h"

/* Starts the MQTT client and the persistent upload-queue worker. */
esp_err_t aqi_mqtt_start(void);

#endif

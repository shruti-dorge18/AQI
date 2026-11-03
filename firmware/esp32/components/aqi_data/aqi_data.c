#include <stddef.h>
#include "aqi_data.h"

#include "freertos/FreeRTOS.h"
#include "freertos/portmacro.h"

static aqi_data_t latest_data;
static bool data_available = false;

static portMUX_TYPE aqi_data_lock = portMUX_INITIALIZER_UNLOCKED;

void aqi_data_publish(const aqi_data_t *data)
{
    if (data == NULL) {
        return;
    }

    portENTER_CRITICAL(&aqi_data_lock);

    latest_data = *data;
    data_available = true;

    portEXIT_CRITICAL(&aqi_data_lock);
}

bool aqi_data_get_latest(aqi_data_t *data)
{
    if (data == NULL) {
        return false;
    }

    bool available;

    portENTER_CRITICAL(&aqi_data_lock);

    available = data_available;

    if (available) {
        *data = latest_data;
    }

    portEXIT_CRITICAL(&aqi_data_lock);

    return available;
}

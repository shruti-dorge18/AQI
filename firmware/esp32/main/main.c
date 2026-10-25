#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "esp_err.h"

#include "sht20.h"
#include "pms5003.h"

static const char *TAG = "AQI";

void app_main(void)
{
    if (sht20_init() != ESP_OK) {
        ESP_LOGE(TAG, "SHT20 initialization failed");
        return;
    }

    if (pms5003_init() != ESP_OK) {
        ESP_LOGE(TAG, "PMS5003 initialization failed");
        return;
    }

    ESP_LOGI(TAG, "Sensor drivers initialized");

    while (1) {
        float temperature, humidity;
        uint16_t pm25, pm10;

        esp_err_t sht_err = sht20_read(&temperature, &humidity);
        esp_err_t pms_err = pms5003_read(&pm25, &pm10);

        if (sht_err == ESP_OK && pms_err == ESP_OK) {
            ESP_LOGI(TAG,
                "PM2.5: %u | PM10: %u ug/m3 | Temp: %.2f C | RH: %.2f%%",
                (unsigned)pm25, (unsigned)pm10,
                (double)temperature, (double)humidity);
        } else {
            ESP_LOGW(TAG, "Sensor read error: SHT20=%s PMS5003=%s",
                esp_err_to_name(sht_err),
                esp_err_to_name(pms_err));
        }

        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <stdbool.h>
#include <stdint.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/event_groups.h"

#include "esp_log.h"
#include "esp_err.h"
#include "esp_event.h"
#include "esp_netif.h"
#include "esp_wifi.h"
#include "esp_sntp.h"

#include "sht20.h"
#include "pms5003.h"
#include "aqi_storage.h"
#include "wifi_config.h"

static const char *TAG = "AQI";

static EventGroupHandle_t wifi_event_group;
static const int WIFI_CONNECTED_BIT = BIT0;

static bool ntp_started = false;

static bool is_time_valid(void)
{
    time_t now = time(NULL);
    return now > 1767225600; // 2026-01-01 00:00:00 UTC
}

static void wifi_event_handler(
    void *arg,
    esp_event_base_t event_base,
    int32_t event_id,
    void *event_data)
{
    if (event_base == WIFI_EVENT &&
        event_id == WIFI_EVENT_STA_START)
    {
        esp_wifi_connect();
    }
    else if (event_base == WIFI_EVENT &&
             event_id == WIFI_EVENT_STA_DISCONNECTED)
    {
        xEventGroupClearBits(wifi_event_group, WIFI_CONNECTED_BIT);

        ESP_LOGW(TAG, "Wi-Fi disconnected; retrying");
        esp_wifi_connect();
    }
    else if (event_base == IP_EVENT &&
             event_id == IP_EVENT_STA_GOT_IP)
    {
        xEventGroupSetBits(wifi_event_group, WIFI_CONNECTED_BIT);
        ESP_LOGI(TAG, "Wi-Fi connected");

        if (!ntp_started)
        {
            setenv("TZ", "IST-5:30", 1);
            tzset();

            esp_sntp_setoperatingmode(SNTP_OPMODE_POLL);
            esp_sntp_setservername(0, "pool.ntp.org");
            esp_sntp_init();

            ntp_started = true;
            ESP_LOGI(TAG, "NTP synchronization started");
        }
    }
}

static esp_err_t wifi_init(void)
{
    wifi_event_group = xEventGroupCreate();

    if (wifi_event_group == NULL)
    {
        return ESP_ERR_NO_MEM;
    }

    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());

    esp_netif_create_default_wifi_sta();

    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));

    ESP_ERROR_CHECK(esp_event_handler_register(
        WIFI_EVENT, ESP_EVENT_ANY_ID, &wifi_event_handler, NULL));

    ESP_ERROR_CHECK(esp_event_handler_register(
        IP_EVENT, IP_EVENT_STA_GOT_IP, &wifi_event_handler, NULL));

    wifi_config_t wifi_config = {0};

    snprintf((char *)wifi_config.sta.ssid,
             sizeof(wifi_config.sta.ssid),
             "%s", WIFI_SSID);

    snprintf((char *)wifi_config.sta.password,
             sizeof(wifi_config.sta.password),
             "%s", WIFI_PASSWORD);

    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));

    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &wifi_config));

    ESP_ERROR_CHECK(esp_wifi_start());

    return ESP_OK;
}

void app_main(void)
{
    if (aqi_storage_init() != ESP_OK)
    {
        ESP_LOGE(TAG, "Storage initialization failed");
        return;
    }

    esp_err_t wifi_err = wifi_init();

    if (wifi_err != ESP_OK)
    {
        ESP_LOGE(TAG, "Wi-Fi initialization failed: %s",
                 esp_err_to_name(wifi_err));
    }

    if (sht20_init() != ESP_OK)
    {
        ESP_LOGE(TAG, "SHT20 initialization failed");
        return;
    }

    if (pms5003_init() != ESP_OK)
    {
        ESP_LOGE(TAG, "PMS5003 initialization failed");
        return;
    }

    ESP_LOGI(TAG, "Sensors and storage initialized");

    while (1)
    {
        float temperature = 0.0f;
        float humidity = 0.0f;
        uint16_t pm25 = 0;
        uint16_t pm10 = 0;

        esp_err_t sht_err = sht20_read(&temperature, &humidity);
        esp_err_t pms_err = pms5003_read(&pm25, &pm10);

        if (sht_err == ESP_OK && pms_err == ESP_OK)
        {
            if (!is_time_valid())
            {
                ESP_LOGW(TAG, "Clock not synchronized; skipping reading");
            }
            else
            {
                time_t now = time(NULL);

                aqi_reading_t reading = {
                    .timestamp = (uint32_t)now,
                    .pm25 = pm25,
                    .pm10 = pm10,
                    .temperature = temperature,
                    .humidity = humidity};

                esp_err_t save_err = aqi_storage_save(&reading);

                ESP_LOGI(TAG,
                         "PM2.5: %u | PM10: %u | Temp: %.2f C | RH: %.2f%%",
                         (unsigned)pm25,
                         (unsigned)pm10,
                         (double)temperature,
                         (double)humidity);

                if (save_err == ESP_OK)
                {
                    ESP_LOGI(TAG, "Reading saved locally");
                }
                else
                {
                    ESP_LOGE(TAG, "Storage error: %s",
                             esp_err_to_name(save_err));
                }
            }
        }
        else
        {
            ESP_LOGW(TAG, "Sensor error: SHT20=%s PMS5003=%s",
                     esp_err_to_name(sht_err),
                     esp_err_to_name(pms_err));
        }

        vTaskDelay(pdMS_TO_TICKS(60000));
    }
}
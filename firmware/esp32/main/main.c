#define AQI_LITTLEFS_PROVISIONING 0

#include "esp_log.h"
#include "esp_err.h"

#if AQI_LITTLEFS_PROVISIONING

#include "esp_littlefs.h"

#define STORAGE_PARTITION "storage"

static const char *TAG = "AQI_PROVISION";

void app_main(void)
{
    ESP_LOGW(TAG, "LITTLEFS PROVISIONING MODE");
    ESP_LOGW(TAG, "Formatting partition: %s", STORAGE_PARTITION);
    ESP_LOGW(TAG, "All existing data in this partition will be erased.");

    esp_err_t err = esp_littlefs_format(STORAGE_PARTITION);

    if (err != ESP_OK) {
        ESP_LOGE(TAG, "LittleFS formatting failed: %s",
                 esp_err_to_name(err));
        return;
    }

    ESP_LOGI(TAG, "LittleFS formatting completed successfully.");
}

#else

#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <stdbool.h>
#include <stdint.h>
#include <sys/time.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/event_groups.h"

#include "esp_event.h"
#include "esp_netif.h"
#include "esp_wifi.h"
#include "esp_sntp.h"

#include "sht20.h"
#include "pms5003.h"
#include "aqi_storage.h"
#include "aqi_history.h"
#include "aqi_calculation.h"
#include "aqi_data.h"
#include "wifi_config.h"
#include "aqi_mqtt.h"

static const char *TAG = "AQI";

static EventGroupHandle_t wifi_event_group;

static const int WIFI_CONNECTED_BIT = BIT0;

static bool ntp_started = false;
static volatile bool ntp_time_synced = false;

static bool pms_initialized = false;
static bool sht_initialized = false;


/* NTP synchronization callback. */
static void time_sync_notification_cb(struct timeval *tv)
{
    (void)tv;

    ntp_time_synced = true;

    ESP_LOGI(TAG, "System time synchronized with NTP");
}


/* Verify system time. */
static bool is_time_valid(void)
{
    time_t now = time(NULL);

    return ntp_time_synced && now > 1767225600;
}


/* Wi-Fi event handler. */
static void wifi_event_handler(
    void *arg,
    esp_event_base_t event_base,
    int32_t event_id,
    void *event_data)
{
    (void)arg;
    (void)event_data;

    if (event_base == WIFI_EVENT &&
        event_id == WIFI_EVENT_STA_START) {

        esp_wifi_connect();

    } else if (event_base == WIFI_EVENT &&
               event_id == WIFI_EVENT_STA_DISCONNECTED) {

        xEventGroupClearBits(
            wifi_event_group,
            WIFI_CONNECTED_BIT
        );

        ESP_LOGW(TAG, "Wi-Fi disconnected; reconnecting");

        esp_wifi_connect();

    } else if (event_base == IP_EVENT &&
               event_id == IP_EVENT_STA_GOT_IP) {

        xEventGroupSetBits(
            wifi_event_group,
            WIFI_CONNECTED_BIT
        );

        ESP_LOGI(TAG, "Wi-Fi connected");

        if (!ntp_started) {

            setenv("TZ", "IST-5:30", 1);
            tzset();

            esp_sntp_setoperatingmode(SNTP_OPMODE_POLL);
            esp_sntp_setservername(0, "pool.ntp.org");

            esp_sntp_set_time_sync_notification_cb(
                time_sync_notification_cb
            );

            esp_sntp_init();

            ntp_started = true;

            ESP_LOGI(TAG, "NTP synchronization started");
        }
    }
}


/* Initialize Wi-Fi. */
static esp_err_t wifi_init(void)
{
    wifi_event_group = xEventGroupCreate();

    if (wifi_event_group == NULL) {
        return ESP_ERR_NO_MEM;
    }

    esp_err_t err = esp_netif_init();

    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) {
        goto cleanup_event_group;
    }

    err = esp_event_loop_create_default();

    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) {
        goto cleanup_event_group;
    }

    esp_netif_t *sta_netif = esp_netif_create_default_wifi_sta();

    if (sta_netif == NULL) {
        err = ESP_FAIL;
        goto cleanup_event_group;
    }

    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();

    err = esp_wifi_init(&cfg);

    if (err != ESP_OK) {
        goto cleanup_event_group;
    }

    err = esp_event_handler_register(
        WIFI_EVENT,
        ESP_EVENT_ANY_ID,
        wifi_event_handler,
        NULL
    );

    if (err != ESP_OK) {
        goto cleanup_wifi;
    }

    err = esp_event_handler_register(
        IP_EVENT,
        IP_EVENT_STA_GOT_IP,
        wifi_event_handler,
        NULL
    );

    if (err != ESP_OK) {
        goto cleanup_wifi_handlers;
    }

    wifi_config_t wifi_config = {0};

    snprintf(
        (char *)wifi_config.sta.ssid,
        sizeof(wifi_config.sta.ssid),
        "%s",
        WIFI_SSID
    );

    snprintf(
        (char *)wifi_config.sta.password,
        sizeof(wifi_config.sta.password),
        "%s",
        WIFI_PASSWORD
    );

    err = esp_wifi_set_mode(WIFI_MODE_STA);

    if (err != ESP_OK) {
        goto cleanup_all_handlers;
    }

    err = esp_wifi_set_config(WIFI_IF_STA, &wifi_config);

    if (err != ESP_OK) {
        goto cleanup_all_handlers;
    }

    err = esp_wifi_start();

    if (err != ESP_OK) {
        goto cleanup_all_handlers;
    }

    ESP_LOGI(TAG, "Wi-Fi station started");

    return ESP_OK;


cleanup_all_handlers:

    esp_event_handler_unregister(
        IP_EVENT,
        IP_EVENT_STA_GOT_IP,
        wifi_event_handler
    );

cleanup_wifi_handlers:

    esp_event_handler_unregister(
        WIFI_EVENT,
        ESP_EVENT_ANY_ID,
        wifi_event_handler
    );

cleanup_wifi:

    esp_wifi_deinit();

cleanup_event_group:

    vEventGroupDelete(wifi_event_group);
    wifi_event_group = NULL;

    return err;
}


/* Publish latest data in logs. */
static void log_aqi_data(const aqi_data_t *data)
{
    ESP_LOGI(TAG, "========== AQI DATA ==========");

    ESP_LOGI(TAG, "Timestamp: %lu",
             (unsigned long)data->timestamp);

    ESP_LOGI(TAG, "Particulate available: %s",
             data->particulate_available ? "YES" : "NO");

    if (data->particulate_available) {
        ESP_LOGI(TAG, "PM2.5: %.2f ug/m3 | PM10: %.2f ug/m3",
                 (double)data->pm25,
                 (double)data->pm10);
    }

    ESP_LOGI(TAG, "Environment available: %s",
             data->environment_available ? "YES" : "NO");

    if (data->environment_available) {
        ESP_LOGI(TAG, "Temperature: %.2f C | Humidity: %.2f%%",
                 (double)data->temperature,
                 (double)data->humidity);
    }

    ESP_LOGI(TAG, "AQI available: %s",
             data->aqi_available ? "YES" : "NO");

    if (data->aqi_available) {
        ESP_LOGI(TAG,
                 "24h PM2.5 average: %u | PM10 average: %u | AQI: %u",
                 (unsigned)data->pm25_average,
                 (unsigned)data->pm10_average,
                 (unsigned)data->aqi);
    } else {
        ESP_LOGI(TAG, "Valid historical minutes: %u",
                 (unsigned)data->valid_minutes);
    }

    ESP_LOGI(TAG, "==============================");
}


/* Main application. */
void app_main(void)
{
    esp_err_t err = aqi_storage_init();

    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Storage initialization failed: %s",
                 esp_err_to_name(err));
        return;
    }

    ESP_LOGI(TAG, "Storage initialized");

    err = wifi_init();

    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Wi-Fi initialization failed: %s",
                 esp_err_to_name(err));
    }

    /*
     * Start MQTT after Wi-Fi initialization. ESP-MQTT handles reconnects;
     * the upload worker waits for a broker connection before draining queue.
     */
    err = aqi_mqtt_start();

    if (err != ESP_OK) {
        ESP_LOGE(TAG, "MQTT startup failed: %s", esp_err_to_name(err));
    }

    /* Initialize sensors independently. */
    err = pms5003_init();

    if (err == ESP_OK) {
        pms_initialized = true;
        ESP_LOGI(TAG, "PMS5003 initialized");
    } else {
        ESP_LOGE(TAG, "PMS5003 initialization failed: %s",
                 esp_err_to_name(err));
    }

    err = sht20_init();

    if (err == ESP_OK) {
        sht_initialized = true;
        ESP_LOGI(TAG, "SHT20 initialized");
    } else {
        ESP_LOGE(TAG, "SHT20 initialization failed: %s",
                 esp_err_to_name(err));
    }

    ESP_LOGI(TAG, "Operation AQI firmware started");

    TickType_t last_wake_time = xTaskGetTickCount();

    while (1) {

        float temperature = 0.0f;
        float humidity = 0.0f;

        uint16_t pm25 = 0;
        uint16_t pm10 = 0;

        esp_err_t pms_err = ESP_FAIL;
        esp_err_t sht_err = ESP_FAIL;

        aqi_data_t output = {0};


        /* Retry PMS5003 initialization if required. */
        if (!pms_initialized) {

            pms_err = pms5003_init();

            if (pms_err == ESP_OK) {
                pms_initialized = true;
                ESP_LOGI(TAG, "PMS5003 initialized successfully");
            }
        }


        /* Read PMS5003. */
        if (pms_initialized) {
            pms_err = pms5003_read(&pm25, &pm10);
        }


        /* Retry SHT20 initialization if required. */
        if (!sht_initialized) {

            sht_err = sht20_init();

            if (sht_err == ESP_OK) {
                sht_initialized = true;
                ESP_LOGI(TAG, "SHT20 initialized successfully");
            }
        }


        /* Read SHT20. */
        if (sht_initialized) {
            sht_err = sht20_read(&temperature, &humidity);
        }


        /* Populate valid sensor readings. */
        if (pms_err == ESP_OK) {

            output.pm25 = (float)pm25;
            output.pm10 = (float)pm10;
            output.particulate_available = true;

        } else {

            ESP_LOGW(TAG, "PMS5003 reading failed: %s",
                     esp_err_to_name(pms_err));
        }


        if (sht_err == ESP_OK) {

            output.temperature = temperature;
            output.humidity = humidity;
            output.environment_available = true;

        } else {

            ESP_LOGW(TAG, "SHT20 reading failed: %s",
                     esp_err_to_name(sht_err));
        }


        /* Timestamp-dependent operations. */
        if (is_time_valid()) {

            time_t now = time(NULL);
            output.timestamp = (uint32_t)now;


            /* Save particulate history when a valid reading is available. */
            if (pms_err == ESP_OK) {

                esp_err_t history_err = aqi_history_save(
                    output.timestamp,
                    pm25,
                    pm10
                );

                if (history_err != ESP_OK) {
                    ESP_LOGE(TAG, "History save failed: %s",
                             esp_err_to_name(history_err));
                }
            }


            /* Calculate AQI using available historical data. */
            aqi_history_average_t average = {0};

            esp_err_t average_err = aqi_history_get_average(
                output.timestamp,
                &average
            );

            output.valid_minutes = average.valid_minutes;


            if (average_err == ESP_OK) {

                output.pm25_average = average.pm25_average;
                output.pm10_average = average.pm10_average;

                uint16_t final_aqi = 0;

                esp_err_t aqi_err = aqi_calculate(
                    (float)average.pm25_average,
                    (float)average.pm10_average,
                    &final_aqi
                );

                if (aqi_err == ESP_OK) {

                    output.aqi = final_aqi;
                    output.aqi_available = true;

                } else {

                    ESP_LOGE(TAG, "AQI calculation failed: %s",
                             esp_err_to_name(aqi_err));
                }

            } else if (average_err == ESP_ERR_INVALID_STATE) {

                ESP_LOGW(TAG, "Insufficient history: %u valid minutes",
                         (unsigned)average.valid_minutes);

            } else {

                ESP_LOGE(TAG, "History average failed: %s",
                         esp_err_to_name(average_err));
            }


            /* Queue complete sensor readings. */
            if (pms_err == ESP_OK && sht_err == ESP_OK) {

                aqi_reading_t reading = {
                    .timestamp = output.timestamp,
                    .pm25 = pm25,
                    .pm10 = pm10,
                    .temperature = temperature,
                    .humidity = humidity
                };

                esp_err_t save_err = aqi_storage_save(&reading);

                if (save_err != ESP_OK) {

                    ESP_LOGE(TAG, "Upload queue save failed: %s",
                             esp_err_to_name(save_err));

                } else {

                    ESP_LOGI(TAG, "Reading saved to upload queue");
                }
            }

        } else {

            ESP_LOGW(TAG,
                     "NTP not synchronized; timestamped storage skipped");
        }


        /* Publish latest data for other components. */
        aqi_data_publish(&output);

        log_aqi_data(&output);


        /* One sampling cycle every 60 seconds. */
        vTaskDelayUntil(
            &last_wake_time,
            pdMS_TO_TICKS(60000)
        );
    }
}

#endif

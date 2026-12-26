#include "aqi_mqtt.h"

#include <stdio.h>
#include <stdbool.h>

#include "esp_log.h"
#include "esp_event.h"
#include "esp_crt_bundle.h"
#include "mqtt_client.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"

#include "aqi_storage.h"
#include "mqtt_config.h"

static const char *TAG = "AQI_MQTT";

#define MQTT_TOPIC "airquality/" MQTT_SITE_ID "/sensors"
#define MQTT_QOS 1
#define MQTT_ACK_TIMEOUT_MS 20000
#define MQTT_RETRY_DELAY_MS 5000

static esp_mqtt_client_handle_t s_client;
static SemaphoreHandle_t s_puback_sem;
static volatile bool s_connected;
static volatile int s_pending_msg_id = -1;
static volatile int s_last_acked_msg_id = -1;


/*
 * Publish a stored sensor reading to the MQTT broker.
 *
 * AQI is read from the persistent reading queue.
 * No historical averaging or AQI recalculation is performed.
 */
static esp_err_t publish_reading(
    const aqi_reading_t *reading,
    int *message_id)
{
    if (reading == NULL || message_id == NULL || s_client == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    char payload[512];
    int length;

    length = snprintf(
        payload,
        sizeof(payload),
        "{\"site_id\":\"%s\",\"device_id\":\"%s\","
        "\"SITE\":\"%s\",\"LONGITUDE\":%.8f,\"LATITUDE\":%.8f,"
        "\"timestamp\":\"%s\",\"pm25\":%u,\"pm10\":%u",
        MQTT_SITE_ID,
        MQTT_DEVICE_ID,
        MQTT_SITE_NAME,
        (double)MQTT_LONGITUDE,
        (double)MQTT_LATITUDE,
        reading->timestamp,
        (unsigned)reading->pm25,
        (unsigned)reading->pm10
    );

    if (length < 0 || (size_t)length >= sizeof(payload)) {
        return ESP_ERR_INVALID_SIZE;
    }

    size_t used = (size_t)length;
    if (reading->aqi_available) {
        length = snprintf(payload + used, sizeof(payload) - used,
                          ",\"aqi\":%u", (unsigned)reading->aqi);
    } else {
        length = snprintf(payload + used, sizeof(payload) - used,
                          ",\"aqi\":null");
    }
    if (length < 0 || (size_t)length >= sizeof(payload) - used) {
        return ESP_ERR_INVALID_SIZE;
    }
    used += (size_t)length;

    if (reading->environment_available) {
        length = snprintf(payload + used, sizeof(payload) - used,
                          ",\"temperature\":%.2f,\"humidity\":%.2f",
                          (double)reading->temperature,
                          (double)reading->humidity);
    } else {
        length = snprintf(payload + used, sizeof(payload) - used,
                          ",\"temperature\":null,\"humidity\":null");
    }
    if (length < 0 || (size_t)length >= sizeof(payload) - used) {
        return ESP_ERR_INVALID_SIZE;
    }
    used += (size_t)length;

    if (used + 2 > sizeof(payload)) {
        return ESP_ERR_INVALID_SIZE;
    }
    payload[used++] = '}';
    payload[used] = '\0';

    int id = esp_mqtt_client_publish(
        s_client,
        MQTT_TOPIC,
        payload,
        (int)used,
        MQTT_QOS,
        0
    );

    if (id < 0) {
        ESP_LOGW(TAG, "MQTT publish could not be queued");
        return ESP_FAIL;
    }

    *message_id = id;

    ESP_LOGI(
        TAG,
        "Queued MQTT message id=%d, topic=%s, timestamp=%s, AQI=%u",
        id,
        MQTT_TOPIC,
        reading->timestamp,
        (unsigned)reading->aqi
    );

    return ESP_OK;
}


static void mqtt_event_handler(
    void *handler_args,
    esp_event_base_t base,
    int32_t event_id,
    void *event_data)
{
    (void)handler_args;
    (void)base;

    esp_mqtt_event_handle_t event =
        (esp_mqtt_event_handle_t)event_data;

    switch ((esp_mqtt_event_id_t)event_id) {

    case MQTT_EVENT_CONNECTED:
        s_connected = true;
        ESP_LOGI(TAG, "Connected to EMQX Cloud");
        break;

    case MQTT_EVENT_DISCONNECTED:
        s_connected = false;
        s_pending_msg_id = -1;

        ESP_LOGW(
            TAG,
            "Disconnected from MQTT broker; client will reconnect"
        );
        break;

    case MQTT_EVENT_PUBLISHED:

        s_last_acked_msg_id = event->msg_id;

        if (event->msg_id == s_pending_msg_id &&
            s_puback_sem != NULL) {

            s_pending_msg_id = -1;
            xSemaphoreGive(s_puback_sem);
        }

        ESP_LOGD(
            TAG,
            "QoS acknowledgement received, msg_id=%d",
            event->msg_id
        );

        break;

    case MQTT_EVENT_ERROR:
        ESP_LOGE(TAG, "MQTT transport/protocol error");
        break;

    default:
        break;
    }
}


/*
 * Remove a queue record only after receiving MQTT QoS 1 PUBACK.
 *
 * If acknowledgement is not received, the record remains on the SD queue
 * and will be retried.
 */
static void upload_worker(void *arg)
{
    (void)arg;

    for (;;) {

        if (!s_connected) {
            vTaskDelay(pdMS_TO_TICKS(1000));
            continue;
        }

        uint32_t count = 0;

        esp_err_t err = aqi_storage_get_count(&count);

        if (err != ESP_OK || count == 0) {
            vTaskDelay(pdMS_TO_TICKS(2000));
            continue;
        }

        aqi_reading_t reading = {0};

        err = aqi_storage_get(0, &reading);

        if (err != ESP_OK) {

            ESP_LOGE(
                TAG,
                "Unable to read oldest queued record: %s",
                esp_err_to_name(err)
            );

            vTaskDelay(pdMS_TO_TICKS(MQTT_RETRY_DELAY_MS));
            continue;
        }

        (void)xSemaphoreTake(s_puback_sem, 0);

        s_last_acked_msg_id = -1;

        int message_id = -1;

        err = publish_reading(&reading, &message_id);

        if (err != ESP_OK) {
            vTaskDelay(pdMS_TO_TICKS(MQTT_RETRY_DELAY_MS));
            continue;
        }

        s_pending_msg_id = message_id;

        /*
         * Handle the case where PUBACK arrives before
         * s_pending_msg_id is assigned.
         */
        bool already_acked =
            (s_last_acked_msg_id == message_id);

        if (already_acked) {
            s_pending_msg_id = -1;
        }

        if (already_acked ||
            xSemaphoreTake(
                s_puback_sem,
                pdMS_TO_TICKS(MQTT_ACK_TIMEOUT_MS)
            ) == pdTRUE) {

            err = aqi_storage_remove_oldest();

            if (err == ESP_OK) {

                ESP_LOGI(
                    TAG,
                    "QoS 1 acknowledged; oldest queue record removed"
                );

            } else {

                ESP_LOGE(
                    TAG,
                    "PUBACK received but queue removal failed: %s",
                    esp_err_to_name(err)
                );
            }

            vTaskDelay(pdMS_TO_TICKS(250));

        } else {

            s_pending_msg_id = -1;

            ESP_LOGW(
                TAG,
                "No PUBACK for msg_id=%d; keeping record for retry",
                message_id
            );

            vTaskDelay(pdMS_TO_TICKS(MQTT_RETRY_DELAY_MS));
        }
    }
}


esp_err_t aqi_mqtt_start(void)
{
    if (s_client != NULL) {
        return ESP_ERR_INVALID_STATE;
    }

    s_puback_sem = xSemaphoreCreateBinary();

    if (s_puback_sem == NULL) {
        return ESP_ERR_NO_MEM;
    }

    const esp_mqtt_client_config_t config = {
        .broker = {
            .address = {
                .uri = MQTT_BROKER_URI,
            },
            .verification = {
                .crt_bundle_attach = esp_crt_bundle_attach,
            },
        },

        .credentials = {
            .username = MQTT_USERNAME,
            .authentication = {
                .password = MQTT_PASSWORD,
            },
            .client_id = MQTT_CLIENT_ID,
        },

        .session = {
            .keepalive = 60,
            .disable_clean_session = false,
        },

        .network = {
            .reconnect_timeout_ms = 5000,
        },
    };

    s_client = esp_mqtt_client_init(&config);

    if (s_client == NULL) {

        vSemaphoreDelete(s_puback_sem);
        s_puback_sem = NULL;

        return ESP_FAIL;
    }

    esp_err_t err = esp_mqtt_client_register_event(
        s_client,
        ESP_EVENT_ANY_ID,
        mqtt_event_handler,
        NULL
    );

    if (err != ESP_OK) {

        esp_mqtt_client_destroy(s_client);
        s_client = NULL;

        vSemaphoreDelete(s_puback_sem);
        s_puback_sem = NULL;

        return err;
    }

    err = esp_mqtt_client_start(s_client);

    if (err != ESP_OK) {

        esp_mqtt_client_destroy(s_client);
        s_client = NULL;

        vSemaphoreDelete(s_puback_sem);
        s_puback_sem = NULL;

        return err;
    }

    BaseType_t task_ok = xTaskCreate(
        upload_worker,
        "aqi_mqtt_upload",
        6144,
        NULL,
        5,
        NULL
    );

    if (task_ok != pdPASS) {

        esp_mqtt_client_stop(s_client);
        esp_mqtt_client_destroy(s_client);
        s_client = NULL;

        vSemaphoreDelete(s_puback_sem);
        s_puback_sem = NULL;

        return ESP_ERR_NO_MEM;
    }

    ESP_LOGI(
        TAG,
        "MQTT client started; publishing to %s at QoS %d",
        MQTT_TOPIC,
        MQTT_QOS
    );

    return ESP_OK;
}

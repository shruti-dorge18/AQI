#include "aqi_history.h"

#include <stdio.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <errno.h>

#include "esp_log.h"

#ifndef AQI_HISTORY_FILE
#define AQI_HISTORY_FILE "/littlefs/aqi_history.bin"
#endif

#define HISTORY_MAGIC   0x41514831U
#define HISTORY_VERSION 1U

#define SECONDS_PER_MINUTE 60U
#define HISTORY_WINDOW_SECONDS \
    (AQI_HISTORY_WINDOW_MINUTES * SECONDS_PER_MINUTE)

#define MIN_VALID_SPAN_SECONDS (16U * 60U * 60U)

static const char *TAG = "AQI_HISTORY";

typedef struct {
    uint32_t magic;
    uint32_t timestamp;
    uint16_t version;
    uint16_t reserved;
    uint16_t pm25;
    uint16_t pm10;
    uint32_t crc;
} history_record_t;

_Static_assert(sizeof(history_record_t) == 20,
               "Unexpected history record size");

/* CRC-32 for record integrity. */
static uint32_t calculate_crc(const void *data, size_t length)
{
    const uint8_t *bytes = data;
    uint32_t crc = 0xFFFFFFFFU;

    for (size_t i = 0; i < length; i++) {
        crc ^= bytes[i];

        for (int bit = 0; bit < 8; bit++) {
            crc = (crc >> 1) ^
                  ((crc & 1U) ? 0xEDB88320U : 0U);
        }
    }

    return ~crc;
}

/* Prepare a new history file with 1440 empty slots. */
static esp_err_t create_history_file(void)
{
    FILE *file = fopen(AQI_HISTORY_FILE, "wb");

    if (file == NULL) {
        ESP_LOGE(TAG, "Unable to create history file");
        return ESP_FAIL;
    }

    history_record_t empty_record = {0};

    for (uint32_t i = 0;
         i < AQI_HISTORY_WINDOW_MINUTES;
         i++) {

        if (fwrite(&empty_record, 1, sizeof(empty_record), file)
            != sizeof(empty_record)) {
            fclose(file);
            return ESP_FAIL;
        }
    }

    int flush_result = fflush(file);
    int close_result = fclose(file);

    if (flush_result != 0 || close_result != 0) {
        return ESP_FAIL;
    }

    ESP_LOGI(TAG, "Created 24-hour history file");
    return ESP_OK;
}

/* Open and verify the history file. */
static esp_err_t open_history_file(FILE **file)
{
    if (file == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    *file = fopen(AQI_HISTORY_FILE, "r+b");

    if (*file == NULL) {
        if (errno != ENOENT) {
            ESP_LOGE(TAG, "Unable to open history file");
            return ESP_FAIL;
        }

        esp_err_t err = create_history_file();

        if (err != ESP_OK) {
            return err;
        }

        *file = fopen(AQI_HISTORY_FILE, "r+b");

        if (*file == NULL) {
            return ESP_FAIL;
        }
    }

    if (fseek(*file, 0, SEEK_END) != 0) {
        fclose(*file);
        *file = NULL;
        return ESP_FAIL;
    }

    long expected_size =
        (long)AQI_HISTORY_WINDOW_MINUTES * sizeof(history_record_t);

    if (ftell(*file) != expected_size) {
        ESP_LOGE(TAG, "History file has unexpected size");
        fclose(*file);
        *file = NULL;
        return ESP_FAIL;
    }

    return ESP_OK;
}

/* Save a reading in its timestamp-based circular slot. */
esp_err_t aqi_history_save(
    uint32_t timestamp,
    uint16_t pm25,
    uint16_t pm10)
{
    if (timestamp == 0) {
        return ESP_ERR_INVALID_ARG;
    }

    uint32_t minute_timestamp =
        (timestamp / SECONDS_PER_MINUTE) * SECONDS_PER_MINUTE;

    uint32_t minute_number =
        minute_timestamp / SECONDS_PER_MINUTE;

    uint32_t slot =
        minute_number % AQI_HISTORY_WINDOW_MINUTES;

    FILE *file = NULL;

    esp_err_t err = open_history_file(&file);

    if (err != ESP_OK) {
        return err;
    }

    long offset = (long)slot * sizeof(history_record_t);

    history_record_t record = {
        .magic = HISTORY_MAGIC,
        .timestamp = minute_timestamp,
        .version = HISTORY_VERSION,
        .reserved = 0,
        .pm25 = pm25,
        .pm10 = pm10
    };

    record.crc = calculate_crc(
        &record,
        offsetof(history_record_t, crc)
    );

    if (fseek(file, offset, SEEK_SET) != 0) {
        fclose(file);
        return ESP_FAIL;
    }

    size_t written =
        fwrite(&record, 1, sizeof(record), file);

    int flush_result = fflush(file);
    int close_result = fclose(file);

    if (written != sizeof(record) ||
        flush_result != 0 ||
        close_result != 0) {

        ESP_LOGE(TAG, "Failed to save history reading");
        return ESP_FAIL;
    }

    return ESP_OK;
}

/* Calculate PM averages from the preceding 24 hours. */
esp_err_t aqi_history_get_average(
    uint32_t current_timestamp,
    aqi_history_average_t *average)
{
    if (current_timestamp == 0 || average == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    memset(average, 0, sizeof(*average));

    uint32_t current_minute =
        (current_timestamp / SECONDS_PER_MINUTE)
        * SECONDS_PER_MINUTE;

    /*
     * Include current minute and previous 1439 minutes.
     * Total: 1440 possible one-minute slots.
     */
    uint32_t window_start =
        (current_minute >= HISTORY_WINDOW_SECONDS)
        ? current_minute - HISTORY_WINDOW_SECONDS
              + SECONDS_PER_MINUTE
        : 0U;

    FILE *file = NULL;

    esp_err_t err = open_history_file(&file);

    if (err != ESP_OK) {
        return err;
    }

    uint64_t pm25_sum = 0;
    uint64_t pm10_sum = 0;

    uint16_t valid_count = 0;

    uint32_t oldest_timestamp = UINT32_MAX;
    uint32_t newest_timestamp = 0;

    for (uint32_t slot = 0;
         slot < AQI_HISTORY_WINDOW_MINUTES;
         slot++) {

        history_record_t record;

        long offset =
            (long)slot * sizeof(history_record_t);

        if (fseek(file, offset, SEEK_SET) != 0) {
            fclose(file);
            return ESP_FAIL;
        }

        if (fread(&record, 1, sizeof(record), file)
            != sizeof(record)) {
            fclose(file);
            return ESP_FAIL;
        }

        /* Ignore empty or invalid records. */
        if (record.magic != HISTORY_MAGIC) {
            continue;
        }

        if (record.version != HISTORY_VERSION) {
            continue;
        }

        uint32_t expected_crc = calculate_crc(
            &record,
            offsetof(history_record_t, crc)
        );

        if (record.crc != expected_crc) {
            continue;
        }

        if (record.timestamp % SECONDS_PER_MINUTE != 0) {
            continue;
        }

        /* Ignore records outside the 24-hour window. */
        if (record.timestamp < window_start ||
            record.timestamp > current_minute) {
            continue;
        }

        pm25_sum += record.pm25;
        pm10_sum += record.pm10;

        valid_count++;

        if (record.timestamp < oldest_timestamp) {
            oldest_timestamp = record.timestamp;
        }

        if (record.timestamp > newest_timestamp) {
            newest_timestamp = record.timestamp;
        }
    }

    fclose(file);

    average->valid_minutes = valid_count;

    if (valid_count > 0) {
        average->pm25_average =
            (uint16_t)(
                (pm25_sum + valid_count / 2U) / valid_count
            );

        average->pm10_average =
            (uint16_t)(
                (pm10_sum + valid_count / 2U) / valid_count
            );
    }

    ESP_LOGI(
        TAG,
        "Valid history readings: %u",
        (unsigned)valid_count
    );

    /* Require at least 960 valid readings. */
    if (valid_count < AQI_HISTORY_MIN_VALID_MINUTES) {
        ESP_LOGW(TAG, "Insufficient valid readings");
        return ESP_ERR_INVALID_STATE;
    }

    /* Require at least 16 hours between first and last reading. */
    if (newest_timestamp - oldest_timestamp
        < MIN_VALID_SPAN_SECONDS) {
        ESP_LOGW(TAG, "History does not cover 16 hours");
        return ESP_ERR_INVALID_STATE;
    }

    return ESP_OK;
}
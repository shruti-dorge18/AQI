#include "aqi_storage.h"

#include <stdio.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "esp_spiffs.h"
#include "esp_log.h"
#include "nvs.h"
#include "nvs_flash.h"

#define STORAGE_PATH "/spiffs"
#define STORAGE_FILE "/spiffs/readings.bin"
#define STORAGE_NAMESPACE "aqi_queue"
#define STORAGE_KEY "ack_count"
#define RECORD_MAGIC 0x41514931U
#define RECORD_VERSION 1U

static const char *TAG = "AQI_STORAGE";

typedef struct {
    uint32_t magic;
    uint16_t version;
    uint16_t payload_size;
    aqi_reading_t reading;
    uint32_t crc;
} stored_record_t;

/* CRC-32: detects incomplete or corrupted records. */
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

static esp_err_t get_ack_count(uint32_t *count)
{
    nvs_handle_t handle;
    esp_err_t err = nvs_open(STORAGE_NAMESPACE, NVS_READONLY, &handle);

    if (err == ESP_ERR_NVS_NOT_FOUND) {
        *count = 0;
        return ESP_OK;
    }

    if (err != ESP_OK) {
        return err;
    }

    err = nvs_get_u32(handle, STORAGE_KEY, count);
    nvs_close(handle);

    if (err == ESP_ERR_NVS_NOT_FOUND) {
        *count = 0;
        return ESP_OK;
    }

    return err;
}

static esp_err_t set_ack_count(uint32_t count)
{
    nvs_handle_t handle;
    esp_err_t err = nvs_open(STORAGE_NAMESPACE, NVS_READWRITE, &handle);

    if (err != ESP_OK) {
        return err;
    }

    err = nvs_set_u32(handle, STORAGE_KEY, count);

    if (err == ESP_OK) {
        err = nvs_commit(handle);
    }

    nvs_close(handle);
    return err;
}

/* Count and validate all complete records in the log. */
static esp_err_t get_total_count(uint32_t *count)
{
    if (count == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    *count = 0;

    FILE *file = fopen(STORAGE_FILE, "rb");

    if (file == NULL) {
        return ESP_OK;
    }

    stored_record_t record;

    while (1) {
        size_t bytes = fread(&record, 1, sizeof(record), file);

        if (bytes == 0 && feof(file)) {
            break;
        }

        /* An incomplete or damaged record must not be uploaded. */
        if (bytes != sizeof(record)) {
            fclose(file);
            ESP_LOGE(TAG, "Incomplete record in storage log");
            return ESP_FAIL;
        }

        uint32_t expected_crc =
            calculate_crc(&record, offsetof(stored_record_t, crc));

        if (record.magic != RECORD_MAGIC ||
            record.version != RECORD_VERSION ||
            record.payload_size != sizeof(aqi_reading_t) ||
            record.crc != expected_crc) {
            fclose(file);
            ESP_LOGE(TAG, "Record validation failed");
            return ESP_FAIL;
        }

        (*count)++;
    }

    if (ferror(file)) {
        fclose(file);
        return ESP_FAIL;
    }

    fclose(file);
    return ESP_OK;
}

esp_err_t aqi_storage_init(void)
{
    esp_err_t err = nvs_flash_init();

    if (err == ESP_ERR_NVS_NO_FREE_PAGES ||
        err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_LOGE(TAG, "NVS needs maintenance; refusing automatic erase");
        return err;
    }

    if (err != ESP_OK) {
        ESP_LOGE(TAG, "NVS initialization failed: %s",
                 esp_err_to_name(err));
        return err;
    }

    esp_vfs_spiffs_conf_t conf = {
        .base_path = STORAGE_PATH,
        .partition_label = "storage",
        .max_files = 2,
        .format_if_mount_failed = false
    };

    err = esp_vfs_spiffs_register(&conf);

    if (err != ESP_OK) {
        ESP_LOGE(TAG, "SPIFFS mount failed: %s", esp_err_to_name(err));
        return err;
    }

    size_t total_bytes = 0;
    size_t used_bytes = 0;

    err = esp_spiffs_info("storage", &total_bytes, &used_bytes);

    if (err != ESP_OK) {
        return err;
    }

    ESP_LOGI(TAG, "SPIFFS total: %u, used: %u, free: %u bytes",
             (unsigned)total_bytes,
             (unsigned)used_bytes,
             (unsigned)(total_bytes - used_bytes));

    uint32_t total = 0;
    uint32_t acknowledged = 0;

    err = get_total_count(&total);

    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Storage log needs recovery; refusing to overwrite it");
        return err;
    }

    err = get_ack_count(&acknowledged);

    if (err != ESP_OK) {
        return err;
    }

    /*
     * An empty log with a nonzero cursor can occur if power was lost
     * after truncation but before resetting the cursor.
     */
    if (total == 0 && acknowledged != 0) {
        err = set_ack_count(0);
        if (err != ESP_OK) {
            return err;
        }

        acknowledged = 0;
    }

    if (acknowledged > total) {
        ESP_LOGE(TAG, "Acknowledgement cursor exceeds log size");
        return ESP_FAIL;
    }

    ESP_LOGI(TAG, "Storage initialized; pending records: %u",
             (unsigned)(total - acknowledged));

    return ESP_OK;
}

esp_err_t aqi_storage_get_count(uint32_t *count)
{
    if (count == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    uint32_t total = 0;
    uint32_t acknowledged = 0;

    esp_err_t err = get_total_count(&total);

    if (err != ESP_OK) {
        return err;
    }

    err = get_ack_count(&acknowledged);

    if (err != ESP_OK) {
        return err;
    }

    if (acknowledged > total) {
        return ESP_FAIL;
    }

    *count = total - acknowledged;
    return ESP_OK;
}

esp_err_t aqi_storage_save(const aqi_reading_t *reading)
{
    if (reading == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    uint32_t pending = 0;
    esp_err_t err = aqi_storage_get_count(&pending);

    if (err != ESP_OK) {
        return err;
    }

    if (pending >= AQI_STORAGE_MAX_RECORDS) {
        ESP_LOGW(TAG, "Queue full; preserving pending readings");
        return ESP_ERR_NO_MEM;
    }

    stored_record_t record = {
        .magic = RECORD_MAGIC,
        .version = RECORD_VERSION,
        .payload_size = sizeof(aqi_reading_t),
        .reading = *reading
    };

    record.crc = calculate_crc(
        &record, offsetof(stored_record_t, crc));

    FILE *file = fopen(STORAGE_FILE, "ab");

    if (file == NULL) {
        return ESP_FAIL;
    }

    size_t written = fwrite(&record, 1, sizeof(record), file);
    int flush_result = fflush(file);
    int close_result = fclose(file);

    if (written != sizeof(record) ||
        flush_result != 0 ||
        close_result != 0) {
        ESP_LOGE(TAG, "Failed to write storage record");
        return ESP_FAIL;
    }

    return ESP_OK;
}

esp_err_t aqi_storage_get(uint32_t index, aqi_reading_t *reading)
{
    if (reading == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    uint32_t total = 0;
    uint32_t acknowledged = 0;

    esp_err_t err = get_total_count(&total);

    if (err != ESP_OK) {
        return err;
    }

    err = get_ack_count(&acknowledged);

    if (err != ESP_OK) {
        return err;
    }

    if (acknowledged > total) {
        return ESP_FAIL;
    }

    if (index >= total - acknowledged) {
        return ESP_ERR_NOT_FOUND;
    }

    uint32_t physical_index = acknowledged + index;

    FILE *file = fopen(STORAGE_FILE, "rb");

    if (file == NULL) {
        return ESP_FAIL;
    }

    if (fseek(file,
              (long)physical_index * sizeof(stored_record_t),
              SEEK_SET) != 0) {
        fclose(file);
        return ESP_FAIL;
    }

    stored_record_t record;

    size_t bytes = fread(&record, 1, sizeof(record), file);
    fclose(file);

    if (bytes != sizeof(record)) {
        return ESP_FAIL;
    }

    uint32_t expected_crc =
        calculate_crc(&record, offsetof(stored_record_t, crc));

    if (record.magic != RECORD_MAGIC ||
        record.version != RECORD_VERSION ||
        record.payload_size != sizeof(aqi_reading_t) ||
        record.crc != expected_crc) {
        return ESP_FAIL;
    }

    *reading = record.reading;
    return ESP_OK;
}

/*
 * Acknowledge the oldest record ONLY after the server confirms
 * successful receipt. No records are shifted or copied.
 */
esp_err_t aqi_storage_remove_oldest(void)
{
    uint32_t total = 0;
    uint32_t acknowledged = 0;

    esp_err_t err = get_total_count(&total);

    if (err != ESP_OK) {
        return err;
    }

    err = get_ack_count(&acknowledged);

    if (err != ESP_OK) {
        return err;
    }

    if (acknowledged >= total) {
        return ESP_ERR_NOT_FOUND;
    }

    acknowledged++;

    /* Persist the acknowledgement before attempting compaction. */
    err = set_ack_count(acknowledged);

    if (err != ESP_OK) {
        return err;
    }

    if (acknowledged == total) {
        /*
         * All records have been acknowledged. Truncating the log
         * cannot discard unacknowledged records.
         */
        FILE *file = fopen(STORAGE_FILE, "wb");

        if (file == NULL) {
            /* All records remain acknowledged in NVS. */
            return ESP_OK;
        }

        int flush_result = fflush(file);
        int close_result = fclose(file);

        if (flush_result != 0 || close_result != 0) {
            return ESP_FAIL;
        }

        err = set_ack_count(0);

        if (err != ESP_OK) {
            ESP_LOGW(TAG, "Log cleared; cursor reset will retry at startup");
        }
    }

    return ESP_OK;
}

esp_err_t aqi_storage_clear(void)
{
    /*
     * Do not silently delete pending readings.
     * Use server acknowledgements to retire records.
     */
    uint32_t count = 0;
    esp_err_t err = aqi_storage_get_count(&count);

    if (err != ESP_OK) {
        return err;
    }

    return count == 0 ? ESP_OK : ESP_ERR_INVALID_STATE;
}
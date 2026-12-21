#include "aqi_storage.h"

#include <stdbool.h>
#include <stdio.h>
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <errno.h>
#include <unistd.h>
#include <sys/stat.h>
#include <math.h>

#include "esp_littlefs.h"
#include "esp_log.h"
#include "esp_vfs_fat.h"
#include "driver/spi_master.h"
#include "sdmmc_cmd.h"
#include "nvs.h"
#include "nvs_flash.h"

#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

/* SD card SPI pins: standard VSPI routing for the ESP32. */
#ifndef AQI_SD_SPI_SCK_GPIO
#define AQI_SD_SPI_SCK_GPIO 18
#endif
#ifndef AQI_SD_SPI_MISO_GPIO
#define AQI_SD_SPI_MISO_GPIO 19
#endif
#ifndef AQI_SD_SPI_MOSI_GPIO
#define AQI_SD_SPI_MOSI_GPIO 23
#endif
#ifndef AQI_SD_SPI_CS_GPIO
#define AQI_SD_SPI_CS_GPIO 5
#endif

/* LittleFS remains available for the AQI 24-hour PM history. */
#define LITTLEFS_PATH "/littlefs"

#ifndef STORAGE_PATH
#define STORAGE_PATH "/sdcard"
#endif

#ifndef STORAGE_FILE
#define STORAGE_FILE STORAGE_PATH "/readings.bin"
#endif

#ifndef STORAGE_TEMP
#define STORAGE_TEMP STORAGE_PATH "/readings.tmp"
#endif

#ifndef STORAGE_BACKUP
#define STORAGE_BACKUP STORAGE_PATH "/readings.bak"
#endif

#define STORAGE_PARTITION "storage"

#define STORAGE_NAMESPACE "aqi_queue"
#define STORAGE_KEY "ack_count"
#define STORAGE_COMPACTION_KEY "compact_state"

#define RECORD_MAGIC 0x41514931U
#define RECORD_VERSION 3U

#define RECORD_SIZE 52U
#define RECORD_PAYLOAD_SIZE 40U
#define RECORD_CRC_OFFSET 48U

#define COMPACTION_ACK_THRESHOLD 50U
#define AQI_STORAGE_FLAG_AQI_AVAILABLE 0x0001U
#define AQI_STORAGE_FLAG_ENVIRONMENT_AVAILABLE 0x0002U

static const char *TAG = "AQI_STORAGE";

/* Mutex and initialization state */

static SemaphoreHandle_t s_storage_mutex = NULL;
static bool s_storage_initialized = false;
static uint32_t s_total_record_count = 0;
static bool s_littlefs_mounted = false;
static bool s_sd_mounted = false;
static sdmmc_card_t *s_sd_card = NULL;


/* --------------------------------------------------
   MUTEX HELPERS
   -------------------------------------------------- */

static esp_err_t storage_lock(void)
{
    if (s_storage_mutex == NULL) {
        return ESP_ERR_INVALID_STATE;
    }

    if (xSemaphoreTake(s_storage_mutex, portMAX_DELAY) != pdTRUE) {
        return ESP_FAIL;
    }

    return ESP_OK;
}


static void storage_unlock(void)
{
    if (s_storage_mutex != NULL) {
        xSemaphoreGive(s_storage_mutex);
    }
}


/* --------------------------------------------------
   EXPLICIT RECORD SERIALIZATION
   -------------------------------------------------- */

/*
 * ESP32 record layout (Version 3):
 *
 * Offset  Size  Field
 * 0       4     Magic
 * 4       2     Version
 * 6       2     Payload size
 * 8       26    ISO 8601 timestamp
 * 34      2     PM2.5
 * 36      2     PM10
 * 38      2     AQI (low 10 bits) and availability flags (high 2 bits)
 * 40      4     Temperature
 * 44      4     Humidity
 * 48      4     CRC32
 *
 * Total: 52 bytes.
 *
 * All records use explicit serialization
 * to maintain a consistent on-flash format.
 */

static void write_u16(uint8_t *buffer, uint16_t value)
{
    buffer[0] = (uint8_t)(value);
    buffer[1] = (uint8_t)(value >> 8);
}


static void write_u32(uint8_t *buffer, uint32_t value)
{
    buffer[0] = (uint8_t)(value);
    buffer[1] = (uint8_t)(value >> 8);
    buffer[2] = (uint8_t)(value >> 16);
    buffer[3] = (uint8_t)(value >> 24);
}


static uint16_t read_u16(const uint8_t *buffer)
{
    return (uint16_t)(
        (uint16_t)buffer[0] |
        ((uint16_t)buffer[1] << 8)
    );
}


static uint32_t read_u32(const uint8_t *buffer)
{
    return
        (uint32_t)buffer[0] |
        ((uint32_t)buffer[1] << 8) |
        ((uint32_t)buffer[2] << 16) |
        ((uint32_t)buffer[3] << 24);
}


/* --------------------------------------------------
   CRC32
   -------------------------------------------------- */

static uint32_t calculate_crc(
    const void *data,
    size_t length
)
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


/* --------------------------------------------------
   RECORD ENCODING AND DECODING
   -------------------------------------------------- */

static bool encode_record(
    const aqi_reading_t *reading,
    uint8_t record[RECORD_SIZE]
)
{
    if (reading == NULL || record == NULL) {
        return false;
    }

    if (!memchr(reading->timestamp, '\0',
                AQI_STORAGE_TIMESTAMP_LENGTH)) {
        return false;
    }

    if (reading->aqi_available && reading->aqi > 500U) {
        return false;
    }

    if (!isfinite(reading->temperature) ||
        !isfinite(reading->humidity)) {
        return false;
    }

    memset(record, 0, RECORD_SIZE);

    write_u32(record + 0, RECORD_MAGIC);
    write_u16(record + 4, RECORD_VERSION);
    write_u16(record + 6, RECORD_PAYLOAD_SIZE);

    /* ISO 8601 timestamp */
    memcpy(record + 8, reading->timestamp,
           AQI_STORAGE_TIMESTAMP_LENGTH);

    write_u16(record + 34, reading->pm25);
    write_u16(record + 36, reading->pm10);
    uint16_t flags = 0;
    if (reading->aqi_available) {
        flags |= AQI_STORAGE_FLAG_AQI_AVAILABLE;
    }
    if (reading->environment_available) {
        flags |= AQI_STORAGE_FLAG_ENVIRONMENT_AVAILABLE;
    }
    /* AQI is at most 500, so the high bits hold availability flags. */
    write_u16(record + 38,
              (uint16_t)((reading->aqi & 0x03FFU) | (flags << 10)));

    uint32_t temperature_bits;
    uint32_t humidity_bits;

    _Static_assert(sizeof(float) == 4,
                   "AQI storage requires 32-bit float");

    memcpy(&temperature_bits, &reading->temperature, 4);
    memcpy(&humidity_bits, &reading->humidity, 4);

    write_u32(record + 40, temperature_bits);
    write_u32(record + 44, humidity_bits);

    uint32_t crc = calculate_crc(record, RECORD_CRC_OFFSET);

    write_u32(record + RECORD_CRC_OFFSET, crc);

    return true;
}


static bool decode_record(
    const uint8_t record[RECORD_SIZE],
    aqi_reading_t *reading
)
{
    if (record == NULL || reading == NULL) {
        return false;
    }

    uint16_t version = read_u16(record + 4);
    if (read_u32(record + 0) != RECORD_MAGIC ||
        (version != 2U && version != RECORD_VERSION) ||
        read_u16(record + 6) != RECORD_PAYLOAD_SIZE) {
        return false;
    }

    uint32_t stored_crc = read_u32(record + RECORD_CRC_OFFSET);

    uint32_t expected_crc =
        calculate_crc(record, RECORD_CRC_OFFSET);

    if (stored_crc != expected_crc) {
        return false;
    }

    memcpy(reading->timestamp, record + 8,
           AQI_STORAGE_TIMESTAMP_LENGTH);

    if (!memchr(reading->timestamp, '\0',
                AQI_STORAGE_TIMESTAMP_LENGTH)) {
        return false;
    }

    reading->pm25 = read_u16(record + 34);
    reading->pm10 = read_u16(record + 36);
    uint16_t stored_aqi = read_u16(record + 38);
    if (version == 2U) {
        reading->aqi = stored_aqi;
        reading->aqi_available = true;
        reading->environment_available = true;
    } else {
        if ((stored_aqi & 0xF000U) != 0) {
            return false;
        }
        reading->aqi = stored_aqi & 0x03FFU;
        reading->aqi_available =
            (stored_aqi & (AQI_STORAGE_FLAG_AQI_AVAILABLE << 10)) != 0;
        reading->environment_available =
            (stored_aqi & (AQI_STORAGE_FLAG_ENVIRONMENT_AVAILABLE << 10)) != 0;
        if (reading->aqi_available && reading->aqi > 500U) {
            return false;
        }
    }

    uint32_t temperature_bits = read_u32(record + 40);
    uint32_t humidity_bits = read_u32(record + 44);

    memcpy(&reading->temperature, &temperature_bits, 4);
    memcpy(&reading->humidity, &humidity_bits, 4);

    if (!isfinite(reading->temperature) ||
        !isfinite(reading->humidity)) {
        return false;
    }

    return true;
}

static bool record_is_valid(
    const uint8_t record[RECORD_SIZE]
)
{
    aqi_reading_t reading;

    return decode_record(record, &reading);
}


/* --------------------------------------------------
   NVS ACKNOWLEDGEMENT COUNTER
   -------------------------------------------------- */

static esp_err_t get_ack_count(uint32_t *count)
{
    if (count == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    nvs_handle_t handle;

    esp_err_t err = nvs_open(
        STORAGE_NAMESPACE,
        NVS_READONLY,
        &handle
    );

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

    esp_err_t err = nvs_open(
        STORAGE_NAMESPACE,
        NVS_READWRITE,
        &handle
    );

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


/* --------------------------------------------------
   NVS COMPACTION MARKER
   -------------------------------------------------- */

static esp_err_t get_compaction_state(uint32_t *state)
{
    if (state == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    nvs_handle_t handle;

    esp_err_t err = nvs_open(
        STORAGE_NAMESPACE,
        NVS_READONLY,
        &handle
    );

    if (err == ESP_ERR_NVS_NOT_FOUND) {
        *state = 0;
        return ESP_OK;
    }

    if (err != ESP_OK) {
        return err;
    }

    err = nvs_get_u32(
        handle,
        STORAGE_COMPACTION_KEY,
        state
    );

    nvs_close(handle);

    if (err == ESP_ERR_NVS_NOT_FOUND) {
        *state = 0;
        return ESP_OK;
    }

    return err;
}


static esp_err_t set_compaction_state(uint32_t state)
{
    nvs_handle_t handle;

    esp_err_t err = nvs_open(
        STORAGE_NAMESPACE,
        NVS_READWRITE,
        &handle
    );

    if (err != ESP_OK) {
        return err;
    }

    err = nvs_set_u32(
        handle,
        STORAGE_COMPACTION_KEY,
        state
    );

    if (err == ESP_OK) {
        err = nvs_commit(handle);
    }

    nvs_close(handle);

    return err;
}


/* --------------------------------------------------
   FILE HELPERS
   -------------------------------------------------- */

static bool file_exists(const char *path)
{
    struct stat info;

    return stat(path, &info) == 0;
}


static esp_err_t remove_file_if_exists(const char *path)
{
    if (unlink(path) == 0 || errno == ENOENT) {
        return ESP_OK;
    }

    ESP_LOGE(
        TAG,
        "Unable to remove %s: errno=%d",
        path,
        errno
    );

    return ESP_FAIL;
}


/* --------------------------------------------------
   FILE VALIDATION
   -------------------------------------------------- */

static esp_err_t validate_file(
    const char *path,
    uint32_t *count
)
{
    if (path == NULL || count == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    *count = 0;

    FILE *file = fopen(path, "rb");

    if (file == NULL) {
        return ESP_FAIL;
    }

    uint8_t record[RECORD_SIZE];

    while (1) {
        size_t bytes = fread(record, 1, RECORD_SIZE, file);

        if (bytes == 0) {
            if (ferror(file)) {
                fclose(file);
                return ESP_FAIL;
            }

            break;
        }

        if (bytes != RECORD_SIZE || !record_is_valid(record)) {
            fclose(file);
            return ESP_FAIL;
        }

        (*count)++;
    }

    return fclose(file) == 0 ? ESP_OK : ESP_FAIL;
}


/* --------------------------------------------------
   ACTIVE QUEUE COUNT
   -------------------------------------------------- */

static esp_err_t get_total_count(uint32_t *count)
{
    if (count == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    *count = 0;

    FILE *file = fopen(STORAGE_FILE, "rb");

    if (file == NULL) {
        return errno == ENOENT ? ESP_OK : ESP_FAIL;
    }

    uint8_t record[RECORD_SIZE];
    off_t valid_size = 0;

    while (1) {
        size_t bytes = fread(record, 1, RECORD_SIZE, file);

        if (bytes == RECORD_SIZE) {
            if (!record_is_valid(record)) {
                ESP_LOGE(
                    TAG,
                    "Corrupted record at index %u",
                    (unsigned)*count
                );

                fclose(file);
                return ESP_FAIL;
            }

            (*count)++;
            valid_size += RECORD_SIZE;
            continue;
        }

        if (ferror(file)) {
            fclose(file);
            return ESP_FAIL;
        }

        if (feof(file)) {
            if (bytes == 0) {
                break;
            }

            if (fclose(file) != 0) {
                return ESP_FAIL;
            }

            if (truncate(STORAGE_FILE, valid_size) != 0) {
                ESP_LOGE(TAG, "Unable to truncate incomplete record");
                return ESP_FAIL;
            }

            ESP_LOGW(TAG, "Incomplete trailing record recovered");

            return ESP_OK;
        }

        fclose(file);
        return ESP_FAIL;
    }

    return fclose(file) == 0 ? ESP_OK : ESP_FAIL;
}


/* --------------------------------------------------
   COMPACTION RECOVERY
   -------------------------------------------------- */

static esp_err_t recover_compaction(void)
{
    uint32_t state = 0;

    esp_err_t err = get_compaction_state(&state);

    if (err != ESP_OK) {
        return err;
    }

    bool original = file_exists(STORAGE_FILE);
    bool temp = file_exists(STORAGE_TEMP);
    bool backup = file_exists(STORAGE_BACKUP);

    if (state == 0) {
        if (backup) {
            ESP_LOGE(TAG, "Unexpected backup without transaction marker");
            return ESP_FAIL;
        }

        return remove_file_if_exists(STORAGE_TEMP);
    }

    if (state != 1) {
        return ESP_FAIL;
    }

    ESP_LOGW(TAG, "Recovering interrupted compaction");

    /* Original still intact: discard incomplete preparation. */

    if (original && temp && !backup) {
        err = remove_file_if_exists(STORAGE_TEMP);

        if (err != ESP_OK) {
            return err;
        }

        return set_compaction_state(0);
    }

    /* Backup and compacted temporary file are available. */

    if (!original && temp && backup) {
        uint32_t temp_count = 0;

        err = validate_file(STORAGE_TEMP, &temp_count);

        if (err == ESP_OK) {
            if (rename(STORAGE_TEMP, STORAGE_FILE) != 0) {
                return ESP_FAIL;
            }

            original = true;
            temp = false;
        } else {
            uint32_t backup_count = 0;

            err = validate_file(STORAGE_BACKUP, &backup_count);

            if (err != ESP_OK) {
                return ESP_FAIL;
            }

            if (rename(STORAGE_BACKUP, STORAGE_FILE) != 0) {
                return ESP_FAIL;
            }

            err = remove_file_if_exists(STORAGE_TEMP);

            if (err != ESP_OK) {
                return err;
            }

            return set_compaction_state(0);
        }
    }

    /* New queue installed, backup still present. */

    if (original && !temp && backup) {
        uint32_t new_count = 0;

        err = validate_file(STORAGE_FILE, &new_count);

        if (err != ESP_OK) {
            uint32_t backup_count = 0;

            err = validate_file(STORAGE_BACKUP, &backup_count);

            if (err != ESP_OK) {
                return ESP_FAIL;
            }

            if (remove(STORAGE_FILE) != 0) {
                return ESP_FAIL;
            }

            if (rename(STORAGE_BACKUP, STORAGE_FILE) != 0) {
                return ESP_FAIL;
            }

            return set_compaction_state(0);
        }

        err = set_ack_count(0);

        if (err != ESP_OK) {
            return err;
        }

        err = remove_file_if_exists(STORAGE_BACKUP);

        if (err != ESP_OK) {
            return err;
        }

        return set_compaction_state(0);
    }

    /* Replacement completed, only marker remains. */

    if (original && !temp && !backup) {
        uint32_t count = 0;

        err = validate_file(STORAGE_FILE, &count);

        if (err != ESP_OK) {
            return err;
        }

        err = set_ack_count(0);

        if (err != ESP_OK) {
            return err;
        }

        return set_compaction_state(0);
    }

    /* Restore backup if replacement never happened. */

    if (!original && !temp && backup) {
        uint32_t backup_count = 0;

        err = validate_file(STORAGE_BACKUP, &backup_count);

        if (err != ESP_OK) {
            return err;
        }

        if (rename(STORAGE_BACKUP, STORAGE_FILE) != 0) {
            return ESP_FAIL;
        }

        return set_compaction_state(0);
    }

    ESP_LOGE(TAG, "Unrecognized compaction recovery state");

    return ESP_FAIL;
}


/* Rebuild the pending queue at startup so a damaged record cannot block it. */
static esp_err_t repair_queue_records(void)
{
    if (!file_exists(STORAGE_FILE)) {
        return ESP_OK;
    }

    uint32_t acknowledged = 0;
    esp_err_t err = get_ack_count(&acknowledged);
    if (err != ESP_OK) {
        return err;
    }

    struct stat queue_stat;
    if (stat(STORAGE_FILE, &queue_stat) != 0 || queue_stat.st_size < 0) {
        return ESP_FAIL;
    }
    uint32_t complete_records = (uint32_t)(queue_stat.st_size / RECORD_SIZE);
    bool invalid_ack_cursor = acknowledged > complete_records;
    if (invalid_ack_cursor) {
        ESP_LOGW(TAG, "Acknowledgement cursor exceeds queue; retaining valid records as pending");
        acknowledged = 0;
    }

    bool needs_rebuild = acknowledged != 0 || invalid_ack_cursor ||
                         (queue_stat.st_size % RECORD_SIZE) != 0;
    uint32_t physical_index = 0;
    uint8_t record[RECORD_SIZE];
    FILE *source = fopen(STORAGE_FILE, "rb");
    if (source == NULL) {
        return ESP_FAIL;
    }

    for (;;) {
        size_t bytes = fread(record, 1, sizeof(record), source);
        if (bytes == 0) {
            if (ferror(source)) {
                fclose(source);
                return ESP_FAIL;
            }
            break;
        }
        if (bytes != sizeof(record)) {
            if (ferror(source)) {
                fclose(source);
                return ESP_FAIL;
            }
            ESP_LOGW(TAG, "Dropping incomplete trailing queue record");
            needs_rebuild = true;
            break;
        }

        bool valid = record_is_valid(record);
        if (!valid) {
            ESP_LOGE(TAG, "Skipping corrupted queue record at index %u",
                     (unsigned)physical_index);
            needs_rebuild = true;
        } else if (physical_index >= acknowledged) {
            /* Valid pending record; copied in the repair pass if needed. */
        }
        physical_index++;
    }

    if (fclose(source) != 0) {
        return ESP_FAIL;
    }

    if (!needs_rebuild) {
        return ESP_OK;
    }

    source = fopen(STORAGE_FILE, "rb");
    FILE *destination = fopen(STORAGE_TEMP, "wb");
    if (source == NULL || destination == NULL) {
        if (source != NULL) {
            fclose(source);
        }
        if (destination != NULL) {
            fclose(destination);
        }
        return ESP_FAIL;
    }

    physical_index = 0;
    uint32_t retained = 0;
    bool failed = false;
    for (;;) {
        size_t bytes = fread(record, 1, sizeof(record), source);
        if (bytes == 0) {
            if (ferror(source)) {
                failed = true;
            }
            break;
        }
        if (bytes != sizeof(record)) {
            if (ferror(source)) {
                failed = true;
            }
            break;
        }
        if (record_is_valid(record) && physical_index >= acknowledged) {
            if (fwrite(record, 1, sizeof(record), destination) != sizeof(record)) {
                failed = true;
                break;
            }
            retained++;
        }
        physical_index++;
    }

    if (fflush(destination) != 0 || fsync(fileno(destination)) != 0) {
        failed = true;
    }
    int source_close_result = fclose(source);
    int destination_close_result = fclose(destination);
    if (source_close_result != 0 || destination_close_result != 0) {
        failed = true;
    }
    if (failed) {
        remove_file_if_exists(STORAGE_TEMP);
        return ESP_FAIL;
    }

    err = set_compaction_state(1);
    if (err != ESP_OK) {
        remove_file_if_exists(STORAGE_TEMP);
        return err;
    }
    if (rename(STORAGE_FILE, STORAGE_BACKUP) != 0) {
        return ESP_FAIL;
    }
    if (rename(STORAGE_TEMP, STORAGE_FILE) != 0) {
        return ESP_FAIL;
    }
    err = set_ack_count(0);
    if (err != ESP_OK) {
        return err;
    }
    err = remove_file_if_exists(STORAGE_BACKUP);
    if (err != ESP_OK) {
        return err;
    }
    err = set_compaction_state(0);
    if (err == ESP_OK) {
        ESP_LOGW(TAG, "Queue recovery retained %u valid pending records",
                 (unsigned)retained);
    }
    return err;
}


/* --------------------------------------------------
   COMPACTION
   -------------------------------------------------- */

static esp_err_t compact_queue(
    uint32_t total,
    uint32_t acknowledged
)
{
    if (acknowledged > total) {
        return ESP_FAIL;
    }

    uint32_t pending = total - acknowledged;

    if (pending == 0) {
        return ESP_ERR_INVALID_STATE;
    }

    esp_err_t err = remove_file_if_exists(STORAGE_TEMP);

    if (err != ESP_OK) {
        return err;
    }

    FILE *source = fopen(STORAGE_FILE, "rb");

    if (source == NULL) {
        return ESP_FAIL;
    }

    FILE *destination = fopen(STORAGE_TEMP, "wb");

    if (destination == NULL) {
        fclose(source);
        return ESP_FAIL;
    }

    uint64_t offset = (uint64_t)acknowledged * RECORD_SIZE;

    if (offset > INT32_MAX ||
        fseek(source, (long)offset, SEEK_SET) != 0) {
        fclose(source);
        fclose(destination);
        remove_file_if_exists(STORAGE_TEMP);
        return ESP_FAIL;
    }

    uint8_t record[RECORD_SIZE];
    uint32_t copied = 0;
    bool failed = false;

    while (copied < pending) {
        size_t bytes = fread(record, 1, RECORD_SIZE, source);

        if (bytes != RECORD_SIZE || !record_is_valid(record)) {
            failed = true;
            break;
        }

        if (fwrite(record, 1, RECORD_SIZE, destination) != RECORD_SIZE) {
            failed = true;
            break;
        }

        copied++;
    }

    if (ferror(source)) {
        failed = true;
    }

    if (fclose(source) != 0) {
        failed = true;
    }

    if (fflush(destination) != 0 || fsync(fileno(destination)) != 0) {
        failed = true;
    }

    if (fclose(destination) != 0) {
        failed = true;
    }

    if (failed || copied != pending) {
        remove_file_if_exists(STORAGE_TEMP);
        return ESP_FAIL;
    }

    uint32_t validated_count = 0;

    err = validate_file(STORAGE_TEMP, &validated_count);

    if (err != ESP_OK || validated_count != pending) {
        remove_file_if_exists(STORAGE_TEMP);
        return ESP_FAIL;
    }

    err = set_compaction_state(1);

    if (err != ESP_OK) {
        remove_file_if_exists(STORAGE_TEMP);
        return err;
    }

    if (rename(STORAGE_FILE, STORAGE_BACKUP) != 0) {
        ESP_LOGE(TAG, "Unable to create queue backup");
        return ESP_FAIL;
    }

    if (rename(STORAGE_TEMP, STORAGE_FILE) != 0) {
        ESP_LOGE(TAG, "Unable to install compacted queue");
        return ESP_FAIL;
    }

    err = set_ack_count(0);

    if (err != ESP_OK) {
        return err;
    }

    err = remove_file_if_exists(STORAGE_BACKUP);

    if (err != ESP_OK) {
        return err;
    }

    err = set_compaction_state(0);

    if (err != ESP_OK) {
        return err;
    }

    ESP_LOGI(
        TAG,
        "Compaction complete: %u pending records",
        (unsigned)pending
    );

    return ESP_OK;
}


/* --------------------------------------------------
   INTERNAL STORAGE OPERATIONS
   These functions assume the mutex is already held.
   -------------------------------------------------- */

static esp_err_t storage_get_count_locked(uint32_t *count)
{
    if (count == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    if (!s_storage_initialized) {
        return ESP_ERR_INVALID_STATE;
    }

    uint32_t acknowledged = 0;
    esp_err_t err = get_ack_count(&acknowledged);

    if (err != ESP_OK) {
        return err;
    }

    if (acknowledged > s_total_record_count) {
        return ESP_FAIL;
    }

    *count = s_total_record_count - acknowledged;

    return ESP_OK;
}


static esp_err_t storage_save_locked(
    const aqi_reading_t *reading
)
{
    if (reading == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    if (!s_storage_initialized) {
        return ESP_ERR_INVALID_STATE;
    }

    uint32_t pending = 0;

    esp_err_t err = storage_get_count_locked(&pending);

    if (err != ESP_OK) {
        return err;
    }

    if (pending >= AQI_STORAGE_MAX_RECORDS) {
        ESP_LOGW(TAG, "Queue full");
        return ESP_ERR_NO_MEM;
    }

    uint8_t record[RECORD_SIZE];

    if (!encode_record(reading, record)) {
        return ESP_ERR_INVALID_ARG;
    }

    FILE *file = fopen(STORAGE_FILE, "ab");

    if (file == NULL) {
        return ESP_FAIL;
    }

    size_t written = fwrite(record, 1, RECORD_SIZE, file);

    int flush_result = fflush(file);
    int sync_result = flush_result == 0 ? fsync(fileno(file)) : -1;
    int close_result = fclose(file);

    if (written != RECORD_SIZE ||
        flush_result != 0 ||
        sync_result != 0 ||
        close_result != 0) {
        ESP_LOGE(TAG, "Failed to save reading to storage");
        return ESP_FAIL;
    }

    s_total_record_count++;

ESP_LOGI(
    TAG,
    "Reading saved: timestamp=%s AQI=%u PM2.5=%u PM10=%u Temp=%.2f C Humidity=%.2f%%",
    reading->timestamp,
    (unsigned)reading->aqi,
    (unsigned)reading->pm25,
    (unsigned)reading->pm10,
    (double)reading->temperature,
    (double)reading->humidity
);

    return ESP_OK;
}


static esp_err_t storage_get_locked(
    uint32_t index,
    aqi_reading_t *reading
)
{
    if (reading == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    if (!s_storage_initialized) {
        return ESP_ERR_INVALID_STATE;
    }

    uint32_t pending = 0;

    esp_err_t err = storage_get_count_locked(&pending);

    if (err != ESP_OK) {
        return err;
    }

    if (index >= pending) {
        return ESP_ERR_NOT_FOUND;
    }

    uint32_t acknowledged = 0;

    err = get_ack_count(&acknowledged);

    if (err != ESP_OK) {
        return err;
    }

    uint64_t physical_index = (uint64_t)acknowledged + index;
    uint64_t offset = physical_index * RECORD_SIZE;

    if (offset > INT32_MAX) {
        return ESP_FAIL;
    }

    FILE *file = fopen(STORAGE_FILE, "rb");

    if (file == NULL) {
        return ESP_FAIL;
    }

    if (fseek(file, (long)offset, SEEK_SET) != 0) {
        fclose(file);
        return ESP_FAIL;
    }

    uint8_t record[RECORD_SIZE];

    size_t bytes = fread(record, 1, RECORD_SIZE, file);

    int close_result = fclose(file);

    if (bytes != RECORD_SIZE || close_result != 0) {
        return ESP_FAIL;
    }

    if (!decode_record(record, reading)) {
        ESP_LOGE(TAG, "Corrupted queue record encountered during read; repairing queue");
        esp_err_t repair_err = repair_queue_records();
        if (repair_err != ESP_OK) {
            return repair_err;
        }
        uint32_t repaired_count = 0;
        repair_err = get_total_count(&repaired_count);
        if (repair_err != ESP_OK) {
            return repair_err;
        }
        s_total_record_count = repaired_count;
        /* Let the upload worker retry against the repaired head next pass. */
        return ESP_ERR_NOT_FOUND;
    }

    return ESP_OK;
}


static esp_err_t storage_remove_oldest_locked(void)
{
    if (!s_storage_initialized) {
        return ESP_ERR_INVALID_STATE;
    }

    uint32_t total = s_total_record_count;
    uint32_t acknowledged = 0;

    esp_err_t err = get_ack_count(&acknowledged);

    if (err != ESP_OK) {
        return err;
    }

    if (acknowledged >= total) {
        return ESP_ERR_NOT_FOUND;
    }

    acknowledged++;

    err = set_ack_count(acknowledged);

    if (err != ESP_OK) {
        return err;
    }

    if (acknowledged == total) {
        FILE *file = fopen(STORAGE_FILE, "wb");

        if (file == NULL) {
            return ESP_FAIL;
        }

        int flush_result = fflush(file);
        int sync_result = flush_result == 0 ? fsync(fileno(file)) : -1;
        int close_result = fclose(file);

        if (flush_result != 0 || sync_result != 0 || close_result != 0) {
            return ESP_FAIL;
        }

        err = set_ack_count(0);
        if (err == ESP_OK) {
            s_total_record_count = 0;
        }
        return err;
    }

    if (acknowledged >= COMPACTION_ACK_THRESHOLD &&
        (uint64_t)acknowledged * 2U >= total) {
        err = compact_queue(total, acknowledged);
        if (err == ESP_OK) {
            s_total_record_count = total - acknowledged;
        }
        return err;
    }

    return ESP_OK;
}


static esp_err_t storage_clear_locked(void)
{
    if (!s_storage_initialized) {
        return ESP_ERR_INVALID_STATE;
    }

    uint32_t count = 0;

    esp_err_t err = storage_get_count_locked(&count);

    if (err != ESP_OK) {
        return err;
    }

    return count == 0 ? ESP_OK : ESP_ERR_INVALID_STATE;
}


/* --------------------------------------------------
   PUBLIC API
   -------------------------------------------------- */

static esp_err_t migrate_file_if_needed(const char *source_path,
                                        const char *destination_path)
{
    struct stat st;
    if (stat(destination_path, &st) == 0) {
        return ESP_OK;
    }
    if (errno != ENOENT) {
        return ESP_FAIL;
    }

    FILE *source = fopen(source_path, "rb");
    if (source == NULL) {
        return errno == ENOENT ? ESP_OK : ESP_FAIL;
    }

    char staging_path[96];
    int path_len = snprintf(staging_path, sizeof(staging_path),
                            "%s.migrate", destination_path);
    if (path_len < 0 || (size_t)path_len >= sizeof(staging_path)) {
        fclose(source);
        return ESP_ERR_INVALID_SIZE;
    }

    FILE *destination = fopen(staging_path, "wb");
    if (destination == NULL) {
        fclose(source);
        return ESP_FAIL;
    }

    uint8_t buffer[512];
    bool failed = false;
    size_t bytes;
    while ((bytes = fread(buffer, 1, sizeof(buffer), source)) != 0) {
        if (fwrite(buffer, 1, bytes, destination) != bytes) {
            failed = true;
            break;
        }
    }
    if (ferror(source) || fflush(destination) != 0 ||
        fsync(fileno(destination)) != 0) {
        failed = true;
    }
    int source_close_result = fclose(source);
    int destination_close_result = fclose(destination);
    if (source_close_result != 0 || destination_close_result != 0) {
        failed = true;
    }

    if (failed || rename(staging_path, destination_path) != 0) {
        remove(staging_path);
        return ESP_FAIL;
    }

    ESP_LOGI(TAG, "Migrated existing queue file to SD: %s", destination_path);
    return ESP_OK;
}

static esp_err_t mount_storage_filesystems(void)
{
    if (!s_littlefs_mounted) {
        esp_vfs_littlefs_conf_t conf = {
            .base_path = LITTLEFS_PATH,
            .partition_label = STORAGE_PARTITION,
            .format_if_mount_failed = true,
            .dont_mount = false
        };
        esp_err_t err = esp_vfs_littlefs_register(&conf);
        if (err != ESP_OK) {
            ESP_LOGE(TAG, "LittleFS mount failed: %s", esp_err_to_name(err));
            return err;
        }
        s_littlefs_mounted = true;
    }

    if (!s_sd_mounted) {
        sdmmc_host_t host = SDSPI_HOST_DEFAULT();
        spi_bus_config_t bus_config = {
            .mosi_io_num = AQI_SD_SPI_MOSI_GPIO,
            .miso_io_num = AQI_SD_SPI_MISO_GPIO,
            .sclk_io_num = AQI_SD_SPI_SCK_GPIO,
            .quadwp_io_num = -1,
            .quadhd_io_num = -1,
            .max_transfer_sz = 4000,
        };

        esp_err_t err = spi_bus_initialize(host.slot, &bus_config,
                                            SDSPI_DEFAULT_DMA);
        if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) {
            ESP_LOGE(TAG, "SD SPI bus initialization failed: %s",
                     esp_err_to_name(err));
            return err;
        }

        sdspi_device_config_t slot_config = SDSPI_DEVICE_CONFIG_DEFAULT();
        slot_config.gpio_cs = AQI_SD_SPI_CS_GPIO;
        slot_config.host_id = host.slot;

        const esp_vfs_fat_mount_config_t mount_config = {
            .format_if_mount_failed = false,
            .max_files = 8,
            .allocation_unit_size = 16 * 1024,
        };

        err = esp_vfs_fat_sdspi_mount(STORAGE_PATH, &host, &slot_config,
                                     &mount_config, &s_sd_card);
        if (err != ESP_OK) {
            ESP_LOGE(TAG, "SD card mount failed: %s", esp_err_to_name(err));
            return err;
        }
        s_sd_mounted = true;
        sdmmc_card_print_info(stdout, s_sd_card);
    }

    uint64_t total_bytes = 0;
    uint64_t free_bytes = 0;
    esp_err_t err = esp_vfs_fat_info(STORAGE_PATH, &total_bytes, &free_bytes);
    if (err != ESP_OK) {
        return err;
    }
    ESP_LOGI(TAG, "SD card total=%llu free=%llu",
             (unsigned long long)total_bytes,
             (unsigned long long)free_bytes);

    err = migrate_file_if_needed(LITTLEFS_PATH "/readings.bin", STORAGE_FILE);
    if (err == ESP_OK) {
        err = migrate_file_if_needed(LITTLEFS_PATH "/readings.tmp", STORAGE_TEMP);
    }
    if (err == ESP_OK) {
        err = migrate_file_if_needed(LITTLEFS_PATH "/readings.bak", STORAGE_BACKUP);
    }
    return err;
}

esp_err_t aqi_storage_init(void)
{
    if (s_storage_mutex == NULL) {
        s_storage_mutex = xSemaphoreCreateMutex();

        if (s_storage_mutex == NULL) {
            return ESP_ERR_NO_MEM;
        }
    }

    esp_err_t err = storage_lock();

    if (err != ESP_OK) {
        return err;
    }

    s_storage_initialized = false;
    s_total_record_count = 0;

    err = nvs_flash_init();

    if (err != ESP_OK) {
        goto cleanup;
    }

    err = mount_storage_filesystems();
    if (err != ESP_OK) {
        goto cleanup;
    }

    size_t total_bytes = 0;
    size_t used_bytes = 0;

    err = esp_littlefs_info(
        STORAGE_PARTITION,
        &total_bytes,
        &used_bytes
    );

    if (err != ESP_OK) {
        goto cleanup;
    }

    ESP_LOGI(
        TAG,
        "Internal LittleFS total=%u used=%u free=%u",
        (unsigned)total_bytes,
        (unsigned)used_bytes,
        (unsigned)(total_bytes - used_bytes)
    );

    err = recover_compaction();

    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Compaction recovery failed");
        goto cleanup;
    }

    err = repair_queue_records();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Queue integrity recovery failed");
        goto cleanup;
    }

    uint32_t total = 0;
    uint32_t acknowledged = 0;

    err = get_total_count(&total);

    if (err != ESP_OK) {
        goto cleanup;
    }

    err = get_ack_count(&acknowledged);

    if (err != ESP_OK) {
        goto cleanup;
    }

    if (total == 0 && acknowledged != 0) {
        err = set_ack_count(0);

        if (err != ESP_OK) {
            goto cleanup;
        }

        acknowledged = 0;
    }

    if (acknowledged > total) {
        ESP_LOGE(TAG, "Acknowledgement cursor exceeds queue size");
        err = ESP_FAIL;
        goto cleanup;
    }

    s_total_record_count = total;
    s_storage_initialized = true;

    ESP_LOGI(
        TAG,
        "Storage initialized; pending=%u",
        (unsigned)(total - acknowledged)
    );

    err = ESP_OK;

cleanup:
    storage_unlock();

    return err;
}


esp_err_t aqi_storage_reinitialize(void)
{
    esp_err_t err = storage_lock();
    if (err != ESP_OK) {
        return err;
    }

    s_storage_initialized = false;
    if (s_sd_mounted) {
        err = esp_vfs_fat_sdcard_unmount(STORAGE_PATH, s_sd_card);
        if (err != ESP_OK) {
            storage_unlock();
            return err;
        }
        s_sd_mounted = false;
        s_sd_card = NULL;

        sdmmc_host_t host = SDSPI_HOST_DEFAULT();
        err = spi_bus_free(host.slot);
        if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) {
            storage_unlock();
            return err;
        }
    }

    storage_unlock();
    return aqi_storage_init();
}


esp_err_t aqi_storage_get_count(uint32_t *count)
{
    if (count == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    esp_err_t err = storage_lock();

    if (err != ESP_OK) {
        return err;
    }

    err = storage_get_count_locked(count);

    storage_unlock();

    return err;
}


esp_err_t aqi_storage_save(const aqi_reading_t *reading)
{
    if (reading == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    esp_err_t err = storage_lock();

    if (err != ESP_OK) {
        return err;
    }

    err = storage_save_locked(reading);

    storage_unlock();

    return err;
}


esp_err_t aqi_storage_get(
    uint32_t index,
    aqi_reading_t *reading
)
{
    if (reading == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    esp_err_t err = storage_lock();

    if (err != ESP_OK) {
        return err;
    }

    err = storage_get_locked(index, reading);

    storage_unlock();

    return err;
}


esp_err_t aqi_storage_remove_oldest(void)
{
    esp_err_t err = storage_lock();

    if (err != ESP_OK) {
        return err;
    }

    err = storage_remove_oldest_locked();

    storage_unlock();

    return err;
}


esp_err_t aqi_storage_clear(void)
{
    esp_err_t err = storage_lock();

    if (err != ESP_OK) {
        return err;
    }

    err = storage_clear_locked();

    storage_unlock();

    return err;
}


esp_err_t aqi_storage_export_pending_csv(FILE *stream)
{
    if (stream == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    esp_err_t err = storage_lock();
    if (err != ESP_OK) {
        return err;
    }

    err = repair_queue_records();
    if (err == ESP_OK) {
        err = get_total_count(&s_total_record_count);
    }

    uint32_t total = s_total_record_count;
    uint32_t acknowledged = 0;
    if (err == ESP_OK) {
        err = get_ack_count(&acknowledged);
    }
    if (err == ESP_OK && acknowledged > total) {
        err = ESP_FAIL;
    }

    if (err == ESP_OK &&
        fprintf(stream, "timestamp,aqi,pm25,pm10,temperature_c,humidity_percent\n") < 0) {
        err = ESP_FAIL;
    }

    uint32_t pending = total - acknowledged;
    if (err == ESP_OK && pending > 0) {
        FILE *queue = fopen(STORAGE_FILE, "rb");
        if (queue == NULL) {
            err = ESP_FAIL;
        } else {
            uint64_t offset = (uint64_t)acknowledged * RECORD_SIZE;
            if (offset > INT32_MAX || fseek(queue, (long)offset, SEEK_SET) != 0) {
                err = ESP_FAIL;
            }

            for (uint32_t index = 0; err == ESP_OK && index < pending; index++) {
                uint8_t record[RECORD_SIZE];
                aqi_reading_t reading = {0};
                if (fread(record, 1, sizeof(record), queue) != sizeof(record) ||
                    !decode_record(record, &reading)) {
                    err = ESP_FAIL;
                    break;
                }
                char aqi_value[8] = "";
                char temperature_value[24] = "";
                char humidity_value[24] = "";
                if (reading.aqi_available) {
                    snprintf(aqi_value, sizeof(aqi_value), "%u",
                             (unsigned)reading.aqi);
                }
                if (reading.environment_available) {
                    snprintf(temperature_value, sizeof(temperature_value),
                             "%.2f", (double)reading.temperature);
                    snprintf(humidity_value, sizeof(humidity_value),
                             "%.2f", (double)reading.humidity);
                }
                if (fprintf(stream, "%s,%s,%u,%u,%s,%s\n",
                            reading.timestamp,
                            aqi_value,
                            (unsigned)reading.pm25,
                            (unsigned)reading.pm10,
                            temperature_value,
                            humidity_value) < 0) {
                    err = ESP_FAIL;
                }
            }

            if (fclose(queue) != 0) {
                err = ESP_FAIL;
            }
        }
    }

    storage_unlock();
    return err;
}

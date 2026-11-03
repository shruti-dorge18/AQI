#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/stat.h>

#include "aqi_storage.h"
#include "nvs.h"

#define TEST_DIR "/tmp/aqi_storage_test"

extern void host_nvs_reset(void);
extern void host_nvs_set_ack(uint32_t value);
extern void host_nvs_set_compaction_state(uint32_t value);

static int passed = 0;
static int failed = 0;

#define CHECK(condition, description)                     \
    do {                                                  \
        if (condition) {                                  \
            printf("[PASS] %s\n", description);           \
            passed++;                                     \
        } else {                                          \
            printf("[FAIL] %s\n", description);           \
            failed++;                                     \
        }                                                 \
    } while (0)


static void reset_storage(void)
{
    unlink(TEST_DIR "/readings.bin");
    unlink(TEST_DIR "/readings.tmp");
    unlink(TEST_DIR "/readings.bak");

    rmdir(TEST_DIR);
    mkdir(TEST_DIR, 0777);

    host_nvs_reset();

    esp_err_t err = aqi_storage_init();

    if (err != ESP_OK) {
        printf("[ERROR] Storage initialization failed: %d\n", err);
        exit(EXIT_FAILURE);
    }
}


static aqi_reading_t make_reading(uint32_t timestamp)
{
    aqi_reading_t reading = {
        .timestamp = timestamp,
        .pm25 = 45,
        .pm10 = 80,
        .temperature = 30.5f,
        .humidity = 65.0f
    };

    return reading;
}


static void test_save_and_retrieve(void)
{
    reset_storage();

    aqi_reading_t reading = make_reading(1000);
    aqi_reading_t retrieved;
    uint32_t count = 0;

    CHECK(
        aqi_storage_save(&reading) == ESP_OK,
        "Save one reading"
    );

    CHECK(
        aqi_storage_get_count(&count) == ESP_OK && count == 1,
        "Queue count is one"
    );

    CHECK(
        aqi_storage_get(0, &retrieved) == ESP_OK &&
        retrieved.timestamp == reading.timestamp &&
        retrieved.pm25 == reading.pm25 &&
        retrieved.pm10 == reading.pm10,
        "Retrieve saved reading"
    );

    CHECK(
        aqi_storage_get(1, &retrieved) == ESP_ERR_NOT_FOUND,
        "Reject out-of-range index"
    );
}


static void test_acknowledgement(void)
{
    reset_storage();

    aqi_reading_t reading = make_reading(2000);
    uint32_t count = 0;

    aqi_storage_save(&reading);

    CHECK(
        aqi_storage_remove_oldest() == ESP_OK,
        "Acknowledge oldest reading"
    );

    CHECK(
        aqi_storage_get_count(&count) == ESP_OK && count == 0,
        "Acknowledged reading removed from pending queue"
    );

    CHECK(
        aqi_storage_remove_oldest() == ESP_ERR_NOT_FOUND,
        "Reject acknowledgement on empty queue"
    );
}


static void test_compaction(void)
{
    reset_storage();

    aqi_reading_t reading;
    aqi_reading_t retrieved;
    uint32_t count = 0;

    int save_ok = 1;

    for (uint32_t i = 0; i < 100; i++) {
        reading = make_reading(3000 + i);

        if (aqi_storage_save(&reading) != ESP_OK) {
            save_ok = 0;
            break;
        }
    }

    CHECK(save_ok, "Save 100 readings before compaction");

    int ack_ok = 1;

    for (int i = 0; i < 50; i++) {
        if (aqi_storage_remove_oldest() != ESP_OK) {
            ack_ok = 0;
            break;
        }
    }

    CHECK(ack_ok, "Acknowledge 50 readings and trigger compaction");

    CHECK(
        aqi_storage_get_count(&count) == ESP_OK && count == 50,
        "50 pending readings remain after compaction"
    );

    CHECK(
        aqi_storage_get(0, &retrieved) == ESP_OK &&
        retrieved.timestamp == 3050,
        "First pending reading is preserved"
    );

    CHECK(
        aqi_storage_get(49, &retrieved) == ESP_OK &&
        retrieved.timestamp == 3099,
        "Last pending reading is preserved"
    );

    CHECK(
        access(TEST_DIR "/readings.tmp", F_OK) != 0 &&
        access(TEST_DIR "/readings.bak", F_OK) != 0,
        "Temporary and backup files removed after compaction"
    );
}


static void test_queue_capacity(void)
{
    reset_storage();

    aqi_reading_t reading;
    uint32_t count = 0;
    int save_ok = 1;

    for (uint32_t i = 0; i < AQI_STORAGE_MAX_RECORDS; i++) {
        reading = make_reading(4000 + i);

        if (aqi_storage_save(&reading) != ESP_OK) {
            save_ok = 0;
            break;
        }
    }

    CHECK(save_ok, "Save up to 600 pending readings");

    reading = make_reading(9999);

    CHECK(
        aqi_storage_save(&reading) == ESP_ERR_NO_MEM,
        "Reject 601st pending reading"
    );

    CHECK(
        aqi_storage_get_count(&count) == ESP_OK &&
        count == AQI_STORAGE_MAX_RECORDS,
        "Queue remains limited to 600 pending readings"
    );
}


/*
 * Scenario 1:
 * Original queue exists.
 * Temporary file exists.
 * Backup does not exist.
 *
 * Expected recovery:
 * Discard temporary file and retain original queue.
 */
static void test_recovery_before_original_rename(void)
{
    reset_storage();

    aqi_reading_t reading = make_reading(7000);
    aqi_reading_t retrieved;
    uint32_t count = 0;

    CHECK(
        aqi_storage_save(&reading) == ESP_OK,
        "Prepare first recovery reading"
    );

    reading = make_reading(7001);

    CHECK(
        aqi_storage_save(&reading) == ESP_OK,
        "Prepare second recovery reading"
    );

    CHECK(
        aqi_storage_remove_oldest() == ESP_OK,
        "Prepare acknowledged recovery reading"
    );

    FILE *temp = fopen(TEST_DIR "/readings.tmp", "wb");

    if (temp != NULL) {
        fputs("temporary", temp);
        fclose(temp);
    }

    host_nvs_set_compaction_state(1);

    CHECK(
        aqi_storage_init() == ESP_OK,
        "Recover when original queue remains intact"
    );

    CHECK(
        access(TEST_DIR "/readings.tmp", F_OK) != 0,
        "Remove abandoned temporary file"
    );

    CHECK(
        aqi_storage_get_count(&count) == ESP_OK && count == 1,
        "Preserve original acknowledgement cursor"
    );

    CHECK(
        aqi_storage_get(0, &retrieved) == ESP_OK &&
        retrieved.timestamp == 7001,
        "Preserve pending reading after recovery"
    );
}


/*
 * Scenario 2:
 * Original queue has been moved to backup.
 * Temporary compacted queue exists.
 * Compaction marker is still set.
 *
 * Expected recovery:
 * Install temporary queue as original,
 * reset acknowledgement cursor,
 * remove backup.
 */
static void test_recovery_after_original_rename(void)
{
    reset_storage();

    aqi_reading_t reading = make_reading(8000);
    aqi_reading_t retrieved;
    uint32_t count = 0;

    CHECK(
        aqi_storage_save(&reading) == ESP_OK,
        "Prepare first interrupted-compaction reading"
    );

    reading = make_reading(8001);

    CHECK(
        aqi_storage_save(&reading) == ESP_OK,
        "Prepare second interrupted-compaction reading"
    );

    CHECK(
        aqi_storage_remove_oldest() == ESP_OK,
        "Acknowledge first interrupted-compaction reading"
    );

    CHECK(
        rename(
            TEST_DIR "/readings.bin",
            TEST_DIR "/readings.bak"
        ) == 0,
        "Simulate original queue moved to backup"
    );

    FILE *source = fopen(TEST_DIR "/readings.bak", "rb");
    FILE *temp = fopen(TEST_DIR "/readings.tmp", "wb");

    int copy_ok = source != NULL && temp != NULL;

    if (copy_ok) {
        struct stat info;

        if (stat(TEST_DIR "/readings.bak", &info) != 0 ||
            info.st_size <= 0 ||
            info.st_size % 2 != 0) {
            copy_ok = 0;
        } else {
            long record_size = info.st_size / 2;
            char buffer[128];

            if (record_size > (long)sizeof(buffer) ||
                fseek(source, record_size, SEEK_SET) != 0) {
                copy_ok = 0;
            } else {
                size_t bytes = fread(
                    buffer,
                    1,
                    (size_t)record_size,
                    source
                );

                if (bytes != (size_t)record_size ||
                    fwrite(buffer, 1, bytes, temp) != bytes) {
                    copy_ok = 0;
                }
            }
        }
    }

    if (source != NULL) {
        fclose(source);
    }

    if (temp != NULL) {
        fclose(temp);
    }

    CHECK(copy_ok, "Prepare compacted temporary queue");

    host_nvs_set_ack(1);
    host_nvs_set_compaction_state(1);

    CHECK(
        aqi_storage_init() == ESP_OK,
        "Recover after original queue was moved to backup"
    );

    CHECK(
        aqi_storage_get_count(&count) == ESP_OK && count == 1,
        "Recover exactly one pending reading"
    );

    CHECK(
        aqi_storage_get(0, &retrieved) == ESP_OK &&
        retrieved.timestamp == 8001,
        "Recover correct pending reading"
    );

    CHECK(
        access(TEST_DIR "/readings.bak", F_OK) != 0 &&
        access(TEST_DIR "/readings.tmp", F_OK) != 0,
        "Remove recovery files after successful recovery"
    );
}

static void test_incomplete_record_recovery(void)
{
    reset_storage();

    aqi_reading_t reading = make_reading(9000);
    uint32_t count = 0;

    CHECK(
        aqi_storage_save(&reading) == ESP_OK,
        "Save valid reading before incomplete record"
    );

    FILE *file = fopen(TEST_DIR "/readings.bin", "ab");

    int append_ok = file != NULL;

    if (file != NULL) {
        const unsigned char incomplete[] = {0x42, 0x4D, 0x01};

        append_ok = fwrite(
            incomplete,
            1,
            sizeof(incomplete),
            file
        ) == sizeof(incomplete);

        fclose(file);
    }

    CHECK(append_ok, "Append incomplete record bytes");

    CHECK(
        aqi_storage_get_count(&count) == ESP_OK && count == 1,
        "Recover queue containing incomplete final record"
    );

    struct stat info;
    CHECK(
        stat(TEST_DIR "/readings.bin", &info) == 0 &&
        info.st_size > 0,
        "Preserve valid queue file after recovery"
    );

    CHECK(
        aqi_storage_get_count(&count) == ESP_OK && count == 1,
        "Queue remains readable after incomplete-record recovery"
    );
}


static void test_corrupted_record_detection(void)
{
    reset_storage();

    aqi_reading_t reading = make_reading(10000);
    uint32_t count = 0;

    CHECK(
        aqi_storage_save(&reading) == ESP_OK,
        "Save reading before corruption test"
    );

    FILE *file = fopen(TEST_DIR "/readings.bin", "r+b");

    int corruption_ok = file != NULL;

    if (file != NULL) {
        if (fseek(file, -1L, SEEK_END) != 0) {
            corruption_ok = 0;
        } else {
            int value = fgetc(file);

            if (value == EOF ||
                fseek(file, -1L, SEEK_CUR) != 0 ||
                fputc(value ^ 0x01, file) == EOF) {
                corruption_ok = 0;
            }
        }

        fclose(file);
    }

    CHECK(corruption_ok, "Corrupt final byte of complete record");

    CHECK(
        aqi_storage_get_count(&count) == ESP_FAIL,
        "Reject complete record with invalid CRC"
    );
}

int main(void)
{
    printf("\nOperation AQI - Storage Tests\n");
    printf("=============================\n\n");

    test_save_and_retrieve();
    test_acknowledgement();
    test_compaction();
    test_queue_capacity();
    test_recovery_before_original_rename();
    test_recovery_after_original_rename();
    test_incomplete_record_recovery();
    test_corrupted_record_detection();

    printf("\n=============================\n");
    printf("Passed: %d\n", passed);
    printf("Failed: %d\n", failed);
    printf("=============================\n");

    return failed == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
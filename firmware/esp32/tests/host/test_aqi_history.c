#include <stdio.h>
#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>
#include <unistd.h>
#include <sys/stat.h>

#include "aqi_history.h"

#define TEST_FILE "/tmp/aqi_history_test.bin"
#define MINUTE 60U

static int passed = 0;
static int failed = 0;

typedef struct {
    uint32_t magic;
    uint32_t timestamp;
    uint16_t version;
    uint16_t reserved;
    uint16_t pm25;
    uint16_t pm10;
    uint32_t crc;
} test_history_record_t;

static void check(int condition, const char *name)
{
    if (condition) {
        printf("[PASS] %s\n", name);
        passed++;
    } else {
        printf("[FAIL] %s\n", name);
        failed++;
    }
}

static uint32_t base_timestamp(void)
{
    uint32_t value = 1700000000U;
    return (value / MINUTE) * MINUTE;
}

static void reset_history(void)
{
    unlink(TEST_FILE);
}

static int create_readings(
    uint32_t base,
    unsigned count,
    uint16_t pm25,
    uint16_t pm10)
{
    for (unsigned i = 0; i < count; i++) {
        if (aqi_history_save(
                base + i * MINUTE, pm25, pm10) != ESP_OK) {
            return 0;
        }
    }

    return 1;
}

static void test_file_creation(void)
{
    reset_history();

    uint32_t base = base_timestamp();

    check(aqi_history_save(base, 40, 80) == ESP_OK,
          "First save creates history file");

    struct stat info;
    int exists = stat(TEST_FILE, &info) == 0;

    check(exists, "History file exists");

    if (exists) {
        check(info.st_size ==
              (off_t)(1440U * sizeof(test_history_record_t)),
              "History file contains 1440 slots");
    }
}

static void test_invalid_timestamp(void)
{
    check(aqi_history_save(0, 40, 80) == ESP_ERR_INVALID_ARG,
          "Zero timestamp is rejected");
}

static void test_insufficient_readings(void)
{
    reset_history();

    uint32_t base = base_timestamp();
    int saved = 1;

    for (unsigned i = 0; i <= 960; i++) {
        if (i == 400 || i == 800) {
            continue;
        }

        if (aqi_history_save(
                base + i * MINUTE, 40, 80) != ESP_OK) {
            saved = 0;
            break;
        }
    }

    check(saved, "Save 959 readings");

    aqi_history_average_t average;

    esp_err_t err = aqi_history_get_average(
        base + 960U * MINUTE, &average);

    check(err == ESP_ERR_INVALID_STATE,
          "Fewer than 960 readings are rejected");

    check(average.valid_minutes == 959,
          "Valid reading count is 959");
}

static void test_valid_average(void)
{
    reset_history();

    uint32_t base = base_timestamp();

    check(create_readings(base, 961, 40, 80),
          "Save 961 one-minute readings");

    aqi_history_average_t average;

    esp_err_t err = aqi_history_get_average(
        base + 960U * MINUTE, &average);

    check(err == ESP_OK,
          "16-hour minimum data requirement is satisfied");

    check(average.valid_minutes == 961,
          "All 961 readings are counted");

    check(average.pm25_average == 40,
          "PM2.5 average is correct");

    check(average.pm10_average == 80,
          "PM10 average is correct");
}

static void test_average_calculation(void)
{
    reset_history();

    uint32_t base = base_timestamp();
    int saved = 1;

    for (unsigned i = 0; i <= 960; i++) {
        uint16_t pm25 = (i % 2 == 0) ? 20 : 40;
        uint16_t pm10 = (i % 2 == 0) ? 60 : 80;

        if (aqi_history_save(
                base + i * MINUTE, pm25, pm10) != ESP_OK) {
            saved = 0;
            break;
        }
    }

    check(saved, "Save varying PM readings");

    aqi_history_average_t average;

    esp_err_t err = aqi_history_get_average(
        base + 960U * MINUTE, &average);

    check(err == ESP_OK, "Varying readings produce valid average");

    check(average.pm25_average == 30,
          "PM2.5 average rounds correctly");

    check(average.pm10_average == 70,
          "PM10 average rounds correctly");
}

static void test_corrupted_record(void)
{
    reset_history();

    uint32_t base = base_timestamp();

    check(create_readings(base, 961, 40, 80),
          "Create history for corruption test");

    FILE *file = fopen(TEST_FILE, "r+b");

    if (file == NULL) {
        check(0, "Open history file for corruption test");
        return;
    }

    unsigned slot = 400;
    long offset = (long)slot * sizeof(test_history_record_t);

    test_history_record_t record;

    int ok = fseek(file, offset, SEEK_SET) == 0 &&
             fread(&record, 1, sizeof(record), file) == sizeof(record);

    if (ok) {
        record.crc ^= 0x12345678U;

        ok = fseek(file, offset, SEEK_SET) == 0 &&
             fwrite(&record, 1, sizeof(record), file) == sizeof(record);
    }

    fclose(file);

    check(ok, "Corrupt one record CRC");

    aqi_history_average_t average;

    esp_err_t err = aqi_history_get_average(
        base + 960U * MINUTE, &average);

    check(err == ESP_OK,
          "History remains valid after one corrupted record");

    check(average.valid_minutes == 960,
          "Corrupted record is excluded from valid count");
}

static void test_circular_overwrite(void)
{
    reset_history();

    uint32_t base = base_timestamp();

    check(aqi_history_save(base, 40, 80) == ESP_OK,
          "Save original circular slot");

    uint32_t newer = base + 1440U * MINUTE;

    check(aqi_history_save(newer, 100, 200) == ESP_OK,
          "Save reading 24 hours later");

    FILE *file = fopen(TEST_FILE, "rb");

    if (file == NULL) {
        check(0, "Open circular history file");
        return;
    }

    unsigned slot = (newer / MINUTE) % 1440U;
    long offset = (long)slot * sizeof(test_history_record_t);

    test_history_record_t record;

    int ok = fseek(file, offset, SEEK_SET) == 0 &&
             fread(&record, 1, sizeof(record), file) == sizeof(record);

    fclose(file);

    check(ok, "Read overwritten circular slot");

    if (ok) {
        check(record.timestamp == newer,
              "Circular slot contains newest timestamp");

        check(record.pm25 == 100 && record.pm10 == 200,
              "Circular slot contains newest PM readings");
    }
}

static void test_persistence_after_reopen(void)
{
    reset_history();

    uint32_t base = base_timestamp();

    check(create_readings(base, 961, 40, 80),
          "Save readings before simulated restart");

    aqi_history_average_t average;

    esp_err_t err = aqi_history_get_average(
        base + 960U * MINUTE, &average);

    check(err == ESP_OK,
          "Previously saved history survives file reopen");

    check(average.pm25_average == 40 &&
          average.pm10_average == 80,
          "Persisted averages remain correct");
}

int main(void)
{
    printf("\nOperation AQI - History Tests\n");
    printf("=============================\n\n");

    test_file_creation();
    test_invalid_timestamp();
    test_insufficient_readings();
    test_valid_average();
    test_average_calculation();
    test_corrupted_record();
    test_circular_overwrite();
    test_persistence_after_reopen();

    printf("\n=============================\n");
    printf("Passed: %d\n", passed);
    printf("Failed: %d\n", failed);
    printf("=============================\n");

    unlink(TEST_FILE);

    return failed == 0 ? 0 : 1;
}

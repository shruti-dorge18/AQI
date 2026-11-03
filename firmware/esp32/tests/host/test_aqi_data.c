#include <stdio.h>
#include <stdbool.h>
#include <string.h>

#include "aqi_data.h"

static int passed = 0;
static int failed = 0;

#define TEST(name, condition) do { \
    if (condition) { \
        printf("[PASS] %s\n", name); \
        passed++; \
    } else { \
        printf("[FAIL] %s\n", name); \
        failed++; \
    } \
} while (0)

int main(void)
{
    aqi_data_t data = {0};
    aqi_data_t result = {0};

    TEST("No data available initially",
         aqi_data_get_latest(&result) == false);

    TEST("Null publish pointer is ignored",
         (aqi_data_publish(NULL), true));

    TEST("Null output pointer is rejected",
         aqi_data_get_latest(NULL) == false);

    data.timestamp = 1793700000;
    data.pm25 = 35.5f;
    data.pm10 = 72.0f;
    data.temperature = 29.5f;
    data.humidity = 65.0f;
    data.pm25_average = 32;
    data.pm10_average = 68;
    data.aqi = 75;
    data.valid_minutes = 1000;
    data.particulate_available = true;
    data.environment_available = true;
    data.aqi_available = true;

    aqi_data_publish(&data);

    TEST("Published data becomes available",
         aqi_data_get_latest(&result) == true);

    TEST("Timestamp is retrieved correctly",
         result.timestamp == data.timestamp);

    TEST("PM2.5 is retrieved correctly",
         result.pm25 == data.pm25);

    TEST("PM10 is retrieved correctly",
         result.pm10 == data.pm10);

    TEST("Temperature and humidity are retrieved",
         result.temperature == data.temperature &&
         result.humidity == data.humidity);

    TEST("AQI averages and valid minutes are retrieved",
         result.pm25_average == data.pm25_average &&
         result.pm10_average == data.pm10_average &&
         result.aqi == data.aqi &&
         result.valid_minutes == data.valid_minutes);

    TEST("Availability flags are retrieved",
         result.particulate_available &&
         result.environment_available &&
         result.aqi_available);

    data.timestamp++;
    data.pm25 = 48.0f;
    data.aqi = 90;
    data.aqi_available = false;

    aqi_data_publish(&data);
    memset(&result, 0, sizeof(result));

    TEST("Latest publication replaces previous data",
         aqi_data_get_latest(&result) &&
         result.timestamp == data.timestamp &&
         result.pm25 == 48.0f &&
         result.aqi == 90 &&
         !result.aqi_available);

    printf("\n=============================\n");
    printf("Passed: %d\n", passed);
    printf("Failed: %d\n", failed);
    printf("=============================\n");

    return failed == 0 ? 0 : 1;
}

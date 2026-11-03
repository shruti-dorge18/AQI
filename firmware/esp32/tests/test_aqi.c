#include <math.h>
#include <stdint.h>

#include "unity.h"
#include "aqi_calculation.h"

/* ---------- PM2.5 tests ---------- */

TEST_CASE("PM2.5 Good category", "[aqi]")
{
    uint16_t result;
    TEST_ASSERT_EQUAL(ESP_OK, aqi_calculate_pm25(20, &result));
    TEST_ASSERT_EQUAL_UINT16(33, result);
}

TEST_CASE("PM2.5 Satisfactory category", "[aqi]")
{
    uint16_t result;
    TEST_ASSERT_EQUAL(ESP_OK, aqi_calculate_pm25(45, &result));
    TEST_ASSERT_EQUAL_UINT16(75, result);
}

TEST_CASE("PM2.5 Moderate category", "[aqi]")
{
    uint16_t result;
    TEST_ASSERT_EQUAL(ESP_OK, aqi_calculate_pm25(75, &result));
    TEST_ASSERT_EQUAL_UINT16(149, result);
}

TEST_CASE("PM2.5 Poor category", "[aqi]")
{
    uint16_t result;
    TEST_ASSERT_EQUAL(ESP_OK, aqi_calculate_pm25(100, &result));
    TEST_ASSERT_EQUAL_UINT16(232, result);
}

TEST_CASE("PM2.5 Very Poor category", "[aqi]")
{
    uint16_t result;
    TEST_ASSERT_EQUAL(ESP_OK, aqi_calculate_pm25(200, &result));
    TEST_ASSERT_EQUAL_UINT16(362, result);
}

TEST_CASE("PM2.5 Severe category", "[aqi]")
{
    uint16_t result;
    TEST_ASSERT_EQUAL(ESP_OK, aqi_calculate_pm25(300, &result));
    TEST_ASSERT_EQUAL_UINT16(438, result);
}

/* ---------- PM10 tests ---------- */

TEST_CASE("PM10 Good category", "[aqi]")
{
    uint16_t result;
    TEST_ASSERT_EQUAL(ESP_OK, aqi_calculate_pm10(40, &result));
    TEST_ASSERT_EQUAL_UINT16(40, result);
}

TEST_CASE("PM10 Satisfactory category", "[aqi]")
{
    uint16_t result;
    TEST_ASSERT_EQUAL(ESP_OK, aqi_calculate_pm10(80, &result));
    TEST_ASSERT_EQUAL_UINT16(80, result);
}

TEST_CASE("PM10 Moderate category", "[aqi]")
{
    uint16_t result;
    TEST_ASSERT_EQUAL(ESP_OK, aqi_calculate_pm10(150, &result));
    TEST_ASSERT_EQUAL_UINT16(134, result);
}

TEST_CASE("PM10 Poor category", "[aqi]")
{
    uint16_t result;
    TEST_ASSERT_EQUAL(ESP_OK, aqi_calculate_pm10(300, &result));
    TEST_ASSERT_EQUAL_UINT16(250, result);
}

TEST_CASE("PM10 Very Poor category", "[aqi]")
{
    uint16_t result;
    TEST_ASSERT_EQUAL(ESP_OK, aqi_calculate_pm10(400, &result));
    TEST_ASSERT_EQUAL_UINT16(362, result);
}

TEST_CASE("PM10 Severe category", "[aqi]")
{
    uint16_t result;
    TEST_ASSERT_EQUAL(ESP_OK, aqi_calculate_pm10(470, &result));
    TEST_ASSERT_EQUAL_UINT16(450, result);
}

/* ---------- Final AQI tests ---------- */

TEST_CASE("Final AQI selects higher PM2.5 sub-index", "[aqi]")
{
    uint16_t result;

    TEST_ASSERT_EQUAL(
        ESP_OK,
        aqi_calculate(75, 40, &result)
    );

    TEST_ASSERT_EQUAL_UINT16(149, result);
}

TEST_CASE("Final AQI selects higher PM10 sub-index", "[aqi]")
{
    uint16_t result;

    TEST_ASSERT_EQUAL(
        ESP_OK,
        aqi_calculate(20, 80, &result)
    );

    TEST_ASSERT_EQUAL_UINT16(80, result);
}

/* ---------- Severe cap tests ---------- */

TEST_CASE("PM2.5 Severe sub-index is capped at 500", "[aqi]")
{
    uint16_t result;

    TEST_ASSERT_EQUAL(
        ESP_OK,
        aqi_calculate_pm25(500, &result)
    );

    TEST_ASSERT_EQUAL_UINT16(500, result);
}

TEST_CASE("PM10 Severe sub-index is capped at 500", "[aqi]")
{
    uint16_t result;

    TEST_ASSERT_EQUAL(
        ESP_OK,
        aqi_calculate_pm10(600, &result)
    );

    TEST_ASSERT_EQUAL_UINT16(500, result);
}

/* ---------- Invalid input tests ---------- */

TEST_CASE("Negative PM2.5 is rejected", "[aqi]")
{
    uint16_t result;

    TEST_ASSERT_EQUAL(
        ESP_ERR_INVALID_ARG,
        aqi_calculate_pm25(-1, &result)
    );
}

TEST_CASE("NaN PM10 is rejected", "[aqi]")
{
    uint16_t result;

    TEST_ASSERT_EQUAL(
        ESP_ERR_INVALID_ARG,
        aqi_calculate_pm10(NAN, &result)
    );
}

TEST_CASE("Null output pointer is rejected", "[aqi]")
{
    TEST_ASSERT_EQUAL(
        ESP_ERR_INVALID_ARG,
        aqi_calculate_pm25(20, NULL)
    );
}
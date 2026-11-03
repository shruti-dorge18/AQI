#include "sht20.h"

#include <stdbool.h>
#include <stdint.h>

#include "driver/i2c_master.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"


/* SHT20 configuration */

#define SHT20_ADDR       0x40

#define SDA_GPIO         21
#define SCL_GPIO         22

#define I2C_FREQUENCY    100000

#define TEMP_COMMAND     0xF3
#define HUMIDITY_COMMAND 0xF5

#define TEMP_DELAY_MS    100
#define HUMIDITY_DELAY_MS 40

#define I2C_TIMEOUT_MS   1000


/* SHT20 I2C handles */

static i2c_master_bus_handle_t bus = NULL;
static i2c_master_dev_handle_t dev = NULL;


/**
 * @brief Calculate CRC-8 for SHT20 measurement data.
 *
 * Polynomial: 0x31
 * Initial CRC: 0x00
 *
 * @param data Pointer to the two measurement bytes.
 *
 * @return Calculated CRC value.
 */
static uint8_t crc8(const uint8_t *data)
{
    uint8_t crc = 0;

    for (int i = 0; i < 2; i++) {

        crc ^= data[i];

        for (int j = 0; j < 8; j++) {

            if (crc & 0x80) {
                crc = (uint8_t)((crc << 1) ^ 0x31);
            }
            else {
                crc = (uint8_t)(crc << 1);
            }
        }
    }

    return crc;
}


/**
 * @brief Initialize I2C communication with SHT20.
 */
esp_err_t sht20_init(void)
{
    /* Avoid initializing the same device twice. */

    if (dev != NULL) {
        return ESP_OK;
    }

    /* Clean up an incomplete previous initialization, if any. */

    if (bus != NULL) {
        i2c_del_master_bus(bus);
        bus = NULL;
    }

    /* Configure I2C master bus. */

    i2c_master_bus_config_t bus_config = {
        .i2c_port = I2C_NUM_0,
        .sda_io_num = SDA_GPIO,
        .scl_io_num = SCL_GPIO,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = true
    };

    esp_err_t err = i2c_new_master_bus(
        &bus_config,
        &bus
    );

    if (err != ESP_OK) {
        bus = NULL;
        return err;
    }


    /* Configure SHT20 as an I2C device. */

    i2c_device_config_t device_config = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = SHT20_ADDR,
        .scl_speed_hz = I2C_FREQUENCY
    };

    err = i2c_master_bus_add_device(
        bus,
        &device_config,
        &dev
    );

    if (err != ESP_OK) {

        i2c_del_master_bus(bus);

        bus = NULL;
        dev = NULL;

        return err;
    }

    return ESP_OK;
}


/**
 * @brief Request and receive one SHT20 measurement.
 *
 * @param command Measurement command.
 * @param delay_ms Sensor conversion delay.
 * @param raw Pointer to store raw measurement.
 *
 * @return ESP_OK on success, otherwise an error code.
 */
static esp_err_t read_value(
    uint8_t command,
    uint32_t delay_ms,
    uint16_t *raw
)
{
    if (dev == NULL || raw == NULL) {
        return ESP_ERR_INVALID_STATE;
    }

    uint8_t data[3];

    /* Send measurement command to SHT20. */

    esp_err_t err = i2c_master_transmit(
        dev,
        &command,
        1,
        I2C_TIMEOUT_MS
    );

    if (err != ESP_OK) {
        return err;
    }


    /* Wait for sensor measurement conversion. */

    vTaskDelay(pdMS_TO_TICKS(delay_ms));


    /* Receive two data bytes and one CRC byte. */

    err = i2c_master_receive(
        dev,
        data,
        sizeof(data),
        I2C_TIMEOUT_MS
    );

    if (err != ESP_OK) {
        return err;
    }


    /* Verify received measurement using CRC. */

    if (crc8(data) != data[2]) {
        return ESP_ERR_INVALID_CRC;
    }


    /* Combine two bytes into a 16-bit raw measurement. */

    uint16_t value =
        ((uint16_t)data[0] << 8) | data[1];


    /* Remove the two status bits. */

    value &= 0xFFFC;

    *raw = value;

    return ESP_OK;
}


/**
 * @brief Read temperature and relative humidity.
 */
esp_err_t sht20_read(
    float *temperature_c,
    float *humidity_rh
)
{
    /* Validate output pointers. */

    if (temperature_c == NULL || humidity_rh == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    /* Check whether SHT20 has been initialized. */

    if (dev == NULL) {
        return ESP_ERR_INVALID_STATE;
    }


    uint16_t raw_temp;
    uint16_t raw_humidity;


    /* Read temperature measurement. */

    esp_err_t err = read_value(
        TEMP_COMMAND,
        TEMP_DELAY_MS,
        &raw_temp
    );

    if (err != ESP_OK) {
        return err;
    }


    /* Read humidity measurement. */

    err = read_value(
        HUMIDITY_COMMAND,
        HUMIDITY_DELAY_MS,
        &raw_humidity
    );

    if (err != ESP_OK) {
        return err;
    }


    /* Convert raw temperature into degrees Celsius. */

    float temperature =
        -46.85f + (175.72f * raw_temp / 65536.0f);


    /* Convert raw humidity into percentage. */

    float humidity =
        -6.0f + (125.0f * raw_humidity / 65536.0f);


    /* Validate converted measurements. */

    if (temperature < -40.0f || temperature > 125.0f) {
        return ESP_ERR_INVALID_RESPONSE;
    }

    if (humidity < 0.0f || humidity > 100.0f) {
        return ESP_ERR_INVALID_RESPONSE;
    }


    /* Update output variables only after successful validation. */

    *temperature_c = temperature;
    *humidity_rh = humidity;

    return ESP_OK;
}
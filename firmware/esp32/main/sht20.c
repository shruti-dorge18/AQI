#include "sht20.h"
#include "driver/i2c_master.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#define SHT20_ADDR 0x40
#define SDA_GPIO 21
#define SCL_GPIO 22

static i2c_master_bus_handle_t bus;
static i2c_master_dev_handle_t dev;

static unsigned char crc8(const unsigned char *data)
{
    unsigned char crc = 0;

    for (int i = 0; i < 2; i++) {
        crc ^= data[i];
        for (int j = 0; j < 8; j++)
            crc = (crc & 0x80) ? (crc << 1) ^ 0x31 : crc << 1;
    }

    return crc;
}

esp_err_t sht20_init(void)
{
    i2c_master_bus_config_t cfg = {
        .i2c_port = I2C_NUM_0,
        .sda_io_num = SDA_GPIO,
        .scl_io_num = SCL_GPIO,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = true
    };

    esp_err_t err = i2c_new_master_bus(&cfg, &bus);
    if (err != ESP_OK) return err;

    i2c_device_config_t device_cfg = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = SHT20_ADDR,
        .scl_speed_hz = 100000
    };

    err = i2c_master_bus_add_device(bus, &device_cfg, &dev);
    if (err != ESP_OK) {
        i2c_del_master_bus(bus);
        bus = NULL;
    }

    return err;
}

static esp_err_t read_value(unsigned char command,
                            int delay_ms, unsigned short *raw)
{
    unsigned char data[3];

    esp_err_t err = i2c_master_transmit(dev, &command, 1, 1000);
    if (err != ESP_OK) return err;

    vTaskDelay(pdMS_TO_TICKS(delay_ms));

    err = i2c_master_receive(dev, data, 3, 1000);
    if (err != ESP_OK) return err;

    if (crc8(data) != data[2]) return ESP_ERR_INVALID_CRC;

    *raw = ((unsigned short)data[0] << 8) | data[1];
    *raw &= 0xFFFC;

    return ESP_OK;
}

esp_err_t sht20_read(float *temperature_c, float *humidity_rh)
{
    if (!temperature_c || !humidity_rh || !dev)
        return ESP_ERR_INVALID_ARG;

    unsigned short raw_temp, raw_rh;

    esp_err_t err = read_value(0xF3, 100, &raw_temp);
    if (err != ESP_OK) return err;

    err = read_value(0xF5, 40, &raw_rh);
    if (err != ESP_OK) return err;

    *temperature_c = -46.85f + 175.72f * raw_temp / 65536.0f;
    *humidity_rh = -6.0f + 125.0f * raw_rh / 65536.0f;

    return ESP_OK;
}
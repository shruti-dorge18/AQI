#include "pms5003.h"

#include <stdint.h>
#include "driver/uart.h"

#define PMS_UART       UART_NUM_1
#define PMS_RX_GPIO    16
#define PMS_TX_GPIO    17
#define PMS_BAUD       9600
#define FRAME_SIZE     32

esp_err_t pms5003_init(void)
{
    uart_config_t config = {
        .baud_rate = PMS_BAUD,
        .data_bits = UART_DATA_8_BITS,
        .parity = UART_PARITY_DISABLE,
        .stop_bits = UART_STOP_BITS_1,
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
        .source_clk = UART_SCLK_DEFAULT,
    };

    esp_err_t err = uart_driver_install(PMS_UART, 1024, 0, 0, NULL, 0);
    if (err != ESP_OK) return err;

    err = uart_param_config(PMS_UART, &config);
    if (err != ESP_OK) return err;

    return uart_set_pin(
        PMS_UART, PMS_TX_GPIO, PMS_RX_GPIO,
        UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE
    );
}

esp_err_t pms5003_read(uint16_t *pm25, uint16_t *pm10)
{
    if (pm25 == NULL || pm10 == NULL)
        return ESP_ERR_INVALID_ARG;

    uint8_t frame[FRAME_SIZE];
    uint8_t byte;
    int state = 0;

    while (1) {
        if (uart_read_bytes(PMS_UART, &byte, 1, pdMS_TO_TICKS(1000)) != 1)
            return ESP_ERR_TIMEOUT;

        if (state == 0) {
            if (byte == 0x42) {
                frame[0] = byte;
                state = 1;
            }
        } else if (state == 1) {
            if (byte == 0x4D) {
                frame[1] = byte;
                state = 2;
            } else {
                state = (byte == 0x42) ? 1 : 0;
                if (state == 1) frame[0] = byte;
            }
        } else {
            frame[state++] = byte;

            if (state == FRAME_SIZE) {
                state = 0;

                uint16_t length =
                    ((uint16_t)frame[2] << 8) | frame[3];

                if (length != 28)
                    continue;

                uint16_t checksum = 0;
                for (int i = 0; i < 30; i++)
                    checksum += frame[i];

                uint16_t received =
                    ((uint16_t)frame[30] << 8) | frame[31];

                if (checksum != received)
                    continue;

                /* Atmospheric/environmental PM readings. */
                *pm25 = ((uint16_t)frame[12] << 8) | frame[13];
                *pm10 = ((uint16_t)frame[14] << 8) | frame[15];

                return ESP_OK;
            }
        }
    }
}
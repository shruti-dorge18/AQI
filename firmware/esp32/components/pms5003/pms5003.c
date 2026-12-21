#include "pms5003.h"

#include <stdbool.h>
#include <stdint.h>

#include "driver/uart.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_timer.h"

/* PMS5003 UART configuration */
#define PMS_UART           UART_NUM_1
#define PMS_RX_GPIO        16
#define PMS_TX_GPIO        17
#define PMS_BAUD           9600

/* Maximum time allowed to receive one complete frame */
#define PMS_READ_TIMEOUT_MS 2000
#define PMS_AVERAGING_WINDOW_MS 55000
#define PMS_MIN_VALID_FRAMES 20

static bool pms5003_initialized = false;


/**
 * @brief Initialize PMS5003 UART communication.
 */
esp_err_t pms5003_init(void)
{
    if (pms5003_initialized) {
        return ESP_OK;
    }

    uart_config_t config = {
        .baud_rate = PMS_BAUD,
        .data_bits = UART_DATA_8_BITS,
        .parity = UART_PARITY_DISABLE,
        .stop_bits = UART_STOP_BITS_1,
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
        .source_clk = UART_SCLK_DEFAULT,
    };

    esp_err_t err = uart_driver_install(
        PMS_UART,
        1024,
        0,
        0,
        NULL,
        0
    );

    if (err != ESP_OK) {
        return err;
    }

    err = uart_param_config(PMS_UART, &config);

    if (err != ESP_OK) {
        uart_driver_delete(PMS_UART);
        return err;
    }

    err = uart_set_pin(
        PMS_UART,
        PMS_TX_GPIO,
        PMS_RX_GPIO,
        UART_PIN_NO_CHANGE,
        UART_PIN_NO_CHANGE
    );

    if (err != ESP_OK) {
        uart_driver_delete(PMS_UART);
        return err;
    }

    pms5003_initialized = true;

    return ESP_OK;
}


/**
 * @brief Validate and parse a complete PMS5003 frame.
 */
esp_err_t pms5003_parse_frame(
    const uint8_t *frame,
    uint16_t *pm25,
    uint16_t *pm10
)
{
    if (frame == NULL || pm25 == NULL || pm10 == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    /* Check frame header */
    if (frame[0] != 0x42 || frame[1] != 0x4D) {
        return ESP_ERR_INVALID_RESPONSE;
    }

    /* Check frame length */
    uint16_t length =
        ((uint16_t)frame[2] << 8) | frame[3];

    if (length != 28) {
        return ESP_ERR_INVALID_SIZE;
    }

    /* Calculate checksum of bytes 0 to 29 */
    uint16_t checksum = 0;

    for (int i = 0; i < 30; i++) {
        checksum += frame[i];
    }

    /* Read received checksum from bytes 30 and 31 */
    uint16_t received_checksum =
        ((uint16_t)frame[30] << 8) | frame[31];

    if (checksum != received_checksum) {
        return ESP_ERR_INVALID_CRC;
    }

    /*
     * Atmospheric environment measurements:
     *
     * Bytes 12-13: PM2.5
     * Bytes 14-15: PM10
     */
    *pm25 = ((uint16_t)frame[12] << 8) | frame[13];

    *pm10 = ((uint16_t)frame[14] << 8) | frame[15];

    return ESP_OK;
}


/**
 * @brief Receive and read PM2.5 and PM10 from PMS5003.
 */
esp_err_t pms5003_read(uint16_t *pm25, uint16_t *pm10)
{
    if (pm25 == NULL || pm10 == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    if (!pms5003_initialized) {
        return ESP_ERR_INVALID_STATE;
    }

    uint8_t frame[PMS5003_FRAME_SIZE];

    uint8_t byte;
    int frame_index = 0;

    int64_t start_time = esp_timer_get_time();

    while (1) {

        /* Check total reading timeout */
        int64_t elapsed_ms =
            (esp_timer_get_time() - start_time) / 1000;

        if (elapsed_ms >= PMS_READ_TIMEOUT_MS) {
            return ESP_ERR_TIMEOUT;
        }

        int remaining_ms =
            PMS_READ_TIMEOUT_MS - (int)elapsed_ms;

        TickType_t wait_ticks = pdMS_TO_TICKS(remaining_ms);

        if (wait_ticks == 0) {
            wait_ticks = 1;
        }

        /* Receive one byte */
        int received = uart_read_bytes(
            PMS_UART,
            &byte,
            1,
            wait_ticks
        );

        if (received < 0) {
            return ESP_FAIL;
        }

        if (received == 0) {
            return ESP_ERR_TIMEOUT;
        }

        /*
         * State 0:
         * Wait for first header byte 0x42.
         */
        if (frame_index == 0) {

            if (byte == 0x42) {
                frame[0] = byte;
                frame_index = 1;
            }
        }

        /*
         * State 1:
         * Wait for second header byte 0x4D.
         */
        else if (frame_index == 1) {

            if (byte == 0x4D) {
                frame[1] = byte;
                frame_index = 2;
            }
            else if (byte == 0x42) {
                /* Possible new frame header */
                frame[0] = byte;
                frame_index = 1;
            }
            else {
                frame_index = 0;
            }
        }

        /*
         * Remaining states:
         * Collect the rest of the 32-byte frame.
         */
        else {

            frame[frame_index++] = byte;

            if (frame_index == PMS5003_FRAME_SIZE) {

                frame_index = 0;

                esp_err_t err = pms5003_parse_frame(
                    frame,
                    pm25,
                    pm10
                );

                if (err == ESP_OK) {
                    return ESP_OK;
                }

                /*
                 * Invalid frame:
                 * Continue searching for another frame.
                 */
            }
        }
    }
}


esp_err_t pms5003_read_minute_average(
    uint16_t *pm25,
    uint16_t *pm10,
    uint16_t *valid_frames)
{
    if (pm25 == NULL || pm10 == NULL || valid_frames == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    if (!pms5003_initialized) {
        return ESP_ERR_INVALID_STATE;
    }

    int64_t start_time = esp_timer_get_time();
    uint64_t pm25_sum = 0;
    uint64_t pm10_sum = 0;
    uint16_t count = 0;

    while ((esp_timer_get_time() - start_time) / 1000 <
           PMS_AVERAGING_WINDOW_MS) {
        uint16_t frame_pm25 = 0;
        uint16_t frame_pm10 = 0;
        esp_err_t err = pms5003_read(&frame_pm25, &frame_pm10);

        if (err == ESP_OK) {
            pm25_sum += frame_pm25;
            pm10_sum += frame_pm10;
            if (count < UINT16_MAX) {
                count++;
            }
        } else if (err != ESP_ERR_TIMEOUT) {
            return err;
        }
    }

    *valid_frames = count;
    if (count < PMS_MIN_VALID_FRAMES) {
        return ESP_ERR_TIMEOUT;
    }

    *pm25 = (uint16_t)((pm25_sum + count / 2U) / count);
    *pm10 = (uint16_t)((pm10_sum + count / 2U) / count);
    return ESP_OK;
}

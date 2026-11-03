#include <string.h>
#include "nvs.h"
#include "nvs_flash.h"

static uint32_t ack_count;
static uint32_t compact_state;

static int ack_exists;
static int compact_exists;

esp_err_t nvs_flash_init(void)
{
    return ESP_OK;
}

esp_err_t nvs_open(
    const char *namespace_name,
    int open_mode,
    nvs_handle_t *out_handle)
{
    (void)open_mode;

    if (namespace_name == NULL || out_handle == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    if (strcmp(namespace_name, "aqi_queue") != 0) {
        return ESP_ERR_INVALID_ARG;
    }

    *out_handle = 1;
    return ESP_OK;
}

esp_err_t nvs_get_u32(
    nvs_handle_t handle,
    const char *key,
    uint32_t *out_value)
{
    if (handle != 1 || key == NULL || out_value == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    if (strcmp(key, "ack_count") == 0) {
        if (!ack_exists) {
            return ESP_ERR_NVS_NOT_FOUND;
        }

        *out_value = ack_count;
        return ESP_OK;
    }

    if (strcmp(key, "compact_state") == 0) {
        if (!compact_exists) {
            return ESP_ERR_NVS_NOT_FOUND;
        }

        *out_value = compact_state;
        return ESP_OK;
    }

    return ESP_ERR_NVS_NOT_FOUND;
}

esp_err_t nvs_set_u32(
    nvs_handle_t handle,
    const char *key,
    uint32_t value)
{
    if (handle != 1 || key == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    if (strcmp(key, "ack_count") == 0) {
        ack_count = value;
        ack_exists = 1;
        return ESP_OK;
    }

    if (strcmp(key, "compact_state") == 0) {
        compact_state = value;
        compact_exists = 1;
        return ESP_OK;
    }

    return ESP_ERR_INVALID_ARG;
}

esp_err_t nvs_commit(nvs_handle_t handle)
{
    return handle == 1 ? ESP_OK : ESP_ERR_INVALID_ARG;
}

void nvs_close(nvs_handle_t handle)
{
    (void)handle;
}

/* Host-test helper: simulate a fresh NVS state. */

void host_nvs_reset(void)
{
    ack_count = 0;
    compact_state = 0;
    ack_exists = 0;
    compact_exists = 0;
}

void host_nvs_set_ack(uint32_t value)
{
    ack_count = value;
    ack_exists = 1;
}


void host_nvs_set_compaction_state(uint32_t value)
{
    compact_state = value;
    compact_exists = 1;
}
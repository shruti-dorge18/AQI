#include <stdio.h>
#include <stdlib.h>
#include <sys/stat.h>

#include "esp_littlefs.h"

esp_err_t esp_vfs_littlefs_register(
    const esp_vfs_littlefs_conf_t *conf)
{
    if (conf == NULL || conf->base_path == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    if (mkdir(conf->base_path, 0777) != 0) {
        struct stat info;

        if (stat(conf->base_path, &info) != 0 ||
            !S_ISDIR(info.st_mode)) {
            return ESP_FAIL;
        }
    }

    return ESP_OK;
}

esp_err_t esp_littlefs_info(
    const char *partition_label,
    size_t *total_bytes,
    size_t *used_bytes)
{
    (void)partition_label;

    if (total_bytes == NULL || used_bytes == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    *total_bytes = 896 * 1024;
    *used_bytes = 0;

    return ESP_OK;
}

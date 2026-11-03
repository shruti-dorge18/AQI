#ifndef ESP_LITTLEFS_H
#define ESP_LITTLEFS_H

#include <stddef.h>
#include "esp_err.h"

typedef struct {
    const char *base_path;
    const char *partition_label;
    int format_if_mount_failed;
    int dont_mount;
} esp_vfs_littlefs_conf_t;

esp_err_t esp_vfs_littlefs_register(
    const esp_vfs_littlefs_conf_t *conf
);

esp_err_t esp_littlefs_info(
    const char *partition_label,
    size_t *total_bytes,
    size_t *used_bytes
);

#endif

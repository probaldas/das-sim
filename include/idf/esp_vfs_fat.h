// FAT on SPI flash for DasSim: "mounting" maps the base path (e.g. /spiflash)
// to <data dir>/<base path>, and fopen/stat/mkdir/... see that folder.
#pragma once
#include <stddef.h>
#include <stdbool.h>
#include "esp_err.h"
#include "wear_levelling.h"
#ifdef __cplusplus
extern "C" {
#endif
typedef struct { bool format_if_mount_failed; int max_files; size_t allocation_unit_size; bool disk_status_check_enable; bool use_one_fat; } esp_vfs_fat_mount_config_t;
esp_err_t esp_vfs_fat_spiflash_mount_rw_wl(const char* base_path, const char* partition_label,
                                           const esp_vfs_fat_mount_config_t* cfg, wl_handle_t* wl);
esp_err_t esp_vfs_fat_spiflash_unmount_rw_wl(const char* base_path, wl_handle_t wl);
esp_err_t esp_vfs_fat_spiflash_mount_ro(const char* base_path, const char* partition_label, const esp_vfs_fat_mount_config_t* cfg);
// Map any path prefix to a folder in DasSim's data dir (also for SPIFFS/LittleFS mounts).
void dassim_vfs_mount(const char* base_path);
#ifdef __cplusplus
}
#endif

// sdkconfig.h for ESP-IDF firmware in DasSim: the StopWatch's chip and sizes.
// Firmware-specific CONFIG_ options can be added with -D in the target.
#pragma once
#define CONFIG_IDF_TARGET "esp32s3"
#define CONFIG_IDF_TARGET_ESP32S3 1
#define CONFIG_FREERTOS_HZ 1000
#define CONFIG_SPIRAM 1
#define CONFIG_ESP_MAIN_TASK_STACK_SIZE 10240
#define CONFIG_ESP_DEFAULT_CPU_FREQ_MHZ 240
#define CONFIG_ESPTOOLPY_FLASHSIZE_16MB 1
#define CONFIG_WL_SECTOR_SIZE 4096
#define CONFIG_LOG_MAXIMUM_LEVEL 3
#define CONFIG_MCUI_RENDER_VECTOR 1

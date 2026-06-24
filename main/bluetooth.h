#ifndef BLUETOOTH_H
#define BLUETOOTH_H

#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief 初始化蓝牙并输出配置信息
 * 
 * @return esp_err_t ESP_OK表示成功，其他值表示失败
 */
esp_err_t bluetooth_init(void);

/**
 * @brief 设置蓝牙设备名称
 * 
 * @param name 设备名称字符串
 * @return esp_err_t ESP_OK表示成功，其他值表示失败
 */
esp_err_t bluetooth_set_device_name(const char *name);

/**
 * @brief 获取当前蓝牙设备名称
 * 
 * @param name 用于存储设备名称的缓冲区
 * @param max_len 缓冲区最大长度
 * @return esp_err_t ESP_OK表示成功，其他值表示失败
 */
esp_err_t bluetooth_get_device_name(char *name, size_t max_len);

#ifdef __cplusplus
}
#endif

#endif /* BLUETOOTH_H */
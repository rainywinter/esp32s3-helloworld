#ifndef WIFI_H
#define WIFI_H

#include <stdint.h>

/**
 * @brief WiFi网络信息结构体
 */
typedef struct {
    char ssid[33];  // WiFi名称（最多32字节）
    int8_t rssi;    // 信号强度（dBm）
} wifi_network_t;

/**
 * @brief WiFi扫描结果结构体
 */
typedef struct {
    wifi_network_t *networks;  // WiFi网络数组
    uint16_t count;            // 网络数量
} wifi_scan_result_t;

void wifi_start(void);

/**
 * @brief 扫描WiFi网络
 * @return wifi_scan_result_t* 扫描结果（需要调用者释放），失败返回NULL
 */
wifi_scan_result_t* wifi_scan_networks(void);

/**
 * @brief 释放WiFi扫描结果内存
 * @param result 扫描结果
 */
void wifi_free_scan_result(wifi_scan_result_t *result);

#endif
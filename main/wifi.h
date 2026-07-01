#ifndef WIFI_H
#define WIFI_H

#include <stdint.h>
#include "esp_err.h"

/**
 * @brief WiFi网络信息结构体
 */
typedef struct {
    char ssid[33];  // WiFi名称（最多32字节）
    int8_t rssi;    // 信号强度（dBm）
    char ip[16];    // 获取到的IP地址（点分十进制格式）
} wifi_network_t;

// WiFi连接状态枚举
typedef enum {
    WIFI_STATUS_DISCONNECTED = 0, // 未连接
    WIFI_STATUS_CONNECTED,       // 已连接
    WIFI_STATUS_CONNECTED_GOT_IP  // 已获取IP
} wifi_status_t;

// WiFi连接信息结构体
typedef struct {
    wifi_status_t status;      // 连接状态
    char failed_reason[128];    // 连接失败原因（最大127字节）
    wifi_network_t network;    // 当前连接的网络信息
} wifi_connection_info_t;

/**
 * @brief WiFi扫描结果结构体
 */
typedef struct {
    wifi_network_t *networks;  // WiFi网络数组
    uint16_t count;            // 当前返回的网络数
    uint16_t total_count;      // 总网络数
    bool has_more;             // 是否有更多数据
} wifi_scan_result_t;

void wifi_init(void);
void wifi_restore(void);

/**
 * @brief 扫描WiFi网络（一次性返回所有结果）
 * @return wifi_scan_result_t* 扫描结果（需要调用者释放），失败返回NULL
 */
wifi_scan_result_t* wifi_scan_networks(void);

/**
 * @brief 分页扫描WiFi网络（支持缓存）
 * @param page_size 每页大小
 * @param page_num 页码（从0开始）
 * @return wifi_scan_result_t* 扫描结果（需要调用者释放），失败返回NULL
 */
wifi_scan_result_t* wifi_scan_networks_paged(uint16_t page_size, uint16_t page_num);

/**
 * @brief 释放WiFi扫描结果内存
 * @param result 扫描结果
 */
void wifi_free_scan_result(wifi_scan_result_t *result);

/**
 * @brief 连接指定的WiFi网络
 * @param ssid WiFi名称
 * @param password WiFi密码
 * @return esp_err_t ESP_OK表示成功，其他表示失败
 */
esp_err_t wifi_connect_to_network(const char *ssid, const char *password);

/**
 * @brief 断开WiFi连接
 * @param wait_disconnect 是否等待断开完成
 * @param timeout_ms 等待超时时间（毫秒）
 * @return true 断开成功，false 失败或超时
 */
bool wifi_disconnect(bool wait_disconnect, uint32_t timeout_ms);

/**
 * @brief 将WiFi断开原因码转换为可读字符串
 * @param reason 断开原因码（来自 WIFI_EVENT_STA_DISCONNECTED 事件）
 * @return 原因字符串描述
 */
const char* wifi_disconnect_reason_to_string(uint8_t reason);

/**
 * @brief 获取当前WiFi连接状态
 * @param info 输出参数，用于存储连接状态信息
 */
wifi_connection_info_t wifi_get_connection_status(void);


void wifi_connected(void);
void wifi_disconnected(void);
#endif
#ifndef BLUETOOTH_MSG_H
#define BLUETOOTH_MSG_H

#include <stdint.h>
#include "cJSON.h"

#ifdef __cplusplus
extern "C" {
#endif

/* 消息ID常量定义 */
#define MSG_ID_ECHO_REQUEST        1    /* echo请求 */
#define MSG_ID_ECHO_RESPONSE       2    /* echo响应 */
#define MSG_ID_WIFI_SCAN_REQUEST   3    /* WiFi扫描请求 */
#define MSG_ID_WIFI_SCAN_RESPONSE  4    /* WiFi扫描响应 */
#define MSG_ID_WIFI_CONNECT_REQUEST  5  /* WiFi连接请求 */
#define MSG_ID_WIFI_CONNECT_RESPONSE 6  /* WiFi连接响应 */
#define MSG_ID_WIFI_STATUS_REQUEST   7  /* WiFi连接状态查询请求 */
#define MSG_ID_WIFI_STATUS_RESPONSE  8  /* WiFi连接状态查询响应 */

/**
 * @brief 解析JSON消息并构建响应
 * 
 * @param data 接收到的原始数据
 * @param length 数据长度
 * @return char* 响应JSON字符串（需要调用者释放），失败返回NULL
 */
char* bluetooth_parse_and_build_response(const uint8_t *data, uint16_t length);

/**
 * @brief 处理消息ID=MSG_ID_ECHO_REQUEST：echo类型，将收到的msg原样返回
 * 
 * @param response 响应JSON对象
 * @param msg_item 消息内容
 */
void bluetooth_handle_echo(cJSON *response, cJSON *msg_item);

/**
 * @brief 处理消息ID=MSG_ID_WIFI_SCAN_REQUEST：扫描WiFi网络（支持分页）
 * 
 * @param response 响应JSON对象
 * @param msg_item 消息内容（可包含分页参数）
 */
void bluetooth_handle_wifi_scan(cJSON *response, cJSON *msg_item);

/**
 * @brief 根据消息ID处理不同类型的消息
 * 
 * @param response 响应JSON对象
 * @param msg_id 消息ID
 * @param msg_item 消息内容
 */
void bluetooth_process_message_id(cJSON *response, int msg_id, cJSON *msg_item);

#ifdef __cplusplus
}
#endif

#endif /* BLUETOOTH_MSG_H */
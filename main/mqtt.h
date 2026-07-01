#ifndef MQTT_H
#define MQTT_H

#include <stdint.h>
#include <stdbool.h>
#include <esp_err.h>

// MQTT客户端配置
typedef struct {
    char *host;                  // MQTT服务器地址
    uint16_t port;               // MQTT服务器端口
    char *client_id;             // 客户端ID
    char *username;              // 用户名（可选）
    char *password;              // 密码（可选）
    int keepalive;               // 心跳间隔（秒）
    bool clean_session;          // 清除会话标志
    char *lwt_topic;             // 遗嘱主题（可选）
    char *lwt_msg;               // 遗嘱消息（可选）
    int lwt_qos;                 // 遗嘱QoS
    bool lwt_retain;             // 遗嘱保留标志
} mqtt_config_t;

// MQTT消息回调函数类型
typedef void (*mqtt_message_callback_t)(const char *topic, const char *payload, int topic_len, int payload_len);

// MQTT连接状态回调函数类型
typedef void (*mqtt_connection_callback_t)(bool connected);

// 初始化MQTT客户端
esp_err_t mqtt_init(const mqtt_config_t *config);

// 连接MQTT服务器
esp_err_t mqtt_connect(void);

// 断开MQTT连接
void mqtt_disconnect(void);

// 订阅主题
esp_err_t mqtt_subscribe(const char *topic, int qos);

// 取消订阅
esp_err_t mqtt_unsubscribe(const char *topic);

// 发布消息
esp_err_t mqtt_publish(const char *topic, const char *payload, int payload_len, int qos, bool retain);

// 设置消息回调
void mqtt_set_message_callback(mqtt_message_callback_t callback);

// 设置连接状态回调
void mqtt_set_connection_callback(mqtt_connection_callback_t callback);

// 获取连接状态
bool mqtt_is_connected(void);

// 启动MQTT事件循环任务
esp_err_t mqtt_start_event_loop(void);

// 停止MQTT事件循环任务
void mqtt_stop_event_loop(void);

#endif // MQTT_H
#include "mqtt.h"
#include "esp_log.h"
#include "esp_event.h"
#include "esp_err.h"
#include <string.h>

// ESP-IDF版本兼容
#if ESP_IDF_VERSION >= ESP_IDF_VERSION_VAL(5, 0, 0)
#include "mqtt_client.h"
#else
#include "esp_mqtt.h"
#endif

static const char *TAG = "MQTT";

static esp_mqtt_client_handle_t mqtt_client = NULL;
static mqtt_message_callback_t message_callback = NULL;
static mqtt_connection_callback_t connection_callback = NULL;
static bool mqtt_connected = false;

// MQTT事件处理函数
static void mqtt_event_handler(void *handler_args, esp_event_base_t base, int32_t event_id, void *event_data) {
    ESP_LOGD(TAG, "Event dispatched from event loop base=%s, event_id=%d", base, event_id);
    
    esp_mqtt_event_handle_t event = event_data;
    esp_mqtt_client_handle_t client = event->client;
    
    switch ((esp_mqtt_event_id_t)event_id) {
        case MQTT_EVENT_CONNECTED:
            ESP_LOGI(TAG, "MQTT连接成功");
            mqtt_connected = true;
            if (connection_callback) {
                connection_callback(true);
            }
            break;
        
        case MQTT_EVENT_DISCONNECTED:
            ESP_LOGI(TAG, "MQTT连接断开");
            mqtt_connected = false;
            if (connection_callback) {
                connection_callback(false);
            }
            break;
        
        case MQTT_EVENT_SUBSCRIBED:
            ESP_LOGI(TAG, "订阅成功, msg_id=%d", event->msg_id);
            break;
        
        case MQTT_EVENT_UNSUBSCRIBED:
            ESP_LOGI(TAG, "取消订阅成功, msg_id=%d", event->msg_id);
            break;
        
        case MQTT_EVENT_PUBLISHED:
            ESP_LOGI(TAG, "发布成功, msg_id=%d", event->msg_id);
            break;
        
        case MQTT_EVENT_DATA:
            ESP_LOGI(TAG, "收到MQTT消息");
            ESP_LOGI(TAG, "主题: %.*s", event->topic_len, event->topic);
            ESP_LOGI(TAG, "消息: %.*s", event->data_len, event->data);
            
            if (message_callback && event->topic && event->data) {
                message_callback(event->topic, event->data, event->topic_len, event->data_len);
            }
            break;
        
        case MQTT_EVENT_ERROR:
            ESP_LOGE(TAG, "MQTT错误");
            if (event->error_handle->error_type == MQTT_ERROR_TYPE_TCP_TRANSPORT) {
                ESP_LOGE(TAG, "TCP传输错误: %s", strerror(event->error_handle->esp_transport_sock_errno));
            }
            break;
        
        default:
            ESP_LOGI(TAG, "未知MQTT事件: %d", event->event_id);
            break;
    }
}

// 初始化MQTT客户端
esp_err_t mqtt_init(const mqtt_config_t *config) {
    if (!config || !config->host || !config->client_id) {
        ESP_LOGE(TAG, "无效的MQTT配置");
        return ESP_ERR_INVALID_ARG;
    }
    
    ESP_LOGI(TAG, "初始化MQTT客户端");
    ESP_LOGI(TAG, "服务器: %s:%d", config->host, config->port);
    ESP_LOGI(TAG, "客户端ID: %s", config->client_id);
    
    esp_mqtt_client_config_t mqtt_cfg = {
        .broker.address.uri = NULL,  // 将在下面设置
        .credentials.username = config->username,
        .credentials.authentication.password = config->password,
        .session.keepalive = config->keepalive > 0 ? config->keepalive : 60,
    };
    
    // 构建URI
    char uri[256];
    snprintf(uri, sizeof(uri), "mqtt://%s:%d", config->host, config->port);
    mqtt_cfg.broker.address.uri = uri;
    
    // 设置遗嘱消息
    if (config->lwt_topic && config->lwt_msg) {
        mqtt_cfg.session.last_will.topic = config->lwt_topic;
        mqtt_cfg.session.last_will.msg = config->lwt_msg;
        mqtt_cfg.session.last_will.qos = config->lwt_qos;
        mqtt_cfg.session.last_will.retain = config->lwt_retain;
        ESP_LOGI(TAG, "遗嘱主题: %s", config->lwt_topic);
    }
    
    mqtt_client = esp_mqtt_client_init(&mqtt_cfg);
    if (!mqtt_client) {
        ESP_LOGE(TAG, "MQTT客户端初始化失败");
        return ESP_FAIL;
    }
    
    // 注册事件处理
    esp_mqtt_client_register_event(mqtt_client, ESP_EVENT_ANY_ID, mqtt_event_handler, NULL);
    
    ESP_LOGI(TAG, "MQTT客户端初始化成功");
    return ESP_OK;
}

// 连接MQTT服务器
esp_err_t mqtt_connect(void) {
    if (!mqtt_client) {
        ESP_LOGE(TAG, "MQTT客户端未初始化");
        return ESP_ERR_INVALID_STATE;
    }
    
    ESP_LOGI(TAG, "连接MQTT服务器...");
    esp_err_t ret = esp_mqtt_client_start(mqtt_client);
    
    if (ret == ESP_OK) {
        ESP_LOGI(TAG, "MQTT连接请求已发送");
    } else {
        ESP_LOGE(TAG, "MQTT连接失败: %s", esp_err_to_name(ret));
    }
    
    return ret;
}

// 断开MQTT连接
void mqtt_disconnect(void) {
    if (!mqtt_client) {
        ESP_LOGW(TAG, "MQTT客户端未初始化");
        return;
    }
    
    ESP_LOGI(TAG, "断开MQTT连接...");
    esp_mqtt_client_stop(mqtt_client);
    ESP_LOGI(TAG, "MQTT连接已断开");
}

// 订阅主题
esp_err_t mqtt_subscribe(const char *topic, int qos) {
    if (!mqtt_client || !topic) {
        ESP_LOGE(TAG, "无效参数");
        return ESP_ERR_INVALID_ARG;
    }
    
    ESP_LOGI(TAG, "订阅主题: %s, QoS: %d", topic, qos);
    
    int msg_id = esp_mqtt_client_subscribe(mqtt_client, topic, qos);
    if (msg_id < 0) {
        ESP_LOGE(TAG, "订阅失败");
        return ESP_FAIL;
    }
    
    ESP_LOGI(TAG, "订阅请求已发送, msg_id=%d", msg_id);
    return ESP_OK;
}

// 取消订阅
esp_err_t mqtt_unsubscribe(const char *topic) {
    if (!mqtt_client || !topic) {
        ESP_LOGE(TAG, "无效参数");
        return ESP_ERR_INVALID_ARG;
    }
    
    ESP_LOGI(TAG, "取消订阅主题: %s", topic);
    
    int msg_id = esp_mqtt_client_unsubscribe(mqtt_client, topic);
    if (msg_id < 0) {
        ESP_LOGE(TAG, "取消订阅失败");
        return ESP_FAIL;
    }
    
    ESP_LOGI(TAG, "取消订阅请求已发送, msg_id=%d", msg_id);
    return ESP_OK;
}

// 发布消息
esp_err_t mqtt_publish(const char *topic, const char *payload, int payload_len, int qos, bool retain) {
    if (!mqtt_client || !topic) {
        ESP_LOGE(TAG, "无效参数");
        return ESP_ERR_INVALID_ARG;
    }
    
    ESP_LOGI(TAG, "发布消息:");
    ESP_LOGI(TAG, "  主题: %s", topic);
    ESP_LOGI(TAG, "  QoS: %d", qos);
    ESP_LOGI(TAG, "  保留: %s", retain ? "是" : "否");
    ESP_LOGI(TAG, "  消息长度: %d", payload_len);
    
    int msg_id = esp_mqtt_client_publish(mqtt_client, topic, payload, payload_len, qos, retain);
    if (msg_id < 0) {
        ESP_LOGE(TAG, "发布失败");
        return ESP_FAIL;
    }
    
    ESP_LOGI(TAG, "发布请求已发送, msg_id=%d", msg_id);
    return ESP_OK;
}

// 设置消息回调
void mqtt_set_message_callback(mqtt_message_callback_t callback) {
    message_callback = callback;
    ESP_LOGI(TAG, "消息回调已设置");
}

// 设置连接状态回调
void mqtt_set_connection_callback(mqtt_connection_callback_t callback) {
    connection_callback = callback;
    ESP_LOGI(TAG, "连接状态回调已设置");
}

// 获取连接状态
bool mqtt_is_connected(void) {
    return mqtt_connected;
}

// 启动MQTT事件循环任务
esp_err_t mqtt_start_event_loop(void) {
    if (!mqtt_client) {
        ESP_LOGE(TAG, "MQTT客户端未初始化");
        return ESP_ERR_INVALID_STATE;
    }
    
    // ESP-IDF的MQTT客户端会自动处理事件循环
    ESP_LOGI(TAG, "MQTT事件循环已启动");
    return ESP_OK;
}

// 停止MQTT事件循环任务
void mqtt_stop_event_loop(void) {
    if (!mqtt_client) {
        ESP_LOGW(TAG, "MQTT客户端未初始化");
        return;
    }
    
    esp_mqtt_client_destroy(mqtt_client);
    mqtt_client = NULL;
    message_callback = NULL;
    connection_callback = NULL;
    
    ESP_LOGI(TAG, "MQTT事件循环已停止");
}
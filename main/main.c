#include <stdio.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "esp_err.h"
#include "esp_netif.h"
#include "nvs_flash.h"

#include "led.h"
#include "wifi.h"
#include "bluetooth.h"
#include "mqtt.h"
#include "network.h"
#include "sntp.h"
#include "util.h"
#include "voice_recognition.h"

void init_mqtt(void);
void report_status(void *pvParameters);

const char *TAG = "MAIN";

// MQTT消息回调函数
static void mqtt_message_received(const char *topic, const char *payload, int topic_len, int payload_len) {
    ESP_LOGI(TAG, "收到MQTT消息 - 主题: %.*s, 消息长度: %d, 消息内容: %s", topic_len, topic, payload_len, payload);
}

static void on_voice_command(int command_id, const char *command_str) {
    ESP_LOGI(TAG, "语音命令: %s (ID: %d)", command_str, command_id);
    mqtt_publish("device/voice_cmd", command_str, strlen(command_str), 0, false);
}

void report_status(void *pvParameters)
{
    while (1) {
        vTaskDelay(pdMS_TO_TICKS(5000));
        char current_time[20];
        get_current_time(current_time, sizeof(current_time));
        mqtt_publish("device/status", current_time, strlen(current_time), 0, false);
    }
}

// MQTT连接状态回调函数
static void mqtt_connection_status(bool connected) {
    ESP_LOGI("MAIN", "MQTT连接状态: %s", connected ? "已连接" : "已断开");
    
    if (connected) {
        // 连接成功后订阅主题
        mqtt_subscribe("device/control", 0);
        mqtt_subscribe("device/config", 1);
        
        // 发布连接状态
        mqtt_publish("device/status", "{\"status\": \"connected\"}", 24, 0, false);

        xTaskCreate(report_status, "report_status", 4096, NULL, tskIDLE_PRIORITY + 1, NULL);
    }
}

void init_mqtt(void)
{
    // 初始化MQTT客户端（从sdkconfig读取配置）
    mqtt_config_t mqtt_config = {
        .host = CONFIG_MQTT_HOST,
        .port = CONFIG_MQTT_PORT,
        .client_id = CONFIG_MQTT_CLIENT_ID,
        .username = (strlen(CONFIG_MQTT_USERNAME) > 0) ? CONFIG_MQTT_USERNAME : NULL,
        .password = (strlen(CONFIG_MQTT_PASSWORD) > 0) ? CONFIG_MQTT_PASSWORD : NULL,
        .keepalive = CONFIG_MQTT_KEEPALIVE,
        .clean_session = true,
#ifdef CONFIG_MQTT_LWT_ENABLE
        .lwt_topic = CONFIG_MQTT_LWT_TOPIC,
        .lwt_msg = CONFIG_MQTT_LWT_MESSAGE,
        .lwt_qos = 0,
        .lwt_retain = false,
#else
        .lwt_topic = NULL,
        .lwt_msg = NULL,
        .lwt_qos = 0,
        .lwt_retain = false,
#endif
    };
    
    esp_err_t ret = mqtt_init(&mqtt_config);
    if (ret == ESP_OK) {
        // 设置回调函数
        mqtt_set_message_callback(mqtt_message_received);
        mqtt_set_connection_callback(mqtt_connection_status);
        
        // 启动MQTT事件循环
        mqtt_start_event_loop();
        
        ESP_LOGI("MAIN", "MQTT客户端初始化成功");
    } else {
        ESP_LOGE("MAIN", "MQTT客户端初始化失败: %s", esp_err_to_name(ret));
    }
}

void app_main(void)
{
    printf("Hello world!\n");
    led_turn_off();

    // should be called once before any other network function
    ESP_ERROR_CHECK(esp_netif_init());

    // 初始化 NVS（必须在 WiFi/BT 初始化之前调用）
    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ret = nvs_flash_init();
    }
    ESP_ERROR_CHECK(ret);

    // 初始化蓝牙并输出配置
    bluetooth_init();

    // 测试阶段，清空 Wi-Fi 配置
    wifi_restore();

    wifi_init();

    init_mqtt();

    while(true) {
        if (network_is_connected()) {
            ESP_LOGI(TAG, "网络已连接");
            // 初始化并同步时间
            my_sntp_init();
            
            // 等待时间同步（最多等待30秒）
            if (sntp_wait_sync(3000)) {
                ESP_LOGI(TAG, "时间同步成功");
            } else {
                ESP_LOGE(TAG, "时间同步失败");
            }

            ESP_LOGI(TAG, "尝试连接MQTT服务器...");
            mqtt_connect();

            // ESP_LOGI(TAG, "启动语音识别...");
            // voice_recognition_init();
            // voice_recognition_set_callback(on_voice_command);
            // voice_recognition_start();

            break;
        }
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}
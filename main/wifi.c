#include "wifi.h"

#include "esp_event.h"
#include "esp_log.h"
#include "esp_err.h"
#include "esp_wifi.h"



#define WIFI_SSID "ychn2.4"
#define WIFI_PASSWORD "home2026"
#define WIFI_MAX_RETRY 3

static const char * TAG = "my_wifi";
static int wifi_retry = 0;

static void event_handler(void *arg, esp_event_base_t eb, int32_t eid, void *ed)
{
    if (eb == WIFI_EVENT && eid == WIFI_EVENT_STA_START){
        ESP_LOGI(TAG, "wifi station 启动");
        esp_wifi_connect();
        return ;
    }

    if (eb == WIFI_EVENT && eid == WIFI_EVENT_STA_DISCONNECTED){
        ESP_LOGI(TAG, "wifi station 断开连接");
        if (wifi_retry < WIFI_MAX_RETRY){
            esp_wifi_connect();
            wifi_retry++;
            ESP_LOGI(TAG, "wifi 重连, retry %d", wifi_retry);
        }else{
            ESP_LOGI(TAG, "wifi 重连失败, max retry %d", WIFI_MAX_RETRY);
        }
        return ;
    }

    if (eb == IP_EVENT && eid == IP_EVENT_STA_GOT_IP){
        ip_event_got_ip_t *event_got_ip = (ip_event_got_ip_t *)ed;
        ESP_LOGI(TAG, "wifi 连接成功, IP地址：" IPSTR, IP2STR(&event_got_ip->ip_info.ip));
        return ;
    }
}

static void wifi_init_sta(void)
{
    // 初始化default事件循环
    ESP_ERROR_CHECK(esp_event_loop_create_default());

    // create wifi station
    esp_netif_create_default_wifi_sta();
    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));

    // register event handler
    esp_event_handler_instance_t any_id;
    esp_event_handler_instance_register(WIFI_EVENT, ESP_EVENT_ANY_ID, event_handler, NULL, &any_id);
    esp_event_handler_instance_t got_ip;
    esp_event_handler_instance_register(IP_EVENT, IP_EVENT_STA_GOT_IP, event_handler, NULL, &got_ip);
}

static void wifi_connect(void)
{
    wifi_config_t wifi_cfg = {
        .sta = {
            .ssid = WIFI_SSID,
            .password = WIFI_PASSWORD,
            .threshold = { WIFI_AUTH_WPA2_PSK },
            .pmf_cfg = {
                .capable = true,
                .required = false
            },
        },
    };
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &wifi_cfg));
    ESP_ERROR_CHECK(esp_wifi_start());
    // 关闭省电模式
    // ESP_ERROR_CHECK(esp_wifi_set_ps(WIFI_PS_NONE)); 
    ESP_LOGI(TAG, "wifi station 启动完成, 开始尝试连接");
}

void wifi_start(void)
{
    wifi_init_sta();
    wifi_connect();
}
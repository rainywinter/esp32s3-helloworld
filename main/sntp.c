#include <time.h>
#include <sys/time.h>
#include "esp_log.h"
#include "esp_sntp.h"

static const char *TAG = "SNTP";

// SNTP服务器列表（国内推荐使用阿里云或腾讯的NTP服务器）
static const char *ntp_servers[] = {
    "ntp.aliyun.com",
    "ntp.tencent.com", 
    "cn.pool.ntp.org",
    NULL
};

// SNTP同步完成回调
void sntp_time_sync_notification_cb(struct timeval *tv) {
    ESP_LOGI(TAG, "SNTP时间同步完成");
    
    // 获取同步后的时间
    time_t now = time(NULL);
    struct tm timeinfo;
    localtime_r(&now, &timeinfo);
    
    char strftime_buf[64];
    strftime(strftime_buf, sizeof(strftime_buf), "%Y-%m-%d %H:%M:%S", &timeinfo);
    ESP_LOGI(TAG, "当前时间: %s", strftime_buf);
}

// 初始化SNTP时间同步
void my_sntp_init(void) {
    ESP_LOGI(TAG, "初始化SNTP时间同步");
    
    // 设置时区（UTC+8，北京时间）
    setenv("TZ", "CST-8", 1);
    tzset();
    
    // 配置SNTP
    esp_sntp_setoperatingmode(SNTP_OPMODE_POLL);
    esp_sntp_setservername(0, ntp_servers[0]);
    
    // 设置同步完成回调
    sntp_set_time_sync_notification_cb(sntp_time_sync_notification_cb);
    
    // 启动SNTP
    esp_sntp_init();
}

// 等待时间同步完成（带超时）
bool sntp_wait_sync(uint32_t timeout_ms) {
    uint32_t start = xTaskGetTickCount();
    
    while (esp_sntp_get_sync_status() != SNTP_SYNC_STATUS_COMPLETED) {
        if ((xTaskGetTickCount() - start) * portTICK_PERIOD_MS >= timeout_ms) {
            ESP_LOGE(TAG, "SNTP同步超时");
            return false;
        }
        vTaskDelay(pdMS_TO_TICKS(100));
    }
    
    return true;
}
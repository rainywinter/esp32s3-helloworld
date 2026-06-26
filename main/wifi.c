#include "wifi.h"

#include "esp_event.h"
#include "esp_log.h"
#include "esp_err.h"
#include "esp_wifi.h"
#include "string.h"
#include "stdlib.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#define WIFI_SSID "ychn2.4"
#define WIFI_PASSWORD "home2026"
#define WIFI_MAX_RETRY 3

static const char * TAG = "my_wifi";
static int wifi_retry = 0;
static bool wifi_auto_reconnect = true;  // 自动重连标志
static TaskHandle_t scan_wait_task = NULL;  // 等待断开事件的任务句柄

// 缓存相关变量
static wifi_scan_result_t *wifi_scan_cache = NULL;
static uint32_t wifi_scan_timestamp = 0;
#define CACHE_EXPIRE_MS 30000  // 缓存有效期30秒

// 获取缓存的扫描结果
static wifi_scan_result_t* wifi_get_cached_result(void) {
    if (wifi_scan_cache != NULL) {
        uint32_t now = xTaskGetTickCount() * portTICK_PERIOD_MS;
        if (now - wifi_scan_timestamp < CACHE_EXPIRE_MS) {
            ESP_LOGI(TAG, "使用缓存的WiFi扫描结果");
            return wifi_scan_cache;
        }
        // 缓存过期，释放旧数据
        wifi_free_scan_result(wifi_scan_cache);
        wifi_scan_cache = NULL;
    }
    return NULL;
}

static void event_handler(void *arg, esp_event_base_t eb, int32_t eid, void *ed)
{
    if (eb == WIFI_EVENT && eid == WIFI_EVENT_STA_START){
        ESP_LOGI(TAG, "wifi station 启动");
        esp_wifi_connect();
        return ;
    }

    if (eb == WIFI_EVENT && eid == WIFI_EVENT_STA_DISCONNECTED){
        ESP_LOGI(TAG, "wifi station 断开连接");
        
        // 如果有任务在等待断开事件，通知它（事件驱动核心）
        if (scan_wait_task != NULL) {
            xTaskNotifyGive(scan_wait_task);
            scan_wait_task = NULL;
        }
        
        // 只有在允许自动重连时才进行重连
        if (wifi_auto_reconnect && wifi_retry < WIFI_MAX_RETRY){
            esp_wifi_connect();
            wifi_retry++;
            ESP_LOGI(TAG, "wifi 重连, retry %d", wifi_retry);
        }else if (!wifi_auto_reconnect){
            ESP_LOGI(TAG, "wifi 自动重连已禁用，跳过重连");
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

/**
 * @brief 等待WiFi断开连接（事件驱动方式）
 * @param timeout_ms 超时时间（毫秒）
 * @return true 断开成功，false 超时
 */
static bool wifi_wait_for_disconnect(uint32_t timeout_ms)
{
    // 先检查当前状态（可能已经断开）
    wifi_ap_record_t ap_info;
    esp_err_t ret = esp_wifi_sta_get_ap_info(&ap_info);
    if (ret != ESP_OK || ap_info.ssid[0] == 0) {
        ESP_LOGI(TAG, "WiFi已断开连接");
        
        // ⚠️ 关键修复：消费可能存在的通知，避免脏数据
        uint32_t dummy;
        xTaskNotifyWait(0, ULONG_MAX, &dummy, 0);  // 超时0，非阻塞消费
        
        scan_wait_task = NULL;  // 清理句柄（句柄已在外部设置）
        return true;
    }
    
    // 句柄已在外部设置，直接等待断开事件（事件驱动核心）
    BaseType_t result = xTaskNotifyWait(
        0,                      // 清除掩码
        ULONG_MAX,              // 退出时清除所有通知
        NULL,                   // 不保存通知值
        pdMS_TO_TICKS(timeout_ms) // 超时时间
    );
    
    scan_wait_task = NULL;  // 清理句柄
    
    if (result == pdPASS) {
        ESP_LOGI(TAG, "收到WiFi断开事件");
        return true;
    } else {
        ESP_LOGE(TAG, "等待WiFi断开连接超时");
        return false;
    }
}

/**
 * @brief 恢复WiFi自动重连并尝试重新连接
 */
static void wifi_resume_connection(void)
{
    wifi_auto_reconnect = true;
    esp_wifi_connect();
}

/**
 * @brief 内部WiFi扫描实现（不处理自动重连状态）
 * @return wifi_scan_result_t* 扫描结果（需要调用者释放），失败返回NULL
 */
static wifi_scan_result_t* wifi_scan_internal(void)
{
    ESP_LOGI(TAG, "开始扫描WiFi网络...");
    
    // WiFi断开后需要短暂延迟，确保硬件就绪
    vTaskDelay(pdMS_TO_TICKS(200));
    
    // 设置扫描配置（扫描所有信道）
    wifi_scan_config_t scan_config = {
        .ssid = 0,
        .bssid = 0,
        .channel = 0,  // 0表示扫描所有信道
        .show_hidden = true
    };
    
    // 开始扫描（使用阻塞模式，确保扫描完成）
    esp_err_t ret = esp_wifi_scan_start(&scan_config, true);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "WiFi扫描启动失败: %s", esp_err_to_name(ret));
        return NULL;
    }
    
    // 获取扫描结果数量
    uint16_t ap_count = 0;
    ret = esp_wifi_scan_get_ap_num(&ap_count);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "获取AP数量失败: %s", esp_err_to_name(ret));
        return NULL;
    }
    
    ESP_LOGI(TAG, "扫描完成，发现 %d 个WiFi网络", ap_count);
    
    // 如果没有发现网络，直接分配并返回空结果
    if (ap_count == 0) {
        wifi_scan_result_t *result = (wifi_scan_result_t *)malloc(sizeof(wifi_scan_result_t));
        if (!result) {
            ESP_LOGE(TAG, "内存分配失败");
            return NULL;
        }
        result->count = 0;
        result->total_count = 0;
        result->has_more = false;
        result->networks = NULL;
        return result;
    }
    
    // 由于支持分页发送，不再限制最大扫描数量
    uint16_t total_count = ap_count;
    
    // 获取AP记录（使用前再分配）
    wifi_ap_record_t *ap_records = (wifi_ap_record_t *)malloc(ap_count * sizeof(wifi_ap_record_t));
    if (!ap_records) {
        ESP_LOGE(TAG, "内存分配失败");
        return NULL;
    }
    
    ret = esp_wifi_scan_get_ap_records(&ap_count, ap_records);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "获取AP记录失败: %s", esp_err_to_name(ret));
        free(ap_records);
        return NULL;
    }
    
    // 分配结果结构体（使用前再分配）
    wifi_scan_result_t *result = (wifi_scan_result_t *)malloc(sizeof(wifi_scan_result_t));
    if (!result) {
        ESP_LOGE(TAG, "内存分配失败");
        free(ap_records);
        return NULL;
    }
    
    // 分配缓冲区存储AP信息（使用前再分配）
    result->networks = (wifi_network_t *)malloc(ap_count * sizeof(wifi_network_t));
    if (!result->networks) {
        ESP_LOGE(TAG, "内存分配失败");
        free(result);
        free(ap_records);
        return NULL;
    }
    
    result->count = ap_count;
    result->total_count = total_count;
    result->has_more = (total_count > ap_count);
    
    // 复制AP信息到结果结构体
    for (int i = 0; i < ap_count; i++) {
        memset(result->networks[i].ssid, 0, sizeof(result->networks[i].ssid));
        
        // 检查SSID是否为空（隐藏网络）
        if (ap_records[i].ssid[0] == 0) {
            strncpy(result->networks[i].ssid, "(隐藏网络)", sizeof(result->networks[i].ssid) - 1);
            ESP_LOGI(TAG, "WiFi网络: (隐藏网络), RSSI: %d dBm", ap_records[i].rssi);
        } else {
            strncpy(result->networks[i].ssid, (char *)ap_records[i].ssid, sizeof(result->networks[i].ssid) - 1);
            ESP_LOGI(TAG, "WiFi网络: %s, RSSI: %d dBm", result->networks[i].ssid, ap_records[i].rssi);
        }
        
        result->networks[i].rssi = ap_records[i].rssi;
    }
    
    free(ap_records);
    return result;
}

wifi_scan_result_t* wifi_scan_networks(void)
{
    // 禁用自动重连，避免扫描时被event_handler打断
    wifi_auto_reconnect = false;
    
    // ⚠️ 关键修复：先设置任务句柄，再断开连接
    // 避免断开事件先触发，而句柄还未赋值的竞态条件
    scan_wait_task = xTaskGetCurrentTaskHandle();
    
    // 停止当前的WiFi连接
    esp_wifi_disconnect();
    
    // 等待WiFi完全断开连接后再扫描（事件驱动方式）
    if (!wifi_wait_for_disconnect(3000)) {
        ESP_LOGE(TAG, "WiFi断开连接失败，跳过扫描");
        scan_wait_task = NULL;  // 清理句柄
        wifi_resume_connection();
        return NULL;
    }
    
    // 执行扫描
    wifi_scan_result_t *result = wifi_scan_internal();
    
    // 统一恢复自动重连并重新连接
    wifi_resume_connection();
    
    return result;
}

/**
 * @brief 分页扫描WiFi网络（支持缓存）
 * @param page_size 每页大小
 * @param page_num 页码（从0开始）
 * @return wifi_scan_result_t* 扫描结果（需要调用者释放），失败返回NULL
 */
wifi_scan_result_t* wifi_scan_networks_paged(uint16_t page_size, uint16_t page_num) {
    // 检查缓存
    wifi_scan_result_t *cached = wifi_get_cached_result();
    if (cached == NULL) {
        // 执行实际扫描（调用现有的扫描函数）
        cached = wifi_scan_networks();
        if (cached == NULL) {
            return NULL;
        }
        // 缓存结果
        wifi_scan_cache = cached;
        wifi_scan_timestamp = xTaskGetTickCount() * portTICK_PERIOD_MS;
    }
    
    // 计算分页
    uint16_t start = page_num * page_size;
    if (start >= cached->total_count) {
        // 超出范围，返回空结果
        wifi_scan_result_t *empty = malloc(sizeof(wifi_scan_result_t));
        empty->count = 0;
        empty->total_count = cached->total_count;
        empty->has_more = false;
        empty->networks = NULL;
        return empty;
    }
    
    // 提取当前页数据
    uint16_t end = (start + page_size > cached->total_count) ? 
                   cached->total_count : (start + page_size);
    uint16_t page_count = end - start;
    
    wifi_scan_result_t *page = malloc(sizeof(wifi_scan_result_t));
    page->count = page_count;
    page->total_count = cached->total_count;
    page->has_more = (end < cached->total_count);
    page->networks = malloc(page_count * sizeof(wifi_network_t));
    
    for (int i = 0; i < page_count; i++) {
        memcpy(&page->networks[i], &cached->networks[start + i], sizeof(wifi_network_t));
    }
    
    return page;
}

void wifi_free_scan_result(wifi_scan_result_t *result)
{
    if (result) {
        if (result->networks) {
            free(result->networks);
        }
        free(result);
    }
}
#include "wifi.h"
#include "network.h"

#include "esp_event.h"
#include "esp_log.h"
#include "esp_wifi.h"
#include "string.h"
#include "stdlib.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char * TAG = "MY_WIFI";
static TaskHandle_t disconnect_wait_task = NULL;  // 等待断开事件的任务句柄
static wifi_connection_info_t wifi_connection_info;  // 当前连接信息
static bool reconnect_enabled = false;  // 是否启用自动重连（蓝牙配网场景）

// 自动重连相关变量（退避算法）
static TaskHandle_t reconnect_task = NULL;         // 重连任务句柄
static uint32_t reconnect_count = 0;              // 重连尝试次数
static const uint32_t RECONNECT_BASE_DELAY_MS = 100;   // 基础重连延迟100毫秒
static const uint32_t RECONNECT_MAX_DELAY_MS = 30000;   // 最大重连延迟30秒


// 缓存相关变量
static wifi_scan_result_t *wifi_scan_cache = NULL;
static uint32_t wifi_scan_timestamp = 0;
#define CACHE_EXPIRE_MS 30000  // 缓存有效期30秒

/**
 * @brief 计算退避延迟时间（指数退避算法）
 * @return 延迟时间（毫秒）
 */
static uint32_t wifi_calculate_backoff_delay(void) {
    // 使用指数退避算法：delay = base_delay * 2^reconnect_count
    // 但不超过最大延迟
    uint32_t delay = RECONNECT_BASE_DELAY_MS;
    for (uint32_t i = 0; i < reconnect_count && delay < RECONNECT_MAX_DELAY_MS; i++) {
        delay *= 2;
    }
    // 确保不超过最大延迟
    if (delay > RECONNECT_MAX_DELAY_MS) {
        delay = RECONNECT_MAX_DELAY_MS;
    }
    return delay;
}

/**
 * @brief 自动重连任务（使用退避算法）
 * @param pvParameters 用户参数
 */
static void wifi_reconnect_task(void *pvParameters) {
    ESP_LOGI(TAG, "自动重连任务启动");
    
    while (reconnect_enabled) {
        // 计算退避延迟
        uint32_t delay_ms = wifi_calculate_backoff_delay();
        ESP_LOGI(TAG, "第 %d 次重连尝试，等待 %d ms...", reconnect_count + 1, delay_ms);
        
        // 等待延迟（期间检查是否需要退出）
        uint32_t wait_ticks = pdMS_TO_TICKS(delay_ms);
        
        for (uint32_t i = 0; i < wait_ticks && reconnect_enabled; i++) {
            vTaskDelay(1);
        }
        
        if (!reconnect_enabled) {
            ESP_LOGI(TAG, "自动重连已禁用，退出重连任务");
            break;
        }
        
        // 尝试重连
        ESP_LOGI(TAG, "尝试重连WiFi...");
        esp_err_t ret = esp_wifi_connect();
        if (ret != ESP_OK) {
            ESP_LOGE(TAG, "重连失败: %s，继续等待", esp_err_to_name(ret));
        } else {
            // 重连请求已发送，等待连接结果
            ESP_LOGI(TAG, "重连请求已发送");
        }
        
        // 每次循环后增加计数（用于退避算法）
        reconnect_count++;
        
        // 检查是否需要退出
        if (!reconnect_enabled) {
            ESP_LOGI(TAG, "自动重连已禁用，退出重连任务");
            break;
        }
    }
    
    reconnect_task = NULL;
    vTaskDelete(NULL);
}

/**
 * @brief 启动自动重连任务
 */
static void wifi_start_reconnect(void) {
    // 如果重连任务已经在运行，不需要重复启动
    if (reconnect_task != NULL) {
        ESP_LOGI(TAG, "自动重连任务已在运行中，无需重复启动");
        return;
    }
    
    // 确保重连标志已启用（可能在之前的断开操作中被禁用）
    reconnect_enabled = true;
    
    // 重置重连计数
    reconnect_count = 0;
    
    // 创建重连任务
    BaseType_t ret = xTaskCreate(
        wifi_reconnect_task,
        "wifi_reconnect",
        4096,
        NULL,
        tskIDLE_PRIORITY + 1,
        &reconnect_task
    );
    
    if (ret != pdPASS) {
        ESP_LOGE(TAG, "创建重连任务失败");
        reconnect_task = NULL;
    } else {
        ESP_LOGI(TAG, "自动重连任务已启动");
    }
}

/**
 * @brief 停止自动重连任务
 */
static void wifi_stop_reconnect(void) {
    if (reconnect_task != NULL) {
        // 禁用重连标志，让任务自行退出
        reconnect_enabled = false;
        
        // 等待任务退出
        vTaskDelay(pdMS_TO_TICKS(100));
        
        // 如果任务还没退出，强制删除
        if (reconnect_task != NULL) {
            vTaskDelete(reconnect_task);
            reconnect_task = NULL;
        }
        
        ESP_LOGI(TAG, "自动重连任务已停止");
    }
}

/**
 * @brief 重置重连计数（连接成功时调用）
 */
static void wifi_reset_reconnect_count(void) {
    reconnect_count = 0;
}

/**
 * @brief 将WiFi断开原因码转换为可读字符串
 * @param reason 断开原因码（来自 WIFI_EVENT_STA_DISCONNECTED 事件）
 * @return 原因字符串描述
 */
const char* wifi_disconnect_reason_to_string(uint8_t reason) {
    switch (reason) {
        case 0:  // 主动断开或认证过期
            return "主动断开";
        case WIFI_REASON_DISASSOC_DUE_TO_INACTIVITY:  // 错误码4
            return "不活动超时断开";
        case WIFI_REASON_BEACON_TIMEOUT:
            return "信标超时（信号弱）";
        case WIFI_REASON_NO_AP_FOUND:
            return "未找到WiFi网络";
        case WIFI_REASON_AUTH_FAIL:
            return "认证失败（密码错误）";
        case WIFI_REASON_ASSOC_FAIL:
            return "关联失败";
        case WIFI_REASON_HANDSHAKE_TIMEOUT:
            return "握手超时";
        case WIFI_REASON_CONNECTION_FAIL:
            return "连接失败";
        default:
            {
                static char unknown_reason[32];
                snprintf(unknown_reason, sizeof(unknown_reason), "未知原因 (%d)", reason);
                return unknown_reason;
            }
    }
}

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

/**
 * @brief WiFi事件处理函数
 * @param arg 用户参数
 * @param eb 事件基础（WiFi_EVENT 或 IP_EVENT）
 * @param eid 事件ID
 * @param ed 事件数据
 */
static void event_handler(void *arg, esp_event_base_t eb, int32_t eid, void *ed)
{
    if (eb == WIFI_EVENT) {
        switch (eid) {
            case WIFI_EVENT_STA_START:
                wifi_connection_info.status = WIFI_STATUS_DISCONNECTED;
                ESP_LOGI(TAG, "WiFi station 启动");
                break;

            case WIFI_EVENT_STA_CONNECTED:
                wifi_connection_info.status = WIFI_STATUS_CONNECTED;
                // 连接成功，停止重连任务并重置计数
                wifi_stop_reconnect();
                wifi_reset_reconnect_count();
                ESP_LOGI(TAG, "WiFi station 连接成功");
                break;

            case WIFI_EVENT_STA_DISCONNECTED: {
                wifi_connection_info.status = WIFI_STATUS_DISCONNECTED;
                wifi_event_sta_disconnected_t *event = (wifi_event_sta_disconnected_t *)ed;
                strcpy(wifi_connection_info.failed_reason, wifi_disconnect_reason_to_string(event->reason));
                ESP_LOGE(TAG, "WiFi station 断开连接, reason: %s", wifi_connection_info.failed_reason);
                
                // 通知等待断开事件的任务
                if (disconnect_wait_task != NULL) {
                    xTaskNotifyGive(disconnect_wait_task);
                    disconnect_wait_task = NULL;
                }

                // 蓝牙/WiFi共存场景：如果启用了重连且不是主动断开，则自动重连
                if (reconnect_enabled && event->reason != 0) {  // reason=0 表示主动断开
                    ESP_LOGI(TAG, "蓝牙配网场景，启动自动重连（退避算法）...");
                    wifi_start_reconnect();
                }

                wifi_disconnected();
                break;
            }

            default:
                break;
        }
    } else if (eb == IP_EVENT) {
        switch (eid) {
            case IP_EVENT_STA_GOT_IP: {
                ip_event_got_ip_t *event = (ip_event_got_ip_t *)ed;
                wifi_connection_info.status = WIFI_STATUS_CONNECTED_GOT_IP;
                snprintf(wifi_connection_info.network.ip, sizeof(wifi_connection_info.network.ip), IPSTR, IP2STR(&event->ip_info.ip));
                ESP_LOGI(TAG, "WiFi 连接成功, IP地址: %s", wifi_connection_info.network.ip);

                wifi_connected();
                break;
            }

            default:
                break;
        }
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



void wifi_init(void)
{
    wifi_init_sta();

    // 检查WiFi是否已启动，如果未启动则先启动
    wifi_mode_t mode;
    esp_err_t ret = esp_wifi_get_mode(&mode);
    ESP_LOGI(TAG, "WiFi未启动，先启动WiFi...");
    // 设置为STA模式
    ret = esp_wifi_set_mode(WIFI_MODE_STA);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "设置WiFi模式失败: %s", esp_err_to_name(ret));
        return ;
    }
    // 启动WiFi
    ret = esp_wifi_start();
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "启动WiFi失败: %s", esp_err_to_name(ret));
        return ;
    }
    // 等待WiFi启动完成
    vTaskDelay(pdMS_TO_TICKS(100));

    // 连接WiFi
    ESP_LOGI(TAG, "启东后尝试连接WiFi...");
    reconnect_enabled = true;
    esp_wifi_connect();
}

void wifi_restore(void)
{
    esp_wifi_restore();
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
        
        disconnect_wait_task = NULL;  // 清理句柄（句柄已在外部设置）
        return true;
    }
    
    // 句柄已在外部设置，直接等待断开事件（事件驱动核心）
    BaseType_t result = xTaskNotifyWait(
        0,                      // 清除掩码
        ULONG_MAX,              // 退出时清除所有通知
        NULL,                   // 不保存通知值
        pdMS_TO_TICKS(timeout_ms) // 超时时间
    );
    
    disconnect_wait_task = NULL;  // 清理句柄
    
    if (result == pdPASS) {
        ESP_LOGI(TAG, "收到WiFi断开事件");
        return true;
    } else {
        ESP_LOGE(TAG, "等待WiFi断开连接超时");
        return false;
    }
}

/**
 * @brief 断开WiFi连接
 * @param wait_disconnect 是否等待断开完成
 * @param timeout_ms 等待超时时间（毫秒）
 * @return true 断开成功，false 失败或超时
 */
bool wifi_disconnect(bool wait_disconnect, uint32_t timeout_ms)
{
    ESP_LOGI(TAG, "断开WiFi连接...");

    // 禁用自动重连，防止断开后自动重连
    reconnect_enabled = false;
    
    // 停止重连任务（如果正在运行）
    wifi_stop_reconnect();
    
    // 如果需要等待断开事件，先设置任务句柄
    if (wait_disconnect) {
        disconnect_wait_task = xTaskGetCurrentTaskHandle();
    }
    
    // 停止当前的WiFi连接
    esp_err_t ret = esp_wifi_disconnect();
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "断开WiFi连接失败: %s", esp_err_to_name(ret));
        disconnect_wait_task = NULL;
        return false;
    }
    
    // 如果需要等待断开完成
    if (wait_disconnect) {
        if (!wifi_wait_for_disconnect(timeout_ms)) {
            ESP_LOGE(TAG, "等待WiFi断开连接超时");
            disconnect_wait_task = NULL;
            return false;
        }
    }
    
    disconnect_wait_task = NULL;
    return true;
}

/**
 * @brief 内部WiFi扫描实现
 * @return wifi_scan_result_t* 扫描结果（需要调用者释放），失败返回NULL
 */
static wifi_scan_result_t* wifi_scan_internal(void)
{
    ESP_LOGI(TAG, "开始扫描WiFi网络...");
    
    // WiFi断开后需要短暂延迟，确保硬件就绪
    vTaskDelay(pdMS_TO_TICKS(200));
    
    // 设置扫描配置（扫描所有信道，使用默认扫描时间以避免影响蓝牙性能）
    wifi_scan_config_t scan_config = {
        .ssid = 0,
        .bssid = 0,
        .channel = 0,  // 0表示扫描所有信道
        .show_hidden = true,
        .scan_type = WIFI_SCAN_TYPE_ACTIVE,
        .scan_time = {
            .active = {
                .min = 0,  // 使用默认值，避免影响蓝牙性能
                .max = 0   // 使用默认值
            }
        }
    };
    
    ESP_LOGI(TAG, "开始扫描WiFi网络，扫描所有信道...");
    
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
    bool is_connected = wifi_connection_info.status >= WIFI_STATUS_CONNECTED;
    // 断开WiFi连接（等待断开完成）
    if (!wifi_disconnect(true, 3000)) {
        ESP_LOGE(TAG, "WiFi断开连接失败，跳过扫描");
        return NULL;
    }
    
    // 执行扫描
    wifi_scan_result_t *result = wifi_scan_internal();

    if (is_connected) {
        reconnect_enabled = true;
        esp_wifi_connect();
    }
    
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
    
    // 如果是最后一页（has_more=false），清空缓存
    if (!page->has_more) {
        ESP_LOGI(TAG, "WiFi扫描最后一页完成，清空缓存");
        wifi_free_scan_result(wifi_scan_cache);
        wifi_scan_cache = NULL;
        wifi_scan_timestamp = 0;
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

/**
 * @brief 连接指定的WiFi网络
 * @param ssid WiFi名称
 * @param password WiFi密码
 * @return esp_err_t ESP_OK表示成功，其他表示失败
 */
esp_err_t wifi_connect_to_network(const char *ssid, const char *password)
{
    if (!ssid || !password) {
        ESP_LOGE(TAG, "SSID或密码为空");
        return ESP_ERR_INVALID_ARG;
    }

    ESP_LOGI(TAG, "准备连接WiFi网络: %s", ssid);

    // 等待断开完成
    wifi_disconnect(true, 1000);

    // 配置WiFi参数
    wifi_config_t wifi_cfg = {
        .sta = {
            .threshold = { WIFI_AUTH_WPA2_PSK },
            .pmf_cfg = {
                .capable = true,
                .required = false
            },
        },
    };

    // 复制SSID和密码（确保不超过最大长度）
    strncpy((char *)wifi_cfg.sta.ssid, ssid, sizeof(wifi_cfg.sta.ssid) - 1);
    strncpy((char *)wifi_cfg.sta.password, password, sizeof(wifi_cfg.sta.password) - 1);

    ESP_LOGI(TAG, "设置WiFi配置: SSID=%s, 密码长度=%d", 
             wifi_cfg.sta.ssid, strlen((char *)wifi_cfg.sta.password));

    // 设置WiFi模式为STA
    esp_err_t ret = esp_wifi_set_mode(WIFI_MODE_STA);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "设置WiFi模式失败: %s", esp_err_to_name(ret));
        return ret;
    }

    // 设置WiFi配置
    ret = esp_wifi_set_config(WIFI_IF_STA, &wifi_cfg);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "设置WiFi配置失败: %s", esp_err_to_name(ret));
        return ret;
    }

    // 连接WiFi
    ret = esp_wifi_connect();
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "连接WiFi失败: %s", esp_err_to_name(ret));
        return ret;
    }

    // 蓝牙/WiFi共存场景：启用自动重连，处理共存冲突导致的断开
    reconnect_enabled = true;

    ESP_LOGI(TAG, "WiFi连接请求已发送，开始尝试连接");
    return ESP_OK;
}

/**
 * @brief 获取当前WiFi连接状态
 * @param info 输出参数，用于存储连接状态信息
 * @return esp_err_t ESP_OK表示成功，其他表示失败
 */
wifi_connection_info_t wifi_get_connection_status(void)
{
    return wifi_connection_info;
}

void wifi_connected(void) {
    network_connected();
}

void wifi_disconnected(void) {
    network_disconnected();
}
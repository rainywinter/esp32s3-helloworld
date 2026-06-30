#include "bluetooth_msg.h"
#include "esp_log.h"
#include "esp_err.h"
#include "string.h"
#include "wifi.h"

static const char *TAG = "BLUETOOTH_MSG";

// 解析JSON消息并构建响应
char* bluetooth_parse_and_build_response(const uint8_t *data, uint16_t length)
{
    ESP_LOGI(TAG, "[蓝牙消息处理] 开始处理消息, 长度: %d", length);
    
    if (length == 0 || data == NULL) {
        ESP_LOGE(TAG, "[蓝牙消息处理] 无效的消息数据: length=%d, data=%p", length, data);
        return NULL;
    }
    
    // 转换为字符串
    char data_str[256];
    memset(data_str, 0, sizeof(data_str));
    strncpy(data_str, (char *)data, 
            length < sizeof(data_str) - 1 ? length : sizeof(data_str) - 1);
    
    ESP_LOGI(TAG, "[蓝牙消息处理] 收到JSON消息: [%s]", data_str);
    ESP_LOGI(TAG, "[蓝牙消息处理] 消息长度: %d", strlen(data_str));
    
    // 解析JSON
    cJSON *root = cJSON_Parse(data_str);
    if (root == NULL) {
        ESP_LOGE(TAG, "JSON解析失败");
        return NULL;
    }
    
    // 获取seq字段
    cJSON *seq_item = cJSON_GetObjectItem(root, "seq");
    cJSON *id_item = cJSON_GetObjectItem(root, "id");
    cJSON *msg_item = cJSON_GetObjectItem(root, "msg");
    
    if (seq_item == NULL || !cJSON_IsNumber(seq_item)) {
        ESP_LOGE(TAG, "缺少或无效的seq字段");
        cJSON_Delete(root);
        return NULL;
    }
    
    long long seq = seq_item->valuedouble;
    
    // 创建响应JSON
    cJSON *response = cJSON_CreateObject();
    cJSON_AddNumberToObject(response, "ack", seq);
    
    if (id_item != NULL && cJSON_IsNumber(id_item)) {
        int msg_id = (int)id_item->valuedouble;
        cJSON_AddNumberToObject(response, "id", msg_id + 1);
        bluetooth_process_message_id(response, msg_id, msg_item);
    } else {
        cJSON_AddStringToObject(response, "err", "缺少或无效的id字段");
        ESP_LOGE(TAG, "缺少或无效的id字段");
    }
    
    // 转换为字符串（使用无格式版本以提高性能）
    char *response_str = cJSON_PrintUnformatted(response);
    if (response_str != NULL) {
        ESP_LOGI(TAG, "生成响应，长度: %d", strlen(response_str));
    }
    
    // 释放内存
    cJSON_Delete(root);
    cJSON_Delete(response);
    
    return response_str;
}

// 处理消息ID=1：echo类型，将收到的msg原样返回
void bluetooth_handle_echo(cJSON *response, cJSON *msg_item)
{
    if (msg_item != NULL && cJSON_IsString(msg_item)) {
        cJSON_AddStringToObject(response, "msg", msg_item->valuestring);
        ESP_LOGI(TAG, "echo消息原样返回: %s", msg_item->valuestring);
    } else {
        cJSON_AddStringToObject(response, "err", "缺少msg字段或msg不是字符串");
        ESP_LOGE(TAG, "缺少msg字段或msg不是字符串");
    }
}

// 处理消息ID=2：扫描WiFi网络（支持分页）
void bluetooth_handle_wifi_scan(cJSON *response, cJSON *msg_item)
{
    ESP_LOGI(TAG, "开始扫描WiFi网络...");
    
    // 默认分页参数
    int page = 0;
    int page_size = 5;
    
    // 解析分页参数（如果msg字段是JSON字符串）
    if (msg_item != NULL && cJSON_IsString(msg_item) && msg_item->valuestring != NULL && strlen(msg_item->valuestring) > 0) {
        cJSON *params = cJSON_Parse(msg_item->valuestring);
        if (params != NULL) {
            cJSON *page_item = cJSON_GetObjectItem(params, "page");
            cJSON *size_item = cJSON_GetObjectItem(params, "size");
            
            if (page_item != NULL && cJSON_IsNumber(page_item)) {
                page = page_item->valueint;
            }
            if (size_item != NULL && cJSON_IsNumber(size_item)) {
                page_size = size_item->valueint;
            }
            cJSON_Delete(params);
        }
    }
    
    // 限制每页最大数量，避免JSON构建耗时过长
    if (page_size > 8) {
        page_size = 8;
    }
    if (page_size < 1) {
        page_size = 5;
    }
    
    ESP_LOGI(TAG, "分页参数: page=%d, size=%d", page, page_size);
    
    // 调用分页扫描函数，获取结构体结果
    wifi_scan_result_t *scan_result = wifi_scan_networks_paged(page_size, page);
    if (scan_result != NULL) {
        // 构建包含所有返回数据的msg对象
        cJSON *msg_obj = cJSON_CreateObject();
        
        // 在蓝牙消息处理处构建JSON响应
        cJSON *wifi_array = cJSON_CreateArray();
        
        for (uint16_t i = 0; i < scan_result->count; i++) {
            cJSON *wifi_obj = cJSON_CreateObject();
            cJSON_AddStringToObject(wifi_obj, "ssid", scan_result->networks[i].ssid);
            cJSON_AddNumberToObject(wifi_obj, "rssi", scan_result->networks[i].rssi);
            cJSON_AddItemToArray(wifi_array, wifi_obj);
            
            ESP_LOGI(TAG, "WiFi网络: %s, RSSI: %d dBm", scan_result->networks[i].ssid, scan_result->networks[i].rssi);
        }
        
        cJSON_AddItemToObject(msg_obj, "networks", wifi_array);
        cJSON_AddNumberToObject(msg_obj, "total", scan_result->total_count);
        cJSON_AddBoolToObject(msg_obj, "has_more", scan_result->has_more);
        
        // 将msg对象添加到响应中
        cJSON_AddItemToObject(response, "msg", msg_obj);
        
        ESP_LOGI(TAG, "WiFi扫描完成，当前页返回 %d 个网络，总数 %d，是否有更多: %s", 
                 scan_result->count, scan_result->total_count, 
                 scan_result->has_more ? "是" : "否");
        
        // 释放扫描结果内存
        wifi_free_scan_result(scan_result);
    } else {
        cJSON_AddStringToObject(response, "err", "WiFi扫描失败");
        ESP_LOGE(TAG, "WiFi扫描失败");
    }
}

// 处理消息ID=MSG_ID_WIFI_CONNECT_REQUEST：连接WiFi网络
void bluetooth_handle_wifi_connect(cJSON *response, cJSON *msg_item)
{
    ESP_LOGI(TAG, "开始处理WiFi连接请求...");
    
    if (msg_item == NULL || !cJSON_IsString(msg_item) || msg_item->valuestring == NULL) {
        cJSON_AddStringToObject(response, "err", "缺少msg字段或msg不是字符串");
        ESP_LOGE(TAG, "缺少msg字段或msg不是字符串");
        return;
    }
    
    // 解析msg中的JSON内容（包含ssid和password）
    cJSON *params = cJSON_Parse(msg_item->valuestring);
    if (params == NULL) {
        cJSON_AddStringToObject(response, "err", "msg字段不是有效的JSON格式");
        ESP_LOGE(TAG, "msg字段不是有效的JSON格式: %s", msg_item->valuestring);
        return;
    }
    
    // 获取ssid和password字段
    cJSON *ssid_item = cJSON_GetObjectItem(params, "ssid");
    cJSON *password_item = cJSON_GetObjectItem(params, "password");
    
    if (ssid_item == NULL || !cJSON_IsString(ssid_item) || ssid_item->valuestring == NULL) {
        cJSON_AddStringToObject(response, "err", "缺少或无效的ssid字段");
        ESP_LOGE(TAG, "缺少或无效的ssid字段");
        cJSON_Delete(params);
        return;
    }
    
    if (password_item == NULL || !cJSON_IsString(password_item) || password_item->valuestring == NULL) {
        cJSON_AddStringToObject(response, "err", "缺少或无效的password字段");
        ESP_LOGE(TAG, "缺少或无效的password字段");
        cJSON_Delete(params);
        return;
    }
    
    const char *ssid = ssid_item->valuestring;
    const char *password = password_item->valuestring;
    
    ESP_LOGI(TAG, "WiFi连接请求: SSID=%s, 密码长度=%d", ssid, strlen(password));
    
    // 验证密码长度（至少8位）
    if (strlen(password) < 8) {
        cJSON_AddStringToObject(response, "err", "密码长度不足8位");
        ESP_LOGE(TAG, "密码长度不足8位");
        cJSON_Delete(params);
        return;
    }
    
    // 调用WiFi连接函数
    esp_err_t ret = wifi_connect_to_network(ssid, password);
    if (ret == ESP_OK) {
        cJSON_AddStringToObject(response, "msg", "连接请求已发送，正在连接");
        ESP_LOGI(TAG, "WiFi连接请求已发送");
    } else {
        cJSON_AddStringToObject(response, "err", esp_err_to_name(ret));
        ESP_LOGE(TAG, "WiFi连接失败: %s", esp_err_to_name(ret));
    }
    
    cJSON_Delete(params);
}

/**
 * @brief 处理消息ID=MSG_ID_WIFI_STATUS_REQUEST：查询WiFi连接状态
 */
void bluetooth_handle_wifi_status(cJSON *response, cJSON *msg_item)
{
    ESP_LOGI(TAG, "处理WiFi连接状态查询请求");
    
    // 查询当前WiFi连接状态
    wifi_connection_info_t info = wifi_get_connection_status();
    
    // 构建包含所有返回数据的msg对象
    cJSON *msg_obj = cJSON_CreateObject();
    
    // 添加状态信息
    switch (info.status) {
        case WIFI_STATUS_DISCONNECTED:
            cJSON_AddStringToObject(msg_obj, "status", "disconnected");
            break;
        case WIFI_STATUS_CONNECTED:
            cJSON_AddStringToObject(msg_obj, "status", "connected");
            break;
        case WIFI_STATUS_CONNECTED_GOT_IP:
            cJSON_AddStringToObject(msg_obj, "status", "connected_got_ip");
            break;
        default:
            cJSON_AddStringToObject(msg_obj, "status", "unknown");
            break;
    }
    
    // 添加SSID信息
    if (info.network.ssid[0] != '\0') {
        cJSON_AddStringToObject(msg_obj, "ssid", info.network.ssid);
    }
    
    // 添加IP地址信息
    if (info.network.ip[0] != '\0') {
        cJSON_AddStringToObject(msg_obj, "ip", info.network.ip);
    }
    
    // 添加信号强度
    cJSON_AddNumberToObject(msg_obj, "rssi", info.network.rssi);
    
    // 添加失败原因（如果有）
    if (info.failed_reason[0] != '\0') {
        cJSON_AddStringToObject(msg_obj, "failed_reason", info.failed_reason);
    }
    
    // 将msg对象添加到响应中
    cJSON_AddItemToObject(response, "msg", msg_obj);
    
    ESP_LOGI(TAG, "WiFi连接状态查询成功: status=%d", info.status);
}

// 根据消息ID处理不同类型的消息
void bluetooth_process_message_id(cJSON *response, int msg_id, cJSON *msg_item)
{
    ESP_LOGI(TAG, "消息ID: %d", msg_id);
    
    switch (msg_id) {
        case MSG_ID_ECHO_REQUEST: // echo类型：将收到的msg原样返回
            bluetooth_handle_echo(response, msg_item);
            break;
        case MSG_ID_WIFI_SCAN_REQUEST: // 扫描WiFi网络
            bluetooth_handle_wifi_scan(response, msg_item);
            break;
        case MSG_ID_WIFI_CONNECT_REQUEST: // 连接WiFi网络
            bluetooth_handle_wifi_connect(response, msg_item);
            break;
        case MSG_ID_WIFI_STATUS_REQUEST: // 查询WiFi连接状态
            bluetooth_handle_wifi_status(response, msg_item);
            break;
        default:
            cJSON_AddStringToObject(response, "err", "未知消息类型");
            ESP_LOGE(TAG, "未知消息类型: %d", msg_id);
            break;
    }
}
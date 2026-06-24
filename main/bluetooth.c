#include <stdio.h>
#include <string.h>
#include <sys/time.h>
#include <time.h>
#include "esp_log.h"
#include "esp_err.h"
#include "esp_bt.h"
#include "esp_gap_ble_api.h"
#include "esp_bt_main.h"
#include "esp_gatts_api.h"
#include "cJSON.h"
#include "bluetooth.h"

static const char *TAG = "BLUETOOTH";
static char device_name[32] = "ESP32S3-BLE";

// GATT服务和特征UUID定义
#define GATT_SERVICE_UUID        0xFFE0
#define GATT_CHARACTERISTIC_UUID 0xFFE1

static esp_err_t bluetooth_start_advertising(void);
static void update_advertising_status(bool status);

// GATT服务和特征句柄
static uint16_t service_handle = 0;
static uint16_t char_handle = 0;

// 指令接收回调函数指针
typedef void (*bt_command_callback_t)(const uint8_t *data, uint16_t length);
static bt_command_callback_t command_callback = NULL;

// 注册指令回调函数
void bluetooth_register_command_callback(bt_command_callback_t callback)
{
    command_callback = callback;
    ESP_LOGI(TAG, "蓝牙指令回调函数已注册");
}

// 发送数据到蓝牙客户端
static esp_err_t bluetooth_send_data(esp_gatt_if_t gatts_if, uint16_t conn_id, const uint8_t *data, uint16_t length)
{
    if (char_handle == 0) {
        ESP_LOGE(TAG, "特征句柄未初始化");
        return ESP_ERR_INVALID_STATE;
    }
    
    esp_err_t ret = esp_ble_gatts_send_indicate(gatts_if, conn_id, char_handle, length, (uint8_t *)data, false);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "发送数据失败: %s", esp_err_to_name(ret));
    } else {
        ESP_LOGI(TAG, "发送数据成功，长度: %d", length);
    }
    return ret;
}

// 处理蓝牙消息（解析JSON并响应）
static void bluetooth_handle_message(esp_gatt_if_t gatts_if, uint16_t conn_id, 
                                     uint32_t trans_id, bool need_rsp,
                                     const uint8_t *data, uint16_t length)
{
    ESP_LOGI(TAG, "[蓝牙消息处理] 开始处理消息, 长度: %d", length);
    
    // 如果需要响应，先发送写响应确认
    if (need_rsp) {
        esp_err_t rsp_ret = esp_ble_gatts_send_response(gatts_if, conn_id, 
                                                       trans_id, ESP_GATT_OK, NULL);
        if (rsp_ret != ESP_OK) {
            ESP_LOGE(TAG, "发送写响应失败: %s", esp_err_to_name(rsp_ret));
        } else {
            ESP_LOGI(TAG, "写响应发送成功");
        }
    }
    
    if (length == 0 || data == NULL) {
        ESP_LOGE(TAG, "[蓝牙消息处理] 无效的消息数据: length=%d, data=%p", length, data);
        return;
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
        return;
    }
    
    // 获取seq字段
    cJSON *seq_item = cJSON_GetObjectItem(root, "seq");
    cJSON *id_item = cJSON_GetObjectItem(root, "id");
    cJSON *msg_item = cJSON_GetObjectItem(root, "msg");
    
    if (seq_item == NULL || !cJSON_IsNumber(seq_item)) {
        ESP_LOGE(TAG, "缺少或无效的seq字段");
        cJSON_Delete(root);
        return;
    }
    
    long long seq = seq_item->valuedouble;
    
    // 创建响应JSON
    cJSON *response = cJSON_CreateObject();
    cJSON_AddNumberToObject(response, "ack", seq);
    
    if (id_item != NULL && cJSON_IsNumber(id_item)) {
        int msg_id = (int)id_item->valuedouble;
        ESP_LOGI(TAG, "消息ID: %d", msg_id);
        
        // 根据消息ID处理不同类型的消息
        switch (msg_id) {
            case 1: // 普通消息类型
                if (msg_item != NULL) {
                    // 获取当前时间作为响应
                    char time_str[64];
                    struct timeval tv;
                    struct tm tm_info;
                    
                    gettimeofday(&tv, NULL);
                    localtime_r(&tv.tv_sec, &tm_info);
                    
                    snprintf(time_str, sizeof(time_str), "%04d-%02d-%02d %02d:%02d:%02d",
                             tm_info.tm_year + 1900,
                             tm_info.tm_mon + 1,
                             tm_info.tm_mday,
                             tm_info.tm_hour,
                             tm_info.tm_min,
                             tm_info.tm_sec);
                    
                    cJSON_AddStringToObject(response, "msg", time_str);
                    ESP_LOGI(TAG, "生成响应消息: %s", time_str);
                } else {
                    cJSON_AddStringToObject(response, "err", "缺少msg字段");
                    ESP_LOGE(TAG, "缺少msg字段");
                }
                break;
            default:
                cJSON_AddStringToObject(response, "err", "未知消息类型");
                ESP_LOGE(TAG, "未知消息类型: %d", msg_id);
                break;
        }
    } else {
        cJSON_AddStringToObject(response, "err", "缺少或无效的id字段");
        ESP_LOGE(TAG, "缺少或无效的id字段");
    }
    
    // 转换为字符串并发送
    char *response_str = cJSON_Print(response);
    if (response_str != NULL) {
        ESP_LOGI(TAG, "发送响应: %s", response_str);
        bluetooth_send_data(gatts_if, conn_id, 
                           (uint8_t *)response_str, strlen(response_str));
        free(response_str);
    }
    
    // 释放内存
    cJSON_Delete(root);
    cJSON_Delete(response);
    
    // 调用指令回调函数
    if (command_callback != NULL) {
        command_callback(data, length);
    }
}

// 创建GATT服务和特征
static esp_err_t create_gatt_service(esp_gatt_if_t gatts_if)
{
    esp_err_t ret;
    
    // 配置服务ID结构体
    esp_gatt_srvc_id_t service_id;
    memset(&service_id, 0, sizeof(esp_gatt_srvc_id_t));
    service_id.id.uuid.len = ESP_UUID_LEN_16;
    service_id.id.uuid.uuid.uuid16 = GATT_SERVICE_UUID;
    service_id.is_primary = true;
    
    // 创建GATT服务 - 使用UUID 0xFFE0
    // 属性数量: 服务声明(1) + 特征声明(2) + 特征值(3) + 描述符(4)
    ret = esp_ble_gatts_create_service(gatts_if, &service_id, 4);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "创建GATT服务失败: %s", esp_err_to_name(ret));
        return ret;
    }
    ESP_LOGI(TAG, "GATT服务创建成功 (UUID: 0x%04X)", GATT_SERVICE_UUID);
    
    return ESP_OK;
}


static void esp_gatts_cb(esp_gatts_cb_event_t event, esp_gatt_if_t gatts_if, esp_ble_gatts_cb_param_t *param)
{
    char remote_addr_str[18];
    switch (event) {
        case ESP_GATTS_CONNECT_EVT:
            snprintf(remote_addr_str, sizeof(remote_addr_str), "%02x:%02x:%02x:%02x:%02x:%02x",
                     param->connect.remote_bda[0], param->connect.remote_bda[1], param->connect.remote_bda[2],
                     param->connect.remote_bda[3], param->connect.remote_bda[4], param->connect.remote_bda[5]);
            ESP_LOGI(TAG, "========== 蓝牙连接建立 ==========");
            ESP_LOGI(TAG, "连接句柄: %d", param->connect.conn_id);
            ESP_LOGI(TAG, "远程地址: %s", remote_addr_str);
            ESP_LOGI(TAG, "===================================");
            break;
        case ESP_GATTS_DISCONNECT_EVT:
            ESP_LOGI(TAG, "========== 蓝牙连接断开 ==========");
            if (param->disconnect.reason == 0) {
                ESP_LOGI(TAG, "断开原因: 正常断开");
            } else {
                ESP_LOGW(TAG, "断开原因: 错误码: %d", param->disconnect.reason);
            }
            ESP_LOGI(TAG, "断开连接句柄: %d", param->disconnect.conn_id);
            ESP_LOGI(TAG, "===================================");
            
            // 断开连接后重新启动广播，使设备再次可被发现
            esp_err_t ret = bluetooth_start_advertising();
            if (ret == ESP_OK) {
                ESP_LOGI(TAG, "蓝牙广播已重新启动，设备再次处于可扫描状态");
            } else {
                ESP_LOGE(TAG, "重新启动广播失败: %s", esp_err_to_name(ret));
            }
            break;
        case ESP_GATTS_MTU_EVT:
            ESP_LOGI(TAG, "========== MTU更新 ==========");
            ESP_LOGI(TAG, "新MTU值: %d 字节", param->mtu.mtu);
            ESP_LOGI(TAG, "===================================");
            break;
        case ESP_GATTS_REG_EVT:
            ESP_LOGI(TAG, "GATT Server 注册成功");
            // 注册成功后创建GATT服务
            create_gatt_service(gatts_if);
            break;
        case ESP_GATTS_CREATE_EVT:
            ESP_LOGI(TAG, "GATT服务创建完成");
            service_handle = param->create.service_handle;
            // 服务创建成功后添加特征
            esp_bt_uuid_t char_uuid;
            char_uuid.len = ESP_UUID_LEN_16;
            char_uuid.uuid.uuid16 = GATT_CHARACTERISTIC_UUID;
            
            esp_err_t char_ret = esp_ble_gatts_add_char(service_handle, &char_uuid, 
                                     ESP_GATT_PERM_READ | ESP_GATT_PERM_WRITE,
                                     ESP_GATT_CHAR_PROP_BIT_READ | ESP_GATT_CHAR_PROP_BIT_WRITE | ESP_GATT_CHAR_PROP_BIT_NOTIFY,
                                     NULL, NULL);
            if (char_ret != ESP_OK) {
                ESP_LOGE(TAG, "添加特征失败: %s", esp_err_to_name(char_ret));
            } else {
                ESP_LOGI(TAG, "正在添加GATT特征 (UUID: 0x%04X)", GATT_CHARACTERISTIC_UUID);
            }
            break;
        case ESP_GATTS_ADD_CHAR_EVT:
            char_handle = param->add_char.attr_handle;
            ESP_LOGI(TAG, "GATT特征添加完成 (句柄: %d)", char_handle);
            
            // 添加客户端特征配置描述符（用于通知功能）- UUID 0x2902
            esp_bt_uuid_t desc_uuid;
            desc_uuid.len = ESP_UUID_LEN_16;
            desc_uuid.uuid.uuid16 = 0x2902; // 客户端特征配置描述符标准UUID
            
            esp_err_t desc_ret = esp_ble_gatts_add_char_descr(service_handle, &desc_uuid,
                                      ESP_GATT_PERM_READ | ESP_GATT_PERM_WRITE,
                                      NULL, NULL);
            if (desc_ret != ESP_OK) {
                ESP_LOGE(TAG, "添加描述符失败: %s", esp_err_to_name(desc_ret));
            } else {
                ESP_LOGI(TAG, "客户端特征配置描述符添加成功");
            }
            break;
        case ESP_GATTS_ADD_CHAR_DESCR_EVT:
            ESP_LOGI(TAG, "描述符添加完成");
            // 启动服务
            esp_ble_gatts_start_service(service_handle);
            ESP_LOGI(TAG, "GATT服务已启动");
            break;
        case ESP_GATTS_WRITE_EVT:
            ESP_LOGI(TAG, "========== 收到蓝牙指令 ==========");
            ESP_LOGI(TAG, "数据长度: %d", param->write.len);
            ESP_LOGI(TAG, "需要响应: %d", param->write.need_rsp);
            ESP_LOGI(TAG, "属性句柄: %d", param->write.handle);
            ESP_LOGI(TAG, "特征句柄: %d", char_handle);
            
            // 判断是写入特征值还是描述符
            if (param->write.handle == char_handle) {
                ESP_LOGI(TAG, ">>> 这是写入特征值（数据）<<<");
                ESP_LOGI(TAG, "数据内容(十六进制): ");
                char hex_str[512] = {0};
                for (int i = 0; i < param->write.len && i < 255; i++) {
                    sprintf(hex_str + strlen(hex_str), "%02x ", param->write.value[i]);
                }
                ESP_LOGI(TAG, "%s", hex_str);
                // 打印内容（支持UTF-8中文）
                if (param->write.len > 0) {
                    char content_str[512];
                    memset(content_str, 0, sizeof(content_str));
                    // 直接复制数据（UTF-8编码）
                    strncpy(content_str, (char *)param->write.value, 
                            param->write.len < sizeof(content_str) - 1 ? param->write.len : sizeof(content_str) - 1);
                    ESP_LOGI(TAG, "数据内容(UTF-8): [%s]", content_str);
                }
                
                // 处理蓝牙消息（解析JSON并响应）
                bluetooth_handle_message(gatts_if, param->write.conn_id, 
                                        param->write.trans_id, param->write.need_rsp,
                                        param->write.value, param->write.len);
            } else {
                ESP_LOGI(TAG, ">>> 这是写入描述符（非数据）<<<");
                // 描述符写入，通常是配置通知，不需要处理JSON
                if (param->write.len >= 2) {
                    ESP_LOGI(TAG, "描述符值: %02x %02x", param->write.value[0], param->write.value[1]);
                    if (param->write.value[0] == 0x01 && param->write.value[1] == 0x00) {
                        ESP_LOGI(TAG, "通知已启用");
                    } else if (param->write.value[0] == 0x00 && param->write.value[1] == 0x00) {
                        ESP_LOGI(TAG, "通知已禁用");
                    }
                }
                // 描述符写入也需要响应
                if (param->write.need_rsp) {
                    esp_ble_gatts_send_response(gatts_if, param->write.conn_id, 
                                               param->write.trans_id, ESP_GATT_OK, NULL);
                }
            }
            ESP_LOGI(TAG, "===================================");
            break;
        case ESP_GATTS_START_EVT:
            ESP_LOGI(TAG, "GATT服务启动完成");
            break;
        default:
            break;
    }
}

static void esp_gap_ble_cb(esp_gap_ble_cb_event_t event, esp_ble_gap_cb_param_t *param)
{
    switch (event) {
        case ESP_GAP_BLE_ADV_DATA_SET_COMPLETE_EVT:
            ESP_LOGI(TAG, "广播数据设置完成");
            break;
        case ESP_GAP_BLE_SCAN_RSP_DATA_SET_COMPLETE_EVT:
            ESP_LOGI(TAG, "扫描响应数据设置完成");
            break;
        case ESP_GAP_BLE_ADV_START_COMPLETE_EVT:
            if (param->adv_start_cmpl.status == ESP_BT_STATUS_SUCCESS) {
                ESP_LOGI(TAG, "广播启动成功");
            } else {
                ESP_LOGE(TAG, "广播启动失败: %d", param->adv_start_cmpl.status);
            }
            break;
        case ESP_GAP_BLE_ADV_STOP_COMPLETE_EVT:
            ESP_LOGI(TAG, "广播停止完成");
            break;
        case ESP_GAP_BLE_EXT_ADV_DATA_SET_COMPLETE_EVT:
            ESP_LOGI(TAG, "扩展广播数据设置完成");
            break;
        case ESP_GAP_BLE_EXT_ADV_START_COMPLETE_EVT:
            ESP_LOGI(TAG, "扩展广播启动完成");
            update_advertising_status(true);
            break;
        case ESP_GAP_BLE_EXT_ADV_STOP_COMPLETE_EVT:
            ESP_LOGI(TAG, "扩展广播停止完成");
            update_advertising_status(false);
            break;
        default:
            break;
    }
}

/**
 * @brief 启动蓝牙广播（使设备处于可被扫描状态）- 使用蓝牙5.0扩展广播API
 */
static bool is_advertising = false;

static void update_advertising_status(bool status)
{
    is_advertising = status;
    ESP_LOGD(TAG, "广播状态更新: %s", status ? "正在广播" : "已停止");
}

static esp_err_t bluetooth_start_advertising(void)
{
    esp_err_t ret;
    uint8_t adv_instance = 0;
    
    // 如果已经在广播中，先停止
    if (is_advertising) {
        ret = esp_ble_gap_ext_adv_stop(1, &adv_instance);
        if (ret != ESP_OK) {
            ESP_LOGW(TAG, "停止广播失败: %s", esp_err_to_name(ret));
        }
        update_advertising_status(false);
    }
    
    uint8_t ext_adv_data[31] = {
        0x02, 0x01, 0x06,                          // Flags: LE General Discoverable Mode, BR/EDR Not Supported
        0x0b, 0x09, 'E', 'S', 'P', '3', '2', 'S', '3', '-', 'B', 'L', 'E'  // Complete Local Name
    };
    uint8_t ext_adv_data_len = 15;
    
    esp_ble_gap_ext_adv_params_t ext_adv_params = {
        .type = ESP_BLE_GAP_SET_EXT_ADV_PROP_LEGACY_IND,
        .interval_min = 0x0020,
        .interval_max = 0x0040,
        .channel_map = ADV_CHNL_ALL,
        .own_addr_type = BLE_ADDR_TYPE_PUBLIC,
        .peer_addr_type = BLE_ADDR_TYPE_PUBLIC,
        .peer_addr = {0, 0, 0, 0, 0, 0},
        .filter_policy = ADV_FILTER_ALLOW_SCAN_ANY_CON_ANY,
        .tx_power = EXT_ADV_TX_PWR_NO_PREFERENCE,
        .primary_phy = ESP_BLE_GAP_PHY_1M,
        .max_skip = 0,
        .secondary_phy = ESP_BLE_GAP_PHY_1M,
        .sid = 0,
        .scan_req_notif = false,
    };
    
    ret = esp_ble_gap_ext_adv_set_params(adv_instance, &ext_adv_params);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "设置扩展广播参数失败: %s", esp_err_to_name(ret));
        return ret;
    }
    ESP_LOGI(TAG, "扩展广播参数设置成功");
    
    ret = esp_ble_gap_config_ext_adv_data_raw(adv_instance, ext_adv_data_len, ext_adv_data);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "配置扩展广播数据失败: %s", esp_err_to_name(ret));
        return ret;
    }
    ESP_LOGI(TAG, "扩展广播数据配置成功");
    
    esp_ble_gap_ext_adv_t ext_adv = {
        .instance = adv_instance,
        .duration = 0,
        .max_events = 0,
    };
    
    ret = esp_ble_gap_ext_adv_start(1, &ext_adv);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "启动扩展广播失败: %s", esp_err_to_name(ret));
        return ret;
    }
    update_advertising_status(true);
    ESP_LOGI(TAG, "蓝牙5.0扩展广播已启动，设备处于可扫描状态");
    
    return ESP_OK;
}

esp_err_t bluetooth_init(void)
{
    esp_err_t ret;
    
    ESP_LOGI(TAG, "========== 蓝牙配置信息 ==========");
    
    // 使用默认配置初始化蓝牙控制器
    esp_bt_controller_config_t bt_cfg = BT_CONTROLLER_INIT_CONFIG_DEFAULT();
    
    // 初始化蓝牙控制器
    ret = esp_bt_controller_init(&bt_cfg);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "蓝牙控制器初始化失败: %s", esp_err_to_name(ret));
        return ret;
    }
    ESP_LOGI(TAG, "蓝牙控制器初始化成功");
    
    // 启用蓝牙控制器（模式由 sdkconfig 配置）
    ret = esp_bt_controller_enable(ESP_BT_MODE_BLE);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "蓝牙控制器启用失败: %s", esp_err_to_name(ret));
        return ret;
    }
    ESP_LOGI(TAG, "蓝牙控制器启用成功，模式: BLE");
    
    // 初始化蓝牙协议栈
    ret = esp_bluedroid_init();
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "蓝牙协议栈初始化失败: %s", esp_err_to_name(ret));
        return ret;
    }
    ESP_LOGI(TAG, "蓝牙协议栈初始化成功");
    
    // 启用蓝牙协议栈
    ret = esp_bluedroid_enable();
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "蓝牙协议栈启用失败: %s", esp_err_to_name(ret));
        return ret;
    }
    ESP_LOGI(TAG, "蓝牙协议栈启用成功");
    
    // 注册 GAP 回调函数
    ret = esp_ble_gap_register_callback(esp_gap_ble_cb);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "注册 GAP 回调失败: %s", esp_err_to_name(ret));
        return ret;
    }
    ESP_LOGI(TAG, "GAP 回调注册成功");
    
    // 设置蓝牙设备名称（必须在协议栈启用后调用）
    ret = esp_ble_gap_set_device_name(device_name);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "设置蓝牙设备名称失败: %s", esp_err_to_name(ret));
        return ret;
    }
    ESP_LOGI(TAG, "蓝牙设备名称: %s", device_name);
    
    // 注册 GATT Server 回调函数
    ret = esp_ble_gatts_register_callback(esp_gatts_cb);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "注册 GATT Server 回调失败: %s", esp_err_to_name(ret));
        return ret;
    }
    ESP_LOGI(TAG, "GATT Server 回调注册成功");
    
    // 注册 GATT Server 应用（必须注册才能接收连接事件）
    ret = esp_ble_gatts_app_register(0);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "注册 GATT Server 应用失败: %s", esp_err_to_name(ret));
        return ret;
    }
    ESP_LOGI(TAG, "GATT Server 应用注册成功");
    
    // 启动蓝牙广播
    ret = bluetooth_start_advertising();
    if (ret != ESP_OK) {
        return ret;
    }
    
    ESP_LOGI(TAG, "===================================");
    
    return ESP_OK;
}

esp_err_t bluetooth_set_device_name(const char *name)
{
    if (name == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    
    strncpy(device_name, name, sizeof(device_name) - 1);
    device_name[sizeof(device_name) - 1] = '\0';
    
    esp_err_t ret = esp_ble_gap_set_device_name(device_name);
    if (ret == ESP_OK) {
        ESP_LOGI(TAG, "蓝牙设备名称已更新为: %s", device_name);
    } else {
        ESP_LOGE(TAG, "更新蓝牙设备名称失败: %s", esp_err_to_name(ret));
    }
    
    return ret;
}

esp_err_t bluetooth_get_device_name(char *name, size_t max_len)
{
    if (name == NULL || max_len == 0) {
        return ESP_ERR_INVALID_ARG;
    }
    
    strncpy(name, device_name, max_len - 1);
    name[max_len - 1] = '\0';
    ESP_LOGI(TAG, "当前蓝牙设备名称: %s", name);
    
    return ESP_OK;
}
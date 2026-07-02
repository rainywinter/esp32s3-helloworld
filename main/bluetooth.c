/*
 * bluetooth.c - BLE GATT Server
 * 负责：蓝牙控制器初始化、BLE 广播、GATT 服务、JSON 命令解析
 * 经典蓝牙 A2DP 在 bluetooth_classic.c 中
 */

#include <stdio.h>
#include <string.h>
#include "esp_log.h"
#include "esp_err.h"
#include "esp_bt.h"
#include "esp_gap_ble_api.h"
#include "esp_gap_bt_api.h"
#include "esp_bt_main.h"

#include "esp_gatts_api.h"
#include "bluetooth.h"
#include "bluetooth_msg.h"

static const char *TAG = "BLE";
static char device_name[32] = "ESP32S3-BLE";

#define GATT_SERVICE_UUID        0xFFE0
#define GATT_CHARACTERISTIC_UUID   0xFFE1

static esp_err_t bluetooth_ble_start_advertising(void);
static void ble_update_advertising_status(bool status);

static uint16_t service_handle = 0;
static uint16_t char_handle = 0;
static bt_command_callback_t command_callback = NULL;

static bool controller_inited = false;
static bool ble_inited = false;
static bool is_advertising = false;

/* ==================== 蓝牙控制器 & Bluedroid 协议栈初始化
 * 注意：控制器初始化只做一次，由 BLE 模块负责
 */

static esp_err_t bluetooth_controller_init(void)
{
    if (controller_inited) {
        return ESP_OK;
    }

    esp_bt_controller_config_t bt_cfg = BT_CONTROLLER_INIT_CONFIG_DEFAULT();

    esp_err_t ret = esp_bt_controller_init(&bt_cfg);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "蓝牙控制器初始化失败: %s", esp_err_to_name(ret));
        return ret;
    }

    ret = esp_bt_controller_enable(ESP_BT_MODE_BTDM);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "蓝牙控制器启用失败: %s", esp_err_to_name(ret));
        return ret;
    }
    ESP_LOGI(TAG, "蓝牙控制器启用成功，模式: BTDM (BLE + 经典蓝牙)");

    ret = esp_bluedroid_init();
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "蓝牙协议栈初始化失败: %s", esp_err_to_name(ret));
        return ret;
    }

    ret = esp_bluedroid_enable();
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "蓝牙协议栈启用失败: %s", esp_err_to_name(ret));
        return ret;
    }
    ESP_LOGI(TAG, "蓝牙协议栈初始化成功");

    controller_inited = true;
    return ESP_OK;
}

/* ==================== BLE GATT Server 相关 ==================== */

void bluetooth_ble_register_command_callback(bt_command_callback_t callback)
{
    command_callback = callback;
    ESP_LOGI(TAG, "BLE 指令回调已注册");
}

static esp_err_t ble_send_data(esp_gatt_if_t gatts_if, uint16_t conn_id, const uint8_t *data, uint16_t length)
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

static void ble_handle_message(esp_gatt_if_t gatts_if, uint16_t conn_id,
                                 uint32_t trans_id, bool need_rsp,
                                 const uint8_t *data, uint16_t length)
{
    ESP_LOGI(TAG, "[BLE 消息处理] 开始处理消息, 长度: %d", length);

    if (need_rsp) {
        esp_err_t rsp_ret = esp_ble_gatts_send_response(gatts_if, conn_id,
                                                       trans_id, ESP_GATT_OK, NULL);
        if (rsp_ret != ESP_OK) {
            ESP_LOGE(TAG, "发送写响应失败: %s", esp_err_to_name(rsp_ret));
        } else {
            ESP_LOGI(TAG, "写响应发送成功");
        }
    }

    char *response_str = bluetooth_parse_and_build_response(data, length);
    if (response_str != NULL) {
        ESP_LOGI(TAG, "发送响应: %s", response_str);
        ble_send_data(gatts_if, conn_id,
                           (uint8_t *)response_str, strlen(response_str));
        free(response_str);
    }

    if (command_callback != NULL) {
        command_callback(data, length);
    }
}

static esp_err_t ble_create_gatt_service(esp_gatt_if_t gatts_if)
{
    esp_err_t ret;

    esp_gatt_srvc_id_t service_id;
    memset(&service_id, 0, sizeof(esp_gatt_srvc_id_t));
    service_id.id.uuid.len = ESP_UUID_LEN_16;
    service_id.id.uuid.uuid.uuid16 = GATT_SERVICE_UUID;
    service_id.is_primary = true;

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
            ESP_LOGI(TAG, "========== BLE 连接建立 ==========");
            ESP_LOGI(TAG, "连接句柄: %d", param->connect.conn_id);
            ESP_LOGI(TAG, "远程地址: %s", remote_addr_str);
            ESP_LOGI(TAG, "===================================");
            break;
        case ESP_GATTS_DISCONNECT_EVT:
            ESP_LOGI(TAG, "========== BLE 连接断开 ==========");
            if (param->disconnect.reason == 0) {
                ESP_LOGI(TAG, "断开原因: 正常断开");
            } else {
                ESP_LOGW(TAG, "断开原因: 错误码: %d", param->disconnect.reason);
            }
            ESP_LOGI(TAG, "断开连接句柄: %d", param->disconnect.conn_id);
            ESP_LOGI(TAG, "===================================");

            esp_err_t ret = bluetooth_ble_start_advertising();
            if (ret == ESP_OK) {
                ESP_LOGI(TAG, "BLE 广播已重新启动");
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
            ble_create_gatt_service(gatts_if);
            break;
        case ESP_GATTS_CREATE_EVT:
            ESP_LOGI(TAG, "GATT服务创建完成");
            service_handle = param->create.service_handle;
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

            esp_bt_uuid_t desc_uuid;
            desc_uuid.len = ESP_UUID_LEN_16;
            desc_uuid.uuid.uuid16 = 0x2902;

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
            esp_ble_gatts_start_service(service_handle);
            ESP_LOGI(TAG, "GATT服务已启动");
            break;
        case ESP_GATTS_WRITE_EVT:
            ESP_LOGI(TAG, "========== 收到 BLE 指令 ==========");
            ESP_LOGI(TAG, "数据长度: %d", param->write.len);
            ESP_LOGI(TAG, "需要响应: %d", param->write.need_rsp);
            ESP_LOGI(TAG, "属性句柄: %d", param->write.handle);
            ESP_LOGI(TAG, "特征句柄: %d", char_handle);

            if (param->write.handle == char_handle) {
                ESP_LOGI(TAG, ">>> 写入特征值 (数据) <<<");
                ESP_LOGI(TAG, "数据内容(十六进制): ");
                char hex_str[512] = {0};
                for (int i = 0; i < param->write.len && i < 255; i++) {
                    sprintf(hex_str + strlen(hex_str), "%02x ", param->write.value[i]);
                }
                ESP_LOGI(TAG, "%s", hex_str);
                if (param->write.len > 0) {
                    char content_str[512];
                    memset(content_str, 0, sizeof(content_str));
                    strncpy(content_str, (char *)param->write.value,
                            param->write.len < sizeof(content_str) - 1 ? param->write.len : sizeof(content_str) - 1);
                    ESP_LOGI(TAG, "数据内容(UTF-8): [%s]", content_str);
                }

                ble_handle_message(gatts_if, param->write.conn_id,
                                        param->write.trans_id, param->write.need_rsp,
                                        param->write.value, param->write.len);
            } else {
                ESP_LOGI(TAG, ">>> 写入描述符 (非数据) <<<");
                if (param->write.len >= 2) {
                    ESP_LOGI(TAG, "描述符值: %02x %02x", param->write.value[0], param->write.value[1]);
                    if (param->write.value[0] == 0x01 && param->write.value[1] == 0x00) {
                        ESP_LOGI(TAG, "通知已启用");
                    } else if (param->write.value[0] == 0x00 && param->write.value[1] == 0x00) {
                        ESP_LOGI(TAG, "通知已禁用");
                    }
                }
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
            ble_update_advertising_status(true);
            break;
        case ESP_GAP_BLE_EXT_ADV_STOP_COMPLETE_EVT:
            ESP_LOGI(TAG, "扩展广播停止完成");
            ble_update_advertising_status(false);
            break;
        default:
            break;
    }
}

static void ble_update_advertising_status(bool status)
{
    is_advertising = status;
    ESP_LOGD(TAG, "广播状态更新: %s", status ? "正在广播" : "已停止");
}

static esp_err_t bluetooth_ble_start_advertising(void)
{
    esp_err_t ret;

    if (is_advertising) {
        ret = esp_ble_gap_stop_advertising();
        if (ret != ESP_OK) {
            ESP_LOGW(TAG, "停止广播失败: %s", esp_err_to_name(ret));
        }
        ble_update_advertising_status(false);
    }

    uint8_t adv_data[31] = {
        0x02, 0x01, 0x06,
        0x0b, 0x09, 'E', 'S', 'P', '3', '2', '-', 'B', 'L', 'E'
    };
    uint8_t adv_data_len = 13;

    ret = esp_ble_gap_config_adv_data_raw(adv_data, adv_data_len);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "配置广播数据失败: %s", esp_err_to_name(ret));
        return ret;
    }

    esp_ble_adv_params_t adv_params = {
        .adv_int_min = 0x0020,
        .adv_int_max = 0x0040,
        .adv_type = ADV_TYPE_IND,
        .own_addr_type = BLE_ADDR_TYPE_PUBLIC,
        .peer_addr_type = BLE_ADDR_TYPE_PUBLIC,
        .peer_addr = {0, 0, 0, 0, 0, 0},
        .channel_map = ADV_CHNL_ALL,
        .adv_filter_policy = ADV_FILTER_ALLOW_SCAN_ANY_CON_ANY,
    };

    ret = esp_ble_gap_start_advertising(&adv_params);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "启动广播失败: %s", esp_err_to_name(ret));
        return ret;
    }
    ble_update_advertising_status(true);
    ESP_LOGI(TAG, "BLE 广播已启动");

    return ESP_OK;
}

esp_err_t bluetooth_ble_init(void)
{
    esp_err_t ret;

    /* 第一步：初始化蓝牙控制器（BTDM 双模模式） */
    ret = bluetooth_controller_init();
    if (ret != ESP_OK) {
        return ret;
    }

    /* 第二步：设置 BLE 设备名称 */
    ret = esp_ble_gap_set_device_name(device_name);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "设置 BLE 设备名称失败: %s", esp_err_to_name(ret));
        return ret;
    }
    ESP_LOGI(TAG, "BLE 设备名称: %s", device_name);

    /* 第三步：注册 BLE GAP 回调 */
    ret = esp_ble_gap_register_callback(esp_gap_ble_cb);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "注册 BLE GAP 回调失败: %s", esp_err_to_name(ret));
        return ret;
    }
    ESP_LOGI(TAG, "BLE GAP 回调注册成功");

    /* 第四步：注册 BLE GATT Server 回调 */
    ret = esp_ble_gatts_register_callback(esp_gatts_cb);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "注册 GATT Server 回调失败: %s", esp_err_to_name(ret));
        return ret;
    }
    ESP_LOGI(TAG, "GATT Server 回调注册成功");

    ret = esp_ble_gatts_app_register(0);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "注册 GATT Server 应用失败: %s", esp_err_to_name(ret));
        return ret;
    }
    ESP_LOGI(TAG, "GATT Server 应用注册成功");

    /* 第五步：启动 BLE 广播 */
    ret = bluetooth_ble_start_advertising();
    if (ret != ESP_OK) {
        return ret;
    }

    ble_inited = true;
    ESP_LOGI(TAG, "========== BLE 初始化完成 ==========");
    ESP_LOGI(TAG, "GATT Service UUID: 0x%04X", GATT_SERVICE_UUID);
    ESP_LOGI(TAG, "GATT Characteristic UUID: 0x%04X", GATT_CHARACTERISTIC_UUID);

    return ESP_OK;
}

esp_err_t bluetooth_ble_set_device_name(const char *name)
{
    if (name == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    strncpy(device_name, name, sizeof(device_name) - 1);
    device_name[sizeof(device_name) - 1] = '\0';

    esp_err_t ret = esp_ble_gap_set_device_name(device_name);
    if (ret == ESP_OK) {
        ESP_LOGI(TAG, "BLE 设备名称已更新为: %s", device_name);
    } else {
        ESP_LOGE(TAG, "更新 BLE 设备名称失败");
    }

    return ret;
}

esp_err_t bluetooth_ble_get_device_name(char *name, size_t max_len)
{
    if (name == NULL || max_len == 0) {
        return ESP_ERR_INVALID_ARG;
    }

    strncpy(name, device_name, max_len - 1);
    name[max_len - 1] = '\0';
    ESP_LOGI(TAG, "当前 BLE 设备名称: %s", name);

    return ESP_OK;
}

/* ==================== 统一 API (BLE + Classic) ==================== */

esp_err_t bluetooth_init(void)
{
    esp_err_t ret;

    ESP_LOGI(TAG, "========== 双模蓝牙启动 (BLE + 经典蓝牙) ==========");

    /* 1. 先初始化 BLE (同时完成控制器/协议栈初始化) */
    ret = bluetooth_ble_init();
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "BLE 初始化失败");
        return ret;
    }

    /* 2. 再初始化经典蓝牙 (依赖控制器已初始化) */
    ret = bluetooth_classic_init();
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "经典蓝牙初始化失败，但 BLE 仍可正常工作");
        /* 不返回错误，让 BLE 部分继续工作 */
    }

    ESP_LOGI(TAG, "========== 双模蓝牙初始化完成 ==========");
    ESP_LOGI(TAG, "BLE: GATT Server 运行中 (可接收命令)");
    ESP_LOGI(TAG, "经典蓝牙: A2DP Sink 运行中 (可播放音频)");

    return ESP_OK;
}

esp_err_t bluetooth_set_device_name(const char *name)
{
    if (name == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    /* 更新内部缓冲区 */
    strncpy(device_name, name, sizeof(device_name) - 1);
    device_name[sizeof(device_name) - 1] = '\0';

    /* 同时设置 BLE 和经典蓝牙 */
    esp_err_t ret_ble = esp_ble_gap_set_device_name(device_name);
    esp_err_t ret_bt  = esp_bt_gap_set_device_name(device_name);

    if (ret_ble == ESP_OK && ret_bt == ESP_OK) {
        ESP_LOGI(TAG, "蓝牙设备名称已更新为: %s", device_name);
        return ESP_OK;
    } else {
        ESP_LOGE(TAG, "更新蓝牙设备名称失败 (BLE: %s, Classic: %s)",
                 esp_err_to_name(ret_ble), esp_err_to_name(ret_bt));
        return ESP_FAIL;
        }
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
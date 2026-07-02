/*
 * bluetooth_classic.c - 经典蓝牙 A2DP Source（连接蓝牙音响播放音频）
 *
 * 功能：
 *   1. 扫描周边蓝牙设备（寻找音响）
 *   2. 连接到指定的蓝牙音响（按 MAC 或按名称）
 *   3. 向音响发送 PCM 音频数据（16bit, 立体声, 44100Hz）
 *   4. 状态管理（连接/断开/播放中）
 *
 * 依赖：bluetooth.c 中的 bluetooth_controller_init()（先调用 bluetooth_ble_init）
 *
 * 使用示例：
 *   bluetooth_classic_init();
 *   bluetooth_classic_connect_by_name("JBL Flip", 10);   // 扫描并连接名为 JBL Flip 的音响
 *   // 连接成功后，循环调用：
 *   bluetooth_classic_write_audio(pcm_data, data_len, 100);
 */

#include <stdio.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/event_groups.h"
#include "esp_log.h"
#include "esp_err.h"
#include "esp_bt.h"
#include "esp_bt_main.h"
#include "esp_bt_device.h"
#include "esp_a2dp_api.h"
#include "esp_avrc_api.h"
#include "esp_gap_bt_api.h"
#include "bluetooth.h"

static const char *TAG = "BT-SRC";
static char device_name[32] = "ESP32-S3-Audio";

/* ========== 内部状态 ========== */

static bt_a2dp_state_t  current_state = BT_A2DP_STATE_IDLE;
static uint8_t          peer_bda[6] = {0};
static bool             peer_bda_valid = false;
static bt_a2dp_state_callback_t state_callback = NULL;
static bt_a2dp_scan_result_callback_t scan_callback = NULL;
static bool             classic_inited = false;

/* 目标连接设备（用于按名称连接的扫描-匹配流程） */
static uint8_t          target_bda[6] = {0};
static bool             target_bda_ready = false;
static char             target_name[64] = "";
static bool             waiting_for_scan = false;

/* 用于扫描回调后延迟发起连接 */
static void connect_task(void *pvParameters)
{
    if (target_bda_ready) {
        vTaskDelay(pdMS_TO_TICKS(1000));
        bluetooth_classic_connect(target_bda);
        target_bda_ready = false;
    }
    vTaskDelete(NULL);
}

/* 音频传输锁：只有连接成功并进入 streaming 状态后才允许写数据 */
static volatile bool    ready_for_audio = false;

/* ========== 内部辅助函数 ========== */

static void update_state(bt_a2dp_state_t new_state)
{
    current_state = new_state;

    if (new_state == BT_A2DP_STATE_STREAMING) {
        ready_for_audio = true;
    } else if (new_state == BT_A2DP_STATE_IDLE ||
               new_state == BT_A2DP_STATE_ERROR) {
        ready_for_audio = false;
    }

    if (state_callback) {
        state_callback(new_state, peer_bda_valid ? peer_bda : NULL);
    }

    switch (new_state) {
    case BT_A2DP_STATE_IDLE:
        ESP_LOGI(TAG, "状态 -> 空闲");
        break;
    case BT_A2DP_STATE_CONNECTING:
        ESP_LOGI(TAG, "状态 -> 连接中...");
        break;
    case BT_A2DP_STATE_CONNECTED:
        ESP_LOGI(TAG, "状态 -> 已连接");
        break;
    case BT_A2DP_STATE_STREAMING:
        ESP_LOGI(TAG, "状态 -> 正在传输音频");
        break;
    case BT_A2DP_STATE_DISCONNECTING:
        ESP_LOGI(TAG, "状态 -> 断开中");
        break;
    case BT_A2DP_STATE_ERROR:
        ESP_LOGW(TAG, "状态 -> 错误");
        break;
    }
}

static void bda_copy(uint8_t *dst, const uint8_t *src)
{
    memcpy(dst, src, 6);
    peer_bda_valid = true;
}

/* ========== 经典蓝牙 GAP 回调（扫描结果、配对请求等） ========== */

static void classic_gap_cb(esp_bt_gap_cb_event_t event, esp_bt_gap_cb_param_t *param)
{
    switch (event) {

    /* 扫描到一个设备 */
    case ESP_BT_GAP_DISC_RES_EVT: {
        bt_device_info_t dev;
        memset(&dev, 0, sizeof(dev));
        memcpy(dev.bda, param->disc_res.bda, 6);

        /* 从扫描结果中提取设备名称和 RSSI */
        for (int i = 0; i < param->disc_res.num_prop; i++) {
            if (param->disc_res.prop[i].type == ESP_BT_GAP_DEV_PROP_BDNAME) {
                strncpy(dev.name, (char *)param->disc_res.prop[i].val, sizeof(dev.name) - 1);
                dev.name[sizeof(dev.name) - 1] = '\0';
            } else if (param->disc_res.prop[i].type == ESP_BT_GAP_DEV_PROP_RSSI) {
                dev.rssi = (int8_t)((uint8_t *)param->disc_res.prop[i].val)[0];
            } else if (param->disc_res.prop[i].type == ESP_BT_GAP_DEV_PROP_EIR) {
                /* 从 EIR 原始数据解析名称 */
                uint8_t *eir = param->disc_res.prop[i].val;
                int eir_len = param->disc_res.prop[i].len;
                int idx = 0;
                while (idx < eir_len) {
                    uint8_t field_len = eir[idx];
                    if (field_len == 0 || idx + 1 + field_len > eir_len) break;
                    uint8_t field_type = eir[idx + 1];
                    if (field_type == 0x09 || field_type == 0x08) {
                        int name_len = field_len - 1;
                        if (name_len > (int)sizeof(dev.name) - 1)
                            name_len = sizeof(dev.name) - 1;
                        memcpy(dev.name, &eir[idx + 2], name_len);
                        dev.name[name_len] = '\0';
                        break;
                    }
                    idx += field_len + 1;
                }
            }
        }

        ESP_LOGI(TAG, "发现设备: %02x:%02x:%02x:%02x:%02x:%02x  名称: '%s'  RSSI: %d",
                 dev.bda[0], dev.bda[1], dev.bda[2],
                 dev.bda[3], dev.bda[4], dev.bda[5],
                 dev.name[0] ? dev.name : "(未知)", dev.rssi);

        /* 调用扫描回调（如果有注册） */
        if (scan_callback) {
            scan_callback(&dev);
        }

        /* 按名称自动连接模式：匹配到目标设备后，在新任务中发起连接 */
        if (waiting_for_scan && target_name[0] != '\0' && dev.name[0] != '\0') {
            if (strstr(dev.name, target_name) != NULL) {
                ESP_LOGI(TAG, "=== 匹配到目标设备: '%s' -> 准备连接 ===", dev.name);
                waiting_for_scan = false;
                memcpy(target_bda, dev.bda, 6);
                target_bda_ready = true;
                esp_bt_gap_cancel_discovery();
                /* 在新任务中发起连接（避免阻塞蓝牙回调） */
                xTaskCreate(connect_task, "bt_connect", 2048, NULL, 5, NULL);
            }
        }
        break;
    }

    case ESP_BT_GAP_DISC_STATE_CHANGED_EVT:
        ESP_LOGD(TAG, "扫描状态变化: %d", param->disc_st_chg.state);
        if (param->disc_st_chg.state == ESP_BT_GAP_DISCOVERY_STOPPED) {
            ESP_LOGI(TAG, "扫描已停止");
            if (waiting_for_scan) {
                waiting_for_scan = false;
                ESP_LOGW(TAG, "扫描结束，但未找到目标设备: '%s'", target_name);
                update_state(BT_A2DP_STATE_IDLE);
            }
        }
        break;

    case ESP_BT_GAP_CONFIG_EIR_DATA_EVT:
        ESP_LOGD(TAG, "EIR 数据配置完成");
        break;

    case ESP_BT_GAP_PIN_REQ_EVT:
        /* 配对请求：自动应答 "1234" */
        ESP_LOGI(TAG, "收到配对请求 -> 自动应答 1234");
        esp_bt_pin_code_t pin_code = {0x31, 0x32, 0x33, 0x34};
        esp_bt_gap_pin_reply(param->pin_req.bda, true, 4, pin_code);
        break;

    case ESP_BT_GAP_CFM_REQ_EVT:
        /* SSP 安全简单配对确认 -> 自动接受 */
        ESP_LOGI(TAG, "收到 SSP 配对确认 -> 自动接受");
        esp_bt_gap_ssp_confirm_reply(param->cfm_req.bda, true);
        break;

    case ESP_BT_GAP_KEY_NOTIF_EVT:
        ESP_LOGI(TAG, "配对码: %06u", (unsigned int)param->key_notif.passkey);
        break;

    case ESP_BT_GAP_MODE_CHG_EVT:
        ESP_LOGD(TAG, "蓝牙模式变化: %d", param->mode_chg.mode);
        break;

    case ESP_BT_GAP_REMOVE_BOND_DEV_COMPLETE_EVT:
        ESP_LOGI(TAG, "移除绑定设备完成");
        break;

    case ESP_BT_GAP_ACL_CONN_CMPL_STAT_EVT:
        ESP_LOGI(TAG, "ACL 连接建立");
        break;

    case ESP_BT_GAP_ACL_DISCONN_CMPL_STAT_EVT:
        ESP_LOGI(TAG, "ACL 连接断开");
        if (peer_bda_valid &&
            memcmp(peer_bda, param->acl_disconn_cmpl_stat.bda, 6) == 0) {
            peer_bda_valid = false;
            update_state(BT_A2DP_STATE_IDLE);
        }
        break;

    default:
        ESP_LOGD(TAG, "GAP 事件: %d", event);
        break;
    }
}

/* ========== A2DP 事件回调 ========== */

static void a2d_cb(esp_a2d_cb_event_t event, esp_a2d_cb_param_t *param)
{
    switch (event) {

    /* 连接状态变化 */
    case ESP_A2D_CONNECTION_STATE_EVT: {
        uint8_t state = param->conn_stat.state;
        if (state == ESP_A2D_CONNECTION_STATE_CONNECTED) {
            bda_copy(peer_bda, param->conn_stat.remote_bda);
            ESP_LOGI(TAG, "A2DP 连接成功");
            update_state(BT_A2DP_STATE_CONNECTED);
        } else if (state == ESP_A2D_CONNECTION_STATE_DISCONNECTED) {
            ESP_LOGI(TAG, "A2DP 已断开");
            peer_bda_valid = false;
            update_state(BT_A2DP_STATE_IDLE);
        } else if (state == ESP_A2D_CONNECTION_STATE_CONNECTING) {
            ESP_LOGI(TAG, "A2DP 连接中...");
        } else {
            ESP_LOGW(TAG, "A2DP 连接状态变化: %d", state);
        }
        break;
    }

    /* 音频配置协商 */
    case ESP_A2D_AUDIO_CFG_EVT:
        ESP_LOGI(TAG, "A2DP 音频配置协商完成");
        break;

    /* 音频传输状态变化 */
    case ESP_A2D_AUDIO_STATE_EVT:
        switch (param->audio_stat.state) {
        case ESP_A2D_AUDIO_STATE_SUSPEND:
            ESP_LOGI(TAG, "音频被远端挂起");
            ready_for_audio = false;
            if (current_state == BT_A2DP_STATE_STREAMING) {
                update_state(BT_A2DP_STATE_CONNECTED);
            }
            break;
        case ESP_A2D_AUDIO_STATE_STARTED:
            ESP_LOGI(TAG, "========== 音频传输开始 ==========");
            update_state(BT_A2DP_STATE_STREAMING);
            break;
        default:
            ESP_LOGD(TAG, "音频状态变化: %d", param->audio_stat.state);
            break;
        }
        break;

    default:
        ESP_LOGD(TAG, "A2DP 事件: %d", event);
        break;
    }
}

/* ========== A2DP Source 数据回调（核心 - 由蓝牙栈调用获取要发送的音频数据）
 *
 * 注意：ESP-IDF 的 A2DP Source 机制是"拉模式"——栈会周期性调用回调
 *       要求应用提供音频数据。我们在内部维护一个简单的环形缓冲，
 *       应用通过 bluetooth_classic_write_audio() 写入数据，
 *       栈的回调从这里读取。
 */

#define AUDIO_BUFFER_SIZE  (64 * 1024)   /* 64KB 缓冲，约 0.75 秒 44.1kHz 立体声 */

static uint8_t  audio_buffer[AUDIO_BUFFER_SIZE];
static volatile uint32_t audio_r_ptr = 0;  /* 读取位置 (栈回调读取) */
static volatile uint32_t audio_w_ptr = 0;  /* 写入位置 (应用写入) */

static inline uint32_t audio_available(void)
{
    return (audio_w_ptr >= audio_r_ptr) ?
           (audio_w_ptr - audio_r_ptr) :
           (AUDIO_BUFFER_SIZE - audio_r_ptr + audio_w_ptr);
}

static inline uint32_t audio_free_space(void)
{
    return AUDIO_BUFFER_SIZE - audio_available() - 1;
}

/* 栈回调：请求音频数据（最多 len 字节）
 * 返回实际填充的字节数（必须是偶数，因为是 16bit 样本）
 */
static int32_t a2d_source_data_callback(uint8_t *buf, int32_t len)
{
    if (!ready_for_audio || buf == NULL || len <= 0) {
        /* 如果没有准备好或没数据，返回静音（静音 = 0 字节的 PCM 静音，
         * 但 A2DP 栈要求每次至少返回一些数据 —— 返回 0 表示没有数据，
         * 由栈自己处理。为避免音频卡顿，我们这里填充 0。
         */
        memset(buf, 0, len);
        return len;
    }

    uint32_t available = audio_available();
    uint32_t to_copy = (uint32_t)len;

    if (to_copy > available) {
        /* 数据不足：先填入现有数据，剩余填 0（静音） */
        uint32_t ptr = audio_r_ptr;
        for (uint32_t i = 0; i < available; i++) {
            buf[i] = audio_buffer[ptr];
            ptr = (ptr + 1) % AUDIO_BUFFER_SIZE;
        }
        memset(buf + available, 0, to_copy - available);
        audio_r_ptr = ptr;
        return len;
    }

    /* 正常：从环形缓冲读取 len 字节 */
    uint32_t ptr = audio_r_ptr;
    for (int32_t i = 0; i < len; i++) {
        buf[i] = audio_buffer[ptr];
        ptr = (ptr + 1) % AUDIO_BUFFER_SIZE;
    }
    audio_r_ptr = ptr;
    return len;
}

/* ========== 公共 API ========== */

esp_err_t bluetooth_classic_init(void)
{
    esp_err_t ret;

    if (classic_inited) {
        ESP_LOGW(TAG, "已初始化，跳过");
        return ESP_OK;
    }

    /* 1. 设置经典蓝牙设备名称 */
    ret = esp_bt_gap_set_device_name(device_name);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "设置设备名称失败: %s", esp_err_to_name(ret));
        /* 不中断初始化，这是非关键功能 */
    } else {
        ESP_LOGI(TAG, "经典蓝牙设备名称: %s", device_name);
    }

    /* 2. 注册 GAP 回调（用于扫描结果、配对） */
    esp_bt_gap_register_callback(classic_gap_cb);

    /* 3. 注册 A2DP 事件回调 */
    ret = esp_a2d_register_callback(a2d_cb);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "注册 A2DP 回调失败: %s", esp_err_to_name(ret));
        return ret;
    }

    /* 4. 注册 A2DP Source 数据回调（蓝牙栈从这里取音频数据） */
    esp_a2d_source_register_data_callback(a2d_source_data_callback);

    /* 5. 初始化 A2DP Source */
    ret = esp_a2d_source_init();
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "A2DP Source 初始化失败: %s", esp_err_to_name(ret));
        return ret;
    }

    classic_inited = true;
    current_state = BT_A2DP_STATE_IDLE;
    audio_r_ptr = 0;
    audio_w_ptr = 0;

    ESP_LOGI(TAG, "========== A2DP Source 初始化完成 ==========");
    ESP_LOGI(TAG, "  可以调用 bluetooth_classic_connect_by_name() 连接音响");
    ESP_LOGI(TAG, "  音频格式: 16bit PCM, 立体声, 44100 Hz");
    ESP_LOGI(TAG, "=============================================");

    return ESP_OK;
}

esp_err_t bluetooth_classic_start_scan(bt_a2dp_scan_result_callback_t cb, uint32_t timeout_sec)
{
    if (!classic_inited) {
        ESP_LOGE(TAG, "经典蓝牙未初始化");
        return ESP_ERR_INVALID_STATE;
    }

    scan_callback = cb;

    if (timeout_sec == 0) timeout_sec = 10;
    if (timeout_sec > 60) timeout_sec = 60;

    esp_err_t ret = esp_bt_gap_start_discovery(ESP_BT_INQ_MODE_GENERAL_INQUIRY,
                                               (uint8_t)timeout_sec, 0);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "启动扫描失败: %s", esp_err_to_name(ret));
        return ret;
    }

    ESP_LOGI(TAG, "开始扫描蓝牙设备 (超时 %u 秒)...", timeout_sec);
    return ESP_OK;
}

esp_err_t bluetooth_classic_stop_scan(void)
{
    esp_err_t ret = esp_bt_gap_cancel_discovery();
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "停止扫描失败: %s", esp_err_to_name(ret));
        return ret;
    }
    ESP_LOGI(TAG, "扫描已停止");
    return ESP_OK;
}

esp_err_t bluetooth_classic_connect(const uint8_t *bda)
{
    if (!classic_inited) {
        ESP_LOGE(TAG, "经典蓝牙未初始化");
        return ESP_ERR_INVALID_STATE;
    }

    if (bda == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    /* 如果已经在连接/已连接，先断开 */
    if (current_state != BT_A2DP_STATE_IDLE && current_state != BT_A2DP_STATE_ERROR) {
        ESP_LOGW(TAG, "当前状态不是空闲，先断开旧连接...");
        if (peer_bda_valid) {
            esp_a2d_source_disconnect(peer_bda);
        }
        vTaskDelay(pdMS_TO_TICKS(1000));
    }

    bda_copy(peer_bda, bda);
    update_state(BT_A2DP_STATE_CONNECTING);

    ESP_LOGI(TAG, "正在连接: %02x:%02x:%02x:%02x:%02x:%02x",
             bda[0], bda[1], bda[2], bda[3], bda[4], bda[5]);

    esp_err_t ret = esp_a2d_source_connect((uint8_t *)bda);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "发起 A2DP 连接失败: %s", esp_err_to_name(ret));
        update_state(BT_A2DP_STATE_ERROR);
        return ret;
    }

    return ESP_OK;
}

esp_err_t bluetooth_classic_connect_by_name(const char *name, uint32_t timeout_sec)
{
    if (name == NULL || name[0] == '\0') {
        return ESP_ERR_INVALID_ARG;
    }

    strncpy(target_name, name, sizeof(target_name) - 1);
    target_name[sizeof(target_name) - 1] = '\0';

    ESP_LOGI(TAG, "将扫描并连接名为 '%s' 的蓝牙音响...", target_name);

    waiting_for_scan = true;
    update_state(BT_A2DP_STATE_CONNECTING);

    /* 启动扫描，扫描结果在 classic_gap_cb 中处理并匹配 */
    return bluetooth_classic_start_scan(NULL, timeout_sec);
}

esp_err_t bluetooth_classic_disconnect(void)
{
    if (!peer_bda_valid) {
        ESP_LOGW(TAG, "没有已连接的设备");
        return ESP_ERR_INVALID_STATE;
    }

    update_state(BT_A2DP_STATE_DISCONNECTING);
    esp_err_t ret = esp_a2d_source_disconnect(peer_bda);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "断开失败: %s", esp_err_to_name(ret));
        return ret;
    }
    return ESP_OK;
}

bool bluetooth_classic_is_connected(void)
{
    return (current_state == BT_A2DP_STATE_CONNECTED ||
            current_state == BT_A2DP_STATE_STREAMING);
}

bt_a2dp_state_t bluetooth_classic_get_state(void)
{
    return current_state;
}

int bluetooth_classic_write_audio(const uint8_t *data, uint32_t len, uint32_t timeout_ms)
{
    if (data == NULL || len == 0) return 0;

    /* 连接但未进入 streaming：让应用持续写入数据（缓冲会被消耗） */
    if (current_state == BT_A2DP_STATE_IDLE || current_state == BT_A2DP_STATE_ERROR) {
        return -1;
    }

    /* 写入环形缓冲。如果空间不足，等待最多 timeout_ms */
    uint32_t elapsed = 0;
    uint32_t written = 0;

    while (written < len) {
        uint32_t free_space = audio_free_space();
        if (free_space == 0) {
            if (timeout_ms > 0 && elapsed >= timeout_ms) {
                ESP_LOGW(TAG, "音频缓冲已满，写入超时 (已写入 %u / %u 字节)", written, len);
                return written;
            }
            vTaskDelay(pdMS_TO_TICKS(5));
            elapsed += 5;
            continue;
        }

        uint32_t chunk = len - written;
        if (chunk > free_space) chunk = free_space;

        for (uint32_t i = 0; i < chunk; i++) {
            audio_buffer[audio_w_ptr] = data[written + i];
            audio_w_ptr = (audio_w_ptr + 1) % AUDIO_BUFFER_SIZE;
        }
        written += chunk;
    }

    return written;
}

void bluetooth_classic_register_state_callback(bt_a2dp_state_callback_t callback)
{
    state_callback = callback;
}

esp_err_t bluetooth_classic_set_device_name(const char *name)
{
    if (name == NULL) return ESP_ERR_INVALID_ARG;

    strncpy(device_name, name, sizeof(device_name) - 1);
    device_name[sizeof(device_name) - 1] = '\0';

    esp_err_t ret = esp_bt_gap_set_device_name(device_name);
    if (ret == ESP_OK) {
        ESP_LOGI(TAG, "经典蓝牙设备名称已更新: %s", device_name);
    }
    return ret;
}
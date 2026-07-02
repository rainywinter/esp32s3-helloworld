#ifndef BLUETOOTH_H
#define BLUETOOTH_H

#include "esp_err.h"
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ==================== BLE (GATT Server) ==================== */

typedef void (*bt_command_callback_t)(const uint8_t *data, uint16_t length);

esp_err_t bluetooth_ble_init(void);
esp_err_t bluetooth_ble_set_device_name(const char *name);
esp_err_t bluetooth_ble_get_device_name(char *name, size_t max_len);
void bluetooth_ble_register_command_callback(bt_command_callback_t callback);

/* ==================== 经典蓝牙 A2DP Source（连接蓝牙音响） ==================== */

typedef enum {
    BT_A2DP_STATE_IDLE = 0,           // 未连接，空闲
    BT_A2DP_STATE_CONNECTING,         // 正在连接
    BT_A2DP_STATE_CONNECTED,          // 已连接（未开始传输）
    BT_A2DP_STATE_STREAMING,          // 正在播放/传输音频
    BT_A2DP_STATE_DISCONNECTING,      // 正在断开
    BT_A2DP_STATE_ERROR,              // 错误
} bt_a2dp_state_t;

typedef struct {
    uint8_t bda[6];                   // 设备 MAC 地址
    char    name[64];                 // 设备名称
    int8_t  rssi;                     // 信号强度
} bt_device_info_t;

typedef void (*bt_a2dp_state_callback_t)(bt_a2dp_state_t state, const uint8_t *bda);
typedef void (*bt_a2dp_scan_result_callback_t)(const bt_device_info_t *device);

/* 初始化经典蓝牙（A2DP Source 模式） */
esp_err_t bluetooth_classic_init(void);

/* 启动扫描蓝牙设备（扫描到的设备通过回调上报） */
esp_err_t bluetooth_classic_start_scan(bt_a2dp_scan_result_callback_t cb, uint32_t timeout_sec);

/* 停止扫描 */
esp_err_t bluetooth_classic_stop_scan(void);

/* 连接到指定 MAC 地址的蓝牙音响
 * 参数 bda: 6 字节 MAC 地址，例如 {0x12, 0x34, 0x56, 0x78, 0x9A, 0xBC}
 */
esp_err_t bluetooth_classic_connect(const uint8_t *bda);

/* 按名称连接蓝牙音响（会先扫描再连接） */
esp_err_t bluetooth_classic_connect_by_name(const char *name, uint32_t timeout_sec);

/* 断开当前连接 */
esp_err_t bluetooth_classic_disconnect(void);

/* 获取当前连接状态 */
bool bluetooth_classic_is_connected(void);
bt_a2dp_state_t bluetooth_classic_get_state(void);

/* 向已连接的音响发送音频数据 (PCM, 16bit, 立体声, 44100Hz)
 * 在连接成功并进入 STREAMING 状态后调用
 */
int bluetooth_classic_write_audio(const uint8_t *data, uint32_t len, uint32_t timeout_ms);

/* 注册 A2DP 状态回调 */
void bluetooth_classic_register_state_callback(bt_a2dp_state_callback_t callback);

/* 设置设备名称（影响蓝牙音响看到的 ESP32 设备名） */
esp_err_t bluetooth_classic_set_device_name(const char *name);

/* ==================== 统一接口 ==================== */

esp_err_t bluetooth_init(void);
esp_err_t bluetooth_set_device_name(const char *name);
esp_err_t bluetooth_get_device_name(char *name, size_t max_len);

#ifdef __cplusplus
}
#endif

#endif /* BLUETOOTH_H */
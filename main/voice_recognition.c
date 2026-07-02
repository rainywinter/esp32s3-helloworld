#include "voice_recognition.h"
#include "esp_log.h"
#include "esp_err.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_afe_sr_models.h"
#include "esp_mn_models.h"
#include "model_path.h"
#include "sdkconfig.h"

static const char *TAG = "VOICE";

static const esp_afe_sr_iface_t *afe_handle = NULL;
static esp_afe_sr_data_t *afe_data = NULL;
static esp_mn_iface_t *multinet = NULL;
static model_iface_data_t *mn_data = NULL;

static voice_command_callback_t cmd_callback = NULL;
static bool is_running = false;
static TaskHandle_t voice_task_handle = NULL;

static const char *command_list[] = {
    "把小时候关机",
    "把小时候开机",
    "避开我吹",
    "超强风速",
    "朝着我吹",
    "抽湿模式",
    "除湿模式",
    "打开百风",
    "打开冰箱",
    "打开抽湿模式",
    "打开除菌",
    "打开除湿模式",
    "打开电辅热",
    "打开顶出风",
    "打开定向储物",
    "打开儿童房冷风",
    "打开防直吹",
    "打开风机",
    "打开辅热",
    "打开干燥",
    "打开换机调温",
    "打开驾驶",
    "打开净化",
    "打开均匀风",
    "打开空调",
    "打开空调灯光",
    "打开母婴风",
    "打开母亲风",
    "打开排风模式",
    "打开排气",
    "打开排气模式",
    "打开强劲",
    "打开全屋风干",
    "打开柔风干",
    "打开上午风干",
    "打开上下百风",
    "打开上下扫风",
    "打开森巴",
    "打开舒省",
    "打开舒适风",
    "打开睡眠",
    "打开四季除湿",
    "打开四季除湿模式",
    "打开送风",
    "打开送风模式",
    "打开午风干",
    "打开下午风干",
    "打开新风",
    "打开休闲模式",
    "打开旋转送风",
    "打开一键储物",
    "打开制冷",
    "打开制冷模式",
    "打开制热",
    "打开制热模式",
    "打开智控温",
    "打开智能管家",
    "打开智能杀菌",
    "打开智能省电",
    "打开自清洁",
    "打开自温感",
    "打开专属温度",
    "打开自动模式",
    "打开左右百风",
    "打开左右扫风",
    "低风速",
    "低速风",
    "低一点",
    "电辅热",
    "调成最冷",
    "调成最暖",
    "调大风速",
    "调大新风",
    "调到二十八度",
    "调到二十度",
    "调到二十二度",
    "调到二十九度",
    "调到二十六度",
    "调到二十七度",
    "调到二十三度",
    "调到二十四度",
    "调到二十五度",
    "调到二十一度",
    "调到三十度",
    "调到十八度",
    "调到十九度",
    "调到十六度",
    "调到十七度",
    "调到最冷",
    "调到最暖",
    "调低零点五度",
    "调低温度",
    "调低一度",
    "调高二十度",
    "调高零点五度",
    "调高温度",
    "调高五度",
    "调高一度",
    "调冷一点",
    "调暖",
    "调暖一点",
    "调小风速",
    "调小新风",
    "顶出风",
    "定时勿扰",
    "定向储物",
    "儿童房冷风",
    "二档新风",
    "风大一点",
    "风速大点",
    "风速二档",
    "风速三档",
    "风速小点",
    "风速一档",
    "风往上吹",
    "风往下吹",
    "风往右吹",
    "风往中间吹",
    "风往左吹",
    "风向上吹",
    "风向下吹",
    "风向右吹",
    "风向中间吹",
    "风向左吹",
    "风小一点",
    "高风速",
    "高速风",
    "关闭百风",
    "防止吹",
    "关闭电辅热",
    "关闭顶出风",
    "关闭定向储物",
    "关闭儿童房冷风",
    "关闭防直吹",
    "关闭风机",
    "关闭辅热",
    "关闭换气",
    "关闭换气模式",
    "关闭驾驶",
    "关闭节能",
    "关闭均匀风",
    "关闭空调",
    "关闭空调灯光",
    "关闭母婴风",
    "关闭母亲风",
    "关闭强劲",
    "关闭全屋风干",
    "关闭柔风干",
    "关闭森巴",
    "关闭上午风干",
    "关闭上下百风",
    "关闭上下扫风",
    "关闭舒省",
    "关闭睡眠",
    "关闭四季除湿",
    "关闭四季除湿模式",
    "关闭午风干",
    "关闭下午风干",
    "关闭新风",
    "关闭旋转送风",
    "关闭一键储物",
    "关闭智控温",
    "关闭自清洁",
    "关闭中文保温",
    "关闭转向温度二",
    "关闭转向温度三",
    "关闭转向温度一",
    "关闭左右百风",
    "关闭左右扫风",
    "关闭专属温度",
    "关掉百风",
    "关掉电辅热",
    "关掉顶出风",
    "关掉定向储物",
    "关掉儿童房冷风",
    "关掉防直吹",
    "关掉干燥",
    "关掉换气",
    "关掉换气模式",
    "关掉驾驶",
    "关掉净化",
    "关掉均匀风",
    "关掉空调",
    "关掉空调灯光",
    "关掉强劲",
    "关掉全屋风干",
    "关掉柔风干",
    "关掉上午风干",
    "关掉上下百风",
    "关掉舒省",
    "关掉睡眠",
    "关掉四季除湿",
    "关掉四季除湿模式",
    "关掉午风干",
    "关掉下午风干",
    "关掉新风",
    "关掉旋转送风",
    "关掉一键储物",
    "关掉智控温",
    "关掉自清洁",
    "关掉左右百风",
    "关空调",
    "关上下百风",
    "关上下风",
    "关新风",
    "关左右百风",
    "关左右风",
    "关闭智能省电",
    "减小风速",
    "减小普通新风",
    "减小新风",
    "降低温度",
    "静音风",
    "静音风速",
    "均匀风",
    "开空调",
    "开启百风",
    "开启除湿",
    "开启除湿模式",
    "开启空调",
    "开启排风模式",
    "开启上下扫风",
    "开启通风",
    "开启制冷",
    "开启制冷模式",
    "开启制热",
    "开启制热模式",
    "开启左右扫风",
    "开始除味",
    "空调打开",
    "空调关闭",
    "空调关掉",
    "空调关机",
    "空调开机",
    "空调开始配网",
    "空调联网",
    "空调重新配网",
    "开新风",
    "冷一点",
    "暖一点",
    "普通新风",
    "启动空调",
    "强劲新风",
    "强力风",
    "强力风速",
    "去湿模式",
    "全屋风干",
    "柔风干",
    "三档新风",
    "上午风干",
    "上下百风",
    "上下风",
    "升高温度",
    "升到最高",
    "升到最高位置",
    "四档新风",
    "四季除湿",
    "四季除湿模式",
    "送风模式",
    "太冷了",
    "太热了",
    "停止上下百风",
    "停止上下扫风",
    "停止百风",
    "停止专属温度",
    "停止左右百风",
    "停止左右扫风",
    "下午风干",
    "新风大点",
    "新风二档",
    "新风强劲",
    "新风强劲档",
    "新风三档",
    "新风四档",
    "新风小点",
    "新风一档",
    "新风最大",
    "新风最大档",
    "新风最小",
    "新风最小档",
    "旋转送风",
    "一档新风",
    "有点冷",
    "有点热",
    "再高一点",
    "增大风速",
    "增大新风",
    "制冷模式",
    "制热模式",
    "智控温",
    "智能勿扰",
    "自清洁",
    "中等风",
    "中风速",
    "中速风",
    "自动",
    "自动风",
    "自动风速",
    "自动模式",
    "最大风",
    "最大风速",
    "最大新风",
    "最小风",
    "最小风速",
    "最小新风",
    "左右百风",
    "左右风",
    "帮关灯",
    "帮开灯",
    "打开电灯",
    "关闭电灯",
    "小了小了",
    "小心小心",
};
#define COMMAND_COUNT (sizeof(command_list) / sizeof(command_list[0]))

static void voice_task(void *pvParameters)
{
    int feed_chunksize = afe_handle->get_feed_chunksize(afe_data);
    int feed_channel = afe_handle->get_channel_num(afe_data);
    int16_t *feed_buffer = (int16_t *)malloc(feed_chunksize * feed_channel * sizeof(int16_t));
    if (!feed_buffer) {
        ESP_LOGE(TAG, "分配音频缓冲区失败");
        vTaskDelete(NULL);
        return;
    }

    ESP_LOGI(TAG, "语音识别任务启动, feed_chunksize=%d, channel=%d",
             feed_chunksize, feed_channel);

    while (is_running) {
        afe_fetch_result_t *result = afe_handle->fetch(afe_data);
        if (result == NULL) {
            continue;
        }

        if (result->wakeup_state == WAKENET_DETECTED) {
            ESP_LOGI(TAG, "唤醒词检测到: 你好小智");
        }

        if (multinet && result->data && result->data_size > 0) {
            esp_mn_state_t state = multinet->detect(mn_data, result->data);
            if (state == ESP_MN_STATE_DETECTED) {
                esp_mn_results_t *mn_result = multinet->get_results(mn_data);
                if (mn_result && mn_result->num > 0) {
                    int cmd_id = mn_result->command_id[0];
                    const char *cmd_str = (cmd_id >= 1 && cmd_id <= COMMAND_COUNT)
                        ? command_list[cmd_id - 1] : "未知";
                    ESP_LOGI(TAG, "检测到命令: %s (ID: %d)", cmd_str, cmd_id);
                    if (cmd_callback) {
                        cmd_callback(cmd_id, cmd_str);
                    }
                }
            }
        }
    }

    free(feed_buffer);
    ESP_LOGI(TAG, "语音识别任务退出");
    vTaskDelete(NULL);
}

esp_err_t voice_recognition_init(void)
{
    ESP_LOGI(TAG, "初始化语音识别");

    srmodel_list_t *models = esp_srmodel_init("model");
    if (!models || models->num == 0) {
        ESP_LOGE(TAG, "模型加载失败");
        return ESP_FAIL;
    }

    afe_config_t *afe_config = afe_config_init("M", models, AFE_TYPE_SR, AFE_MODE_HIGH_PERF);
    if (!afe_config) {
        ESP_LOGE(TAG, "AFE 配置初始化失败");
        return ESP_FAIL;
    }
    afe_config->wakenet_init = true;
    afe_config->aec_init = false;
    afe_config->afe_perferred_core = 1;
    afe_config->afe_perferred_priority = 5;
    afe_config->memory_alloc_mode = AFE_MEMORY_ALLOC_MORE_PSRAM;

    afe_config = afe_config_check(afe_config);

    afe_handle = esp_afe_handle_from_config(afe_config);
    if (!afe_handle) {
        ESP_LOGE(TAG, "创建 AFE 句柄失败");
        afe_config_free(afe_config);
        return ESP_FAIL;
    }

    afe_config_print(afe_config);
    afe_data = afe_handle->create_from_config(afe_config);
    afe_config_free(afe_config);

    if (!afe_data) {
        ESP_LOGE(TAG, "创建 AFE 数据失败");
        return ESP_FAIL;
    }

    multinet = esp_mn_handle_from_name("mn6_cn");
    if (!multinet) {
        ESP_LOGE(TAG, "创建 MultiNet 句柄失败");
        return ESP_FAIL;
    }

    mn_data = multinet->create("mn6_cn", 6000);
    if (!mn_data) {
        ESP_LOGE(TAG, "创建 MultiNet 数据失败");
        return ESP_FAIL;
    }

    ESP_LOGI(TAG, "语音识别初始化完成");
    return ESP_OK;
}

esp_err_t voice_recognition_start(void)
{
    if (is_running) {
        ESP_LOGW(TAG, "语音识别已在运行中");
        return ESP_OK;
    }
    is_running = true;
    BaseType_t ret = xTaskCreate(voice_task, "voice_task", 4096 * 4,
                                 NULL, tskIDLE_PRIORITY + 2, &voice_task_handle);
    if (ret != pdPASS) {
        ESP_LOGE(TAG, "创建语音识别任务失败");
        is_running = false;
        return ESP_FAIL;
    }
    ESP_LOGI(TAG, "语音识别已启动");
    return ESP_OK;
}

esp_err_t voice_recognition_stop(void)
{
    is_running = false;
    vTaskDelay(pdMS_TO_TICKS(500));
    if (voice_task_handle) {
        vTaskDelete(voice_task_handle);
        voice_task_handle = NULL;
    }
    ESP_LOGI(TAG, "语音识别已停止");
    return ESP_OK;
}

void voice_recognition_set_callback(voice_command_callback_t callback)
{
    cmd_callback = callback;
}
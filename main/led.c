#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "led_strip.h"


#define BLINK_GPIO 48

static const char * TAG = "RGB_v6.1";
static led_strip_handle_t led_strip_handle = NULL;

static void configure_led(void)
{
    ESP_LOGI(TAG, "Configure LED strip");
    led_strip_config_t strip_config = {
        .strip_gpio_num = BLINK_GPIO,
        .max_leds = 1,
        .color_component_format = LED_STRIP_COLOR_COMPONENT_FMT_GRB,
        .led_model = LED_MODEL_WS2812,
        .flags.invert_out = false,
    };

    led_strip_rmt_config_t rmt_config = {
        .clk_src = RMT_CLK_SRC_DEFAULT,    // 使用系统默认时钟
        .resolution_hz = 10 * 1000 * 1000, // 10MHz 脉冲分辨率
        .flags.with_dma = false,           // 单颗灯珠不需要开启 DMA
    };

    ESP_ERROR_CHECK(led_strip_new_rmt_device(&strip_config, &rmt_config, &led_strip_handle));
    
    /* 4. 清除灯珠状态（使其默认熄灭） */
    led_strip_clear(led_strip_handle);
}

void led_strip_set_pixel_with_brightness(led_strip_handle_t strip, uint32_t index, uint8_t r, uint8_t g, uint8_t b, float brightness)
{
    // 限制亮度系数在 0.0 到 1.0 之间
    if (brightness < 0.0f) brightness = 0.0f;
    if (brightness > 1.0f) brightness = 1.0f;

    // 依比例计算实际输出的脉冲强度
    uint8_t br = (uint8_t)(r * brightness);
    uint8_t bg = (uint8_t)(g * brightness);
    uint8_t bb = (uint8_t)(b * brightness);

    // 写入新生成的低亮度色彩数据
    led_strip_set_pixel(strip, index, br, bg, bb);
}

void led_start(void)
{
    configure_led();
    while (1) {
        // 红色闪烁 (亮 1 秒 -> 灭 1 秒)
        ESP_LOGI(TAG, "LED -> RED");
        // 参数说明：(句柄, 灯珠索引, 红r, 绿g, 蓝b)
        led_strip_set_pixel_with_brightness(led_strip_handle, 0, 255, 0, 0,0.2f); 
        led_strip_refresh(led_strip_handle); // 修改颜色后必须刷新才会物理生效
        vTaskDelay(pdMS_TO_TICKS(1000));

        ESP_LOGI(TAG, "LED -> OFF");
        led_strip_clear(led_strip_handle);   // 熄灭灯珠
        vTaskDelay(pdMS_TO_TICKS(1000));

        // 绿色闪烁
        ESP_LOGI(TAG, "LED -> GREEN");
        led_strip_set_pixel(led_strip_handle, 0, 0, 255, 0);
        led_strip_refresh(led_strip_handle);
        vTaskDelay(pdMS_TO_TICKS(1000));

        ESP_LOGI(TAG, "LED -> OFF");
        led_strip_clear(led_strip_handle);
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}

void led_turn_off(void)
{
    configure_led();
    led_strip_clear(led_strip_handle);   // 熄灭灯珠
}
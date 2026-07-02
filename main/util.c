#include "util.h"
#include "esp_log.h"
// 可见字符：19 个
// 加上字符串终止符 '\0'：1 个
// 总共需要：20 字节
#define TIME_STR_LEN 20
#define TAG "UTIL"


void get_current_time(char *buf, size_t len) {
    if (len < TIME_STR_LEN) {
        ESP_LOGE(TAG, "缓冲区长度不足");
        return;
    }
    time_t now = time(NULL);
    struct tm timeinfo;
    localtime_r(&now, &timeinfo);
    strftime(buf, len, "%Y-%m-%d %H:%M:%S", &timeinfo);
    buf[TIME_STR_LEN - 1] = '\0';
}

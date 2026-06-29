#include <stdio.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "esp_err.h"
#include "esp_netif.h"
#include "nvs_flash.h"

#include "led.h"
#include "wifi.h"
#include "bluetooth.h"

// static void eth_event_handler(void *arg, esp_event_base_t event_base,
//                               int32_t event_id, void *event_data)
// {
//     uint8_t mac_addr[6] = {0};
//     esp_eth_handle_t eth_handle = *(esp_eth_handle_t *)arg;
//     switch (event_id) {
//         case ETHERNET_EVENT_CONNECTED:
//             esp_eth_ioctl(eth_handle, ETH_CMD_G_MAC_ADDR, mac_addr);
//             printf("Ethernet Link Up\n");
//             printf("MAC Address: %02x:%02x:%02x:%02x:%02x:%02x\n",
//                    mac_addr[0], mac_addr[1], mac_addr[2],
//                    mac_addr[3], mac_addr[4], mac_addr[5]);
//             break;
//         case ETHERNET_EVENT_DISCONNECTED:
//             printf("Ethernet Link Down\n");
//             break;
//         case ETHERNET_EVENT_START:
//             printf("Ethernet Started\n");
//             break;
//         case ETHERNET_EVENT_STOP:
//             printf("Ethernet Stopped\n");
//             break;
//         default:
//             break;
//     }
// }

// void eth_init(void)
// {
//     ESP_ERROR_CHECK(esp_netif_init());
//     ESP_ERROR_CHECK(esp_event_loop_create_default());

//     eth_mac_config_t mac_config = ETH_MAC_DEFAULT_CONFIG();
//     eth_phy_config_t phy_config = ETH_PHY_DEFAULT_CONFIG();

//     esp_eth_mac_t *mac = esp_eth_mac_new_esp32(&mac_config);
//     if (mac == NULL) {
//         printf("Ethernet MAC create failed\n");
//         return;
//     }
//     esp_eth_phy_t *phy = esp_eth_phy_new_generic(&phy_config);
//     if (phy == NULL) {
//         printf("Ethernet PHY create failed\n");
//         return;
//     }
//     esp_eth_config_t eth_config = ETH_DEFAULT_CONFIG(mac, phy);

//     esp_err_t ret = esp_eth_driver_install(&eth_config, &eth_handle);
//     if (ret != ESP_OK) {
//         printf("Ethernet driver install failed: %d\n", ret);
//         return;
//     }

//     esp_eth_handle_t eth_handle = NULL;
//     ret = esp_event_handler_register(ETH_EVENT, ESP_EVENT_ANY_ID, eth_event_handler, &eth_handle);
//     if (ret != ESP_OK) {
//         printf("Event handler register failed: %d\n", ret);
//         return;
//     }

//     ret = esp_eth_start(eth_handle);
//     if (ret != ESP_OK) {
//         printf("Ethernet start failed: %d\n", ret);
//         return;
//     }

//     printf("Ethernet initialization completed\n");
// }




void app_main(void)
{
    printf("Hello world!\n");
    led_turn_off();

    // should be called once before any other network function
    ESP_ERROR_CHECK(esp_netif_init());

    // 初始化 NVS（必须在 WiFi/BT 初始化之前调用）
    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ret = nvs_flash_init();
    }
    ESP_ERROR_CHECK(ret);

    // 初始化蓝牙并输出配置
    bluetooth_init();

    // 测试阶段，清空 Wi-Fi 配置
    wifi_restore();

    wifi_init();
}
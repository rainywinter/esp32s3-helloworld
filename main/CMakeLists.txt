idf_component_register(SRCS "network.c" "mqtt.c" "bluetooth_msg.c" "bluetooth.c" "main.c" "wifi.c" "led.c"
                    INCLUDE_DIRS "."
                    REQUIRES bt nvs_flash esp_wifi mqtt)
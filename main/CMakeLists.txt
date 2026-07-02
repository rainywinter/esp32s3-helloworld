idf_component_register(SRCS "util.c" "sntp.c" "network.c" "mqtt.c" "bluetooth_msg.c" "bluetooth.c" "main.c" "wifi.c" "led.c" "voice_recognition.c"
                    INCLUDE_DIRS "."
                    REQUIRES bt nvs_flash esp_wifi mqtt esp_driver_i2s esp-sr)
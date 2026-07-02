#ifndef VOICE_RECOGNITION_H
#define VOICE_RECOGNITION_H

#include <stdint.h>
#include <stdbool.h>
#include "esp_err.h"

typedef void (*voice_command_callback_t)(int command_id, const char *command_str);

esp_err_t voice_recognition_init(void);
esp_err_t voice_recognition_start(void);
esp_err_t voice_recognition_stop(void);
void voice_recognition_set_callback(voice_command_callback_t callback);

#endif
#pragma once

#include <stdbool.h>

#include "esp_err.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

esp_err_t presence_init(void);
bool presence_receiving(void);
TickType_t presence_last_motion_tick(void);
void presence_note_activity(void);
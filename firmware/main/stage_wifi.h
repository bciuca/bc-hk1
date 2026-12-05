#pragma once

#include <stdbool.h>
#include "esp_err.h"
#include "bringup_common.h"

stage_result_t stage_wifi_run(void);
esp_err_t stage_wifi_scan_quiet(int *ap_count_out);
int wifi_cmd_connect(const char *ssid, const char *password);
int wifi_cmd_disconnect(void);

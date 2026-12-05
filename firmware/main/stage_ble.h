#pragma once

#include "bringup_common.h"

stage_result_t stage_ble_run(int scan_sec);
int ble_cmd_scan(int seconds);
int ble_cmd_adv(int seconds);
int ble_cmd_stop(void);

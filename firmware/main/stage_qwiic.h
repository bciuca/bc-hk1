#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "bringup_common.h"

stage_result_t stage_qwiic_run(int expect_addr);
int qwiic_cmd_reset(void);
int qwiic_cmd_read(uint8_t addr, uint8_t reg, int len);
int qwiic_cmd_write(uint8_t addr, uint8_t reg, const uint8_t *data, int len);

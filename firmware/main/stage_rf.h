#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"
#include "bringup_common.h"

stage_result_t stage_rf_run(void);
void stage_rf_teardown(void);
bool stage_rf_is_ready(void);

/* Helpers for Stage 8 stress & CLI subcommands */
esp_err_t stage_rf_ensure_init(void);
esp_err_t stage_rf_read_id(uint8_t *partnum, uint8_t *version);
esp_err_t stage_rf_sample_rssi_once(float *rssi_dbm_out);
esp_err_t stage_rf_tx_single_packet(uint32_t seq, int dbm);

int rf_cmd_rssi(int duration_ms);
int rf_cmd_rx(int seconds, bool raw_mode);
int rf_cmd_tx(int count, int dbm);
int rf_cmd_cw(int duration_ms);

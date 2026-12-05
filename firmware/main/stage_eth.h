#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"
#include "bringup_common.h"

/* Shared SPI2_HOST bus management (used by W5500 and CC1101) */
esp_err_t bringup_spi2_ensure_init(void);
void bringup_spi2_acquire_device_ref(void);
void bringup_spi2_release_device_ref(void);

/* Stage 3 Ethernet APIs */
stage_result_t stage_eth_run(int spi_mhz);
void stage_eth_teardown(void);

bool stage_eth_is_ready(void);
bool stage_eth_has_ip(void);
esp_err_t stage_eth_get_gw_ip(char *buf, size_t buf_len);

/* Direct silicon VERSIONR probe (works both before driver install and via custom SPI / driver check) */
esp_err_t stage_eth_probe_versionr(uint8_t *version_out);

/* Reusable ICMP ping helper (returns ESP_OK if >= min_ok packets replied) */
esp_err_t bringup_icmp_ping(const char *ip_str, int count, int timeout_ms,
                            int *tx_out, int *rx_out, uint32_t *avg_rtt_ms_out,
                            bool quiet);

int eth_cmd_ping(const char *ip_str, int count);

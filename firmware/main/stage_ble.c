#include "stage_ble.h"
#include "stage_power.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "esp_err.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "host/ble_hs.h"
#include "host/util/util.h"
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"

#define BLE_MAX_SEEN 64

typedef struct {
    uint8_t addr[6];
    uint8_t addr_type;
    int8_t  rssi;
    char    name[32];
} ble_seen_dev_t;

static bool s_ble_inited = false;
static bool s_ble_synced = false;
static uint8_t s_own_addr_type = BLE_OWN_ADDR_PUBLIC;
static SemaphoreHandle_t s_sync_sem = NULL;
static SemaphoreHandle_t s_seen_lock = NULL;
static ble_seen_dev_t s_seen[BLE_MAX_SEEN];
static ble_seen_dev_t s_seen_copy[BLE_MAX_SEEN];
static int s_seen_count = 0;

static void ble_on_sync(void)
{
    int rc = ble_hs_util_ensure_addr(0);
    if (rc == 0) {
        rc = ble_hs_id_infer_auto(0, &s_own_addr_type);
    }
    s_ble_synced = (rc == 0);
    if (s_sync_sem) {
        xSemaphoreGive(s_sync_sem);
    }
}

static void ble_on_reset(int reason)
{
    (void)reason;
    s_ble_synced = false;
}

static void ble_host_task(void *param)
{
    (void)param;
    nimble_port_run();
    nimble_port_freertos_deinit();
}

static esp_err_t ble_ensure_init(void)
{
    if (s_ble_inited && s_ble_synced) {
        return ESP_OK;
    }

    if (s_sync_sem == NULL) {
        s_sync_sem = xSemaphoreCreateBinary();
    }
    if (s_seen_lock == NULL) {
        s_seen_lock = xSemaphoreCreateMutex();
    }

    if (!s_ble_inited) {
        esp_err_t err = nimble_port_init();
        if (err != ESP_OK) {
            return err;
        }
        ble_hs_cfg.sync_cb = ble_on_sync;
        ble_hs_cfg.reset_cb = ble_on_reset;
        nimble_port_freertos_init(ble_host_task);
        s_ble_inited = true;
    }

    if (!s_ble_synced) {
        if (xSemaphoreTake(s_sync_sem, pdMS_TO_TICKS(5000)) != pdTRUE || !s_ble_synced) {
            return ESP_ERR_TIMEOUT;
        }
    }

    return ESP_OK;
}

static void print_own_ble_addr(void)
{
    uint8_t addr[6] = {0};
    ble_hs_id_copy_addr(s_own_addr_type, addr, NULL);
    printf("BLE address (%s): %02X:%02X:%02X:%02X:%02X:%02X\n",
           (s_own_addr_type == BLE_OWN_ADDR_PUBLIC) ? "public" : "random",
           addr[5], addr[4], addr[3], addr[2], addr[1], addr[0]);
}

static void parse_adv_name(const uint8_t *data, uint8_t len, char *out, size_t out_sz)
{
    struct ble_hs_adv_fields fields;
    memset(&fields, 0, sizeof(fields));
    if (ble_hs_adv_parse_fields(&fields, data, len) != 0) {
        return;
    }
    if (fields.name != NULL && fields.name_len > 0) {
        size_t copy_len = fields.name_len;
        if (copy_len >= out_sz) {
            copy_len = out_sz - 1;
        }
        memcpy(out, fields.name, copy_len);
        out[copy_len] = '\0';
    }
}

static int ble_gap_event_cb(struct ble_gap_event *event, void *arg)
{
    (void)arg;
    if (event->type == BLE_GAP_EVENT_DISC) {
        const struct ble_gap_disc_desc *d = &event->disc;
        if (s_seen_lock && xSemaphoreTake(s_seen_lock, pdMS_TO_TICKS(20)) == pdTRUE) {
            int idx = -1;
            for (int i = 0; i < s_seen_count; i++) {
                if (memcmp(s_seen[i].addr, d->addr.val, 6) == 0 &&
                    s_seen[i].addr_type == d->addr.type) {
                    idx = i;
                    break;
                }
            }
            if (idx < 0 && s_seen_count < BLE_MAX_SEEN) {
                idx = s_seen_count++;
                memcpy(s_seen[idx].addr, d->addr.val, 6);
                s_seen[idx].addr_type = d->addr.type;
                s_seen[idx].rssi = d->rssi;
                s_seen[idx].name[0] = '\0';
            }
            if (idx >= 0) {
                if (d->rssi > s_seen[idx].rssi) {
                    s_seen[idx].rssi = d->rssi;
                }
                if (s_seen[idx].name[0] == '\0' && d->length_data > 0) {
                    parse_adv_name(d->data, d->length_data, s_seen[idx].name, sizeof(s_seen[idx].name));
                }
            }
            xSemaphoreGive(s_seen_lock);
        }
    }
    return 0;
}

static int cmp_ble_rssi_desc(const void *a, const void *b)
{
    const ble_seen_dev_t *pa = (const ble_seen_dev_t *)a;
    const ble_seen_dev_t *pb = (const ble_seen_dev_t *)b;
    return (int)pb->rssi - (int)pa->rssi;
}

static int run_passive_scan(int seconds, int *unique_out, int *best_rssi_out)
{
    if (seconds <= 0) {
        seconds = 5;
    }

    (void)ble_gap_disc_cancel();
    (void)ble_gap_adv_stop();

    xSemaphoreTake(s_seen_lock, portMAX_DELAY);
    s_seen_count = 0;
    xSemaphoreGive(s_seen_lock);

    struct ble_gap_disc_params params;
    memset(&params, 0, sizeof(params));
    params.passive = 1;
    params.filter_duplicates = 0;
    params.itvl = BLE_GAP_SCAN_FAST_INTERVAL_MIN;
    params.window = BLE_GAP_SCAN_FAST_WINDOW;

    printf("BLE passive scan for %d s...\n", seconds);
    fflush(stdout);

    int rc = ble_gap_disc(s_own_addr_type, (int32_t)seconds * 1000, &params, ble_gap_event_cb, NULL);
    if (rc != 0) {
        printf("  [ERROR] ble_gap_disc failed (rc=%d)\n", rc);
        return rc;
    }

    vTaskDelay(pdMS_TO_TICKS((uint32_t)seconds * 1000 + 150));
    (void)ble_gap_disc_cancel();

    xSemaphoreTake(s_seen_lock, portMAX_DELAY);
    int n = s_seen_count;
    if (n > 0) {
        memcpy(s_seen_copy, s_seen, (size_t)n * sizeof(ble_seen_dev_t));
    }
    xSemaphoreGive(s_seen_lock);

    if (n > 1) {
        qsort(s_seen_copy, (size_t)n, sizeof(ble_seen_dev_t), cmp_ble_rssi_desc);
    }

    int show = (n > 5) ? 5 : n;
    printf("BLE scan complete: %d unique advertiser(s). Top %d:\n", n, show);
    printf("  # | RSSI | Address           | Name\n");
    for (int i = 0; i < show; i++) {
        printf("  %d | %4d | %02X:%02X:%02X:%02X:%02X:%02X | %s\n",
               i + 1, s_seen_copy[i].rssi,
               s_seen_copy[i].addr[5], s_seen_copy[i].addr[4], s_seen_copy[i].addr[3],
               s_seen_copy[i].addr[2], s_seen_copy[i].addr[1], s_seen_copy[i].addr[0],
               s_seen_copy[i].name[0] ? s_seen_copy[i].name : "(unnamed)");
    }

    if (unique_out) {
        *unique_out = n;
    }
    if (best_rssi_out) {
        *best_rssi_out = (n > 0) ? s_seen_copy[0].rssi : -127;
    }
    return 0;
}

static int start_beacon_adv(int seconds, bool blocking)
{
    (void)ble_gap_disc_cancel();
    (void)ble_gap_adv_stop();

    struct ble_hs_adv_fields fields;
    memset(&fields, 0, sizeof(fields));
    fields.flags = BLE_HS_ADV_F_DISC_GEN | BLE_HS_ADV_F_BREDR_UNSUP;
    const char *name = "BC-HK1-REVI";
    fields.name = (const uint8_t *)name;
    fields.name_len = (uint8_t)strlen(name);
    fields.name_is_complete = 1;

    int rc = ble_gap_adv_set_fields(&fields);
    if (rc != 0) {
        printf("  [ERROR] ble_gap_adv_set_fields rc=%d\n", rc);
        return rc;
    }

    struct ble_gap_adv_params adv_params;
    memset(&adv_params, 0, sizeof(adv_params));
    adv_params.conn_mode = BLE_GAP_CONN_MODE_NON;
    adv_params.disc_mode = BLE_GAP_DISC_MODE_GEN;

    int32_t dur_ms = (seconds > 0) ? ((int32_t)seconds * 1000) : BLE_HS_FOREVER;
    rc = ble_gap_adv_start(s_own_addr_type, NULL, dur_ms, &adv_params, ble_gap_event_cb, NULL);
    if (rc != 0) {
        printf("  [ERROR] ble_gap_adv_start rc=%d\n", rc);
        return rc;
    }

    printf("BLE beacon advertising as '%s' for %d s...\n", name, seconds);
    fflush(stdout);
    if (blocking && seconds > 0) {
        vTaskDelay(pdMS_TO_TICKS((uint32_t)seconds * 1000));
        (void)ble_gap_adv_stop();
        printf("BLE beacon stopped.\n");
    }
    return 0;
}

stage_result_t stage_ble_run(int scan_sec)
{
    if (!power_is_qualified() && !power_is_per_forced()) {
        bringup_print_verdict(5, "ble", STAGE_SKIP, "unqualified power (radios gated)");
        return STAGE_SKIP;
    }

    esp_err_t err = ble_ensure_init();
    if (err != ESP_OK) {
        bringup_print_verdict(5, "ble", STAGE_FAIL, "NimBLE init failed: %s", esp_err_to_name(err));
        return STAGE_FAIL;
    }

    print_own_ble_addr();

    int unique = 0, best_rssi = -127;
    int rc = run_passive_scan(scan_sec > 0 ? scan_sec : 5, &unique, &best_rssi);
    if (rc != 0) {
        bringup_print_verdict(5, "ble", STAGE_FAIL, "BLE scan HCI error rc=%d", rc);
        return STAGE_FAIL;
    }

    if (unique >= 1) {
        bringup_print_verdict(5, "ble", STAGE_PASS,
                              "advertisers=%d, best_rssi=%ddBm", unique, best_rssi);
        return STAGE_PASS;
    }

    /* No nearby advertisers heard: verify TX advertising starts cleanly with zero HCI error */
    printf("No BLE advertisers detected nearby; verifying TX advertising path (2 s)...\n");
    rc = start_beacon_adv(2, true);
    if (rc == 0) {
        bringup_print_verdict(5, "ble", STAGE_PASS,
                              "advertisers=0, tx_beacon=OK (zero HCI error)");
        return STAGE_PASS;
    }

    bringup_print_verdict(5, "ble", STAGE_FAIL, "advertisers=0, tx_beacon rc=%d", rc);
    return STAGE_FAIL;
}

int ble_cmd_scan(int seconds)
{
    if (!power_is_qualified() && !power_is_per_forced()) {
        printf("[ERROR] Power unqualified; radios are gated.\n");
        return 1;
    }
    if (ble_ensure_init() != ESP_OK) {
        printf("[ERROR] NimBLE init failed.\n");
        return 1;
    }
    print_own_ble_addr();
    return (run_passive_scan(seconds > 0 ? seconds : 5, NULL, NULL) == 0) ? 0 : 1;
}

int ble_cmd_adv(int seconds)
{
    if (!power_is_qualified() && !power_is_per_forced()) {
        printf("[ERROR] Power unqualified; radios are gated.\n");
        return 1;
    }
    if (ble_ensure_init() != ESP_OK) {
        printf("[ERROR] NimBLE init failed.\n");
        return 1;
    }
    print_own_ble_addr();
    int dur = (seconds > 0) ? seconds : 30;
    return (start_beacon_adv(dur, false) == 0) ? 0 : 1;
}

int ble_cmd_stop(void)
{
    if (!s_ble_inited) {
        printf("BLE not initialized.\n");
        return 0;
    }
    (void)ble_gap_disc_cancel();
    (void)ble_gap_adv_stop();
    printf("BLE scan/advertising stopped.\n");
    return 0;
}

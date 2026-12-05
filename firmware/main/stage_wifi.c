#include "stage_wifi.h"
#include "stage_eth.h"
#include "stage_power.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "esp_event.h"
#include "esp_netif.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"

#define WIFI_BIT_CONNECTED  BIT0
#define WIFI_BIT_FAIL       BIT1

static bool s_wifi_inited    = false;
static bool s_wifi_connected = false;
static esp_netif_t *s_sta_netif = NULL;
static EventGroupHandle_t s_wifi_events = NULL;
static esp_netif_ip_info_t s_sta_ip = {0};

static const char *auth_mode_str(wifi_auth_mode_t m)
{
    switch (m) {
    case WIFI_AUTH_OPEN:            return "OPEN";
    case WIFI_AUTH_WEP:             return "WEP";
    case WIFI_AUTH_WPA_PSK:         return "WPA";
    case WIFI_AUTH_WPA2_PSK:        return "WPA2";
    case WIFI_AUTH_WPA_WPA2_PSK:    return "WPA/WPA2";
    case WIFI_AUTH_WPA3_PSK:        return "WPA3";
    case WIFI_AUTH_WPA2_WPA3_PSK:   return "WPA2/WPA3";
    case WIFI_AUTH_WPA2_ENTERPRISE: return "WPA2-ENT";
    default:                        return "OTHER";
    }
}

static void wifi_event_handler(void *arg, esp_event_base_t base, int32_t event_id, void *event_data)
{
    (void)arg;
    if (base == WIFI_EVENT && event_id == WIFI_EVENT_STA_DISCONNECTED) {
        s_wifi_connected = false;
        if (s_wifi_events) {
            xEventGroupSetBits(s_wifi_events, WIFI_BIT_FAIL);
        }
    } else if (base == IP_EVENT && event_id == IP_EVENT_STA_GOT_IP) {
        ip_event_got_ip_t *ev = (ip_event_got_ip_t *)event_data;
        s_sta_ip = ev->ip_info;
        s_wifi_connected = true;
        if (s_wifi_events) {
            xEventGroupSetBits(s_wifi_events, WIFI_BIT_CONNECTED);
        }
    }
}

static esp_err_t wifi_ensure_init(void)
{
    if (s_wifi_inited) {
        return ESP_OK;
    }

    if (s_wifi_events == NULL) {
        s_wifi_events = xEventGroupCreate();
    }

    /* Keep any existing Ethernet netif completely intact */
    s_sta_netif = esp_netif_create_default_wifi_sta();
    if (!s_sta_netif) {
        return ESP_ERR_NO_MEM;
    }

    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    esp_err_t err = esp_wifi_init(&cfg);
    if (err != ESP_OK) {
        return err;
    }

    /* RAM-only credential storage: never persist Wi-Fi secrets to flash */
    err = esp_wifi_set_storage(WIFI_STORAGE_RAM);
    if (err != ESP_OK) {
        return err;
    }

    err = esp_wifi_set_mode(WIFI_MODE_STA);
    if (err != ESP_OK) {
        return err;
    }

    esp_event_handler_instance_register(WIFI_EVENT, WIFI_EVENT_STA_DISCONNECTED, wifi_event_handler, NULL, NULL);
    esp_event_handler_instance_register(IP_EVENT, IP_EVENT_STA_GOT_IP, wifi_event_handler, NULL, NULL);

    err = esp_wifi_start();
    if (err != ESP_OK) {
        return err;
    }

    /* US 2.4 GHz regulatory domain: channels 1-11 */
    wifi_country_t us_country = {
        .cc = "US",
        .schan = 1,
        .nchan = 11,
        .policy = WIFI_COUNTRY_POLICY_MANUAL,
    };
    (void)esp_wifi_set_country(&us_country);

    s_wifi_inited = true;
    return ESP_OK;
}

static int cmp_ap_rssi_desc(const void *a, const void *b)
{
    const wifi_ap_record_t *pa = (const wifi_ap_record_t *)a;
    const wifi_ap_record_t *pb = (const wifi_ap_record_t *)b;
    return (int)pb->rssi - (int)pa->rssi;
}

esp_err_t stage_wifi_scan_quiet(int *ap_count_out)
{
    if (!power_is_qualified() && !power_is_per_forced()) {
        return ESP_ERR_INVALID_STATE;
    }
    esp_err_t err = wifi_ensure_init();
    if (err != ESP_OK) {
        return err;
    }

    wifi_scan_config_t scan_cfg = {
        .ssid = NULL,
        .bssid = NULL,
        .channel = 0,
        .show_hidden = false,
        .scan_type = WIFI_SCAN_TYPE_ACTIVE,
    };
    err = esp_wifi_scan_start(&scan_cfg, true);
    if (err != ESP_OK) {
        return err;
    }

    uint16_t ap_num = 0;
    esp_wifi_scan_get_ap_num(&ap_num);
    esp_wifi_clear_ap_list();
    if (ap_count_out) {
        *ap_count_out = (int)ap_num;
    }
    return ESP_OK;
}

stage_result_t stage_wifi_run(void)
{
    if (!power_is_qualified() && !power_is_per_forced()) {
        bringup_print_verdict(4, "wifi", STAGE_SKIP, "unqualified power (radios gated)");
        return STAGE_SKIP;
    }

    esp_err_t err = wifi_ensure_init();
    if (err != ESP_OK) {
        bringup_print_verdict(4, "wifi", STAGE_FAIL, "esp_wifi init failed: %s", esp_err_to_name(err));
        return STAGE_FAIL;
    }

    printf("Scanning 2.4 GHz Wi-Fi (US ch 1-11, RAM-only storage)...\n");
    fflush(stdout);

    wifi_scan_config_t scan_cfg = {
        .ssid = NULL,
        .bssid = NULL,
        .channel = 0,
        .show_hidden = false,
        .scan_type = WIFI_SCAN_TYPE_ACTIVE,
    };
    err = esp_wifi_scan_start(&scan_cfg, true);
    if (err != ESP_OK) {
        bringup_print_verdict(4, "wifi", STAGE_FAIL, "scan failed: %s", esp_err_to_name(err));
        return STAGE_FAIL;
    }

    uint16_t total_aps = 0;
    esp_wifi_scan_get_ap_num(&total_aps);
    uint16_t fetch_n = (total_aps > 32) ? 32 : total_aps;

    wifi_ap_record_t *recs = NULL;
    if (fetch_n > 0) {
        recs = calloc(fetch_n, sizeof(wifi_ap_record_t));
        if (recs) {
            esp_wifi_scan_get_ap_records(&fetch_n, recs);
            qsort(recs, fetch_n, sizeof(wifi_ap_record_t), cmp_ap_rssi_desc);
        }
    }

    printf("Found %u AP(s). Top %u:\n", total_aps, (fetch_n > 10) ? 10 : fetch_n);
    printf("  #  | RSSI | Ch | Auth      | BSSID             | SSID\n");

    int best_rssi = -127;
    uint16_t show_n = (fetch_n > 10) ? 10 : fetch_n;
    for (uint16_t i = 0; i < show_n; i++) {
        if (i == 0) {
            best_rssi = recs[i].rssi;
        }
        printf("  %2u | %4d | %2u | %-9s | %02X:%02X:%02X:%02X:%02X:%02X | %.32s\n",
               (unsigned)(i + 1), recs[i].rssi, recs[i].primary,
               auth_mode_str(recs[i].authmode),
               recs[i].bssid[0], recs[i].bssid[1], recs[i].bssid[2],
               recs[i].bssid[3], recs[i].bssid[4], recs[i].bssid[5],
               (const char *)recs[i].ssid);
    }

    free(recs);

    if (total_aps >= 1 && best_rssi >= -100 && best_rssi <= -10) {
        bringup_print_verdict(4, "wifi", STAGE_PASS,
                              "aps=%u, best_rssi=%ddBm", total_aps, best_rssi);
        return STAGE_PASS;
    }

    bringup_print_verdict(4, "wifi", STAGE_FAIL,
                          "aps=%u, best_rssi=%ddBm (check 2.4 GHz antenna/RF path)",
                          total_aps, best_rssi);
    return STAGE_FAIL;
}

int wifi_cmd_connect(const char *ssid, const char *password)
{
    if (!power_is_qualified() && !power_is_per_forced()) {
        printf("[ERROR] Power unqualified; radios are gated.\n");
        return 1;
    }
    if (ssid == NULL || ssid[0] == '\0') {
        printf("Usage: wifi connect <ssid> <password>\n");
        return 1;
    }

    esp_err_t err = wifi_ensure_init();
    if (err != ESP_OK) {
        printf("[ERROR] Wi-Fi init failed: %s\n", esp_err_to_name(err));
        return 1;
    }

    wifi_config_t wcfg;
    memset(&wcfg, 0, sizeof(wcfg));
    snprintf((char *)wcfg.sta.ssid, sizeof(wcfg.sta.ssid), "%s", ssid);
    if (password != NULL) {
        snprintf((char *)wcfg.sta.password, sizeof(wcfg.sta.password), "%s", password);
    }
    wcfg.sta.threshold.authmode = (password && password[0]) ? WIFI_AUTH_WPA2_PSK : WIFI_AUTH_OPEN;

    xEventGroupClearBits(s_wifi_events, WIFI_BIT_CONNECTED | WIFI_BIT_FAIL);
    ESP_ERROR_CHECK_WITHOUT_ABORT(esp_wifi_set_config(WIFI_IF_STA, &wcfg));
    printf("Connecting to SSID '%s' (RAM-only, up to 15 s)...\n", ssid);
    fflush(stdout);

    err = esp_wifi_connect();
    if (err != ESP_OK) {
        printf("[ERROR] esp_wifi_connect failed: %s\n", esp_err_to_name(err));
        return 1;
    }

    EventBits_t bits = xEventGroupWaitBits(s_wifi_events,
                                           WIFI_BIT_CONNECTED | WIFI_BIT_FAIL,
                                           pdFALSE, pdFALSE, pdMS_TO_TICKS(15000));
    if (!(bits & WIFI_BIT_CONNECTED)) {
        printf("[ERROR] Wi-Fi connection failed or DHCP timed out.\n");
        (void)esp_wifi_disconnect();
        return 1;
    }

    wifi_ap_record_t ap = {0};
    esp_wifi_sta_get_ap_info(&ap);
    printf("Wi-Fi connected: IP=" IPSTR ", GW=" IPSTR ", RSSI=%d dBm, ch=%u\n",
           IP2STR(&s_sta_ip.ip), IP2STR(&s_sta_ip.gw), ap.rssi, ap.primary);

    char gw_str[20];
    snprintf(gw_str, sizeof(gw_str), IPSTR, IP2STR(&s_sta_ip.gw));
    printf("Pinging Wi-Fi gateway %s (5 packets)...\n", gw_str);
    int tx = 0, rx = 0;
    uint32_t avg_rtt = 0;
    bringup_icmp_ping(gw_str, 5, 1000, &tx, &rx, &avg_rtt, false);
    printf("Wi-Fi ping: %d/%d received, avg RTT=%lu ms\n", rx, tx, (unsigned long)avg_rtt);
    return (rx >= 4) ? 0 : 1;
}

int wifi_cmd_disconnect(void)
{
    if (!s_wifi_inited) {
        printf("Wi-Fi not initialized.\n");
        return 0;
    }
    (void)esp_wifi_disconnect();
    s_wifi_connected = false;
    printf("Wi-Fi disconnected.\n");
    return 0;
}

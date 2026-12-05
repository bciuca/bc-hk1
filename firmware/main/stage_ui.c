#include "stage_ui.h"
#include "board_pins.h"

#include <stdio.h>
#include "driver/gpio.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static volatile ui_led_mode_t s_green_mode  = UI_LED_OFF;
static volatile ui_led_mode_t s_blue_mode   = UI_LED_OFF;
static volatile ui_led_mode_t s_yellow_mode = UI_LED_OFF;
static volatile bool s_manual_override      = false;
static bool s_ui_initialized                = false;

/* Active-low LED helper: on=true -> drive 0, on=false -> drive 1 */
static inline void led_write(gpio_num_t pin, bool on)
{
    gpio_set_level(pin, on ? 0 : 1);
}

static bool eval_led_mode(ui_led_mode_t mode, uint32_t tick_50ms)
{
    switch (mode) {
    case UI_LED_OFF:
        return false;
    case UI_LED_SOLID:
        return true;
    case UI_LED_BLINK_SLOW:
        /* 1 Hz: 500 ms on (10 ticks), 500 ms off (10 ticks) */
        return ((tick_50ms % 20) < 10);
    case UI_LED_BLINK_FAST:
        /* 2 Hz: 250 ms on (5 ticks), 250 ms off (5 ticks) */
        return ((tick_50ms % 10) < 5);
    case UI_LED_HEARTBEAT: {
        uint32_t phase = tick_50ms % 20;
        return (phase == 0 || phase == 1 || phase == 4 || phase == 5);
    }
    default:
        return false;
    }
}

static void ui_led_task(void *arg)
{
    (void)arg;
    uint32_t tick = 0;
    for (;;) {
        if (!s_manual_override) {
            led_write(PIN_LED_GREEN,  eval_led_mode(s_green_mode,  tick));
            led_write(PIN_LED_BLUE,   eval_led_mode(s_blue_mode,   tick));
            led_write(PIN_LED_YELLOW, eval_led_mode(s_yellow_mode, tick));
        }
        tick++;
        vTaskDelay(pdMS_TO_TICKS(50));
    }
}

void ui_init(void)
{
    if (s_ui_initialized) {
        return;
    }

    /* Reset GPIO16 explicitly to detach UART0 TX mux from ROM boot */
    gpio_reset_pin(PIN_LED_GREEN);
    gpio_reset_pin(PIN_LED_BLUE);
    gpio_reset_pin(PIN_LED_YELLOW);

    /* Pre-load OFF (HIGH) before enabling output drivers */
    led_write(PIN_LED_GREEN,  false);
    led_write(PIN_LED_BLUE,   false);
    led_write(PIN_LED_YELLOW, false);

    gpio_config_t led_cfg = {
        .pin_bit_mask = (1ULL << PIN_LED_GREEN) |
                        (1ULL << PIN_LED_BLUE)  |
                        (1ULL << PIN_LED_YELLOW),
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    gpio_config(&led_cfg);

    /* Configure SW1 (LEARN_N) and SW2 (FACTORY_N) as inputs with NO internal pull-up
     * so missing external R22/R23 10 kOhm pull-ups are caught during bring-up. */
    gpio_config_t btn_cfg = {
        .pin_bit_mask = (1ULL << PIN_BTN_LEARN_N) | (1ULL << PIN_BTN_FACTORY_N),
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    gpio_config(&btn_cfg);

    s_ui_initialized = true;
    xTaskCreate(ui_led_task, "ui_led", 2048, NULL, 2, NULL);
}

void ui_boot_lamp_test(void)
{
    s_manual_override = true;
    led_write(PIN_LED_GREEN,  true);
    led_write(PIN_LED_BLUE,   true);
    led_write(PIN_LED_YELLOW, true);
    vTaskDelay(pdMS_TO_TICKS(1000));

    led_write(PIN_LED_GREEN,  false);
    led_write(PIN_LED_BLUE,   false);
    led_write(PIN_LED_YELLOW, false);

    s_green_mode  = UI_LED_BLINK_FAST;
    s_blue_mode   = UI_LED_OFF;
    s_yellow_mode = UI_LED_OFF;
    s_manual_override = false;
}

void ui_set_green_mode(ui_led_mode_t mode)  { s_green_mode  = mode; }
void ui_set_blue_mode(ui_led_mode_t mode)   { s_blue_mode   = mode; }
void ui_set_yellow_mode(ui_led_mode_t mode) { s_yellow_mode = mode; }

stage_result_t ui_run_led_walk(void)
{
    printf("UI LED walk: verify D3 (Green), D4 (Blue), D5 (Yellow) polarity & brightness...\n");
    s_manual_override = true;

    struct {
        const char *label;
        bool g, b, y;
    } steps[] = {
        { "GREEN  (D3 / GPIO16)", true,  false, false },
        { "BLUE   (D4 / GPIO20)", false, true,  false },
        { "YELLOW (D5 / GPIO21)", false, false, true  },
        { "ALL ON (D3+D4+D5)",    true,  true,  true  },
        { "ALL OFF",              false, false, false },
    };

    for (size_t i = 0; i < sizeof(steps) / sizeof(steps[0]); i++) {
        printf("  LED -> %s\n", steps[i].label);
        fflush(stdout);
        led_write(PIN_LED_GREEN,  steps[i].g);
        led_write(PIN_LED_BLUE,   steps[i].b);
        led_write(PIN_LED_YELLOW, steps[i].y);
        vTaskDelay(pdMS_TO_TICKS(500));
    }

    s_manual_override = false;
    return STAGE_PASS;
}

stage_result_t ui_run_button_test(bool interactive, int timeout_s)
{
    int learn_idle   = gpio_get_level(PIN_BTN_LEARN_N);
    int factory_idle = gpio_get_level(PIN_BTN_FACTORY_N);

    printf("UI buttons idle state: SW1(LEARN_N/GPIO22)=%d, SW2(FACTORY_N/GPIO23)=%d\n",
           learn_idle, factory_idle);

    if (learn_idle != 1 || factory_idle != 1) {
        printf("  [ERROR] Button stuck LOW at idle (check SW1/SW2 or R22/R23 10k pull-ups)\n");
        return STAGE_FAIL;
    }

    if (!interactive) {
        printf("  Non-interactive mode: idle-HIGH verified (skipping manual press wait)\n");
        return STAGE_PASS;
    }

    if (timeout_s <= 0) {
        timeout_s = 15;
    }

    printf("Press and release SW1 (LEARN) and SW2 (FACTORY) within %d s...\n", timeout_s);
    fflush(stdout);

    bool sw1_done = false;
    bool sw2_done = false;
    bool sw1_down = false;
    bool sw2_down = false;
    int64_t sw1_down_us = 0;
    int64_t sw2_down_us = 0;
    int64_t deadline_us = esp_timer_get_time() + ((int64_t)timeout_s * 1000000LL);

    while (!(sw1_done && sw2_done) && esp_timer_get_time() < deadline_us) {
        int l = gpio_get_level(PIN_BTN_LEARN_N);
        int f = gpio_get_level(PIN_BTN_FACTORY_N);
        int64_t now = esp_timer_get_time();

        if (!sw1_done) {
            if (!sw1_down && l == 0) {
                vTaskDelay(pdMS_TO_TICKS(20));
                if (gpio_get_level(PIN_BTN_LEARN_N) == 0) {
                    sw1_down = true;
                    sw1_down_us = now;
                    printf("  SW1 (LEARN) pressed...\n");
                    fflush(stdout);
                }
            } else if (sw1_down && l == 1) {
                vTaskDelay(pdMS_TO_TICKS(20));
                if (gpio_get_level(PIN_BTN_LEARN_N) == 1) {
                    int64_t dur_ms = (esp_timer_get_time() - sw1_down_us) / 1000;
                    sw1_down = false;
                    sw1_done = true;
                    printf("  SW1 (LEARN) released (duration=%lld ms) [OK]\n", (long long)dur_ms);
                    fflush(stdout);
                }
            }
        }

        if (!sw2_done) {
            if (!sw2_down && f == 0) {
                vTaskDelay(pdMS_TO_TICKS(20));
                if (gpio_get_level(PIN_BTN_FACTORY_N) == 0) {
                    sw2_down = true;
                    sw2_down_us = now;
                    printf("  SW2 (FACTORY) pressed...\n");
                    fflush(stdout);
                }
            } else if (sw2_down && f == 1) {
                vTaskDelay(pdMS_TO_TICKS(20));
                if (gpio_get_level(PIN_BTN_FACTORY_N) == 1) {
                    int64_t dur_ms = (esp_timer_get_time() - sw2_down_us) / 1000;
                    sw2_down = false;
                    sw2_done = true;
                    printf("  SW2 (FACTORY) released (duration=%lld ms) [OK]\n", (long long)dur_ms);
                    fflush(stdout);
                }
            }
        }

        vTaskDelay(pdMS_TO_TICKS(10));
    }

    if (sw1_done && sw2_done) {
        return STAGE_PASS;
    }

    printf("  [ERROR] Timeout waiting for button presses (SW1=%s, SW2=%s)\n",
           sw1_done ? "OK" : "MISSING", sw2_done ? "OK" : "MISSING");
    return STAGE_FAIL;
}

stage_result_t stage_ui_run(bool interactive, int timeout_s)
{
    ui_run_led_walk();
    stage_result_t btn_res = ui_run_button_test(interactive, timeout_s);
    if (btn_res == STAGE_PASS) {
        bringup_print_verdict(1, "ui", STAGE_PASS,
                              "leds=walk_done, sw1_idle=1, sw2_idle=1, interactive=%s",
                              interactive ? "yes" : "no");
    } else {
        bringup_print_verdict(1, "ui", STAGE_FAIL,
                              "button check failed (stuck low or press timeout)");
    }
    return btn_res;
}

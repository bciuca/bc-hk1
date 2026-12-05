#pragma once

#include <stdbool.h>
#include "bringup_common.h"

typedef enum {
    UI_LED_OFF = 0,
    UI_LED_SOLID,
    UI_LED_BLINK_SLOW,      /* 1 Hz (500 ms on / 500 ms off) */
    UI_LED_BLINK_FAST,      /* 2 Hz (250 ms on / 250 ms off) */
    UI_LED_HEARTBEAT,       /* Double-blip heartbeat for stress mode */
} ui_led_mode_t;

void ui_init(void);
void ui_boot_lamp_test(void);

void ui_set_green_mode(ui_led_mode_t mode);
void ui_set_blue_mode(ui_led_mode_t mode);
void ui_set_yellow_mode(ui_led_mode_t mode);

stage_result_t ui_run_led_walk(void);
stage_result_t ui_run_button_test(bool interactive, int timeout_s);
stage_result_t stage_ui_run(bool interactive, int timeout_s);

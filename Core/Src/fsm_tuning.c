/**
  ******************************************************************************
  * @file    fsm_tuning.c
  * @brief   Tuning mode FSM — strictly hardware-independent (zero HAL calls).
  *          Blinks AMBER on both roads (2 Hz maintenance mode), edits staging
  *          values g_tmp_red/green/amber, and validates R == G + A on confirm.
  ******************************************************************************
  */

#include "fsm_tuning.h"
#include "global.h"
#include "software_timer.h"
#include "button.h"
#include "traffic_light.h"
#include "lcd.h"
#include <stdio.h>

static void fsm_tuning_update_blink(void)
{
    if (software_timer_consume(TIMER_BLINK) != 0U) {
        g_tune_blink_on = (uint8_t)(g_tune_blink_on ^ 1U);
        traffic_set_maintenance_amber(g_tune_blink_on);
        software_timer_set(TIMER_BLINK, TUNE_BLINK_PERIOD_MS);
    }
}

static void fsm_tuning_render_lcd(const char *label, uint8_t value)
{
    char line0[32];
    char line1[32];

    snprintf(line0, sizeof(line0), "TUNE %-7s:%02us", label, (unsigned)(value % 100U));

    if (g_toast_active != 0U) {
        lcd_set_line(0U, line0);
        lcd_set_line(1U, g_toast_msg);
    } else {
        uint8_t valid = (global_validate_timings(g_tmp_red, g_tmp_green, g_tmp_amber) == TIMING_VALID);
        snprintf(line1, sizeof(line1), "R%02u G%02u A%02u %s",
                 (unsigned)(g_tmp_red % 100U),
                 (unsigned)(g_tmp_green % 100U),
                 (unsigned)(g_tmp_amber % 100U),
                 valid ? "[OK]" : "[!!]");
        lcd_set_line(0U, line0);
        lcd_set_line(1U, line1);
    }
}

static void fsm_tuning_adjust_value(uint8_t *target, uint8_t min_val, uint8_t max_val)
{
    if (button_is_pressed_or_repeat(BTN_INC) != 0U) {
        if (*target < max_val) {
            (*target)++;
        } else {
            *target = min_val;
        }
    }
    if (button_is_pressed_or_repeat(BTN_DEC) != 0U) {
        if (*target > min_val) {
            (*target)--;
        } else {
            *target = max_val;
        }
    }
}

static uint8_t fsm_tuning_handle_confirm_and_reset(void)
{
    /* BTN_USER (PC13): Restore safe factory defaults (5 / 3 / 2 s) */
    if (button_is_pressed(BTN_USER_IDX) != 0U) {
        g_tmp_red   = DEFAULT_TIME_RED;
        g_tmp_green = DEFAULT_TIME_GREEN;
        g_tmp_amber = DEFAULT_TIME_AMBER;
        global_show_toast("RESET: 5s/3s/2s ", 100U);
        return 0U;
    }

    /* Long-press BTN_CONFIRM: Bidirectional auto-balance helper
     *   - If RED > GREEN + AMBER: keep RED & AMBER, set GREEN = RED - AMBER
     *   - If RED < GREEN + AMBER: keep GREEN & AMBER, set RED = GREEN + AMBER
     */
    if (button_is_long_pressed(BTN_CONFIRM) != 0U) {
        uint16_t sum = (uint16_t)g_tmp_green + (uint16_t)g_tmp_amber;
        if ((uint16_t)g_tmp_red > sum) {
            uint16_t new_green = (uint16_t)g_tmp_red - (uint16_t)g_tmp_amber;
            if (new_green >= MIN_TIME_GREEN && new_green <= MAX_TIME_GREEN) {
                g_tmp_green = (uint8_t)new_green;
                global_show_toast("BAL: G = R - A! ", 100U);
            } else {
                global_show_toast("ERR: OUT RANGE! ", TOAST_DURATION_TICKS);
            }
        } else if ((uint16_t)g_tmp_red < sum) {
            if (sum >= MIN_TIME_RED && sum <= MAX_TIME_RED) {
                g_tmp_red = (uint8_t)sum;
                global_show_toast("BAL: R = G + A! ", 100U);
            } else {
                global_show_toast("ERR: G+A > 99s! ", TOAST_DURATION_TICKS);
            }
        } else {
            global_show_toast("ALREADY BALANCED", 100U);
        }
        return 0U;
    }

    /* Short-press BTN_CONFIRM (D10): Validate & commit timings -> AUTO */
    if (button_is_pressed(BTN_CONFIRM) != 0U) {
        uint8_t check = global_validate_timings(g_tmp_red, g_tmp_green, g_tmp_amber);
        if (check == TIMING_VALID) {
            g_time_red   = g_tmp_red;
            g_time_green = g_tmp_green;
            g_time_amber = g_tmp_amber;
            global_enter_automatic("SAVED! AUTO MODE");
            return 1U;
        } else if (check == TIMING_ERR_SUM_MISMATCH) {
            global_show_toast("ERR: R != G + A ", TOAST_DURATION_TICKS);
        } else {
            global_show_toast("ERR: OUT RANGE! ", TOAST_DURATION_TICKS);
        }
    }

    return 0U;
}

void fsm_tuning_run(void)
{
    if (g_status < TUNE_INIT) {
        return;
    }

    fsm_tuning_update_blink();

    switch (g_status) {
        case TUNE_INIT:
            global_enter_tuning();
            break;

        case TUNE_RED:
            fsm_tuning_adjust_value(&g_tmp_red, MIN_TIME_RED, MAX_TIME_RED);
            fsm_tuning_render_lcd("[RED]", g_tmp_red);

            if (fsm_tuning_handle_confirm_and_reset() != 0U) {
                break;
            }
            if (button_is_pressed(BTN_MODE) != 0U) {
                g_status = TUNE_GREEN;
            }
            break;

        case TUNE_GREEN:
            fsm_tuning_adjust_value(&g_tmp_green, MIN_TIME_GREEN, MAX_TIME_GREEN);
            fsm_tuning_render_lcd("[GREEN]", g_tmp_green);

            if (fsm_tuning_handle_confirm_and_reset() != 0U) {
                break;
            }
            if (button_is_pressed(BTN_MODE) != 0U) {
                g_status = TUNE_AMBER;
            }
            break;

        case TUNE_AMBER:
            fsm_tuning_adjust_value(&g_tmp_amber, MIN_TIME_AMBER, MAX_TIME_AMBER);
            fsm_tuning_render_lcd("[AMBER]", g_tmp_amber);

            if (fsm_tuning_handle_confirm_and_reset() != 0U) {
                break;
            }
            if (button_is_pressed(BTN_MODE) != 0U) {
                /* Discard unsaved edits and safely return to Automatic mode */
                global_enter_automatic("CANCEL->OLD CFG ");
            }
            break;

        default:
            break;
    }
}

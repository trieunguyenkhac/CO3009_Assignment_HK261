/**
  ******************************************************************************
  * @file    fsm_automatic.c
  * @brief   Automatic mode FSM — strictly hardware-independent (zero HAL calls).
  *          Phases: RED1-GREEN2 -> RED1-AMBER2 -> GREEN1-RED2 -> AMBER1-RED2.
  ******************************************************************************
  */

#include "fsm_automatic.h"
#include "global.h"
#include "software_timer.h"
#include "button.h"
#include "traffic_light.h"
#include "dht20.h"
#include "lcd.h"
#include <stdio.h>

static void fsm_auto_render_lcd(const char *r1_tag, uint16_t r1_sec,
                                const char *r2_tag, uint16_t r2_sec)
{
    char line0[32];
    char line1[17];

    if (g_auto_lcd_page == 0U) {
        snprintf(line0, sizeof(line0), "AUTO %s1:%02u %s2:%02u",
                 r1_tag, (unsigned)(r1_sec % 100U),
                 r2_tag, (unsigned)(r2_sec % 100U));
    } else {
        snprintf(line0, sizeof(line0), "CFG R%02u G%02u A%02u",
                 (unsigned)g_time_red, (unsigned)g_time_green, (unsigned)g_time_amber);
    }

    if (g_toast_active != 0U) {
        lcd_set_line(0U, line0);
        lcd_set_line(1U, g_toast_msg);
    } else {
        global_format_dht_line(line1);
        lcd_set_line(0U, line0);
        lcd_set_line(1U, line1);
    }
}

static uint8_t fsm_auto_handle_common_buttons(SystemState mapped_manual_state)
{
    /* BTN_MODE (D7): Context-preserving safe handoff into Manual mode */
    if (button_is_pressed(BTN_MODE) != 0U) {
        global_enter_manual(mapped_manual_state, "MODE: MANUAL    ");
        return 1U;
    }

    /* BTN_USER (PC13): Immediate Emergency ALL RED */
    if (button_is_pressed(BTN_USER_IDX) != 0U) {
        global_enter_manual(MAN_ALL_RED, "EMERGENCY: STOP!");
        return 1U;
    }

    /* BTN_INC (D8): Toggle LCD page (Live Countdown vs Config Summary) */
    if (button_is_pressed(BTN_INC) != 0U) {
        g_auto_lcd_page = (uint8_t)(g_auto_lcd_page ^ 1U);
    }

    /* BTN_DEC (D9): Request immediate DHT20 sensor reading */
    if (button_is_pressed(BTN_DEC) != 0U) {
        dht20_request_now();
        global_show_toast("DHT20 REFRESH...", 100U);
    }

    /* BTN_CONFIRM (D10): Restart Automatic cycle cleanly from phase 1 */
    if (button_is_pressed(BTN_CONFIRM) != 0U) {
        global_enter_automatic("CYCLE RESTARTED ");
        return 1U;
    }

    return 0U;
}

void fsm_automatic_run(void)
{
    uint16_t rem_s = software_timer_get_remaining_sec(TIMER_TRAFFIC);

    switch (g_status) {
        case AUTO_INIT:
            traffic_set_pair(TL_RED, TL_GREEN);
            software_timer_set(TIMER_TRAFFIC, (uint32_t)g_time_green * 1000U);
            g_status = AUTO_RED1_GREEN2;
            fsm_auto_render_lcd("R", (uint16_t)(g_time_green + g_time_amber),
                                "G", (uint16_t)g_time_green);
            break;

        case AUTO_RED1_GREEN2:
            traffic_set_pair(TL_RED, TL_GREEN);
            fsm_auto_render_lcd("R", (uint16_t)(rem_s + g_time_amber), "G", rem_s);

            if (fsm_auto_handle_common_buttons(MAN_RED1_GREEN2) != 0U) {
                break;
            }
            if (software_timer_consume(TIMER_TRAFFIC) != 0U) {
                g_status = AUTO_RED1_AMBER2;
                traffic_set_pair(TL_RED, TL_AMBER);
                software_timer_set(TIMER_TRAFFIC, (uint32_t)g_time_amber * 1000U);
            }
            break;

        case AUTO_RED1_AMBER2:
            traffic_set_pair(TL_RED, TL_AMBER);
            fsm_auto_render_lcd("R", rem_s, "A", rem_s);

            if (fsm_auto_handle_common_buttons(MAN_RED1_AMBER2) != 0U) {
                break;
            }
            if (software_timer_consume(TIMER_TRAFFIC) != 0U) {
                g_status = AUTO_GREEN1_RED2;
                traffic_set_pair(TL_GREEN, TL_RED);
                software_timer_set(TIMER_TRAFFIC, (uint32_t)g_time_green * 1000U);
            }
            break;

        case AUTO_GREEN1_RED2:
            traffic_set_pair(TL_GREEN, TL_RED);
            fsm_auto_render_lcd("G", rem_s, "R", (uint16_t)(rem_s + g_time_amber));

            if (fsm_auto_handle_common_buttons(MAN_GREEN1_RED2) != 0U) {
                break;
            }
            if (software_timer_consume(TIMER_TRAFFIC) != 0U) {
                g_status = AUTO_AMBER1_RED2;
                traffic_set_pair(TL_AMBER, TL_RED);
                software_timer_set(TIMER_TRAFFIC, (uint32_t)g_time_amber * 1000U);
            }
            break;

        case AUTO_AMBER1_RED2:
            traffic_set_pair(TL_AMBER, TL_RED);
            fsm_auto_render_lcd("A", rem_s, "R", rem_s);

            if (fsm_auto_handle_common_buttons(MAN_AMBER1_RED2) != 0U) {
                break;
            }
            if (software_timer_consume(TIMER_TRAFFIC) != 0U) {
                g_status = AUTO_RED1_GREEN2;
                traffic_set_pair(TL_RED, TL_GREEN);
                software_timer_set(TIMER_TRAFFIC, (uint32_t)g_time_green * 1000U);
            }
            break;

        default:
            /* Not in Automatic mode */
            break;
    }
}

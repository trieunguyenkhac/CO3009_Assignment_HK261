/**
  ******************************************************************************
  * @file    fsm_manual.c
  * @brief   Manual mode FSM — strictly hardware-independent (zero HAL calls).
  ******************************************************************************
  */

#include "fsm_manual.h"
#include "global.h"
#include "software_timer.h"
#include "button.h"
#include "traffic_light.h"
#include "lcd.h"
#include <stdio.h>

static void fsm_manual_render_lcd(const char *row0_text)
{
    char line1[17];
    lcd_set_line(0U, row0_text);
    if (g_toast_active != 0U) {
        lcd_set_line(1U, g_toast_msg);
    } else {
        global_format_dht_line(line1);
        lcd_set_line(1U, line1);
    }
}

void fsm_manual_run(void)
{
    if (g_status < MAN_INIT || g_status >= TUNE_INIT) {
        return;
    }

    /* BTN_MODE (D7): Transition safely from Manual to Tuning mode */
    if (button_is_pressed(BTN_MODE) != 0U) {
        global_enter_tuning();
        return;
    }

    /* BTN_USER (PC13): Toggle Emergency ALL RED from any Manual state */
    if (button_is_pressed(BTN_USER_IDX) != 0U) {
        software_timer_clear(TIMER_MAN_CLEARANCE);
        if (g_status == MAN_ALL_RED) {
            g_status = MAN_RED1_GREEN2;
            traffic_set_pair(TL_RED, TL_GREEN);
            global_show_toast("RESUME: R1-G2   ", 100U);
        } else {
            g_status = MAN_ALL_RED;
            traffic_all_red();
            global_show_toast("ALL RED ACTIVE! ", 100U);
        }
        return;
    }

    switch (g_status) {
        case MAN_INIT:
            g_status = MAN_RED1_GREEN2;
            traffic_set_pair(TL_RED, TL_GREEN);
            fsm_manual_render_lcd("MAN  R1-G2  HOLD");
            break;

        case MAN_RED1_GREEN2:
            traffic_set_pair(TL_RED, TL_GREEN);
            fsm_manual_render_lcd("MAN  R1-G2  HOLD");

            if (button_is_pressed(BTN_INC) != 0U) {
                g_status = MAN_RED1_AMBER2;
                traffic_set_pair(TL_RED, TL_AMBER);
            } else if (button_is_pressed(BTN_DEC) != 0U) {
                g_status = MAN_ALL_RED;
                traffic_all_red();
            } else if (button_is_pressed(BTN_CONFIRM) != 0U) {
                /* Safe assisted swap: R1-G2 -> R1-A2 (time_amber) -> G1-R2 */
                g_status = MAN_SWAP_TO_G1_AMBER2;
                traffic_set_pair(TL_RED, TL_AMBER);
                software_timer_set(TIMER_MAN_CLEARANCE, (uint32_t)g_time_amber * 1000U);
            }
            break;

        case MAN_RED1_AMBER2:
            traffic_set_pair(TL_RED, TL_AMBER);
            fsm_manual_render_lcd("MAN  R1-A2  HOLD");

            if (button_is_pressed(BTN_INC) != 0U || button_is_pressed(BTN_CONFIRM) != 0U) {
                g_status = MAN_GREEN1_RED2;
                traffic_set_pair(TL_GREEN, TL_RED);
            } else if (button_is_pressed(BTN_DEC) != 0U) {
                g_status = MAN_RED1_GREEN2;
                traffic_set_pair(TL_RED, TL_GREEN);
            }
            break;

        case MAN_GREEN1_RED2:
            traffic_set_pair(TL_GREEN, TL_RED);
            fsm_manual_render_lcd("MAN  G1-R2  HOLD");

            if (button_is_pressed(BTN_INC) != 0U) {
                g_status = MAN_AMBER1_RED2;
                traffic_set_pair(TL_AMBER, TL_RED);
            } else if (button_is_pressed(BTN_DEC) != 0U) {
                g_status = MAN_ALL_RED;
                traffic_all_red();
            } else if (button_is_pressed(BTN_CONFIRM) != 0U) {
                /* Safe assisted swap: G1-R2 -> A1-R2 (time_amber) -> R1-G2 */
                g_status = MAN_SWAP_TO_G2_AMBER1;
                traffic_set_pair(TL_AMBER, TL_RED);
                software_timer_set(TIMER_MAN_CLEARANCE, (uint32_t)g_time_amber * 1000U);
            }
            break;

        case MAN_AMBER1_RED2:
            traffic_set_pair(TL_AMBER, TL_RED);
            fsm_manual_render_lcd("MAN  A1-R2  HOLD");

            if (button_is_pressed(BTN_INC) != 0U || button_is_pressed(BTN_CONFIRM) != 0U) {
                g_status = MAN_RED1_GREEN2;
                traffic_set_pair(TL_RED, TL_GREEN);
            } else if (button_is_pressed(BTN_DEC) != 0U) {
                g_status = MAN_GREEN1_RED2;
                traffic_set_pair(TL_GREEN, TL_RED);
            }
            break;

        case MAN_ALL_RED:
            traffic_all_red();
            fsm_manual_render_lcd("MAN  ALL RED!   ");

            if (button_is_pressed(BTN_INC) != 0U || button_is_pressed(BTN_CONFIRM) != 0U) {
                g_status = MAN_RED1_GREEN2;
                traffic_set_pair(TL_RED, TL_GREEN);
            } else if (button_is_pressed(BTN_DEC) != 0U) {
                g_status = MAN_GREEN1_RED2;
                traffic_set_pair(TL_GREEN, TL_RED);
            }
            break;

        case MAN_SWAP_TO_G1_AMBER2: {
            char buf[32];
            uint16_t rem = software_timer_get_remaining_sec(TIMER_MAN_CLEARANCE);
            traffic_set_pair(TL_RED, TL_AMBER);
            snprintf(buf, sizeof(buf), "MAN R1-A2>G1 %02us", (unsigned)(rem % 100U));
            fsm_manual_render_lcd(buf);

            if (button_is_pressed(BTN_DEC) != 0U) {
                software_timer_clear(TIMER_MAN_CLEARANCE);
                g_status = MAN_ALL_RED;
                traffic_all_red();
            } else if (software_timer_consume(TIMER_MAN_CLEARANCE) != 0U) {
                g_status = MAN_GREEN1_RED2;
                traffic_set_pair(TL_GREEN, TL_RED);
            }
            break;
        }

        case MAN_SWAP_TO_G2_AMBER1: {
            char buf[32];
            uint16_t rem = software_timer_get_remaining_sec(TIMER_MAN_CLEARANCE);
            traffic_set_pair(TL_AMBER, TL_RED);
            snprintf(buf, sizeof(buf), "MAN A1-R2>G2 %02us", (unsigned)(rem % 100U));
            fsm_manual_render_lcd(buf);

            if (button_is_pressed(BTN_DEC) != 0U) {
                software_timer_clear(TIMER_MAN_CLEARANCE);
                g_status = MAN_ALL_RED;
                traffic_all_red();
            } else if (software_timer_consume(TIMER_MAN_CLEARANCE) != 0U) {
                g_status = MAN_RED1_GREEN2;
                traffic_set_pair(TL_RED, TL_GREEN);
            }
            break;
        }

        default:
            break;
    }
}

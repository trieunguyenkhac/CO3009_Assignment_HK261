/**
  ******************************************************************************
  * @file    global.c
  * @brief   Shared application state, timing validation, safe mode-transition
  *          orchestrators, and one-shot toast notifications (zero HAL calls).
  ******************************************************************************
  */

#include "global.h"
#include "scheduler.h"
#include "software_timer.h"
#include "button.h"
#include "traffic_light.h"
#include "dht20.h"
#include "lcd.h"
#include "fsm_automatic.h"
#include "fsm_manual.h"
#include "fsm_tuning.h"
#include <stdio.h>
#include <string.h>

SystemState g_status        = AUTO_INIT;

uint8_t     g_time_red      = DEFAULT_TIME_RED;
uint8_t     g_time_green    = DEFAULT_TIME_GREEN;
uint8_t     g_time_amber    = DEFAULT_TIME_AMBER;

uint8_t     g_tmp_red       = DEFAULT_TIME_RED;
uint8_t     g_tmp_green     = DEFAULT_TIME_GREEN;
uint8_t     g_tmp_amber     = DEFAULT_TIME_AMBER;

uint8_t     g_tune_blink_on = 0U;
uint8_t     g_auto_lcd_page = 0U;

uint8_t     g_toast_active  = 0U;
char        g_toast_msg[17] = "                ";

static uint32_t s_toast_task_id = SCH_INVALID_TASK_ID;

static void global_toast_oneshot_cb(void)
{
    s_toast_task_id = SCH_INVALID_TASK_ID;
    g_toast_active  = 0U;
}

void global_init(void)
{
    g_status        = AUTO_INIT;
    g_time_red      = DEFAULT_TIME_RED;
    g_time_green    = DEFAULT_TIME_GREEN;
    g_time_amber    = DEFAULT_TIME_AMBER;
    g_tmp_red       = DEFAULT_TIME_RED;
    g_tmp_green     = DEFAULT_TIME_GREEN;
    g_tmp_amber     = DEFAULT_TIME_AMBER;
    g_tune_blink_on = 0U;
    g_auto_lcd_page = 0U;
    g_toast_active  = 0U;
    s_toast_task_id = SCH_INVALID_TASK_ID;
    memset(g_toast_msg, ' ', 16U);
    g_toast_msg[16] = '\0';
}

uint8_t global_validate_timings(uint8_t red_s, uint8_t green_s, uint8_t amber_s)
{
    if (red_s < MIN_TIME_RED || red_s > MAX_TIME_RED ||
        green_s < MIN_TIME_GREEN || green_s > MAX_TIME_GREEN ||
        amber_s < MIN_TIME_AMBER || amber_s > MAX_TIME_AMBER) {
        return TIMING_ERR_OUT_OF_RANGE;
    }

    if ((uint16_t)red_s != (uint16_t)green_s + (uint16_t)amber_s) {
        return TIMING_ERR_SUM_MISMATCH;
    }

    return TIMING_VALID;
}

void global_show_toast(const char *msg, uint32_t duration_ticks)
{
    if (msg == NULL) {
        return;
    }

    /* Cancel any previous pending toast one-shot task to prevent leaks */
    if (s_toast_task_id != SCH_INVALID_TASK_ID) {
        (void)SCH_Delete_Task(s_toast_task_id);
        s_toast_task_id = SCH_INVALID_TASK_ID;
    }

    uint8_t i = 0U;
    while (i < 16U && msg[i] != '\0') {
        g_toast_msg[i] = msg[i];
        i++;
    }
    while (i < 16U) {
        g_toast_msg[i] = ' ';
        i++;
    }
    g_toast_msg[16] = '\0';
    g_toast_active  = 1U;

    /* Schedule one-shot task (PERIOD = 0) to clear toast automatically */
    s_toast_task_id = SCH_Add_Task(global_toast_oneshot_cb, duration_ticks, 0U);
}

void global_clear_toast(void)
{
    if (s_toast_task_id != SCH_INVALID_TASK_ID) {
        (void)SCH_Delete_Task(s_toast_task_id);
        s_toast_task_id = SCH_INVALID_TASK_ID;
    }
    g_toast_active = 0U;
}

void global_format_dht_line(char out[17])
{
    const Dht20Data *d = dht20_get_data();
    if (d == NULL || d->valid == 0U) {
        memcpy(out, "DHT20: READING..", 17U);
        return;
    }

    int32_t t = (int32_t)d->temp_x10;
    uint8_t neg = 0U;
    if (t < 0) {
        neg = 1U;
        t = -t;
    }
    if (t > 999) {
        t = 999;
    }
    uint32_t h = (uint32_t)d->humi_x10;
    if (h > 1000U) {
        h = 1000U;
    }

    char tmp[32];
    unsigned t_int = (unsigned)(t / 10);
    unsigned t_dec = (unsigned)(t % 10);
    unsigned h_int = (unsigned)(h / 10U);
    unsigned h_dec = (unsigned)(h % 10U);

    if (neg != 0U) {
        snprintf(tmp, sizeof(tmp), "T-%02u.%1uC H:%02u.%1u%%",
                 t_int, t_dec, h_int, h_dec);
    } else {
        snprintf(tmp, sizeof(tmp), "T:%02u.%1uC H:%02u.%1u%%",
                 t_int, t_dec, h_int, h_dec);
    }
    strncpy(out, tmp, 16U);
    out[16] = '\0';
}

void global_enter_automatic(const char *toast_msg)
{
    software_timer_clear(TIMER_TRAFFIC);
    software_timer_clear(TIMER_BLINK);
    software_timer_clear(TIMER_MAN_CLEARANCE);
    button_clear_all_flags();

    /* Safe neutral handoff: ALL RED before starting fresh Auto cycle */
    traffic_all_red();
    g_auto_lcd_page = 0U;
    g_status        = AUTO_INIT;

    if (toast_msg != NULL) {
        global_show_toast(toast_msg, TOAST_DURATION_TICKS);
    }
}

void global_enter_manual(SystemState target_man_state, const char *toast_msg)
{
    software_timer_clear(TIMER_TRAFFIC);
    software_timer_clear(TIMER_BLINK);
    software_timer_clear(TIMER_MAN_CLEARANCE);
    button_clear_all_flags();

    g_status = target_man_state;

    /* Immediately enforce physical lamps for the entered safe manual state */
    switch (target_man_state) {
        case MAN_RED1_GREEN2:
            traffic_set_pair(TL_RED, TL_GREEN);
            break;
        case MAN_RED1_AMBER2:
            traffic_set_pair(TL_RED, TL_AMBER);
            break;
        case MAN_GREEN1_RED2:
            traffic_set_pair(TL_GREEN, TL_RED);
            break;
        case MAN_AMBER1_RED2:
            traffic_set_pair(TL_AMBER, TL_RED);
            break;
        case MAN_ALL_RED:
        case MAN_INIT:
        default:
            g_status = MAN_ALL_RED;
            traffic_all_red();
            break;
    }

    if (toast_msg != NULL) {
        global_show_toast(toast_msg, TOAST_DURATION_TICKS);
    }
}

void global_enter_tuning(void)
{
    software_timer_clear(TIMER_TRAFFIC);
    software_timer_clear(TIMER_MAN_CLEARANCE);
    button_clear_all_flags();
    global_clear_toast();

    /* Copy active validated config into staging buffers */
    g_tmp_red       = g_time_red;
    g_tmp_green     = g_time_green;
    g_tmp_amber     = g_time_amber;

    /* Immediately exit any GREEN state into 2 Hz Maintenance Amber warning */
    g_tune_blink_on = 1U;
    traffic_set_maintenance_amber(1U);
    software_timer_set(TIMER_BLINK, TUNE_BLINK_PERIOD_MS);

    g_status = TUNE_RED;
}

void fsm_system_run(void)
{
    if (g_status < MAN_INIT) {
        fsm_automatic_run();
    } else if (g_status < TUNE_INIT) {
        fsm_manual_run();
    } else {
        fsm_tuning_run();
    }
}

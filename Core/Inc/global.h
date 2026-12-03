/**
  ******************************************************************************
  * @file    global.h
  * @brief   Shared application states, timing configuration, validation rules,
  *          and LCD presentation helpers (zero HAL dependencies).
  ******************************************************************************
  */

#ifndef INC_GLOBAL_H_
#define INC_GLOBAL_H_

#include <stdint.h>

/* Default durations in seconds (strictly satisfies RED = GREEN + AMBER) */
#define DEFAULT_TIME_RED        5U
#define DEFAULT_TIME_GREEN      3U
#define DEFAULT_TIME_AMBER      2U

/* Timing parameter bounds (seconds) */
#define MIN_TIME_RED            2U
#define MAX_TIME_RED            99U
#define MIN_TIME_GREEN          1U
#define MAX_TIME_GREEN          98U
#define MIN_TIME_AMBER          1U
#define MAX_TIME_AMBER          98U

/* Blink & Toast durations */
#define TUNE_BLINK_PERIOD_MS    500U   /* 2 Hz maintenance amber blink        */
#define TOAST_DURATION_TICKS    150U   /* 1.5 s one-shot LCD notification     */

/* Timing validation status codes */
#define TIMING_VALID            0U
#define TIMING_ERR_OUT_OF_RANGE 1U
#define TIMING_ERR_SUM_MISMATCH 2U

typedef enum {
    /* Automatic Mode */
    AUTO_INIT = 0,
    AUTO_RED1_GREEN2,
    AUTO_RED1_AMBER2,
    AUTO_GREEN1_RED2,
    AUTO_AMBER1_RED2,

    /* Manual Mode */
    MAN_INIT = 10,
    MAN_RED1_GREEN2,
    MAN_RED1_AMBER2,
    MAN_GREEN1_RED2,
    MAN_AMBER1_RED2,
    MAN_ALL_RED,
    MAN_SWAP_TO_G1_AMBER2,
    MAN_SWAP_TO_G2_AMBER1,

    /* Tuning Mode */
    TUNE_INIT = 20,
    TUNE_RED,
    TUNE_GREEN,
    TUNE_AMBER
} SystemState;

/* Shared application state variables */
extern SystemState g_status;

/* Active validated timing parameters (seconds) */
extern uint8_t     g_time_red;
extern uint8_t     g_time_green;
extern uint8_t     g_time_amber;

/* Staging timing parameters edited in Tuning mode (seconds) */
extern uint8_t     g_tmp_red;
extern uint8_t     g_tmp_green;
extern uint8_t     g_tmp_amber;

/* Tuning blink toggle state & Automatic LCD page */
extern uint8_t     g_tune_blink_on;
extern uint8_t     g_auto_lcd_page;

/* LCD transient toast notification state (cleared by one-shot scheduler task) */
extern uint8_t     g_toast_active;
extern char        g_toast_msg[17];

void    global_init(void);
uint8_t global_validate_timings(uint8_t red_s, uint8_t green_s, uint8_t amber_s);
void    global_show_toast(const char *msg, uint32_t duration_ticks);
void    global_clear_toast(void);
void    global_format_dht_line(char out[17]);

/* Safe mode transition entry helpers */
void    global_enter_automatic(const char *toast_msg);
void    global_enter_manual(SystemState target_man_state, const char *toast_msg);
void    global_enter_tuning(void);

/* Unified FSM runner scheduled as a periodic task */
void    fsm_system_run(void);

#endif /* INC_GLOBAL_H_ */

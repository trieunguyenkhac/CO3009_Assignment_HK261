/**
  ******************************************************************************
  * @file    software_timer.h
  * @brief   Multi-channel software timer driven by a 10 ms scheduler task.
  ******************************************************************************
  */

#ifndef INC_SOFTWARE_TIMER_H_
#define INC_SOFTWARE_TIMER_H_

#include <stdint.h>

/* Must match scheduler tick interval (10 ms) */
#define SW_TIMER_TICK_MS        10U
#define SW_TIMER_COUNT          6U

/* Assigned logical timer channels */
#define TIMER_TRAFFIC           0U  /* Main phase countdown in Auto mode       */
#define TIMER_BLINK             1U  /* 2 Hz (500 ms) blink in Tuning mode      */
#define TIMER_MAN_CLEARANCE     2U  /* Safe Amber clearance on manual swap     */
#define TIMER_UI_REFRESH        3U  /* Auxiliary UI timing                     */
#define TIMER_AUX_1             4U  /* Reserved / extensible                   */
#define TIMER_AUX_2             5U  /* Reserved / extensible                   */

extern volatile uint8_t  timer_flag[SW_TIMER_COUNT];
extern volatile uint32_t timer_counter[SW_TIMER_COUNT];

void     software_timer_init(void);
void     software_timer_set(uint8_t index, uint32_t duration_ms);
void     software_timer_clear(uint8_t index);
uint8_t  software_timer_is_expired(uint8_t index);
uint8_t  software_timer_consume(uint8_t index);
uint32_t software_timer_get_remaining_ms(uint8_t index);
uint16_t software_timer_get_remaining_sec(uint8_t index);
void     software_timer_run(void);

#endif /* INC_SOFTWARE_TIMER_H_ */

/**
  ******************************************************************************
  * @file    button.h
  * @brief   Debounced push-button driver (5 channels: D7..D10 + USER PC13)
  *          with short-press, long-press (1 s), and auto-repeat (250 ms).
  ******************************************************************************
  */

#ifndef INC_BUTTON_H_
#define INC_BUTTON_H_

#include <stdint.h>

/* Logical button indices */
#define BTN_MODE                0U  /* D7  (PA8)  - Switch major mode / item   */
#define BTN_INC                 1U  /* D8  (PA9)  - Next state / Increment +1s */
#define BTN_DEC                 2U  /* D9  (PC7)  - Prev state / Decrement -1s */
#define BTN_CONFIRM             3U  /* D10 (PB6)  - Confirm / Safe swap / Reset*/
#define BTN_USER_IDX            4U  /* PC13       - Emergency All-Red / Default*/
#define BTN_COUNT               5U

/*
 * Active logic level when a button is physically pressed (Step 3.3).
 * CO3009 Grove pull-up buttons & Nucleo PC13 USER button are Active LOW (0).
 * If your button module is Active HIGH, swap these two values.
 */
#define BTN_ACTIVE_LOW          1U

/* Timing constants in 10 ms ticks (button_read called every 10 ms) */
#define BTN_LONG_PRESS_TICKS    100U /* 1000 ms hold triggers long-press       */
#define BTN_REPEAT_TICKS        25U  /* 250 ms auto-repeat interval while held */

void    button_init(void);
void    button_read(void);
uint8_t button_is_pressed(uint8_t idx);
uint8_t button_is_long_pressed(uint8_t idx);
uint8_t button_is_pressed_or_repeat(uint8_t idx);
uint8_t button_is_held(uint8_t idx);
void    button_clear_all_flags(void);

#endif /* INC_BUTTON_H_ */

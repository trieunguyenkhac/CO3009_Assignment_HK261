/**
  ******************************************************************************
  * @file    button.c
  * @brief   Hardware-encapsulated debounced button driver (3-sample filter).
  ******************************************************************************
  */

#include "button.h"
#include "main.h"

#if BTN_ACTIVE_LOW
#define BTN_PRESSED_LEVEL   GPIO_PIN_RESET
#define BTN_RELEASED_LEVEL  GPIO_PIN_SET
#else
#define BTN_PRESSED_LEVEL   GPIO_PIN_SET
#define BTN_RELEASED_LEVEL  GPIO_PIN_RESET
#endif

typedef struct {
    GPIO_TypeDef *port;
    uint16_t      pin;
} ButtonPinConfig;

typedef struct {
    GPIO_PinState reg0;
    GPIO_PinState reg1;
    GPIO_PinState reg2;
    GPIO_PinState stable;
    uint16_t      hold_ticks;
    uint8_t       long_triggered;
    uint8_t       pressed_flag;
    uint8_t       long_flag;
    uint8_t       repeat_flag;
} ButtonState;

static const ButtonPinConfig s_btn_pins[BTN_COUNT] = {
    { BTN_1_GPIO_Port,    BTN_1_Pin    }, /* BTN_MODE     (D7  / PA8)  */
    { BTN_2_GPIO_Port,    BTN_2_Pin    }, /* BTN_INC      (D8  / PA9)  */
    { BTN_3_GPIO_Port,    BTN_3_Pin    }, /* BTN_DEC      (D9  / PC7)  */
    { BTN_4_GPIO_Port,    BTN_4_Pin    }, /* BTN_CONFIRM  (D10 / PB6)  */
    { BTN_USER_GPIO_Port, BTN_USER_Pin }  /* BTN_USER_IDX (PC13)       */
};

static ButtonState s_btn[BTN_COUNT];

void button_init(void)
{
    for (uint8_t i = 0U; i < BTN_COUNT; i++) {
        s_btn[i].reg0           = BTN_RELEASED_LEVEL;
        s_btn[i].reg1           = BTN_RELEASED_LEVEL;
        s_btn[i].reg2           = BTN_RELEASED_LEVEL;
        s_btn[i].stable         = BTN_RELEASED_LEVEL;
        s_btn[i].hold_ticks     = 0U;
        s_btn[i].long_triggered = 0U;
        s_btn[i].pressed_flag   = 0U;
        s_btn[i].long_flag      = 0U;
        s_btn[i].repeat_flag    = 0U;
    }
}

void button_read(void)
{
    for (uint8_t i = 0U; i < BTN_COUNT; i++) {
        ButtonState *b = &s_btn[i];

        /* 3-sample shift register debounce (3 x 10 ms = 30 ms) */
        b->reg2 = b->reg1;
        b->reg1 = b->reg0;
        b->reg0 = HAL_GPIO_ReadPin(s_btn_pins[i].port, s_btn_pins[i].pin);

        if (b->reg0 == b->reg1 && b->reg1 == b->reg2) {
            if (b->reg2 != b->stable) {
                /* Stable edge transition */
                b->stable         = b->reg2;
                b->hold_ticks     = 0U;
                b->long_triggered = 0U;

                if (b->stable == BTN_PRESSED_LEVEL) {
                    b->pressed_flag = 1U;
                    b->repeat_flag  = 1U;
                }
            } else if (b->stable == BTN_PRESSED_LEVEL) {
                /* Button continuously held */
                b->hold_ticks++;
                if (b->long_triggered == 0U) {
                    if (b->hold_ticks >= BTN_LONG_PRESS_TICKS) {
                        b->long_triggered = 1U;
                        b->long_flag      = 1U;
                        b->repeat_flag    = 1U;
                        b->hold_ticks     = 0U;
                    }
                } else {
                    if (b->hold_ticks >= BTN_REPEAT_TICKS) {
                        b->repeat_flag = 1U;
                        b->hold_ticks  = 0U;
                    }
                }
            }
        }
    }
}

uint8_t button_is_pressed(uint8_t idx)
{
    if (idx >= BTN_COUNT) {
        return 0U;
    }
    if (s_btn[idx].pressed_flag != 0U) {
        s_btn[idx].pressed_flag = 0U;
        return 1U;
    }
    return 0U;
}

uint8_t button_is_long_pressed(uint8_t idx)
{
    if (idx >= BTN_COUNT) {
        return 0U;
    }
    if (s_btn[idx].long_flag != 0U) {
        s_btn[idx].long_flag = 0U;
        return 1U;
    }
    return 0U;
}

uint8_t button_is_pressed_or_repeat(uint8_t idx)
{
    if (idx >= BTN_COUNT) {
        return 0U;
    }
    if (s_btn[idx].repeat_flag != 0U) {
        s_btn[idx].repeat_flag  = 0U;
        s_btn[idx].pressed_flag = 0U;
        return 1U;
    }
    return 0U;
}

uint8_t button_is_held(uint8_t idx)
{
    if (idx >= BTN_COUNT) {
        return 0U;
    }
    return (s_btn[idx].stable == BTN_PRESSED_LEVEL) ? 1U : 0U;
}

void button_clear_all_flags(void)
{
    for (uint8_t i = 0U; i < BTN_COUNT; i++) {
        s_btn[i].pressed_flag = 0U;
        s_btn[i].long_flag    = 0U;
        s_btn[i].repeat_flag  = 0U;
    }
}

/**
  ******************************************************************************
  * @file    software_timer.c
  * @brief   Multi-channel software timer implementation (no HAL dependencies).
  ******************************************************************************
  */

#include "software_timer.h"

volatile uint8_t  timer_flag[SW_TIMER_COUNT];
volatile uint32_t timer_counter[SW_TIMER_COUNT];

void software_timer_init(void)
{
    for (uint8_t i = 0U; i < SW_TIMER_COUNT; i++) {
        timer_counter[i] = 0U;
        timer_flag[i]    = 0U;
    }
}

void software_timer_set(uint8_t index, uint32_t duration_ms)
{
    if (index >= SW_TIMER_COUNT) {
        return;
    }
    if (duration_ms == 0U) {
        timer_counter[index] = 0U;
        timer_flag[index]    = 1U;
        return;
    }
    uint32_t ticks = (duration_ms + (SW_TIMER_TICK_MS - 1U)) / SW_TIMER_TICK_MS;
    timer_counter[index] = ticks;
    timer_flag[index]    = 0U;
}

void software_timer_clear(uint8_t index)
{
    if (index >= SW_TIMER_COUNT) {
        return;
    }
    timer_counter[index] = 0U;
    timer_flag[index]    = 0U;
}

uint8_t software_timer_is_expired(uint8_t index)
{
    if (index >= SW_TIMER_COUNT) {
        return 0U;
    }
    return timer_flag[index];
}

uint8_t software_timer_consume(uint8_t index)
{
    if (index >= SW_TIMER_COUNT) {
        return 0U;
    }
    if (timer_flag[index] != 0U) {
        timer_flag[index] = 0U;
        return 1U;
    }
    return 0U;
}

uint32_t software_timer_get_remaining_ms(uint8_t index)
{
    if (index >= SW_TIMER_COUNT) {
        return 0U;
    }
    return timer_counter[index] * SW_TIMER_TICK_MS;
}

uint16_t software_timer_get_remaining_sec(uint8_t index)
{
    uint32_t ms = software_timer_get_remaining_ms(index);
    if (ms == 0U) {
        return 0U;
    }
    return (uint16_t)((ms + 999U) / 1000U);
}

void software_timer_run(void)
{
    for (uint8_t i = 0U; i < SW_TIMER_COUNT; i++) {
        if (timer_counter[i] > 0U) {
            timer_counter[i]--;
            if (timer_counter[i] == 0U) {
                timer_flag[i] = 1U;
            }
        }
    }
}

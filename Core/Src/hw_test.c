/**
  ******************************************************************************
  * @file    hw_test.c
  * @brief   Hardware bring-up tests matching Step 3 of ThongBao_BTL_CO3009.docx.
  ******************************************************************************
  */

#include "hw_test.h"
#include "main.h"

volatile uint8_t g_i2c_found_addrs[8] = { 0 };
volatile uint8_t g_i2c_found_count    = 0U;

void hw_test_run_mode(uint8_t mode)
{
    if (mode == 1U) {
        /* Step 3.1: Blink onboard LED PA5 every 500 ms */
        while (1) {
            HAL_GPIO_TogglePin(LED_USER1_GPIO_Port, LED_USER1_Pin);
            HAL_Delay(500U);
        }
    } else if (mode == 2U) {
        /* Step 3.2: Cycle 4 bit combinations (00, 01, 10, 11) on TL1 & TL2 */
        while (1) {
            for (uint8_t i = 0U; i < 4U; i++) {
                GPIO_PinState a = ((i >> 1) & 1U) ? GPIO_PIN_SET : GPIO_PIN_RESET;
                GPIO_PinState b = (i & 1U)        ? GPIO_PIN_SET : GPIO_PIN_RESET;

                HAL_GPIO_WritePin(TL1_A_GPIO_Port, TL1_A_Pin, a);
                HAL_GPIO_WritePin(TL1_B_GPIO_Port, TL1_B_Pin, b);
                HAL_GPIO_WritePin(TL2_A_GPIO_Port, TL2_A_Pin, a);
                HAL_GPIO_WritePin(TL2_B_GPIO_Port, TL2_B_Pin, b);
                HAL_GPIO_TogglePin(LED_USER1_GPIO_Port, LED_USER1_Pin);
                HAL_Delay(2000U);
            }
        }
    } else if (mode == 3U) {
        /* Step 3.3: Test active logic levels of BTN_1..4 (D7..D10) & BTN_USER */
        while (1) {
            uint8_t any_low = 0U;
            if (HAL_GPIO_ReadPin(BTN_1_GPIO_Port, BTN_1_Pin)       == GPIO_PIN_RESET) any_low = 1U;
            if (HAL_GPIO_ReadPin(BTN_2_GPIO_Port, BTN_2_Pin)       == GPIO_PIN_RESET) any_low = 1U;
            if (HAL_GPIO_ReadPin(BTN_3_GPIO_Port, BTN_3_Pin)       == GPIO_PIN_RESET) any_low = 1U;
            if (HAL_GPIO_ReadPin(BTN_4_GPIO_Port, BTN_4_Pin)       == GPIO_PIN_RESET) any_low = 1U;
            if (HAL_GPIO_ReadPin(BTN_USER_GPIO_Port, BTN_USER_Pin) == GPIO_PIN_RESET) any_low = 1U;

            HAL_GPIO_WritePin(LED_USER1_GPIO_Port, LED_USER1_Pin,
                              any_low ? GPIO_PIN_SET : GPIO_PIN_RESET);
            HAL_Delay(20U);
        }
    } else if (mode == 4U) {
        /* Step 3.4: Scan I2C1 bus 0x01..0x7F; inspect g_i2c_found_addrs[] */
        g_i2c_found_count = 0U;
        for (uint8_t addr = 1U; addr < 128U; addr++) {
            if (HAL_I2C_IsDeviceReady(&hi2c1, (uint16_t)(addr << 1), 1U, 10U) == HAL_OK) {
                if (g_i2c_found_count < 8U) {
                    g_i2c_found_addrs[g_i2c_found_count++] = addr;
                }
            }
        }
        /* Blink LED_USER2 as many times as devices found, then pause */
        while (1) {
            for (uint8_t i = 0U; i < g_i2c_found_count; i++) {
                HAL_GPIO_WritePin(LED_USER2_GPIO_Port, LED_USER2_Pin, GPIO_PIN_SET);
                HAL_Delay(250U);
                HAL_GPIO_WritePin(LED_USER2_GPIO_Port, LED_USER2_Pin, GPIO_PIN_RESET);
                HAL_Delay(250U);
            }
            HAL_Delay(1500U);
        }
    }
}

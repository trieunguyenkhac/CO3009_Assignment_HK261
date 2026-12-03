/**
  ******************************************************************************
  * @file    main.h
  * @brief   Header for main.c — XNUCLEO-F103RB (STM32F103RB) pin definitions.
  ******************************************************************************
  */

#ifndef __MAIN_H
#define __MAIN_H

#ifdef __cplusplus
extern "C" {
#endif

#ifndef UNIT_TEST
#include "stm32f1xx_hal.h"
#else
#include "mock_hal.h"
#endif

/* ============================================================================
 * Hardware Test Mode Selector (Step 3 of ThongBao_BTL_CO3009.docx)
 *   0 = Normal Application (Scheduler + 3 FSMs + DHT20 + LCD)
 *   1 = Test 3.1: Toggle onboard LED PA5 every 500 ms
 *   2 = Test 3.2: Cycle 4 signal pairs (00,01,10,11) on Traffic Lights 1 & 2
 *   3 = Test 3.3: Read buttons D7..D10 + PC13 -> mirror pressed state to PA5/PC9
 *   4 = Test 3.4: Scan I2C1 bus (0x01..0x7F) -> store detected devices in array
 * ============================================================================ */
#ifndef HW_TEST_MODE
#define HW_TEST_MODE            0
#endif

/* ============================================================================
 * XNUCLEO-F103RB Arduino Header Pin Mapping (verified from schematic)
 *   D3  -> PB3  : Traffic Light 1 bit A (Output PP)
 *   D4  -> PB5  : Traffic Light 1 bit B (Output PP)
 *   D5  -> PB4  : Traffic Light 2 bit A (Output PP)
 *   D6  -> PB10 : Traffic Light 2 bit B (Output PP)
 *   D7  -> PA8  : Button 1 - MODE       (Input Pull-Up)
 *   D8  -> PA9  : Button 2 - NEXT / INC (Input Pull-Up)
 *   D9  -> PC7  : Button 3 - PREV / DEC (Input Pull-Up)
 *   D10 -> PB6  : Button 4 - CONFIRM    (Input Pull-Up)
 *   D14 -> PB9  : I2C1_SDA (Remapped, GROVE red I2C slots)
 *   D15 -> PB8  : I2C1_SCL (Remapped, GROVE red I2C slots)
 *   Onboard     : PA5 (LED_USER1), PC9 (LED_USER2), PC13 (BTN_USER)
 * ============================================================================ */

/* Traffic Light 1 (D3 - D4) */
#define TL1_A_Pin               GPIO_PIN_3
#define TL1_A_GPIO_Port         GPIOB
#define TL1_B_Pin               GPIO_PIN_5
#define TL1_B_GPIO_Port         GPIOB

/* Traffic Light 2 (D5 - D6) */
#define TL2_A_Pin               GPIO_PIN_4
#define TL2_A_GPIO_Port         GPIOB
#define TL2_B_Pin               GPIO_PIN_10
#define TL2_B_GPIO_Port         GPIOB

/* External Push Buttons (D7 - D10) */
#define BTN_1_Pin               GPIO_PIN_8
#define BTN_1_GPIO_Port         GPIOA
#define BTN_2_Pin               GPIO_PIN_9
#define BTN_2_GPIO_Port         GPIOA
#define BTN_3_Pin               GPIO_PIN_7
#define BTN_3_GPIO_Port         GPIOC
#define BTN_4_Pin               GPIO_PIN_6
#define BTN_4_GPIO_Port         GPIOB

/* Onboard LEDs & User Button */
#define LED_USER1_Pin           GPIO_PIN_5
#define LED_USER1_GPIO_Port     GPIOA
#define LED_USER2_Pin           GPIO_PIN_9
#define LED_USER2_GPIO_Port     GPIOC
#define BTN_USER_Pin            GPIO_PIN_13
#define BTN_USER_GPIO_Port      GPIOC

/* Peripheral handles */
extern I2C_HandleTypeDef hi2c1;
extern TIM_HandleTypeDef htim2;

void Error_Handler(void);

#ifdef __cplusplus
}
#endif

#endif /* __MAIN_H */

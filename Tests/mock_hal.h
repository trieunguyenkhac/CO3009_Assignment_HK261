/**
  ******************************************************************************
  * @file    mock_hal.h
  * @brief   Lightweight STM32 HAL mock for host-side unit & integration tests.
  ******************************************************************************
  */

#ifndef TESTS_MOCK_HAL_H_
#define TESTS_MOCK_HAL_H_

#include <stdint.h>
#include <stddef.h>

typedef enum {
    HAL_OK      = 0x00U,
    HAL_ERROR   = 0x01U,
    HAL_BUSY    = 0x02U,
    HAL_TIMEOUT = 0x03U
} HAL_StatusTypeDef;

typedef enum {
    GPIO_PIN_RESET = 0U,
    GPIO_PIN_SET   = 1U
} GPIO_PinState;

typedef struct {
    uint16_t idr;
    uint16_t odr;
} GPIO_TypeDef;

typedef struct {
    uint8_t dummy;
} I2C_HandleTypeDef;

typedef struct {
    uint8_t dummy;
} TIM_HandleTypeDef;

#define GPIO_PIN_0   ((uint16_t)0x0001U)
#define GPIO_PIN_1   ((uint16_t)0x0002U)
#define GPIO_PIN_2   ((uint16_t)0x0004U)
#define GPIO_PIN_3   ((uint16_t)0x0008U)
#define GPIO_PIN_4   ((uint16_t)0x0010U)
#define GPIO_PIN_5   ((uint16_t)0x0020U)
#define GPIO_PIN_6   ((uint16_t)0x0040U)
#define GPIO_PIN_7   ((uint16_t)0x0080U)
#define GPIO_PIN_8   ((uint16_t)0x0100U)
#define GPIO_PIN_9   ((uint16_t)0x0200U)
#define GPIO_PIN_10  ((uint16_t)0x0400U)
#define GPIO_PIN_11  ((uint16_t)0x0800U)
#define GPIO_PIN_12  ((uint16_t)0x1000U)
#define GPIO_PIN_13  ((uint16_t)0x2000U)
#define GPIO_PIN_14  ((uint16_t)0x4000U)
#define GPIO_PIN_15  ((uint16_t)0x8000U)

extern GPIO_TypeDef MOCK_GPIOA;
extern GPIO_TypeDef MOCK_GPIOB;
extern GPIO_TypeDef MOCK_GPIOC;

#define GPIOA (&MOCK_GPIOA)
#define GPIOB (&MOCK_GPIOB)
#define GPIOC (&MOCK_GPIOC)

/* Mock HAL API */
GPIO_PinState     HAL_GPIO_ReadPin(GPIO_TypeDef *GPIOx, uint16_t GPIO_Pin);
void              HAL_GPIO_WritePin(GPIO_TypeDef *GPIOx, uint16_t GPIO_Pin, GPIO_PinState PinState);
void              HAL_GPIO_TogglePin(GPIO_TypeDef *GPIOx, uint16_t GPIO_Pin);
void              HAL_Delay(uint32_t Delay);
HAL_StatusTypeDef HAL_I2C_IsDeviceReady(I2C_HandleTypeDef *hi2c, uint16_t DevAddress,
                                        uint32_t Trials, uint32_t Timeout);
HAL_StatusTypeDef HAL_I2C_Master_Transmit(I2C_HandleTypeDef *hi2c, uint16_t DevAddress,
                                          uint8_t *pData, uint16_t Size, uint32_t Timeout);
HAL_StatusTypeDef HAL_I2C_Master_Receive(I2C_HandleTypeDef *hi2c, uint16_t DevAddress,
                                         uint8_t *pData, uint16_t Size, uint32_t Timeout);

/* Test harness controls */
void     mock_hal_reset(void);
void     mock_set_button_raw(uint8_t btn_idx, uint8_t pressed);
void     mock_set_lcd_i2c_addr(uint8_t addr_7bit);
void     mock_set_dht20_frame(const uint8_t frame[7]);
uint32_t mock_get_i2c_tx_count(void);
uint16_t mock_get_i2c_tx_log_size(uint32_t idx);
uint8_t  mock_get_i2c_tx_log_byte(uint32_t idx, uint8_t byte_pos);
uint32_t mock_get_dual_green_glitches(void);
void     mock_reset_dual_green_glitches(void);
void     mock_get_tl_raw_bits(uint8_t road, uint8_t *a, uint8_t *b);

#endif /* TESTS_MOCK_HAL_H_ */

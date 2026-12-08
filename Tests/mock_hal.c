/**
  ******************************************************************************
  * @file    mock_hal.c
  * @brief   Simulated STM32F103RB GPIO & I2C1 peripherals for host unit tests.
  ******************************************************************************
  */

#include "mock_hal.h"
#include "main.h"
#include "traffic_light.h"
#include "dht20.h"
#include <string.h>

GPIO_TypeDef MOCK_GPIOA;
GPIO_TypeDef MOCK_GPIOB;
GPIO_TypeDef MOCK_GPIOC;

I2C_HandleTypeDef hi2c1;
TIM_HandleTypeDef htim2;

static uint8_t  s_mock_lcd_addr_7bit   = 0x21U;
static uint8_t  s_mock_dht20_frame[7]  = { 0x18, 0, 0, 0, 0, 0, 0 };
static uint32_t s_i2c_tx_count         = 0U;
static uint32_t s_dual_green_glitches  = 0U;

#define MOCK_I2C_LOG_CAP 64U
static uint16_t s_i2c_log_size[MOCK_I2C_LOG_CAP];
static uint8_t  s_i2c_log_data[MOCK_I2C_LOG_CAP][8];

static void check_physical_dual_green_invariant(void)
{
    uint8_t r1_a = (MOCK_GPIOB.odr & TL1_A_Pin) ? 1U : 0U;
    uint8_t r1_b = (MOCK_GPIOB.odr & TL1_B_Pin) ? 1U : 0U;
    uint8_t r2_a = (MOCK_GPIOB.odr & TL2_A_Pin) ? 1U : 0U;
    uint8_t r2_b = (MOCK_GPIOB.odr & TL2_B_Pin) ? 1U : 0U;

    uint8_t r1_is_green = (r1_a == TL_CODE_GREEN_A && r1_b == TL_CODE_GREEN_B);
    uint8_t r2_is_green = (r2_a == TL_CODE_GREEN_A && r2_b == TL_CODE_GREEN_B);

    if (r1_is_green && r2_is_green) {
        s_dual_green_glitches++;
    }
}

void mock_hal_reset(void)
{
    memset(&MOCK_GPIOA, 0, sizeof(MOCK_GPIOA));
    memset(&MOCK_GPIOB, 0, sizeof(MOCK_GPIOB));
    memset(&MOCK_GPIOC, 0, sizeof(MOCK_GPIOC));

    /* All pull-up buttons default HIGH (released) */
    MOCK_GPIOA.idr = (uint16_t)(BTN_1_Pin | BTN_2_Pin);
    MOCK_GPIOB.idr = (uint16_t)(BTN_4_Pin);
    MOCK_GPIOC.idr = (uint16_t)(BTN_3_Pin | BTN_USER_Pin);

    s_mock_lcd_addr_7bit  = 0x21U;
    s_i2c_tx_count        = 0U;
    s_dual_green_glitches = 0U;
    memset(s_i2c_log_size, 0, sizeof(s_i2c_log_size));
    memset(s_i2c_log_data, 0, sizeof(s_i2c_log_data));
    memset(s_mock_dht20_frame, 0, sizeof(s_mock_dht20_frame));
    s_mock_dht20_frame[0] = 0x18U;
}

void mock_set_button_raw(uint8_t btn_idx, uint8_t pressed)
{
    GPIO_TypeDef *port = NULL;
    uint16_t      pin  = 0U;

    switch (btn_idx) {
        case 0U: port = BTN_1_GPIO_Port;    pin = BTN_1_Pin;    break;
        case 1U: port = BTN_2_GPIO_Port;    pin = BTN_2_Pin;    break;
        case 2U: port = BTN_3_GPIO_Port;    pin = BTN_3_Pin;    break;
        case 3U: port = BTN_4_GPIO_Port;    pin = BTN_4_Pin;    break;
        case 4U: port = BTN_USER_GPIO_Port; pin = BTN_USER_Pin; break;
        default: return;
    }

    /* Active LOW pull-up buttons */
    if (pressed != 0U) {
        port->idr &= (uint16_t)(~pin);
    } else {
        port->idr |= pin;
    }
}

void mock_set_lcd_i2c_addr(uint8_t addr_7bit)
{
    s_mock_lcd_addr_7bit = addr_7bit;
}

void mock_set_dht20_frame(const uint8_t frame[7])
{
    memcpy(s_mock_dht20_frame, frame, 7U);
}

uint32_t mock_get_i2c_tx_count(void)
{
    return s_i2c_tx_count;
}

uint16_t mock_get_i2c_tx_log_size(uint32_t idx)
{
    return (idx < MOCK_I2C_LOG_CAP) ? s_i2c_log_size[idx] : 0U;
}

uint8_t mock_get_i2c_tx_log_byte(uint32_t idx, uint8_t byte_pos)
{
    return (idx < MOCK_I2C_LOG_CAP && byte_pos < 8U) ? s_i2c_log_data[idx][byte_pos] : 0U;
}

uint32_t mock_get_dual_green_glitches(void)
{
    return s_dual_green_glitches;
}

void mock_reset_dual_green_glitches(void)
{
    s_dual_green_glitches = 0U;
}

void mock_get_tl_raw_bits(uint8_t road, uint8_t *a, uint8_t *b)
{
    if (road == TRAFFIC_ROAD_1) {
        *a = (MOCK_GPIOB.odr & TL1_A_Pin) ? 1U : 0U;
        *b = (MOCK_GPIOB.odr & TL1_B_Pin) ? 1U : 0U;
    } else {
        *a = (MOCK_GPIOB.odr & TL2_A_Pin) ? 1U : 0U;
        *b = (MOCK_GPIOB.odr & TL2_B_Pin) ? 1U : 0U;
    }
}

GPIO_PinState HAL_GPIO_ReadPin(GPIO_TypeDef *GPIOx, uint16_t GPIO_Pin)
{
    return ((GPIOx->idr & GPIO_Pin) != 0U) ? GPIO_PIN_SET : GPIO_PIN_RESET;
}

void HAL_GPIO_WritePin(GPIO_TypeDef *GPIOx, uint16_t GPIO_Pin, GPIO_PinState PinState)
{
    if (PinState == GPIO_PIN_SET) {
        GPIOx->odr |= GPIO_Pin;
    } else {
        GPIOx->odr &= (uint16_t)(~GPIO_Pin);
    }
    if (GPIOx == GPIOB) {
        check_physical_dual_green_invariant();
    }
}

void HAL_GPIO_TogglePin(GPIO_TypeDef *GPIOx, uint16_t GPIO_Pin)
{
    GPIOx->odr ^= GPIO_Pin;
}

void HAL_Delay(uint32_t Delay)
{
    (void)Delay;
}

HAL_StatusTypeDef HAL_I2C_IsDeviceReady(I2C_HandleTypeDef *hi2c, uint16_t DevAddress,
                                        uint32_t Trials, uint32_t Timeout)
{
    (void)hi2c; (void)Trials; (void)Timeout;
    uint8_t addr7 = (uint8_t)(DevAddress >> 1);
    if (addr7 == DHT20_I2C_ADDR_7BIT || (s_mock_lcd_addr_7bit != 0U && addr7 == s_mock_lcd_addr_7bit)) {
        return HAL_OK;
    }
    return HAL_ERROR;
}

HAL_StatusTypeDef HAL_I2C_Master_Transmit(I2C_HandleTypeDef *hi2c, uint16_t DevAddress,
                                          uint8_t *pData, uint16_t Size, uint32_t Timeout)
{
    (void)hi2c; (void)Timeout;
    uint8_t addr7 = (uint8_t)(DevAddress >> 1);
    if (addr7 == DHT20_I2C_ADDR_7BIT || (s_mock_lcd_addr_7bit != 0U && addr7 == s_mock_lcd_addr_7bit)) {
        if (s_i2c_tx_count < MOCK_I2C_LOG_CAP && pData != NULL) {
            s_i2c_log_size[s_i2c_tx_count] = Size;
            uint16_t copy_len = (Size < 8U) ? Size : 8U;
            memcpy(s_i2c_log_data[s_i2c_tx_count], pData, copy_len);
        }
        s_i2c_tx_count++;
        return HAL_OK;
    }
    return HAL_ERROR;
}

HAL_StatusTypeDef HAL_I2C_Master_Receive(I2C_HandleTypeDef *hi2c, uint16_t DevAddress,
                                         uint8_t *pData, uint16_t Size, uint32_t Timeout)
{
    (void)hi2c; (void)Timeout;
    uint8_t addr7 = (uint8_t)(DevAddress >> 1);
    if (addr7 == DHT20_I2C_ADDR_7BIT) {
        if (Size == 1U) {
            pData[0] = 0x18U;
            return HAL_OK;
        }
        if (Size == 7U) {
            memcpy(pData, s_mock_dht20_frame, 7U);
            return HAL_OK;
        }
    }
    return HAL_ERROR;
}

/**
  ******************************************************************************
  * @file    stm32f1xx_hal_msp.c
  * @brief   MCU Support Package (MSP) initialization for XNUCLEO-F103RB.
  *          Configures Serial Wire Debug (releases PB3/PB4 from JTAG),
  *          I2C1 pin remapping to PB8 (SCL) / PB9 (SDA), and TIM2 NVIC.
  ******************************************************************************
  */

#include "main.h"

void HAL_MspInit(void)
{
    __HAL_RCC_AFIO_CLK_ENABLE();
    __HAL_RCC_PWR_CLK_ENABLE();

    /*
     * CRITICAL for XNUCLEO-F103RB (STM32F103RB):
     * Keep Serial Wire Debug (PA13/PA14) enabled and disable JTAG so that
     * PB3 (D3 -> TL1_A) and PB4 (D5 -> TL2_A) operate as normal GPIOs
     * while SWD flashing/debugging always remains accessible.
     */
    __HAL_AFIO_REMAP_SWJ_NOJTAG();
}

void HAL_I2C_MspInit(I2C_HandleTypeDef *hi2c)
{
    GPIO_InitTypeDef GPIO_InitStruct = {0};

    if (hi2c->Instance == I2C1)
    {
        __HAL_RCC_AFIO_CLK_ENABLE();
        __HAL_RCC_GPIOB_CLK_ENABLE();

        /*
         * XNUCLEO-F103RB Arduino header D15/D14 (red GROVE I2C connectors):
         * PB8 -> I2C1_SCL
         * PB9 -> I2C1_SDA
         * Remapping I2C1 to PB8/PB9 also avoids conflicting with PB6 (D10 -> BTN_4).
         */
        GPIO_InitStruct.Pin   = GPIO_PIN_8 | GPIO_PIN_9;
        GPIO_InitStruct.Mode  = GPIO_MODE_AF_OD;
        GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_HIGH;
        HAL_GPIO_Init(GPIOB, &GPIO_InitStruct);

        __HAL_AFIO_REMAP_I2C1_ENABLE();

        /* Peripheral clock enable */
        __HAL_RCC_I2C1_CLK_ENABLE();
    }
}

void HAL_I2C_MspDeInit(I2C_HandleTypeDef *hi2c)
{
    if (hi2c->Instance == I2C1)
    {
        __HAL_RCC_I2C1_CLK_DISABLE();
        HAL_GPIO_DeInit(GPIOB, GPIO_PIN_8 | GPIO_PIN_9);
    }
}

void HAL_TIM_Base_MspInit(TIM_HandleTypeDef *htim_base)
{
    if (htim_base->Instance == TIM2)
    {
        /* Peripheral clock enable */
        __HAL_RCC_TIM2_CLK_ENABLE();

        /* TIM2 interrupt Init */
        HAL_NVIC_SetPriority(TIM2_IRQn, 1, 0);
        HAL_NVIC_EnableIRQ(TIM2_IRQn);
    }
}

void HAL_TIM_Base_MspDeInit(TIM_HandleTypeDef *htim_base)
{
    if (htim_base->Instance == TIM2)
    {
        __HAL_RCC_TIM2_CLK_DISABLE();
        HAL_NVIC_DisableIRQ(TIM2_IRQn);
    }
}

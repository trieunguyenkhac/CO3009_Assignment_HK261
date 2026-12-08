/**
  ******************************************************************************
  * @file    main.c
  * @brief   CO3009 Two-Way Traffic Light System on XNUCLEO-F103RB (STM32F103RB).
  *          Architecture: HAL Init -> Drivers Init -> O(1) Scheduler -> 3 FSMs.
  *          Zero HAL_Delay() calls inside the main runtime loop.
  ******************************************************************************
  */

#include "main.h"
#include "scheduler.h"
#include "software_timer.h"
#include "button.h"
#include "traffic_light.h"
#include "dht20.h"
#include "lcd.h"
#include "global.h"
#include "hw_test.h"

/* Peripheral handles */
I2C_HandleTypeDef hi2c1;
TIM_HandleTypeDef htim2;

/* Private function prototypes */
void SystemClock_Config(void);
static void MX_GPIO_Init(void);
static void MX_I2C1_Init(void);
static void MX_TIM2_Init(void);

/* Periodic heartbeat task (toggles PA5 every 500 ms to prove live scheduler) */
static void task_heartbeat_led(void)
{
    board_led_toggle(1U);
}

/* One-shot boot banner clear task (runs once after 1.5 s, auto-deleted) */
static void task_boot_complete_oneshot(void)
{
    board_led_set(2U, 1U);
}

int main(void)
{
    /* Reset of all peripherals, Initializes the Flash interface and Systick */
    HAL_Init();

    /* Configure the system clock: HSI 8 MHz / 2 * PLL 16 = 64 MHz */
    SystemClock_Config();

    /* Initialize configured peripherals (GPIO, I2C1 remapped PB8/PB9, TIM2 10ms) */
    MX_GPIO_Init();
    MX_I2C1_Init();
    MX_TIM2_Init();

#if (HW_TEST_MODE != 0)
    /* Run Step 3 hardware diagnostic mode (1=LED, 2=Traffic, 3=Buttons, 4=I2C) */
    hw_test_run_mode((uint8_t)HW_TEST_MODE);
#endif

    /* Initialize application & driver modules */
    SCH_Init();
    software_timer_init();
    button_init();
    traffic_init();
    global_init();

    /* Allow LCD & I2C peripherals >=100 ms to stabilize after power-on */
    HAL_Delay(100U);
    lcd_init();
    dht20_init();

    /* Initial startup LCD banner (cleared by one-shot toast after 1.5 s) */
    global_show_toast("CO3009 READY!   ", TOAST_DURATION_TICKS);

    /*
     * Register cooperative tasks on the O(1) scheduler (1 tick = 10 ms):
     *   1. button_read           : Delay = 0 ms,    Period = 10 ms   (1 tick)
     *   2. software_timer_run    : Delay = 0 ms,    Period = 10 ms   (1 tick)
     *   3. fsm_system_run        : Delay = 10 ms,   Period = 20 ms   (2 ticks)
     *   4. lcd_update_task       : Delay = 50 ms,   Period = 100 ms  (10 ticks)
     *   5. dht20_trigger_task    : Delay = 500 ms,  Period = 2000 ms (200 ticks)
     *      (spawns one-shot dht20_read_oneshot_task with Delay=100ms, Period=0)
     *   6. task_heartbeat_led    : Delay = 0 ms,    Period = 500 ms  (50 ticks)
     *   7. task_boot_complete    : Delay = 1500 ms, Period = 0 ms    (one-shot)
     */
    (void)SCH_Add_Task(button_read,                0U,   1U);
    (void)SCH_Add_Task(software_timer_run,         0U,   1U);
    (void)SCH_Add_Task(fsm_system_run,             1U,   2U);
    (void)SCH_Add_Task(lcd_update_task,            5U,  10U);
    (void)SCH_Add_Task(dht20_trigger_task,        50U, 200U);
    (void)SCH_Add_Task(task_heartbeat_led,         0U,  50U);
    (void)SCH_Add_Task(task_boot_complete_oneshot, 150U, 0U);

    /* Start 10 ms hardware timer interrupt driving O(1) SCH_Update() */
    if (HAL_TIM_Base_Start_IT(&htim2) != HAL_OK) {
        Error_Handler();
    }

    /* Main cooperative super-loop: zero HAL_Delay() */
    while (1) {
        SCH_Dispatch_Tasks();
    }
}

/**
 * @brief TIM2 Period Elapsed Callback — fires every 10 ms.
 *        Calls strictly O(1) SCH_Update().
 */
void HAL_TIM_PeriodElapsedCallback(TIM_HandleTypeDef *htim)
{
    if (htim->Instance == TIM2) {
        SCH_Update();
    }
}

/**
 * @brief System Clock Configuration
 *        SYSCLK = 64 MHz (HSI 8 MHz / 2 * 16)
 *        HCLK   = 64 MHz, APB1 = 32 MHz (APB1 Timers = 64 MHz), APB2 = 64 MHz
 */
void SystemClock_Config(void)
{
    RCC_OscInitTypeDef RCC_OscInitStruct = {0};
    RCC_ClkInitTypeDef RCC_ClkInitStruct = {0};

    RCC_OscInitStruct.OscillatorType      = RCC_OSCILLATORTYPE_HSI;
    RCC_OscInitStruct.HSIState            = RCC_HSI_ON;
    RCC_OscInitStruct.HSICalibrationValue = RCC_HSICALIBRATION_DEFAULT;
    RCC_OscInitStruct.PLL.PLLState        = RCC_PLL_ON;
    RCC_OscInitStruct.PLL.PLLSource       = RCC_PLLSOURCE_HSI_DIV2;
    RCC_OscInitStruct.PLL.PLLMUL          = RCC_PLL_MUL16;
    if (HAL_RCC_OscConfig(&RCC_OscInitStruct) != HAL_OK) {
        Error_Handler();
    }

    RCC_ClkInitStruct.ClockType      = RCC_CLOCKTYPE_HCLK | RCC_CLOCKTYPE_SYSCLK
                                     | RCC_CLOCKTYPE_PCLK1 | RCC_CLOCKTYPE_PCLK2;
    RCC_ClkInitStruct.SYSCLKSource   = RCC_SYSCLKSOURCE_PLLCLK;
    RCC_ClkInitStruct.AHBCLKDivider  = RCC_SYSCLK_DIV1;
    RCC_ClkInitStruct.APB1CLKDivider = RCC_HCLK_DIV2;
    RCC_ClkInitStruct.APB2CLKDivider = RCC_HCLK_DIV1;
    if (HAL_RCC_ClockConfig(&RCC_ClkInitStruct, FLASH_LATENCY_2) != HAL_OK) {
        Error_Handler();
    }
}

/**
 * @brief I2C1 Initialization Function
 *        100 kHz Standard Mode, remapped to PB8 (SCL) / PB9 (SDA) in MSP.
 */
static void MX_I2C1_Init(void)
{
    hi2c1.Instance             = I2C1;
    hi2c1.Init.ClockSpeed      = 100000;
    hi2c1.Init.DutyCycle       = I2C_DUTYCYCLE_2;
    hi2c1.Init.OwnAddress1     = 0;
    hi2c1.Init.AddressingMode  = I2C_ADDRESSINGMODE_7BIT;
    hi2c1.Init.DualAddressMode = I2C_DUALADDRESS_DISABLE;
    hi2c1.Init.OwnAddress2     = 0;
    hi2c1.Init.GeneralCallMode = I2C_GENERALCALL_DISABLE;
    hi2c1.Init.NoStretchMode   = I2C_NOSTRETCH_DISABLE;
    if (HAL_I2C_Init(&hi2c1) != HAL_OK) {
        Error_Handler();
    }
}

/**
 * @brief TIM2 Initialization Function
 *        f_TIM2 = 64 MHz -> PSC = 6399, ARR = 99
 *        T = (6399 + 1) * (99 + 1) / 64,000,000 = 0.01 s = 10 ms tick.
 */
static void MX_TIM2_Init(void)
{
    TIM_ClockConfigTypeDef  sClockSourceConfig = {0};
    TIM_MasterConfigTypeDef sMasterConfig      = {0};

    htim2.Instance               = TIM2;
    htim2.Init.Prescaler         = 6399;
    htim2.Init.CounterMode       = TIM_COUNTERMODE_UP;
    htim2.Init.Period            = 99;
    htim2.Init.ClockDivision     = TIM_CLOCKDIVISION_DIV1;
    htim2.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_DISABLE;
    if (HAL_TIM_Base_Init(&htim2) != HAL_OK) {
        Error_Handler();
    }

    sClockSourceConfig.ClockSource = TIM_CLOCKSOURCE_INTERNAL;
    if (HAL_TIM_ConfigClockSource(&htim2, &sClockSourceConfig) != HAL_OK) {
        Error_Handler();
    }

    sMasterConfig.MasterOutputTrigger = TIM_TRGO_RESET;
    sMasterConfig.MasterSlaveMode     = TIM_MASTERSLAVEMODE_DISABLE;
    if (HAL_TIMEx_MasterConfigSynchronization(&htim2, &sMasterConfig) != HAL_OK) {
        Error_Handler();
    }
}

/**
 * @brief GPIO Initialization Function (XNUCLEO-F103RB Arduino D3..D10 + Onboard)
 */
static void MX_GPIO_Init(void)
{
    GPIO_InitTypeDef GPIO_InitStruct = {0};

    /* GPIO Ports Clock Enable */
    __HAL_RCC_GPIOA_CLK_ENABLE();
    __HAL_RCC_GPIOB_CLK_ENABLE();
    __HAL_RCC_GPIOC_CLK_ENABLE();

    /* Configure initial safe output levels */
    HAL_GPIO_WritePin(GPIOA, LED_USER1_Pin, GPIO_PIN_RESET);
    HAL_GPIO_WritePin(GPIOC, LED_USER2_Pin, GPIO_PIN_RESET);
    HAL_GPIO_WritePin(GPIOB, TL1_A_Pin | TL1_B_Pin | TL2_A_Pin | TL2_B_Pin, GPIO_PIN_RESET);

    /* PA5 (LED_USER1): Output Push-Pull */
    GPIO_InitStruct.Pin   = LED_USER1_Pin;
    GPIO_InitStruct.Mode  = GPIO_MODE_OUTPUT_PP;
    GPIO_InitStruct.Pull  = GPIO_NOPULL;
    GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);

    /* PC9 (LED_USER2): Output Push-Pull */
    GPIO_InitStruct.Pin   = LED_USER2_Pin;
    GPIO_InitStruct.Mode  = GPIO_MODE_OUTPUT_PP;
    GPIO_InitStruct.Pull  = GPIO_NOPULL;
    GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(GPIOC, &GPIO_InitStruct);

    /* PB3 (D3/TL1_A), PB5 (D4/TL1_B), PB4 (D5/TL2_A), PB10 (D6/TL2_B): Output PP */
    GPIO_InitStruct.Pin   = TL1_A_Pin | TL1_B_Pin | TL2_A_Pin | TL2_B_Pin;
    GPIO_InitStruct.Mode  = GPIO_MODE_OUTPUT_PP;
    GPIO_InitStruct.Pull  = GPIO_NOPULL;
    GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(GPIOB, &GPIO_InitStruct);

    /* PA8 (D7/BTN_1), PA9 (D8/BTN_2): Input Pull-Up */
    GPIO_InitStruct.Pin  = BTN_1_Pin | BTN_2_Pin;
    GPIO_InitStruct.Mode = GPIO_MODE_INPUT;
    GPIO_InitStruct.Pull = GPIO_PULLUP;
    HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);

    /* PC7 (D9/BTN_3), PC13 (BTN_USER): Input Pull-Up */
    GPIO_InitStruct.Pin  = BTN_3_Pin | BTN_USER_Pin;
    GPIO_InitStruct.Mode = GPIO_MODE_INPUT;
    GPIO_InitStruct.Pull = GPIO_PULLUP;
    HAL_GPIO_Init(GPIOC, &GPIO_InitStruct);

    /* PB6 (D10/BTN_4): Input Pull-Up */
    GPIO_InitStruct.Pin  = BTN_4_Pin;
    GPIO_InitStruct.Mode = GPIO_MODE_INPUT;
    GPIO_InitStruct.Pull = GPIO_PULLUP;
    HAL_GPIO_Init(GPIOB, &GPIO_InitStruct);
}

void Error_Handler(void)
{
    __disable_irq();
    while (1) {
    }
}

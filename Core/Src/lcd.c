/**
  ******************************************************************************
  * @file    lcd.c
  * @brief   I2C LCD1602 (PCF8574 backpack) driver — zero HAL_Delay in tasks,
  *          dirty-diff updates to prevent flicker and keep WCET < 10 ms.
  ******************************************************************************
  */

#include "lcd.h"
#include "dht20.h"
#include "main.h"
#include <string.h>

/* PCF8574 pin mapping: P7..P4 = D7..D4, P3 = BL, P2 = EN, P1 = RW, P0 = RS */
#define LCD_BIT_RS              0x01U
#define LCD_BIT_EN              0x04U
#define LCD_BIT_BACKLIGHT       0x08U

static uint8_t s_lcd_addr_7bit = LCD_DEFAULT_ADDR_7BIT;
static uint8_t s_lcd_ready     = 0U;
static char    s_pending[LCD_ROWS][LCD_COLS + 1U];
static char    s_displayed[LCD_ROWS][LCD_COLS + 1U];
static uint8_t s_dirty[LCD_ROWS] = { 0U, 0U };
static uint8_t s_next_row = 0U;

static void lcd_send_byte(uint8_t val, uint8_t rs_flag)
{
    uint8_t hi = (uint8_t)(val & 0xF0U);
    uint8_t lo = (uint8_t)((val << 4) & 0xF0U);
    uint8_t ctrl = (uint8_t)(LCD_BIT_BACKLIGHT | (rs_flag ? LCD_BIT_RS : 0x00U));

    uint8_t pkt[4];
    pkt[0] = (uint8_t)(hi | ctrl | LCD_BIT_EN);
    pkt[1] = (uint8_t)(hi | ctrl);
    pkt[2] = (uint8_t)(lo | ctrl | LCD_BIT_EN);
    pkt[3] = (uint8_t)(lo | ctrl);

    (void)HAL_I2C_Master_Transmit(&hi2c1,
                                  (uint16_t)(s_lcd_addr_7bit << 1),
                                  pkt,
                                  4U,
                                  LCD_I2C_TIMEOUT_MS);
}

static void lcd_send_cmd(uint8_t cmd)
{
    lcd_send_byte(cmd, 0U);
}

static void lcd_send_data(uint8_t data)
{
    lcd_send_byte(data, 1U);
}

static void lcd_set_cursor(uint8_t row, uint8_t col)
{
    uint8_t base = (row == 0U) ? 0x80U : 0xC0U;
    lcd_send_cmd((uint8_t)(base + (col & 0x0FU)));
}

static uint8_t lcd_detect_address(void)
{
    /* Probe most common CO3009 / PCF8574 backpack addresses first */
    static const uint8_t candidates[] = {
        0x27U, 0x21U, 0x3FU, 0x20U, 0x22U, 0x23U, 0x24U, 0x25U, 0x26U, 0x3EU
    };

    for (uint8_t i = 0U; i < (uint8_t)(sizeof(candidates) / sizeof(candidates[0])); i++) {
        uint8_t addr = candidates[i];
        if (HAL_I2C_IsDeviceReady(&hi2c1, (uint16_t)(addr << 1), 1U, 10U) == HAL_OK) {
            return addr;
        }
    }

    /* Fallback scan skipping DHT20 (0x38) */
    for (uint8_t addr = 0x08U; addr <= 0x77U; addr++) {
        if (addr == DHT20_I2C_ADDR_7BIT) {
            continue;
        }
        if (HAL_I2C_IsDeviceReady(&hi2c1, (uint16_t)(addr << 1), 1U, 10U) == HAL_OK) {
            return addr;
        }
    }

    return 0U;
}

void lcd_init(void)
{
    for (uint8_t r = 0U; r < LCD_ROWS; r++) {
        memset(s_pending[r], ' ', LCD_COLS);
        s_pending[r][LCD_COLS] = '\0';
        memset(s_displayed[r], '\0', LCD_COLS + 1U);
        s_dirty[r] = 1U;
    }
    s_next_row = 0U;

    uint8_t detected = lcd_detect_address();
    if (detected != 0U) {
        s_lcd_addr_7bit = detected;
        s_lcd_ready     = 1U;
    } else {
        s_lcd_addr_7bit = LCD_DEFAULT_ADDR_7BIT;
        s_lcd_ready     = 0U;
        return;
    }

    /* HD44780 4-bit initialization sequence (runs once before scheduler starts) */
    HAL_Delay(50U);
    lcd_send_cmd(0x30U);
    HAL_Delay(5U);
    lcd_send_cmd(0x30U);
    HAL_Delay(1U);
    lcd_send_cmd(0x30U);
    HAL_Delay(1U);
    lcd_send_cmd(0x20U);  /* Switch to 4-bit interface */
    HAL_Delay(1U);

    lcd_send_cmd(0x28U);  /* 4-bit, 2-line, 5x8 font   */
    lcd_send_cmd(0x08U);  /* Display off               */
    lcd_send_cmd(0x01U);  /* Clear display             */
    HAL_Delay(2U);
    lcd_send_cmd(0x06U);  /* Entry mode: increment     */
    lcd_send_cmd(0x0CU);  /* Display ON, cursor OFF    */
}

void lcd_clear(void)
{
    for (uint8_t r = 0U; r < LCD_ROWS; r++) {
        memset(s_pending[r], ' ', LCD_COLS);
        s_pending[r][LCD_COLS] = '\0';
        s_dirty[r] = 1U;
    }
}

void lcd_set_line(uint8_t row, const char *text)
{
    if (row >= LCD_ROWS || text == NULL) {
        return;
    }

    char formatted[LCD_COLS + 1U];
    uint8_t i = 0U;
    while (i < LCD_COLS && text[i] != '\0') {
        formatted[i] = text[i];
        i++;
    }
    while (i < LCD_COLS) {
        formatted[i] = ' ';
        i++;
    }
    formatted[LCD_COLS] = '\0';

    if (memcmp(s_pending[row], formatted, LCD_COLS) != 0) {
        memcpy(s_pending[row], formatted, LCD_COLS + 1U);
        s_dirty[row] = 1U;
    }
}

void lcd_force_redraw(void)
{
    for (uint8_t r = 0U; r < LCD_ROWS; r++) {
        memset(s_displayed[r], '\0', LCD_COLS);
        s_dirty[r] = 1U;
    }
}

void lcd_update_task(void)
{
    if (s_lcd_ready == 0U) {
        return;
    }

    /* Flush at most one dirty row per invocation to keep task WCET < 10 ms */
    for (uint8_t attempt = 0U; attempt < LCD_ROWS; attempt++) {
        uint8_t row = (uint8_t)((s_next_row + attempt) % LCD_ROWS);
        if (s_dirty[row] == 0U) {
            continue;
        }

        /* Find minimal changed span [first .. last] to reduce I2C bus load */
        uint8_t first = LCD_COLS;
        uint8_t last  = 0U;
        for (uint8_t c = 0U; c < LCD_COLS; c++) {
            if (s_pending[row][c] != s_displayed[row][c]) {
                if (first == LCD_COLS) {
                    first = c;
                }
                last = c;
            }
        }

        if (first < LCD_COLS) {
            lcd_set_cursor(row, first);
            for (uint8_t c = first; c <= last; c++) {
                lcd_send_data((uint8_t)s_pending[row][c]);
                s_displayed[row][c] = s_pending[row][c];
            }
        }

        s_dirty[row] = 0U;
        s_next_row   = (uint8_t)((row + 1U) % LCD_ROWS);
        break;
    }
}

uint8_t lcd_get_address(void)
{
    return s_lcd_addr_7bit;
}

uint8_t lcd_is_ready(void)
{
    return s_lcd_ready;
}

const char *lcd_get_line(uint8_t row)
{
    if (row >= LCD_ROWS) {
        return "";
    }
    return s_pending[row];
}

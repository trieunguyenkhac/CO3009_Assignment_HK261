/**
  ******************************************************************************
  * @file    lcd.c
  * @brief   I2C LCD1602 driver supporting BOTH:
  *            1. PCF8574/PCF8574A 4-bit backpack (0x21 OhStem, 0x27, 0x3F...)
  *               with datasheet-compliant single-nibble HD44780 4-bit init
  *            2. Native I2C AiP31068 / Grove LCD1602 (0x3E, + optional 0x62 RGB)
  *          Zero HAL_Delay in runtime tasks; dirty-diff refresh keeps WCET < 10 ms.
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

/* Known Grove / AiP31068 native I2C LCD and RGB backlight addresses */
#define LCD_AIP31068_ADDR_7BIT  0x3EU
#define LCD_RGB_BL_ADDR_7BIT    0x62U

static uint8_t s_lcd_addr_7bit = LCD_DEFAULT_ADDR_7BIT;
static uint8_t s_lcd_ctrl      = LCD_CTRL_NONE;
static uint8_t s_lcd_ready     = 0U;
static char    s_pending[LCD_ROWS][LCD_COLS + 1U];
static char    s_displayed[LCD_ROWS][LCD_COLS + 1U];
static uint8_t s_dirty[LCD_ROWS] = { 0U, 0U };
static uint8_t s_next_row = 0U;

/* Send a SINGLE 4-bit nibble (high 4 bits of nibble_hi) to PCF8574.
 * Required by HD44780U Fig. 24 during 8-bit -> 4-bit initialization so that
 * no spurious trailing 0x0 nibble shifts all subsequent commands by 4 bits. */
static void lcd_pcf8574_send_nibble(uint8_t nibble_hi, uint8_t rs_flag)
{
    uint8_t hi   = (uint8_t)(nibble_hi & 0xF0U);
    uint8_t ctrl = (uint8_t)(LCD_BIT_BACKLIGHT | (rs_flag ? LCD_BIT_RS : 0x00U));

    /* Setup RS/data before EN rising edge, latch on falling edge */
    uint8_t pkt[3];
    pkt[0] = (uint8_t)(hi | ctrl);
    pkt[1] = (uint8_t)(hi | ctrl | LCD_BIT_EN);
    pkt[2] = (uint8_t)(hi | ctrl);

    (void)HAL_I2C_Master_Transmit(&hi2c1, (uint16_t)(s_lcd_addr_7bit << 1),
                                  pkt,
                                  3U,
                                  LCD_I2C_TIMEOUT_MS);
}

/* Send a full 8-bit command or character over PCF8574 (2 nibbles) */
static void lcd_pcf8574_send_byte(uint8_t val, uint8_t rs_flag)
{
    uint8_t hi   = (uint8_t)(val & 0xF0U);
    uint8_t lo   = (uint8_t)((val << 4) & 0xF0U);
    uint8_t ctrl = (uint8_t)(LCD_BIT_BACKLIGHT | (rs_flag ? LCD_BIT_RS : 0x00U));

    uint8_t pkt[6];
    pkt[0] = (uint8_t)(hi | ctrl);
    pkt[1] = (uint8_t)(hi | ctrl | LCD_BIT_EN);
    pkt[2] = (uint8_t)(hi | ctrl);
    pkt[3] = (uint8_t)(lo | ctrl);
    pkt[4] = (uint8_t)(lo | ctrl | LCD_BIT_EN);
    pkt[5] = (uint8_t)(lo | ctrl);

    (void)HAL_I2C_Master_Transmit(&hi2c1, (uint16_t)(s_lcd_addr_7bit << 1),
                                  pkt,
                                  6U,
                                  LCD_I2C_TIMEOUT_MS);
}

/* Send command or character over native I2C AiP31068 / Grove LCD (0x3E) */
static void lcd_aip31068_send_byte(uint8_t val, uint8_t rs_flag)
{
    uint8_t pkt[2];
    pkt[0] = rs_flag ? 0x40U : 0x80U;
    pkt[1] = val;

    (void)HAL_I2C_Master_Transmit(&hi2c1, (uint16_t)(s_lcd_addr_7bit << 1),
                                  pkt,
                                  2U,
                                  LCD_I2C_TIMEOUT_MS);
}

static void lcd_send_cmd(uint8_t cmd)
{
    if (s_lcd_ctrl == LCD_CTRL_AIP31068) {
        lcd_aip31068_send_byte(cmd, 0U);
    } else {
        lcd_pcf8574_send_byte(cmd, 0U);
    }
}

static void lcd_send_data(uint8_t data)
{
    if (s_lcd_ctrl == LCD_CTRL_AIP31068) {
        lcd_aip31068_send_byte(data, 1U);
    } else {
        lcd_pcf8574_send_byte(data, 1U);
    }
}

static void lcd_set_cursor(uint8_t row, uint8_t col)
{
    uint8_t base = (row == 0U) ? 0x80U : 0xC0U;
    lcd_send_cmd((uint8_t)(base + (col & 0x0FU)));
}

static void lcd_grove_rgb_backlight_init(void)
{
    /* Optional PCA9633 RGB backlight on Grove LCD RGB (0x62) */
    if (HAL_I2C_IsDeviceReady(&hi2c1, (uint16_t)(LCD_RGB_BL_ADDR_7BIT << 1), 2U, 10U) != HAL_OK) {
        return;
    }
    static const uint8_t regs[6][2] = {
        { 0x00U, 0x00U }, /* MODE1: normal               */
        { 0x01U, 0x00U }, /* MODE2: normal               */
        { 0x08U, 0xAAU }, /* LEDOUT: PWM controlled      */
        { 0x02U, 0xFFU }, /* Blue  = 255                 */
        { 0x03U, 0xFFU }, /* Green = 255                 */
        { 0x04U, 0xFFU }  /* Red   = 255 (white screen)  */
    };
    for (uint8_t i = 0U; i < 6U; i++) {
        uint8_t tx[2] = { regs[i][0], regs[i][1] };
        (void)HAL_I2C_Master_Transmit(&hi2c1, (uint16_t)(LCD_RGB_BL_ADDR_7BIT << 1),
                                      tx, 2U, LCD_I2C_TIMEOUT_MS);
    }
}

static uint8_t lcd_detect_address(uint8_t *out_ctrl)
{
    /* Probe common PCF8574 / PCF8574A backpack addresses first (OhStem 0x21, std 0x27/0x3F) */
    static const uint8_t pcf_candidates[] = {
        0x21U, 0x27U, 0x3FU, 0x20U, 0x22U, 0x23U, 0x24U, 0x25U, 0x26U,
        0x38U /* skipped below */, 0x39U, 0x3AU, 0x3BU, 0x3CU, 0x3DU
    };

    for (uint8_t i = 0U; i < (uint8_t)(sizeof(pcf_candidates) / sizeof(pcf_candidates[0])); i++) {
        uint8_t addr = pcf_candidates[i];
        if (addr == DHT20_I2C_ADDR_7BIT) {
            continue;
        }
        if (HAL_I2C_IsDeviceReady(&hi2c1, (uint16_t)(addr << 1), 3U, 10U) == HAL_OK) {
            *out_ctrl = LCD_CTRL_PCF8574;
            return addr;
        }
    }

    /* Probe native I2C Grove / AiP31068 LCD1602 (0x3E) */
    if (HAL_I2C_IsDeviceReady(&hi2c1, (uint16_t)(LCD_AIP31068_ADDR_7BIT << 1), 3U, 10U) == HAL_OK) {
        *out_ctrl = LCD_CTRL_AIP31068;
        return LCD_AIP31068_ADDR_7BIT;
    }

    /* Fallback full bus scan skipping DHT20 (0x38) and RGB backlight (0x62) */
    for (uint8_t addr = 0x08U; addr <= 0x77U; addr++) {
        if (addr == DHT20_I2C_ADDR_7BIT || addr == LCD_RGB_BL_ADDR_7BIT) {
            continue;
        }
        if (HAL_I2C_IsDeviceReady(&hi2c1, (uint16_t)(addr << 1), 2U, 10U) == HAL_OK) {
            *out_ctrl = (addr == LCD_AIP31068_ADDR_7BIT) ? LCD_CTRL_AIP31068 : LCD_CTRL_PCF8574;
            return addr;
        }
    }

    *out_ctrl = LCD_CTRL_NONE;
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

    /* Wait for LCD controller power rails to stabilize BEFORE probing I2C */
    HAL_Delay(60U);

    uint8_t ctrl     = LCD_CTRL_NONE;
    uint8_t detected = lcd_detect_address(&ctrl);
    if (detected != 0U) {
        s_lcd_addr_7bit = detected;
        s_lcd_ctrl      = ctrl;
        s_lcd_ready     = 1U;
    } else {
        s_lcd_addr_7bit = LCD_DEFAULT_ADDR_7BIT;
        s_lcd_ctrl      = LCD_CTRL_NONE;
        s_lcd_ready     = 0U;
        return;
    }

    if (s_lcd_ctrl == LCD_CTRL_AIP31068) {
        /* Native I2C AiP31068 / Grove LCD1602 initialization */
        lcd_send_cmd(0x38U);  /* 8-bit, 2-line, 5x8 font */
        HAL_Delay(5U);
        lcd_send_cmd(0x38U);
        HAL_Delay(2U);
        lcd_send_cmd(0x0CU);  /* Display ON, cursor OFF  */
        HAL_Delay(2U);
        lcd_send_cmd(0x01U);  /* Clear display           */
        HAL_Delay(5U);
        lcd_send_cmd(0x06U);  /* Entry mode: increment   */
        HAL_Delay(2U);
        lcd_grove_rgb_backlight_init();
    } else {
        /* HD44780U Fig. 24: strict SINGLE-NIBBLE 8-bit -> 4-bit handshake */
        lcd_pcf8574_send_nibble(0x30U, 0U);
        HAL_Delay(5U);
        lcd_pcf8574_send_nibble(0x30U, 0U);
        HAL_Delay(2U);
        lcd_pcf8574_send_nibble(0x30U, 0U);
        HAL_Delay(2U);
        lcd_pcf8574_send_nibble(0x20U, 0U);  /* Enter 4-bit mode cleanly (1 nibble!) */
        HAL_Delay(2U);

        /* Now cleanly aligned in 4-bit mode: send 2-nibble configuration commands */
        lcd_send_cmd(0x28U);  /* 4-bit, 2-line, 5x8 font */
        HAL_Delay(2U);
        lcd_send_cmd(0x08U);  /* Display off             */
        HAL_Delay(2U);
        lcd_send_cmd(0x01U);  /* Clear display           */
        HAL_Delay(5U);
        lcd_send_cmd(0x06U);  /* Entry mode: increment   */
        HAL_Delay(2U);
        lcd_send_cmd(0x0CU);  /* Display ON, cursor OFF  */
        HAL_Delay(2U);
    }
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

uint8_t lcd_get_controller(void)
{
    return s_lcd_ctrl;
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

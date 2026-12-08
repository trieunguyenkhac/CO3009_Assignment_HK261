/**
  ******************************************************************************
  * @file    lcd.h
  * @brief   16x2 I2C LCD (PCF8574 + HD44780 4-bit) driver with automatic I2C
  *          address detection and flicker-free dirty-buffered runtime refresh.
  ******************************************************************************
  */

#ifndef INC_LCD_H_
#define INC_LCD_H_

#include <stdint.h>

#define LCD_ROWS                2U
#define LCD_COLS                16U

/* Default fallback 7-bit I2C address if auto-detect finds no backpack */
#define LCD_DEFAULT_ADDR_7BIT   0x27U
#define LCD_I2C_TIMEOUT_MS      20U

/* Detected LCD I2C controller type */
#define LCD_CTRL_NONE           0U
#define LCD_CTRL_PCF8574        1U  /* Standard PCF8574 backpack (0x21/0x27/0x3F) */
#define LCD_CTRL_AIP31068       2U  /* Native I2C Grove/AiP31068 LCD (0x3E)       */

void        lcd_init(void);
void        lcd_clear(void);
void        lcd_set_line(uint8_t row, const char *text);
void        lcd_force_redraw(void);
void        lcd_update_task(void);       /* Periodic scheduler task (100 ms) */
uint8_t     lcd_get_address(void);       /* Detected 7-bit I2C address       */
uint8_t     lcd_get_controller(void);    /* LCD_CTRL_* type                  */
uint8_t     lcd_is_ready(void);
const char *lcd_get_line(uint8_t row);   /* For debugging & unit tests       */

#endif /* INC_LCD_H_ */

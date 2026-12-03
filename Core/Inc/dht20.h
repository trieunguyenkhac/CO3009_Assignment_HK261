/**
  ******************************************************************************
  * @file    dht20.h
  * @brief   Non-blocking I2C driver for Aosong DHT20 Temperature & Humidity
  *          sensor (7-bit address 0x38). Uses a scheduler one-shot task for the
  *          required >=80 ms conversion wait — zero HAL_Delay during runtime.
  ******************************************************************************
  */

#ifndef INC_DHT20_H_
#define INC_DHT20_H_

#include <stdint.h>

/* DHT20 7-bit I2C address & shifted 8-bit HAL address */
#define DHT20_I2C_ADDR_7BIT     0x38U
#define DHT20_I2C_ADDR_HAL      (DHT20_I2C_ADDR_7BIT << 1)

/* Datasheet commands */
#define DHT20_CMD_STATUS        0x71U
#define DHT20_CMD_TRIGGER_0     0xACU
#define DHT20_CMD_TRIGGER_1     0x33U
#define DHT20_CMD_TRIGGER_2     0x00U

/* Timing constants */
#define DHT20_CONV_WAIT_TICKS   10U   /* 100 ms (> 80 ms datasheet minimum)    */
#define DHT20_I2C_TIMEOUT_MS    20U

typedef struct {
    int16_t  temp_x10;      /* Temperature in 0.1 deg C (e.g. 265 = 26.5 C)    */
    uint16_t humi_x10;      /* Relative humidity in 0.1 % (e.g. 642 = 64.2 %)  */
    float    temperature;   /* Temperature in deg C                            */
    float    humidity;      /* Relative humidity in %RH                        */
    uint8_t  valid;         /* 1 if at least one valid CRC frame was parsed    */
    uint32_t read_count;    /* Number of successful measurements               */
    uint32_t error_count;   /* Number of I2C / busy / CRC errors               */
} Dht20Data;

void             dht20_init(void);
void             dht20_trigger_task(void);       /* Periodic scheduler task    */
void             dht20_read_oneshot_task(void);  /* One-shot task (+100 ms)    */
void             dht20_request_now(void);        /* Trigger immediate reading  */
const Dht20Data *dht20_get_data(void);

/* Pure helpers exposed for deterministic host unit testing */
uint8_t          dht20_crc8(const uint8_t *data, uint8_t len);
uint8_t          dht20_parse_frame(const uint8_t raw[7], Dht20Data *out);

#endif /* INC_DHT20_H_ */

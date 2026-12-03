/**
  ******************************************************************************
  * @file    dht20.c
  * @brief   Aosong DHT20 I2C driver using scheduler one-shot conversion wait.
  ******************************************************************************
  */

#include "dht20.h"
#include "scheduler.h"
#include "main.h"
#include <string.h>

static Dht20Data s_dht_data;
static uint32_t  s_oneshot_task_id = SCH_INVALID_TASK_ID;
static uint8_t   s_busy_waiting    = 0U;

static void dht20_reset_reg(uint8_t reg)
{
    uint8_t tx[3] = { reg, 0x00U, 0x00U };
    uint8_t rx[3] = { 0U, 0U, 0U };

    if (HAL_I2C_Master_Transmit(&hi2c1, DHT20_I2C_ADDR_HAL, tx, 3U, DHT20_I2C_TIMEOUT_MS) != HAL_OK) {
        return;
    }
    HAL_Delay(5U);
    if (HAL_I2C_Master_Receive(&hi2c1, DHT20_I2C_ADDR_HAL, rx, 3U, DHT20_I2C_TIMEOUT_MS) != HAL_OK) {
        return;
    }
    HAL_Delay(10U);
    tx[0] = (uint8_t)(0xB0U | reg);
    tx[1] = rx[1];
    tx[2] = rx[2];
    (void)HAL_I2C_Master_Transmit(&hi2c1, DHT20_I2C_ADDR_HAL, tx, 3U, DHT20_I2C_TIMEOUT_MS);
}

void dht20_init(void)
{
    memset(&s_dht_data, 0, sizeof(s_dht_data));
    s_oneshot_task_id = SCH_INVALID_TASK_ID;
    s_busy_waiting    = 0U;

    /* Per DHT20 datasheet: wait >=100 ms after power-on, then verify calibration */
    HAL_Delay(100U);

    uint8_t status = 0U;
    uint8_t cmd    = DHT20_CMD_STATUS;
    if (HAL_I2C_Master_Transmit(&hi2c1, DHT20_I2C_ADDR_HAL, &cmd, 1U, DHT20_I2C_TIMEOUT_MS) == HAL_OK) {
        if (HAL_I2C_Master_Receive(&hi2c1, DHT20_I2C_ADDR_HAL, &status, 1U, DHT20_I2C_TIMEOUT_MS) == HAL_OK) {
            if ((status & 0x18U) != 0x18U) {
                dht20_reset_reg(0x1BU);
                dht20_reset_reg(0x1CU);
                dht20_reset_reg(0x1EU);
                HAL_Delay(10U);
            }
        }
    }
}

uint8_t dht20_crc8(const uint8_t *data, uint8_t len)
{
    uint8_t crc = 0xFFU;
    for (uint8_t i = 0U; i < len; i++) {
        crc ^= data[i];
        for (uint8_t bit = 0U; bit < 8U; bit++) {
            if ((crc & 0x80U) != 0U) {
                crc = (uint8_t)((crc << 1) ^ 0x31U);
            } else {
                crc = (uint8_t)(crc << 1);
            }
        }
    }
    return crc;
}

uint8_t dht20_parse_frame(const uint8_t raw[7], Dht20Data *out)
{
    if (raw == NULL || out == NULL) {
        return 0U;
    }

    /* Bit 7 of status byte must be 0 (conversion finished) */
    if ((raw[0] & 0x80U) != 0U) {
        return 0U;
    }

    /* Verify CRC-8 over bytes 0..5 against byte 6 */
    if (dht20_crc8(raw, 6U) != raw[6]) {
        return 0U;
    }

    uint32_t raw_h = ((uint32_t)raw[1] << 12)
                   | ((uint32_t)raw[2] << 4)
                   | ((uint32_t)raw[3] >> 4);

    uint32_t raw_t = (((uint32_t)raw[3] & 0x0FU) << 16)
                   | ((uint32_t)raw[4] << 8)
                   | ((uint32_t)raw[5]);

    /* Fixed-point conversion in 0.1 units (avoids printf float bloat) */
    uint32_t h_x10 = (uint32_t)(((uint64_t)raw_h * 1000ULL + (1ULL << 19)) >> 20);
    if (h_x10 > 1000U) {
        h_x10 = 1000U;
    }
    int32_t t_x10 = (int32_t)(((uint64_t)raw_t * 2000ULL + (1ULL << 19)) >> 20) - 500;

    out->humi_x10    = (uint16_t)h_x10;
    out->temp_x10    = (int16_t)t_x10;
    out->humidity    = ((float)raw_h * 100.0f) / 1048576.0f;
    out->temperature = ((float)raw_t * 200.0f) / 1048576.0f - 50.0f;
    out->valid       = 1U;
    return 1U;
}

void dht20_trigger_task(void)
{
    if (s_busy_waiting != 0U) {
        return;
    }

    uint8_t cmd[3] = { DHT20_CMD_TRIGGER_0, DHT20_CMD_TRIGGER_1, DHT20_CMD_TRIGGER_2 };
    if (HAL_I2C_Master_Transmit(&hi2c1, DHT20_I2C_ADDR_HAL, cmd, 3U, DHT20_I2C_TIMEOUT_MS) == HAL_OK) {
        s_busy_waiting = 1U;
        /* Schedule one-shot task (PERIOD = 0) to read conversion after 100 ms */
        s_oneshot_task_id = SCH_Add_Task(dht20_read_oneshot_task, DHT20_CONV_WAIT_TICKS, 0U);
        if (s_oneshot_task_id == SCH_INVALID_TASK_ID) {
            s_busy_waiting = 0U;
            s_dht_data.error_count++;
        }
    } else {
        s_dht_data.error_count++;
    }
}

void dht20_read_oneshot_task(void)
{
    uint8_t raw[7] = { 0 };
    s_oneshot_task_id = SCH_INVALID_TASK_ID;
    s_busy_waiting    = 0U;

    if (HAL_I2C_Master_Receive(&hi2c1, DHT20_I2C_ADDR_HAL, raw, 7U, DHT20_I2C_TIMEOUT_MS) == HAL_OK) {
        if (dht20_parse_frame(raw, &s_dht_data) != 0U) {
            s_dht_data.read_count++;
        } else {
            s_dht_data.error_count++;
        }
    } else {
        s_dht_data.error_count++;
    }
}

void dht20_request_now(void)
{
    dht20_trigger_task();
}

const Dht20Data *dht20_get_data(void)
{
    return &s_dht_data;
}

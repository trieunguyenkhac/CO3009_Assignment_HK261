/**
  ******************************************************************************
  * @file    hw_test.h
  * @brief   Step 3 hardware bring-up diagnostics (compiled in only when
  *          HW_TEST_MODE in main.h is set to 1..4).
  ******************************************************************************
  */

#ifndef INC_HW_TEST_H_
#define INC_HW_TEST_H_

#include <stdint.h>

extern volatile uint8_t g_i2c_found_addrs[8];
extern volatile uint8_t g_i2c_found_count;

void hw_test_run_mode(uint8_t mode);

#endif /* INC_HW_TEST_H_ */

/**
  ******************************************************************************
  * @file    traffic_light.h
  * @brief   2-road traffic light & onboard status LED driver with hardware-level
  *          green-conflict safety interlock.
  ******************************************************************************
  */

#ifndef INC_TRAFFIC_LIGHT_H_
#define INC_TRAFFIC_LIGHT_H_

#include <stdint.h>

/* Road identifiers */
#define TRAFFIC_ROAD_1          1U
#define TRAFFIC_ROAD_2          2U

/*
 * 2-bit truth table for CO3009 Grove Traffic Light modules (Step 3.2).
 * Each module receives 2 GPIO lines (A, B) encoding 4 states:
 *   (0, 0) -> OFF
 *   (0, 1) -> GREEN
 *   (1, 0) -> AMBER (YELLOW)
 *   (1, 1) -> RED
 * Adjust these defines after verifying your physical kit in HW_TEST_MODE = 2.
 */
#define TL_CODE_OFF_A           0U
#define TL_CODE_OFF_B           0U

#define TL_CODE_GREEN_A         0U
#define TL_CODE_GREEN_B         1U

#define TL_CODE_AMBER_A         1U
#define TL_CODE_AMBER_B         0U

#define TL_CODE_RED_A           1U
#define TL_CODE_RED_B           1U

typedef enum {
    TL_OFF   = 0,
    TL_GREEN = 1,
    TL_AMBER = 2,
    TL_RED   = 3
} TrafficColor;

void         traffic_init(void);
void         traffic_set(uint8_t road, TrafficColor color);
void         traffic_set_pair(TrafficColor road1, TrafficColor road2);
void         traffic_set_maintenance_amber(uint8_t on);
void         traffic_all_red(void);
void         traffic_all_off(void);
TrafficColor traffic_get(uint8_t road);
const char  *traffic_color_short_str(TrafficColor color);
uint32_t     traffic_get_safety_fault_count(void);

/* Onboard diagnostic LED helpers (PA5 = LED1, PC9 = LED2) */
void         board_led_toggle(uint8_t led_id);
void         board_led_set(uint8_t led_id, uint8_t on);

#endif /* INC_TRAFFIC_LIGHT_H_ */

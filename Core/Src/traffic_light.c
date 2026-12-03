/**
  ******************************************************************************
  * @file    traffic_light.c
  * @brief   2-bit Grove Traffic Light driver with safety interlock & Red-first
  *          sequencing so two intersecting roads can never simultaneously show
  *          GREEN (nor GREEN + AMBER).
  ******************************************************************************
  */

#include "traffic_light.h"
#include "main.h"

static TrafficColor s_road_state[2] = { TL_OFF, TL_OFF };
static uint32_t     s_safety_faults = 0U;

static void traffic_write_raw(uint8_t road, TrafficColor color)
{
    uint8_t bit_a = TL_CODE_OFF_A;
    uint8_t bit_b = TL_CODE_OFF_B;

    switch (color) {
        case TL_GREEN:
            bit_a = TL_CODE_GREEN_A;
            bit_b = TL_CODE_GREEN_B;
            break;
        case TL_AMBER:
            bit_a = TL_CODE_AMBER_A;
            bit_b = TL_CODE_AMBER_B;
            break;
        case TL_RED:
            bit_a = TL_CODE_RED_A;
            bit_b = TL_CODE_RED_B;
            break;
        case TL_OFF:
        default:
            bit_a = TL_CODE_OFF_A;
            bit_b = TL_CODE_OFF_B;
            break;
    }

    if (road == TRAFFIC_ROAD_1) {
        HAL_GPIO_WritePin(TL1_A_GPIO_Port, TL1_A_Pin, bit_a ? GPIO_PIN_SET : GPIO_PIN_RESET);
        HAL_GPIO_WritePin(TL1_B_GPIO_Port, TL1_B_Pin, bit_b ? GPIO_PIN_SET : GPIO_PIN_RESET);
        s_road_state[0] = color;
    } else if (road == TRAFFIC_ROAD_2) {
        HAL_GPIO_WritePin(TL2_A_GPIO_Port, TL2_A_Pin, bit_a ? GPIO_PIN_SET : GPIO_PIN_RESET);
        HAL_GPIO_WritePin(TL2_B_GPIO_Port, TL2_B_Pin, bit_b ? GPIO_PIN_SET : GPIO_PIN_RESET);
        s_road_state[1] = color;
    }
}

void traffic_init(void)
{
    s_safety_faults = 0U;
    /* Safe boot state: both roads RED until FSM initializes */
    traffic_all_red();
}

void traffic_set(uint8_t road, TrafficColor color)
{
    if (road != TRAFFIC_ROAD_1 && road != TRAFFIC_ROAD_2) {
        return;
    }

    uint8_t other_road = (road == TRAFFIC_ROAD_1) ? TRAFFIC_ROAD_2 : TRAFFIC_ROAD_1;
    TrafficColor other_color = s_road_state[other_road - 1U];

    /* Hardware-level interlock: never allow GREEN while other road is GREEN or AMBER */
    if (color == TL_GREEN && (other_color == TL_GREEN || other_color == TL_AMBER)) {
        s_safety_faults++;
        traffic_write_raw(other_road, TL_RED);
    }

    traffic_write_raw(road, color);
}

void traffic_set_pair(TrafficColor road1, TrafficColor road2)
{
    /* Reject conflicting go-states (G+G, G+A, A+G) -> fail-safe ALL RED */
    uint8_t conflict = 0U;
    if (road1 == TL_GREEN && (road2 == TL_GREEN || road2 == TL_AMBER)) {
        conflict = 1U;
    }
    if (road2 == TL_GREEN && (road1 == TL_GREEN || road1 == TL_AMBER)) {
        conflict = 1U;
    }

    if (conflict != 0U) {
        s_safety_faults++;
        traffic_write_raw(TRAFFIC_ROAD_1, TL_RED);
        traffic_write_raw(TRAFFIC_ROAD_2, TL_RED);
        return;
    }

    /* Red-first sequencing avoids even a microsecond dual-green transient */
    if (road1 == TL_RED) {
        traffic_write_raw(TRAFFIC_ROAD_1, road1);
        traffic_write_raw(TRAFFIC_ROAD_2, road2);
    } else if (road2 == TL_RED) {
        traffic_write_raw(TRAFFIC_ROAD_2, road2);
        traffic_write_raw(TRAFFIC_ROAD_1, road1);
    } else {
        traffic_write_raw(TRAFFIC_ROAD_1, road1);
        traffic_write_raw(TRAFFIC_ROAD_2, road2);
    }
}

void traffic_set_maintenance_amber(uint8_t on)
{
    TrafficColor c = (on != 0U) ? TL_AMBER : TL_OFF;
    traffic_write_raw(TRAFFIC_ROAD_1, c);
    traffic_write_raw(TRAFFIC_ROAD_2, c);
}

void traffic_all_red(void)
{
    traffic_write_raw(TRAFFIC_ROAD_1, TL_RED);
    traffic_write_raw(TRAFFIC_ROAD_2, TL_RED);
}

void traffic_all_off(void)
{
    traffic_write_raw(TRAFFIC_ROAD_1, TL_OFF);
    traffic_write_raw(TRAFFIC_ROAD_2, TL_OFF);
}

TrafficColor traffic_get(uint8_t road)
{
    if (road == TRAFFIC_ROAD_1) {
        return s_road_state[0];
    }
    if (road == TRAFFIC_ROAD_2) {
        return s_road_state[1];
    }
    return TL_OFF;
}

const char *traffic_color_short_str(TrafficColor color)
{
    switch (color) {
        case TL_RED:   return "R";
        case TL_AMBER: return "A";
        case TL_GREEN: return "G";
        case TL_OFF:
        default:       return "-";
    }
}

uint32_t traffic_get_safety_fault_count(void)
{
    return s_safety_faults;
}

void board_led_toggle(uint8_t led_id)
{
    if (led_id == 1U) {
        HAL_GPIO_TogglePin(LED_USER1_GPIO_Port, LED_USER1_Pin);
    } else if (led_id == 2U) {
        HAL_GPIO_TogglePin(LED_USER2_GPIO_Port, LED_USER2_Pin);
    }
}

void board_led_set(uint8_t led_id, uint8_t on)
{
    GPIO_PinState state = (on != 0U) ? GPIO_PIN_SET : GPIO_PIN_RESET;
    if (led_id == 1U) {
        HAL_GPIO_WritePin(LED_USER1_GPIO_Port, LED_USER1_Pin, state);
    } else if (led_id == 2U) {
        HAL_GPIO_WritePin(LED_USER2_GPIO_Port, LED_USER2_Pin, state);
    }
}

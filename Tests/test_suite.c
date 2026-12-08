/**
  ******************************************************************************
  * @file    test_suite.c
  * @brief   Comprehensive host C unit & integration test suite for CO3009
  *          Traffic Light System (Scheduler O(1), Drivers, 3 FSMs, Safety).
  ******************************************************************************
  */

#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>

#include "mock_hal.h"
#include "main.h"
#include "scheduler.h"
#include "software_timer.h"
#include "button.h"
#include "traffic_light.h"
#include "dht20.h"
#include "lcd.h"
#include "global.h"
#include "fsm_automatic.h"
#include "fsm_manual.h"
#include "fsm_tuning.h"

static int g_tests_passed = 0;
static int g_tests_failed = 0;

#define ASSERT_TRUE(cond, msg) do { \
    if (!(cond)) { \
        fprintf(stderr, "  [FAIL] %s:%d: %s\n", __FILE__, __LINE__, (msg)); \
        g_tests_failed++; \
        return; \
    } \
} while (0)

#define RUN_TEST(fn) do { \
    int before_fail = g_tests_failed; \
    fn(); \
    if (g_tests_failed == before_fail) { \
        printf("  [PASS] %s\n", #fn); \
        g_tests_passed++; \
    } else { \
        printf("  [FAIL] %s\n", #fn); \
    } \
} while (0)

/* ---------------------------------------------------------------------------
 * 1. Scheduler O(1) Unit Tests
 * --------------------------------------------------------------------------- */
static uint32_t s_cnt_a = 0, s_cnt_b = 0, s_cnt_oneshot = 0;
static uint32_t s_order_log[32];
static uint32_t s_order_len = 0;
static uint32_t s_self_id   = 0;
static uint32_t s_self_runs = 0;

static void cb_task_a(void)       { s_cnt_a++; s_order_log[s_order_len++] = 1U; }
static void cb_task_b(void)       { s_cnt_b++; s_order_log[s_order_len++] = 2U; }
static void cb_task_oneshot(void) { s_cnt_oneshot++; s_order_log[s_order_len++] = 3U; }
static void cb_self_cancel(void)
{
    s_self_runs++;
    if (s_self_runs == 3U) {
        (void)SCH_Delete_Task(s_self_id);
    }
}

static void step_scheduler_ticks(uint32_t ticks)
{
    for (uint32_t t = 0; t < ticks; t++) {
        SCH_Update();
        SCH_Dispatch_Tasks();
    }
}

static void test_scheduler_periodic_and_oneshot(void)
{
    SCH_Init();
    s_cnt_a = s_cnt_b = s_cnt_oneshot = 0;
    s_order_len = 0;

    uint32_t id_a = SCH_Add_Task(cb_task_a, 0U, 50U);       /* 500 ms */
    uint32_t id_b = SCH_Add_Task(cb_task_b, 0U, 100U);      /* 1000 ms */
    uint32_t id_o = SCH_Add_Task(cb_task_oneshot, 300U, 0U);/* 3000 ms one-shot */

    ASSERT_TRUE(id_a != SCH_INVALID_TASK_ID, "id_a valid");
    ASSERT_TRUE(id_b != SCH_INVALID_TASK_ID, "id_b valid");
    ASSERT_TRUE(id_o != SCH_INVALID_TASK_ID, "id_o valid");
    ASSERT_TRUE(SCH_Get_Task_Count() == 3U, "3 tasks queued");

    /* Initial dispatch at t = 0 fires Delay=0 tasks in FIFO order */
    SCH_Dispatch_Tasks();
    ASSERT_TRUE(s_cnt_a == 1U && s_cnt_b == 1U && s_cnt_oneshot == 0U, "t=0 runs");
    ASSERT_TRUE(s_order_log[0] == 1U && s_order_log[1] == 2U, "FIFO order at t=0");

    /* Advance 299 ticks (2990 ms): one-shot not yet fired */
    step_scheduler_ticks(299U);
    ASSERT_TRUE(s_cnt_oneshot == 0U, "one-shot not premature");
    ASSERT_TRUE(SCH_Get_Task_Count() == 3U, "one-shot still queued");

    /* Tick 300 (3000 ms): one-shot fires once and auto-deletes */
    step_scheduler_ticks(1U);
    ASSERT_TRUE(s_cnt_oneshot == 1U, "one-shot fired at tick 300");
    ASSERT_TRUE(SCH_Get_Task_Count() == 2U, "one-shot auto-deleted");
    ASSERT_TRUE(s_cnt_a == 7U, "task A ran at t=0,50,100,150,200,250,300");
    ASSERT_TRUE(s_cnt_b == 4U, "task B ran at t=0,100,200,300");

    /* Advance another 700 ticks (total 1000 ticks = 10 s): one-shot never runs again */
    step_scheduler_ticks(700U);
    ASSERT_TRUE(s_cnt_oneshot == 1U, "one-shot ran strictly once");
    ASSERT_TRUE(s_cnt_a == 21U, "task A zero drift over 10 s");
    ASSERT_TRUE(s_cnt_b == 11U, "task B zero drift over 10 s");
}

static void test_scheduler_insert_and_delete_preserves_timing(void)
{
    SCH_Init();
    s_cnt_a = s_cnt_b = s_cnt_oneshot = 0;
    s_order_len = 0;

    /* Insert out-of-order: tail(30), head(10), middle(20) */
    uint32_t id30 = SCH_Add_Task(cb_task_oneshot, 30U, 0U);
    uint32_t id10 = SCH_Add_Task(cb_task_a, 10U, 0U);
    uint32_t id20 = SCH_Add_Task(cb_task_b, 20U, 0U);

    ASSERT_TRUE(SCH_tasks_G[0].TaskID == id10 && SCH_tasks_G[0].Delay == 10U, "head=10");
    ASSERT_TRUE(SCH_tasks_G[1].TaskID == id20 && SCH_tasks_G[1].Delay == 10U, "mid rel=10");
    ASSERT_TRUE(SCH_tasks_G[2].TaskID == id30 && SCH_tasks_G[2].Delay == 10U, "tail rel=10");

    /* Delete middle task (id20): tail relative delay must become 20 (10 + 10) */
    ASSERT_TRUE(SCH_Delete_Task(id20) == SCH_RETURN_OK, "delete mid OK");
    ASSERT_TRUE(SCH_Get_Task_Count() == 2U, "2 tasks left");
    ASSERT_TRUE(SCH_tasks_G[0].TaskID == id10 && SCH_tasks_G[0].Delay == 10U, "head still 10");
    ASSERT_TRUE(SCH_tasks_G[1].TaskID == id30 && SCH_tasks_G[1].Delay == 20U, "tail rel=20");

    /* Delete non-existent task returns error */
    ASSERT_TRUE(SCH_Delete_Task(id20) == SCH_RETURN_ERROR, "double delete returns error");
    ASSERT_TRUE(SCH_Delete_Task(SCH_INVALID_TASK_ID) == SCH_RETURN_ERROR, "id 0 invalid");

    /* Advance 10 ticks -> id10 fires */
    step_scheduler_ticks(10U);
    ASSERT_TRUE(s_cnt_a == 1U && s_cnt_b == 0U && s_cnt_oneshot == 0U, "id10 fired at tick 10");

    /* Advance 19 ticks (tick 29) -> id30 not yet fired */
    step_scheduler_ticks(19U);
    ASSERT_TRUE(s_cnt_oneshot == 0U, "id30 not early");

    /* Tick 30 -> id30 fires at exact original absolute time */
    step_scheduler_ticks(1U);
    ASSERT_TRUE(s_cnt_oneshot == 1U, "id30 fired at exact tick 30");
    ASSERT_TRUE(SCH_Get_Task_Count() == 0U, "queue empty");
}

static void test_scheduler_persistent_id_self_cancel_and_limits(void)
{
    SCH_Init();
    s_self_runs = 0;
    s_self_id   = SCH_Add_Task(cb_self_cancel, 5U, 5U);
    ASSERT_TRUE(s_self_id != SCH_INVALID_TASK_ID, "valid self_id");

    /* After 30 ticks, task must have run exactly 3 times then self-deleted */
    step_scheduler_ticks(30U);
    ASSERT_TRUE(s_self_runs == 3U, "self-cancelled after 3 runs");
    ASSERT_TRUE(SCH_Get_Task_Count() == 0U, "table empty after self-cancel");

    /* NULL function rejected */
    ASSERT_TRUE(SCH_Add_Task(NULL, 10U, 10U) == SCH_INVALID_TASK_ID, "NULL rejected");

    /* Fill table to SCH_MAX_TASKS then verify overflow rejected */
    for (uint8_t i = 0; i < SCH_MAX_TASKS; i++) {
        ASSERT_TRUE(SCH_Add_Task(cb_task_a, (uint32_t)(i + 1U), 0U) != SCH_INVALID_TASK_ID, "slot ok");
    }
    ASSERT_TRUE(SCH_Add_Task(cb_task_a, 100U, 0U) == SCH_INVALID_TASK_ID, "overflow rejected");
    ASSERT_TRUE(SCH_Get_Error_Code() == SCH_ERR_TOO_MANY_TASKS, "overflow error recorded");
}

/* ---------------------------------------------------------------------------
 * 2. Software Timer & Button Debounce Tests
 * --------------------------------------------------------------------------- */
static void test_software_timer_accuracy(void)
{
    software_timer_init();
    software_timer_set(TIMER_TRAFFIC, 3000U);
    ASSERT_TRUE(software_timer_is_expired(TIMER_TRAFFIC) == 0U, "not expired initially");
    ASSERT_TRUE(software_timer_get_remaining_sec(TIMER_TRAFFIC) == 3U, "rem 3s");

    for (int i = 0; i < 100; i++) software_timer_run(); /* 1000 ms */
    ASSERT_TRUE(software_timer_get_remaining_sec(TIMER_TRAFFIC) == 2U, "rem 2s");

    for (int i = 0; i < 199; i++) software_timer_run(); /* 2990 ms */
    ASSERT_TRUE(software_timer_is_expired(TIMER_TRAFFIC) == 0U, "not expired at 2990ms");
    ASSERT_TRUE(software_timer_get_remaining_sec(TIMER_TRAFFIC) == 1U, "ceil 10ms -> 1s");

    software_timer_run(); /* 3000 ms */
    ASSERT_TRUE(software_timer_is_expired(TIMER_TRAFFIC) == 1U, "expired at 3000ms");
    ASSERT_TRUE(software_timer_consume(TIMER_TRAFFIC) == 1U, "consume returns 1");
    ASSERT_TRUE(software_timer_consume(TIMER_TRAFFIC) == 0U, "second consume returns 0");
}

static void test_button_debounce_and_long_press(void)
{
    mock_hal_reset();
    button_init();

    /* 2-tick bounce glitch (20 ms) must be rejected */
    mock_set_button_raw(BTN_MODE, 1U);
    button_read();
    button_read();
    mock_set_button_raw(BTN_MODE, 0U);
    button_read();
    ASSERT_TRUE(button_is_pressed(BTN_MODE) == 0U, "20ms glitch ignored");

    /* 3-tick stable press (30 ms) must trigger exactly ONE short press */
    mock_set_button_raw(BTN_INC, 1U);
    button_read();
    button_read();
    ASSERT_TRUE(button_is_pressed(BTN_INC) == 0U, "not yet 3 samples");
    button_read();
    ASSERT_TRUE(button_is_pressed(BTN_INC) == 1U, "3rd sample triggers press");
    ASSERT_TRUE(button_is_pressed(BTN_INC) == 0U, "flag cleared after read");
    /* Clear initial repeat flag too */
    (void)button_is_pressed_or_repeat(BTN_INC);

    /* Hold for 99 more ticks -> no long press yet */
    for (int i = 0; i < 99; i++) button_read();
    ASSERT_TRUE(button_is_long_pressed(BTN_INC) == 0U, "not yet 1000ms hold");

    /* 100th hold tick -> triggers long press and repeat */
    button_read();
    ASSERT_TRUE(button_is_long_pressed(BTN_INC) == 1U, "1000ms triggers long press");
    ASSERT_TRUE(button_is_pressed_or_repeat(BTN_INC) == 1U, "1000ms triggers repeat");

    /* 25 more ticks -> triggers auto-repeat */
    for (int i = 0; i < 25; i++) button_read();
    ASSERT_TRUE(button_is_pressed_or_repeat(BTN_INC) == 1U, "250ms triggers auto-repeat");

    /* Release */
    mock_set_button_raw(BTN_INC, 0U);
    for (int i = 0; i < 4; i++) button_read();
    ASSERT_TRUE(button_is_held(BTN_INC) == 0U, "released");
}

/* ---------------------------------------------------------------------------
 * 3. Traffic Light Driver & Hardware Safety Interlock Tests
 * --------------------------------------------------------------------------- */
static void test_traffic_light_truth_table_and_safety_interlock(void)
{
    mock_hal_reset();
    traffic_init();

    uint8_t a1, b1, a2, b2;
    /* Safe boot state is ALL RED */
    ASSERT_TRUE(traffic_get(1) == TL_RED && traffic_get(2) == TL_RED, "boot ALL RED");
    mock_get_tl_raw_bits(1, &a1, &b1);
    ASSERT_TRUE(a1 == TL_CODE_RED_A && b1 == TL_CODE_RED_B, "RED bits match");

    /* Valid switch (RED, GREEN) -> (GREEN, RED) must never glitch dual-green */
    mock_reset_dual_green_glitches();
    traffic_set_pair(TL_RED, TL_GREEN);
    mock_get_tl_raw_bits(2, &a2, &b2);
    ASSERT_TRUE(a2 == TL_CODE_GREEN_A && b2 == TL_CODE_GREEN_B, "GREEN bits match");
    traffic_set_pair(TL_GREEN, TL_RED);
    ASSERT_TRUE(mock_get_dual_green_glitches() == 0U, "red-first prevents dual-green glitch");

    /* Unsafe (GREEN, GREEN) must be blocked -> forced ALL RED */
    traffic_set_pair(TL_GREEN, TL_GREEN);
    ASSERT_TRUE(traffic_get(1) == TL_RED && traffic_get(2) == TL_RED, "G+G forced ALL RED");
    ASSERT_TRUE(traffic_get_safety_fault_count() == 1U, "fault counter incremented");

    /* Unsafe (GREEN, AMBER) must be blocked -> forced ALL RED */
    traffic_set_pair(TL_GREEN, TL_AMBER);
    ASSERT_TRUE(traffic_get(1) == TL_RED && traffic_get(2) == TL_RED, "G+A forced ALL RED");
    ASSERT_TRUE(traffic_get_safety_fault_count() == 2U, "fault counter incremented");

    /* Single-road interlock: if Road 2 is GREEN, setting Road 1 GREEN forces Road 2 RED first */
    traffic_set_pair(TL_RED, TL_GREEN);
    traffic_set(TRAFFIC_ROAD_1, TL_GREEN);
    ASSERT_TRUE(traffic_get(1) == TL_GREEN && traffic_get(2) == TL_RED, "single-road interlock");
    ASSERT_TRUE(mock_get_dual_green_glitches() == 0U, "zero physical dual-green glitches");
}

/* ---------------------------------------------------------------------------
 * 4. DHT20 CRC-8, Conversion & One-Shot Task + LCD Auto-Detect Tests
 * --------------------------------------------------------------------------- */
static void make_dht20_frame(uint32_t raw_h, uint32_t raw_t, uint8_t status, uint8_t out[7])
{
    out[0] = status;
    out[1] = (uint8_t)((raw_h >> 12) & 0xFFU);
    out[2] = (uint8_t)((raw_h >> 4) & 0xFFU);
    out[3] = (uint8_t)(((raw_h & 0x0FU) << 4) | ((raw_t >> 16) & 0x0FU));
    out[4] = (uint8_t)((raw_t >> 8) & 0xFFU);
    out[5] = (uint8_t)(raw_t & 0xFFU);
    out[6] = dht20_crc8(out, 6U);
}

static void test_dht20_crc_conversion_and_oneshot_scheduler(void)
{
    mock_hal_reset();
    SCH_Init();
    dht20_init();

    /* Construct frame for T = 26.5 C, RH = 64.2 % */
    uint32_t raw_h = (uint32_t)lround((64.2 / 100.0) * 1048576.0);
    uint32_t raw_t = (uint32_t)lround(((26.5 + 50.0) / 200.0) * 1048576.0);
    uint8_t frame[7];
    make_dht20_frame(raw_h, raw_t, 0x18U, frame);

    Dht20Data parsed;
    memset(&parsed, 0, sizeof(parsed));
    ASSERT_TRUE(dht20_parse_frame(frame, &parsed) == 1U, "valid frame parsed");
    ASSERT_TRUE(parsed.temp_x10 == 265, "temp = 26.5 C");
    ASSERT_TRUE(parsed.humi_x10 == 642, "humi = 64.2 %");

    /* Corrupt CRC must be rejected */
    frame[6] ^= 0x01U;
    ASSERT_TRUE(dht20_parse_frame(frame, &parsed) == 0U, "bad CRC rejected");

    /* Busy status bit (0x80) must be rejected */
    make_dht20_frame(raw_h, raw_t, 0x98U, frame);
    ASSERT_TRUE(dht20_parse_frame(frame, &parsed) == 0U, "busy frame rejected");

    /* End-to-end non-blocking scheduler one-shot read */
    make_dht20_frame(raw_h, raw_t, 0x18U, frame);
    mock_set_dht20_frame(frame);

    ASSERT_TRUE(SCH_Get_Task_Count() == 0U, "empty scheduler");
    dht20_trigger_task();
    ASSERT_TRUE(SCH_Get_Task_Count() == 1U, "one-shot conversion task added");

    step_scheduler_ticks(9U); /* 90 ms */
    ASSERT_TRUE(dht20_get_data()->valid == 0U, "not read before 100 ms");

    step_scheduler_ticks(1U); /* 100 ms */
    ASSERT_TRUE(dht20_get_data()->valid == 1U, "read at 100 ms");
    ASSERT_TRUE(dht20_get_data()->temp_x10 == 265 && dht20_get_data()->humi_x10 == 642, "values match");
    ASSERT_TRUE(SCH_Get_Task_Count() == 0U, "one-shot auto-deleted");
}

static void test_lcd_autodetect_and_dirty_diff(void)
{
    /* 1. PCF8574 (OhStem 0x21): verify single-nibble 4-bit handshake + dirty diff */
    mock_hal_reset();
    mock_set_lcd_i2c_addr(0x21U);
    lcd_init();
    ASSERT_TRUE(lcd_is_ready() == 1U && lcd_get_address() == 0x21U, "auto-detected 0x21");
    ASSERT_TRUE(lcd_get_controller() == LCD_CTRL_PCF8574, "PCF8574 controller detected");

    /* First 4 TX must be 3-byte SINGLE-NIBBLE packets (0x30, 0x30, 0x30, 0x20) */
    ASSERT_TRUE(mock_get_i2c_tx_log_size(0) == 3U && (mock_get_i2c_tx_log_byte(0, 0) & 0xF0U) == 0x30U, "nibble 1 = 0x3");
    ASSERT_TRUE(mock_get_i2c_tx_log_size(1) == 3U && (mock_get_i2c_tx_log_byte(1, 0) & 0xF0U) == 0x30U, "nibble 2 = 0x3");
    ASSERT_TRUE(mock_get_i2c_tx_log_size(2) == 3U && (mock_get_i2c_tx_log_byte(2, 0) & 0xF0U) == 0x30U, "nibble 3 = 0x3");
    ASSERT_TRUE(mock_get_i2c_tx_log_size(3) == 3U && (mock_get_i2c_tx_log_byte(3, 0) & 0xF0U) == 0x20U, "nibble 4 = 0x2 (1 nibble!)");
    /* 5th TX must be 6-byte full 4-bit command 0x28 */
    ASSERT_TRUE(mock_get_i2c_tx_log_size(4) == 6U && (mock_get_i2c_tx_log_byte(4, 0) & 0xF0U) == 0x20U
                && (mock_get_i2c_tx_log_byte(4, 3) & 0xF0U) == 0x80U, "cmd 0x28 aligned");

    lcd_set_line(0U, "AUTO R1:05 G2:03");
    lcd_set_line(1U, "T:26.5C H:64.2%");
    lcd_update_task(); /* Flushes row 0 */
    lcd_update_task(); /* Flushes row 1 */
    uint32_t tx_after_draw = mock_get_i2c_tx_count();

    /* Re-writing identical content must send ZERO I2C packets */
    lcd_set_line(0U, "AUTO R1:05 G2:03");
    lcd_update_task();
    lcd_update_task();
    ASSERT_TRUE(mock_get_i2c_tx_count() == tx_after_draw, "no redundant I2C traffic");

    /* Changing 1 char transmits minimal span */
    lcd_set_line(0U, "AUTO R1:04 G2:02");
    lcd_update_task();
    ASSERT_TRUE(mock_get_i2c_tx_count() > tx_after_draw, "dirty row updated");

    /* 2. Native I2C AiP31068 / Grove LCD (0x3E): verify 2-byte native protocol */
    mock_hal_reset();
    mock_set_lcd_i2c_addr(0x3EU);
    lcd_init();
    ASSERT_TRUE(lcd_is_ready() == 1U && lcd_get_address() == 0x3EU, "auto-detected 0x3E");
    ASSERT_TRUE(lcd_get_controller() == LCD_CTRL_AIP31068, "AiP31068 controller detected");
    ASSERT_TRUE(mock_get_i2c_tx_log_size(0) == 2U && mock_get_i2c_tx_log_byte(0, 0) == 0x80U
                && mock_get_i2c_tx_log_byte(0, 1) == 0x38U, "AiP31068 cmd 0x38");
    uint32_t before_char = mock_get_i2c_tx_count();
    lcd_set_line(0U, "A");
    lcd_update_task();
    ASSERT_TRUE(mock_get_i2c_tx_log_size(before_char + 1U) == 2U
                && mock_get_i2c_tx_log_byte(before_char + 1U, 0) == 0x40U
                && mock_get_i2c_tx_log_byte(before_char + 1U, 1) == 'A', "AiP31068 char 'A'");
}

/* ---------------------------------------------------------------------------
 * 5. Full System Integration Tests (All 3 FSMs + Mode Transitions + 10-Min Stress)
 * --------------------------------------------------------------------------- */
static void init_full_system(void)
{
    mock_hal_reset();
    mock_set_lcd_i2c_addr(0x27U);

    uint32_t raw_h = (uint32_t)lround((60.0 / 100.0) * 1048576.0);
    uint32_t raw_t = (uint32_t)lround(((28.0 + 50.0) / 200.0) * 1048576.0);
    uint8_t frame[7];
    make_dht20_frame(raw_h, raw_t, 0x18U, frame);
    mock_set_dht20_frame(frame);

    SCH_Init();
    software_timer_init();
    button_init();
    traffic_init();
    global_init();
    lcd_init();
    dht20_init();

    (void)SCH_Add_Task(button_read,        0U,   1U);
    (void)SCH_Add_Task(software_timer_run, 0U,   1U);
    (void)SCH_Add_Task(fsm_system_run,     1U,   2U);
    (void)SCH_Add_Task(lcd_update_task,    5U,  10U);
    (void)SCH_Add_Task(dht20_trigger_task, 50U, 200U);
}

static void press_button_clean(uint8_t btn_idx)
{
    mock_set_button_raw(btn_idx, 1U);
    step_scheduler_ticks(5U); /* 50 ms press (>30 ms debounce) */
    mock_set_button_raw(btn_idx, 0U);
    step_scheduler_ticks(5U); /* 50 ms release */
}

static void long_press_button_clean(uint8_t btn_idx)
{
    mock_set_button_raw(btn_idx, 1U);
    step_scheduler_ticks(108U); /* 1080 ms hold (>30 ms debounce + 1000 ms long press) */
    mock_set_button_raw(btn_idx, 0U);
    step_scheduler_ticks(5U);   /* 50 ms release */
}

static void test_full_auto_manual_tuning_workflow_and_edge_cases(void)
{
    init_full_system();
    SCH_Dispatch_Tasks();

    /* Boot -> AUTO_RED1_GREEN2 (R=5s, G=3s, A=2s) */
    step_scheduler_ticks(2U);
    ASSERT_TRUE(g_status == AUTO_RED1_GREEN2, "starts in AUTO_RED1_GREEN2");
    ASSERT_TRUE(traffic_get(1) == TL_RED && traffic_get(2) == TL_GREEN, "lamps R1-G2");

    /* After 3.0 s -> AUTO_RED1_AMBER2 */
    step_scheduler_ticks(302U);
    ASSERT_TRUE(g_status == AUTO_RED1_AMBER2, "entered AUTO_RED1_AMBER2");
    ASSERT_TRUE(traffic_get(1) == TL_RED && traffic_get(2) == TL_AMBER, "lamps R1-A2");

    /* EDGE CASE: Switch AUTO -> MANUAL RIGHT IN THE MIDDLE OF AMBER! */
    press_button_clean(BTN_MODE);
    ASSERT_TRUE(g_status == MAN_RED1_AMBER2, "context-preserving handoff during AMBER");
    ASSERT_TRUE(traffic_get(1) == TL_RED && traffic_get(2) == TL_AMBER, "lamps preserved R1-A2");

    /* Wait 5 s in Manual -> must HOLD indefinitely (stale Auto timer was cleared!) */
    step_scheduler_ticks(500U);
    ASSERT_TRUE(g_status == MAN_RED1_AMBER2, "Manual holds indefinitely");

    /* Press BTN_INC in MAN_RED1_AMBER2 -> MAN_GREEN1_RED2 */
    press_button_clean(BTN_INC);
    ASSERT_TRUE(g_status == MAN_GREEN1_RED2, "stepped to MAN_GREEN1_RED2");
    ASSERT_TRUE(traffic_get(1) == TL_GREEN && traffic_get(2) == TL_RED, "lamps G1-R2");

    /* Assisted safe swap via BTN_CONFIRM: G1-R2 -> A1-R2 (2s) -> R1-G2 */
    press_button_clean(BTN_CONFIRM);
    ASSERT_TRUE(g_status == MAN_SWAP_TO_G2_AMBER1, "entered safe amber clearance");
    ASSERT_TRUE(traffic_get(1) == TL_AMBER && traffic_get(2) == TL_RED, "lamps A1-R2");
    step_scheduler_ticks(205U);
    ASSERT_TRUE(g_status == MAN_RED1_GREEN2, "completed safe swap to R1-G2");
    ASSERT_TRUE(traffic_get(1) == TL_RED && traffic_get(2) == TL_GREEN, "lamps R1-G2");

    /* Emergency ALL RED via BTN_USER */
    press_button_clean(BTN_USER_IDX);
    ASSERT_TRUE(g_status == MAN_ALL_RED, "emergency ALL RED active");
    ASSERT_TRUE(traffic_get(1) == TL_RED && traffic_get(2) == TL_RED, "both lamps RED");

    /* Transition MANUAL -> TUNING via BTN_MODE */
    press_button_clean(BTN_MODE);
    ASSERT_TRUE(g_status == TUNE_RED, "entered TUNE_RED");
    ASSERT_TRUE(traffic_get(1) == TL_AMBER && traffic_get(2) == TL_AMBER, "maintenance amber ON");
    /* Verify 500 ms blink toggle */
    step_scheduler_ticks(52U);
    ASSERT_TRUE(traffic_get(1) == TL_OFF && traffic_get(2) == TL_OFF, "maintenance amber blinked OFF");

    /* EDGE CASE: Try INVALID timings (R=8, G=3, A=2 -> 8 != 5) and press CONFIRM */
    press_button_clean(BTN_INC); /* 6 */
    press_button_clean(BTN_INC); /* 7 */
    press_button_clean(BTN_INC); /* 8 */
    ASSERT_TRUE(g_tmp_red == 8U, "tmp_red = 8");
    press_button_clean(BTN_CONFIRM);
    ASSERT_TRUE(g_status == TUNE_RED, "invalid config rejected, stayed in TUNE_RED");
    ASSERT_TRUE(g_time_red == 5U && g_time_green == 3U && g_time_amber == 2U, "live config untouched");
    ASSERT_TRUE(strncmp(lcd_get_line(1U), "ERR: R != G + A", 15U) == 0, "LCD displays error toast");

    /* Now fix to VALID timings: R=9, G=6, A=3 -> 9 == 6 + 3 */
    press_button_clean(BTN_INC);  /* R = 9 */
    press_button_clean(BTN_MODE); /* -> TUNE_GREEN */
    ASSERT_TRUE(g_status == TUNE_GREEN, "entered TUNE_GREEN");
    press_button_clean(BTN_INC);  /* G = 4 */
    press_button_clean(BTN_INC);  /* G = 5 */
    press_button_clean(BTN_INC);  /* G = 6 */
    press_button_clean(BTN_MODE); /* -> TUNE_AMBER */
    ASSERT_TRUE(g_status == TUNE_AMBER, "entered TUNE_AMBER");
    press_button_clean(BTN_INC);  /* A = 3 */

    /* Confirm valid timings -> returns to AUTOMATIC with new 9/6/3 durations */
    press_button_clean(BTN_CONFIRM);
    ASSERT_TRUE(g_time_red == 9U && g_time_green == 6U && g_time_amber == 3U, "new config committed");
    ASSERT_TRUE(g_status == AUTO_RED1_GREEN2 || g_status == AUTO_INIT, "returned to AUTO");

    /* Verify new 6 s GREEN2 -> 3 s AMBER2 -> 6 s GREEN1 timing */
    step_scheduler_ticks(595U); /* ~6 s */
    ASSERT_TRUE(g_status == AUTO_RED1_GREEN2, "still in 6s GREEN2 at ~5.95s");
    step_scheduler_ticks(15U);  /* past 6.0 s */
    ASSERT_TRUE(g_status == AUTO_RED1_AMBER2, "switched to 3s AMBER2 after 6s");

    /* Verify Cancel path: AUTO -> MAN -> TUNE_RED -> edit -> TUNE_GREEN -> TUNE_AMBER -> MODE cancels */
    press_button_clean(BTN_MODE); /* -> MANUAL */
    press_button_clean(BTN_MODE); /* -> TUNE_RED */
    press_button_clean(BTN_INC);  /* tmp_red = 10 (unsaved) */
    press_button_clean(BTN_MODE); /* -> TUNE_GREEN */
    press_button_clean(BTN_MODE); /* -> TUNE_AMBER */
    press_button_clean(BTN_MODE); /* -> CANCEL -> AUTO */
    ASSERT_TRUE(g_status == AUTO_RED1_GREEN2 || g_status == AUTO_INIT, "cancelled back to AUTO");
    ASSERT_TRUE(g_time_red == 9U, "unsaved edit discarded");

    /* Verify DHT20 updated automatically via periodic + one-shot tasks */
    ASSERT_TRUE(dht20_get_data()->valid == 1U && dht20_get_data()->temp_x10 == 280, "DHT20 live 28.0C");
    ASSERT_TRUE(mock_get_dual_green_glitches() == 0U, "ZERO physical dual-green glitches");
    ASSERT_TRUE(traffic_get_safety_fault_count() == 0U, "ZERO safety faults");
}

static void test_tuning_bidirectional_auto_balance(void)
{
    init_full_system();
    SCH_Dispatch_Tasks();
    step_scheduler_ticks(2U);

    /* Enter TUNING mode: AUTO -> MANUAL -> TUNE_RED (defaults: R=5, G=3, A=2) */
    press_button_clean(BTN_MODE);
    press_button_clean(BTN_MODE);
    ASSERT_TRUE(g_status == TUNE_RED, "entered TUNE_RED for auto-balance");

    /* Case 1: RED > GREEN + AMBER (R=8, G=3, A=2 -> 8 > 5) => set GREEN = RED - AMBER = 6 */
    press_button_clean(BTN_INC); /* 6 */
    press_button_clean(BTN_INC); /* 7 */
    press_button_clean(BTN_INC); /* 8 */
    ASSERT_TRUE(g_tmp_red == 8U && g_tmp_green == 3U && g_tmp_amber == 2U, "staging R=8,G=3,A=2");

    long_press_button_clean(BTN_CONFIRM);
    ASSERT_TRUE(g_status == TUNE_RED, "stayed in TUNE_RED after R>G+A auto-balance");
    ASSERT_TRUE(g_tmp_red == 8U && g_tmp_green == 6U && g_tmp_amber == 2U,
                "R>G+A balanced GREEN = RED - AMBER (8/6/2)");
    ASSERT_TRUE(strncmp(lcd_get_line(1U), "BAL: G = R - A!", 15U) == 0,
                "LCD toast shows BAL: G = R - A!");

    /* Short-press CONFIRM now commits 8/6/2 and returns to AUTO */
    press_button_clean(BTN_CONFIRM);
    ASSERT_TRUE(g_time_red == 8U && g_time_green == 6U && g_time_amber == 2U, "committed 8/6/2");
    ASSERT_TRUE(g_status == AUTO_RED1_GREEN2 || g_status == AUTO_INIT, "returned to AUTO");

    /* Case 2: RED < GREEN + AMBER (R=8, G=8, A=2 -> 8 < 10) => set RED = GREEN + AMBER = 10 */
    press_button_clean(BTN_MODE); /* -> MANUAL */
    press_button_clean(BTN_MODE); /* -> TUNE_RED */
    press_button_clean(BTN_MODE); /* -> TUNE_GREEN */
    ASSERT_TRUE(g_status == TUNE_GREEN, "entered TUNE_GREEN");
    press_button_clean(BTN_INC);  /* G=7 */
    press_button_clean(BTN_INC);  /* G=8 */
    ASSERT_TRUE(g_tmp_red == 8U && g_tmp_green == 8U && g_tmp_amber == 2U, "staging R=8,G=8,A=2");

    long_press_button_clean(BTN_CONFIRM);
    ASSERT_TRUE(g_status == TUNE_GREEN, "stayed in TUNE_GREEN after R<G+A auto-balance");
    ASSERT_TRUE(g_tmp_red == 10U && g_tmp_green == 8U && g_tmp_amber == 2U,
                "R<G+A balanced RED = GREEN + AMBER (10/8/2)");
    ASSERT_TRUE(strncmp(lcd_get_line(1U), "BAL: R = G + A!", 15U) == 0,
                "LCD toast shows BAL: R = G + A!");

    /* Case 3: Overflow guard when R < G + A and G + A > 99s */
    g_tmp_red   = 10U;
    g_tmp_green = 60U;
    g_tmp_amber = 50U;
    long_press_button_clean(BTN_CONFIRM);
    ASSERT_TRUE(g_tmp_red == 10U && g_tmp_green == 60U && g_tmp_amber == 50U,
                "overflow G+A>99s rejected without corrupting staging");
    ASSERT_TRUE(strncmp(lcd_get_line(1U), "ERR: G+A > 99s!", 15U) == 0,
                "LCD toast shows ERR: G+A > 99s!");
}

static void test_10_minute_stability_stress_test(void)
{
    init_full_system();
    SCH_Dispatch_Tasks();

    /* Simulate 10 full minutes = 600,000 ms = 60,000 scheduler ticks */
    uint32_t max_tasks_seen = 0U;
    for (uint32_t t = 0; t < 60000U; t++) {
        SCH_Update();
        SCH_Dispatch_Tasks();

        /* Assert safety invariant on EVERY SINGLE 10 ms tick */
        ASSERT_TRUE(!(traffic_get(1) == TL_GREEN && traffic_get(2) == TL_GREEN),
                    "dual green invariant violated");
        uint8_t tc = SCH_Get_Task_Count();
        if (tc > max_tasks_seen) {
            max_tasks_seen = tc;
        }
    }

    ASSERT_TRUE(mock_get_dual_green_glitches() == 0U, "0 physical dual-green glitches in 10 min");
    ASSERT_TRUE(max_tasks_seen <= 7U, "zero scheduler task leaks in 10 min");
    ASSERT_TRUE(dht20_get_data()->read_count >= 295U, "DHT20 sampled ~300 times in 10 min");
}

int main(void)
{
    printf("=== CO3009 Traffic Light System Verification Suite ===\n");
    RUN_TEST(test_scheduler_periodic_and_oneshot);
    RUN_TEST(test_scheduler_insert_and_delete_preserves_timing);
    RUN_TEST(test_scheduler_persistent_id_self_cancel_and_limits);
    RUN_TEST(test_software_timer_accuracy);
    RUN_TEST(test_button_debounce_and_long_press);
    RUN_TEST(test_traffic_light_truth_table_and_safety_interlock);
    RUN_TEST(test_dht20_crc_conversion_and_oneshot_scheduler);
    RUN_TEST(test_lcd_autodetect_and_dirty_diff);
    RUN_TEST(test_full_auto_manual_tuning_workflow_and_edge_cases);
    RUN_TEST(test_tuning_bidirectional_auto_balance);
    RUN_TEST(test_10_minute_stability_stress_test);

    printf("=== Summary: %d PASSED, %d FAILED ===\n", g_tests_passed, g_tests_failed);
    return (g_tests_failed == 0) ? 0 : 1;
}

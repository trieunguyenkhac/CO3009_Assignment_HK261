/**
  ******************************************************************************
  * @file    scheduler.c
  * @brief   O(1)-Update Cooperative Scheduler (Relative-Delay Sorted Array).
  ******************************************************************************
  */

#include "scheduler.h"
#include <string.h>

#ifndef UNIT_TEST
#include "stm32f1xx.h"
static inline uint32_t sch_enter_critical(void)
{
    uint32_t primask = __get_PRIMASK();
    __disable_irq();
    return primask;
}
static inline void sch_exit_critical(uint32_t primask)
{
    if (primask == 0U) {
        __enable_irq();
    }
}
#else
static inline uint32_t sch_enter_critical(void) { return 0U; }
static inline void sch_exit_critical(uint32_t primask) { (void)primask; }
#endif

/* Global sorted delta-queue array */
sTask            SCH_tasks_G[SCH_MAX_TASKS];
volatile uint8_t SCH_count = 0U;

static uint32_t s_next_task_id = 1U;
static uint8_t  s_error_code   = SCH_ERR_NONE;

/**
 * @brief Allocate a unique non-zero TaskID not currently active in the table.
 *        Called inside a critical section.
 */
static uint32_t sch_alloc_task_id(void)
{
    uint32_t candidate;
    uint8_t  in_use;

    do {
        candidate = s_next_task_id++;
        if (s_next_task_id == SCH_INVALID_TASK_ID) {
            s_next_task_id = 1U;
        }
        in_use = 0U;
        for (uint8_t i = 0U; i < SCH_count; i++) {
            if (SCH_tasks_G[i].TaskID == candidate) {
                in_use = 1U;
                break;
            }
        }
    } while (in_use != 0U || candidate == SCH_INVALID_TASK_ID);

    return candidate;
}

/**
 * @brief Internal insertion preserving relative-delay delta-queue invariant.
 *        Must be called inside a critical section.
 */
static uint32_t sch_insert_locked(void (*pFunc)(void),
                                  uint32_t delay,
                                  uint32_t period,
                                  uint32_t task_id)
{
    if (pFunc == NULL) {
        s_error_code = SCH_ERR_INVALID_FUNC;
        return SCH_INVALID_TASK_ID;
    }
    if (SCH_count >= SCH_MAX_TASKS) {
        s_error_code = SCH_ERR_TOO_MANY_TASKS;
        return SCH_INVALID_TASK_ID;
    }

    uint32_t remaining = delay;
    uint8_t  pos       = 0U;

    /* Walk sorted queue subtracting preceding relative delays (FIFO tie-break) */
    while (pos < SCH_count && SCH_tasks_G[pos].Delay <= remaining) {
        remaining -= SCH_tasks_G[pos].Delay;
        pos++;
    }

    /* Shift tail elements right by one slot */
    for (uint8_t i = SCH_count; i > pos; i--) {
        SCH_tasks_G[i] = SCH_tasks_G[i - 1U];
    }

    /* Adjust relative delay of the task immediately following the new task */
    if (pos < SCH_count) {
        SCH_tasks_G[pos + 1U].Delay -= remaining;
    }

    /* Populate the new slot */
    SCH_tasks_G[pos].pTask  = pFunc;
    SCH_tasks_G[pos].Delay  = remaining;
    SCH_tasks_G[pos].Period = period;
    SCH_tasks_G[pos].RunMe  = (pos == 0U && remaining == 0U) ? 1U : 0U;
    SCH_tasks_G[pos].TaskID = (task_id != SCH_INVALID_TASK_ID)
                              ? task_id
                              : sch_alloc_task_id();

    SCH_count++;
    return SCH_tasks_G[pos].TaskID;
}

void SCH_Init(void)
{
    uint32_t primask = sch_enter_critical();
    memset(SCH_tasks_G, 0, sizeof(SCH_tasks_G));
    SCH_count      = 0U;
    s_next_task_id = 1U;
    s_error_code   = SCH_ERR_NONE;
    sch_exit_critical(primask);
}

uint32_t SCH_Add_Task(void (*pFunc)(void), uint32_t DELAY, uint32_t PERIOD)
{
    uint32_t primask = sch_enter_critical();
    uint32_t id = sch_insert_locked(pFunc, DELAY, PERIOD, SCH_INVALID_TASK_ID);
    sch_exit_critical(primask);
    return id;
}

uint8_t SCH_Delete_Task(uint32_t taskID)
{
    if (taskID == SCH_INVALID_TASK_ID) {
        s_error_code = SCH_ERR_TASK_NOT_FOUND;
        return SCH_RETURN_ERROR;
    }

    uint32_t primask = sch_enter_critical();
    uint8_t  found   = 0U;
    uint8_t  idx     = 0U;

    for (uint8_t i = 0U; i < SCH_count; i++) {
        if (SCH_tasks_G[i].TaskID == taskID) {
            idx   = i;
            found = 1U;
            break;
        }
    }

    if (found == 0U) {
        s_error_code = SCH_ERR_TASK_NOT_FOUND;
        sch_exit_critical(primask);
        return SCH_RETURN_ERROR;
    }

    uint32_t deleted_delay = SCH_tasks_G[idx].Delay;
    uint8_t  deleted_runme = SCH_tasks_G[idx].RunMe;

    /* Preserve absolute firing time of the successor task */
    if ((idx + 1U) < SCH_count) {
        SCH_tasks_G[idx + 1U].Delay += deleted_delay;
        if (idx == 0U && deleted_runme > 0U && SCH_tasks_G[1].Delay == 0U) {
            SCH_tasks_G[1].RunMe = 1U;
        }
    }

    /* Compact array left */
    for (uint8_t i = idx; (i + 1U) < SCH_count; i++) {
        SCH_tasks_G[i] = SCH_tasks_G[i + 1U];
    }

    SCH_count--;
    memset(&SCH_tasks_G[SCH_count], 0, sizeof(sTask));

    sch_exit_critical(primask);
    return SCH_RETURN_OK;
}

void SCH_Update(void)
{
    /* Strictly O(1): only inspect head element SCH_tasks_G[0] */
    if (SCH_count == 0U) {
        return;
    }
    if (SCH_tasks_G[0].Delay > 0U) {
        SCH_tasks_G[0].Delay--;
    }
    if (SCH_tasks_G[0].Delay == 0U) {
        SCH_tasks_G[0].RunMe = 1U;
    }
}

void SCH_Dispatch_Tasks(void)
{
    while (1) {
        uint32_t primask = sch_enter_critical();

        if (SCH_count == 0U || SCH_tasks_G[0].RunMe == 0U) {
            sch_exit_critical(primask);
            break;
        }

        /* Pop head task */
        sTask current = SCH_tasks_G[0];

        for (uint8_t i = 0U; (i + 1U) < SCH_count; i++) {
            SCH_tasks_G[i] = SCH_tasks_G[i + 1U];
        }
        SCH_count--;
        memset(&SCH_tasks_G[SCH_count], 0, sizeof(sTask));

        /* Propagate ready flag to any chained task sharing the exact same tick */
        if (SCH_count > 0U && SCH_tasks_G[0].Delay == 0U) {
            SCH_tasks_G[0].RunMe = 1U;
        }

        /* Re-schedule periodic task preserving its persistent TaskID;
         * one-shot tasks (Period == 0) are NOT re-inserted (auto-deleted). */
        if (current.Period > 0U) {
            (void)sch_insert_locked(current.pTask,
                                    current.Period,
                                    current.Period,
                                    current.TaskID);
        }

        sch_exit_critical(primask);

        /* Execute task outside critical section so TIM2 ticks remain responsive */
        if (current.pTask != NULL) {
            current.pTask();
        }
    }
}

uint8_t SCH_Get_Task_Count(void)
{
    return SCH_count;
}

uint8_t SCH_Get_Error_Code(void)
{
    return s_error_code;
}

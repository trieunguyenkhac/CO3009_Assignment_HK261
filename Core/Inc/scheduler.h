/**
  ******************************************************************************
  * @file    scheduler.h
  * @brief   Cooperative O(1)-Update Scheduler using a Relative-Delay Sorted Array.
  *          Supports periodic tasks, one-shot tasks (PERIOD == 0), dynamic task
  *          deletion by persistent TaskID, and ISR-safe critical sections.
  ******************************************************************************
  */

#ifndef INC_SCHEDULER_H_
#define INC_SCHEDULER_H_

#include <stdint.h>
#include <stddef.h>

/* Maximum concurrent scheduled tasks (no dynamic heap allocation) */
#define SCH_MAX_TASKS           40U

/* Reserved TaskID returned on error (table full or NULL callback) */
#define SCH_INVALID_TASK_ID     0U

/* Return codes for SCH_Delete_Task */
#define SCH_RETURN_ERROR        0U
#define SCH_RETURN_OK           1U

/* Scheduler tick period in milliseconds (matches TIM2 10 ms interrupt) */
#define SCH_TICK_MS             10U

/* Diagnostic error codes */
#define SCH_ERR_NONE            0U
#define SCH_ERR_TOO_MANY_TASKS  1U
#define SCH_ERR_INVALID_FUNC    2U
#define SCH_ERR_TASK_NOT_FOUND  3U

typedef struct {
    void     (*pTask)(void);   /* Pointer to task callback function            */
    uint32_t Delay;            /* Relative delay in ticks from preceding task  */
    uint32_t Period;           /* Repeat period in ticks; 0 = one-shot task    */
    uint8_t  RunMe;            /* Ready flag incremented/set when Delay == 0   */
    uint32_t TaskID;           /* Persistent unique identifier (>= 1)          */
} sTask;

/* Exposed for STM32CubeIDE Live Expressions and unit test inspection */
extern sTask            SCH_tasks_G[SCH_MAX_TASKS];
extern volatile uint8_t SCH_count;

/**
 * @brief Initialize scheduler state and clear all task slots. O(SCH_MAX_TASKS).
 */
void SCH_Init(void);

/**
 * @brief Insert a task into the relative-delay sorted array. O(n).
 * @param pFunc   Callback function pointer (must be non-NULL).
 * @param DELAY   Initial delay in scheduler ticks (1 tick = 10 ms).
 * @param PERIOD  Repeat interval in ticks; 0 indicates a one-shot task.
 * @return        Unique TaskID (>= 1), or SCH_INVALID_TASK_ID (0) on error.
 */
uint32_t SCH_Add_Task(void (*pFunc)(void), uint32_t DELAY, uint32_t PERIOD);

/**
 * @brief Delete a scheduled task by its persistent TaskID while preserving
 *        exact firing times of all subsequent tasks. O(n).
 * @param taskID  Task identifier returned by SCH_Add_Task.
 * @return        SCH_RETURN_OK (1) if deleted, SCH_RETURN_ERROR (0) if not found.
 */
uint8_t SCH_Delete_Task(uint32_t taskID);

/**
 * @brief Timer ISR tick handler — strictly O(1). Only inspects SCH_tasks_G[0].
 *        Must be called every SCH_TICK_MS (10 ms) from TIM2 interrupt callback.
 */
void SCH_Update(void);

/**
 * @brief Dispatch all ready tasks (RunMe > 0) from main while(1) loop.
 *        Periodic tasks (Period > 0) are automatically re-inserted preserving
 *        TaskID; one-shot tasks (Period == 0) are deleted after executing once.
 */
void SCH_Dispatch_Tasks(void);

/**
 * @brief Get current number of active scheduled tasks.
 */
uint8_t SCH_Get_Task_Count(void);

/**
 * @brief Get last scheduler diagnostic error code.
 */
uint8_t SCH_Get_Error_Code(void);

#endif /* INC_SCHEDULER_H_ */

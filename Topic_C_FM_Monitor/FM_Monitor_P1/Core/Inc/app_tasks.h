#ifndef APP_TASKS_H
#define APP_TASKS_H

#include <stdint.h>

/* Creates the P1 static tasks.
 * Call this immediately after HAL_Init(), before any long peripheral init, so
 * the FreeRTOS task lists exist before the first SysTick interrupt fires. */
void AppTasks_Create(void);

/* Starts the FreeRTOS scheduler. This function does not return. */
void AppTasks_Start(void);

/* Last values sampled by TaskMon (diagnostics only). */
extern volatile uint32_t g_app_free_heap;
extern volatile uint32_t g_app_min_heap;
extern volatile uint32_t g_app_task_count;
extern volatile uint32_t g_app_min_stack_sys;

#endif /* APP_TASKS_H */

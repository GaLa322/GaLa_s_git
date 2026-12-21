#include "app_tasks.h"
#include "app_config.h"
#include "cli.h"
#include "comm.h"
#include "main.h"
#include "p7.h"
#include "FreeRTOS.h"
#include "task.h"

#include <stddef.h>

/* Static idle task memory (configSUPPORT_STATIC_ALLOCATION = 1). */
static StaticTask_t s_idle_tcb;
static StackType_t s_idle_stack[configMINIMAL_STACK_SIZE];

/* Static application task memory: no heap allocation for task stacks. */
static StaticTask_t s_sys_tcb;
static StackType_t s_sys_stack[APP_TASK_SYS_STACK];
static StaticTask_t s_cli_tcb;
static StackType_t s_cli_stack[APP_TASK_CLI_STACK];
static StaticTask_t s_mon_tcb;
static StackType_t s_mon_stack[APP_TASK_MON_STACK];
static StaticTask_t s_comm_tcb;
static StackType_t s_comm_stack[APP_TASK_COMM_STACK];
static StaticTask_t s_scan_tcb;
static StackType_t s_scan_stack[APP_TASK_SCAN_STACK];
static StaticTask_t s_store_tcb;
static StackType_t s_store_stack[APP_TASK_STORE_STACK];
static TaskHandle_t s_handles[APP_HB_COUNT];

volatile uint32_t g_app_free_heap;
volatile uint32_t g_app_min_heap;
volatile uint32_t g_app_task_count;
volatile uint32_t g_app_min_stack_sys;
volatile uint32_t g_app_min_stack_all;

static void TaskSys(void *argument)
{
    TickType_t last_wake = xTaskGetTickCount();

    (void)argument;
    for (;;)
    {
        P7_Heartbeat(APP_HB_SYS);
        HAL_GPIO_TogglePin(LED_GPIO_Port, LED_Pin);
        g_app_min_stack_sys = (uint32_t)uxTaskGetStackHighWaterMark(NULL);
        if (P7_AllAlive() != 0U)
        {
            P7_WatchdogFeed();
            P7_ClearHeartbeats();
        }
        vTaskDelayUntil(&last_wake, pdMS_TO_TICKS(APP_LED_PERIOD_MS));
    }
}

static void TaskMon(void *argument)
{
    TickType_t last_wake = xTaskGetTickCount();
    uint32_t ticks = 0U;

    (void)argument;
    for (;;)
    {
        uint32_t i;
        uint32_t min_stack = 0xFFFFFFFFUL;

        P7_Heartbeat(APP_HB_MON);
        for (i = 0U; i < (uint32_t)APP_HB_COUNT; i++)
        {
            uint32_t value = (uint32_t)uxTaskGetStackHighWaterMark(s_handles[i]);

            if (value < min_stack) { min_stack = value; }
        }
        g_app_min_stack_all = min_stack;
        if ((ticks % 5U) == 0U)
        {
            g_app_task_count = (uint32_t)uxTaskGetNumberOfTasks();
        }
        if ((ticks % 60U) == 0U)
        {
            P7_PrintStats(min_stack);
        }
        ticks++;
        vTaskDelayUntil(&last_wake, pdMS_TO_TICKS(APP_MON_PERIOD_MS));
    }
}

void AppTasks_Create(void)
{
    TaskHandle_t handle;

    handle = xTaskCreateStatic(TaskSys, "sys", APP_TASK_SYS_STACK, NULL,
                               APP_TASK_SYS_PRIO, s_sys_stack, &s_sys_tcb);
    if (handle == NULL)
    {
        Error_Handler();
    }
    s_handles[APP_HB_SYS] = handle;

    handle = xTaskCreateStatic(Cli_Task, "cli", APP_TASK_CLI_STACK, NULL,
                               APP_TASK_CLI_PRIO, s_cli_stack, &s_cli_tcb);
    if (handle == NULL)
    {
        Error_Handler();
    }
    s_handles[APP_HB_CLI] = handle;

    handle = xTaskCreateStatic(TaskMon, "mon", APP_TASK_MON_STACK, NULL,
                               APP_TASK_MON_PRIO, s_mon_stack, &s_mon_tcb);
    if (handle == NULL)
    {
        Error_Handler();
    }
    s_handles[APP_HB_MON] = handle;

    handle = xTaskCreateStatic(Comm_Task, "comm", APP_TASK_COMM_STACK, NULL,
                               APP_TASK_COMM_PRIO, s_comm_stack, &s_comm_tcb);
    if (handle == NULL)
    {
        Error_Handler();
    }
    s_handles[APP_HB_COMM] = handle;

    handle = xTaskCreateStatic(P7_Scan_Task, "scan", APP_TASK_SCAN_STACK, NULL,
                               APP_TASK_SCAN_PRIO, s_scan_stack, &s_scan_tcb);
    if (handle == NULL)
    {
        Error_Handler();
    }
    s_handles[APP_HB_SCAN] = handle;

    handle = xTaskCreateStatic(P7_Storage_Task, "store", APP_TASK_STORE_STACK, NULL,
                               APP_TASK_STORE_PRIO, s_store_stack, &s_store_tcb);
    if (handle == NULL)
    {
        Error_Handler();
    }
    s_handles[APP_HB_STORE] = handle;
}

void AppTasks_Start(void)
{
    P7_StartWatchdog();
    vTaskStartScheduler();

    /* The scheduler only returns if there was insufficient heap. */
    Error_Handler();
}

/* ---------------------------------------------------------------- hooks */

/* 本项目只用 xTaskCreateStatic + 静态 TCB/栈，不提供动态堆。
   下面两个符号是 FreeRTOS 内核链接时仍会引用的最小桩，任何调用都返回失败。 */
void *pvPortMalloc(size_t size)
{
    (void)size;
    return NULL;
}

void vPortFree(void *pointer)
{
    (void)pointer;
}

void vApplicationGetIdleTaskMemory(StaticTask_t **ppxIdleTaskTCBBuffer,
                                   StackType_t **ppxIdleTaskStackBuffer,
                                   uint32_t *pulIdleTaskStackSize)
{
    *ppxIdleTaskTCBBuffer = &s_idle_tcb;
    *ppxIdleTaskStackBuffer = s_idle_stack;
    *pulIdleTaskStackSize = configMINIMAL_STACK_SIZE;
}

/* FreeRTOS tick hook: keep HAL_GetTick() alive for HAL timeouts. */
void vApplicationTickHook(void)
{
    HAL_IncTick();
}

void vApplicationMallocFailedHook(void)
{
    __disable_irq();
    for (;;)
    {
    }
}

void vApplicationStackOverflowHook(TaskHandle_t xTask, char *pcTaskName)
{
    (void)xTask;
    (void)pcTaskName;
    __disable_irq();
    for (;;)
    {
    }
}

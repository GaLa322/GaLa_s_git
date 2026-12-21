#include "p7.h"
#include "app_config.h"
#include "bsp_uart.h"
#include "cli.h"
#include "comm.h"
#include "config_store.h"
#include "log_store.h"
#include "tiny_snprintf.h"
#include "FreeRTOS.h"
#include "task.h"

#include <stdio.h>
#include <string.h>

#define snprintf Tiny_Snprintf

#define P7_Q_DEPTH        2U
#define P7_IWDG_RELOAD    2500U   /* LSI 40 kHz / 64 = 625 Hz -> 4 s */

typedef struct
{
    ScanReport item[P7_Q_DEPTH];
    uint8_t head;
    uint8_t tail;
    uint8_t count;
} P7_ReportQueue;

static P7_ReportQueue s_store_q;
static P7_ReportQueue s_comm_q;
static volatile uint32_t s_hb_mask;
static volatile uint8_t s_i2c_busy;
static volatile uint8_t s_scan_request;
static const char *s_reset_cause = "?";
static volatile uint32_t s_scan_ms;
static volatile uint32_t s_drop_count;
static volatile uint32_t s_scan_count;
static volatile uint8_t s_last_peaks;

static uint8_t P7_QueuePush(P7_ReportQueue *q, const ScanReport *report)
{
    uint8_t ok = 1U;

    taskENTER_CRITICAL();
    if (q->count >= P7_Q_DEPTH)
    {
        q->head = (uint8_t)((q->head + 1U) % P7_Q_DEPTH);
        q->count--;
        s_drop_count++;
        ok = 0U;
    }
    q->item[q->tail] = *report;
    q->tail = (uint8_t)((q->tail + 1U) % P7_Q_DEPTH);
    q->count++;
    taskEXIT_CRITICAL();
    return ok;
}

static uint8_t P7_QueuePop(P7_ReportQueue *q, ScanReport *report)
{
    uint8_t ok = 0U;

    taskENTER_CRITICAL();
    if (q->count != 0U)
    {
        *report = q->item[q->head];
        q->head = (uint8_t)((q->head + 1U) % P7_Q_DEPTH);
        q->count--;
        ok = 1U;
    }
    taskEXIT_CRITICAL();
    return ok;
}

void P7_Init(void)
{
    uint32_t csr = RCC->CSR;

    if ((csr & RCC_CSR_IWDGRSTF) != 0U) { s_reset_cause = "IWDG"; }
    else if ((csr & RCC_CSR_SFTRSTF) != 0U) { s_reset_cause = "SW"; }
    else if ((csr & RCC_CSR_PORRSTF) != 0U) { s_reset_cause = "POR"; }
    else if ((csr & RCC_CSR_PINRSTF) != 0U) { s_reset_cause = "PIN"; }
    RCC->CSR |= RCC_CSR_RMVF;

    (void)memset(&s_store_q, 0, sizeof(s_store_q));
    (void)memset(&s_comm_q, 0, sizeof(s_comm_q));
    s_hb_mask = 0U;
    s_i2c_busy = 0U;
    s_scan_request = 0U;
    s_scan_ms = 0U;
    s_drop_count = 0U;
    s_scan_count = 0U;
    s_last_peaks = 0U;
}

const char *P7_ResetCause(void)
{
    return s_reset_cause;
}

void P7_StartWatchdog(void)
{
    IWDG->KR = 0x5555U;              /* 解锁配置 */
    IWDG->PR = 0x04U;                /* 64 分频 */
    IWDG->RLR = P7_IWDG_RELOAD;      /* 约 4 s 超时 */
    IWDG->KR = 0xAAAAU;              /* 先重装一次 */
    IWDG->KR = 0xCCCCU;              /* 启动 */
}

void P7_WatchdogFeed(void)
{
    IWDG->KR = 0xAAAAU;
}

void P7_Heartbeat(uint32_t id)
{
    taskENTER_CRITICAL();
    s_hb_mask |= (1UL << id);
    taskEXIT_CRITICAL();
}

uint8_t P7_AllAlive(void)
{
    const uint32_t all = (1UL << APP_HB_COUNT) - 1UL;
    uint32_t mask;

    taskENTER_CRITICAL();
    mask = s_hb_mask;
    taskEXIT_CRITICAL();
    return (uint8_t)((mask & all) == all);
}

void P7_ClearHeartbeats(void)
{
    taskENTER_CRITICAL();
    s_hb_mask = 0UL;
    taskEXIT_CRITICAL();
}

uint8_t P7_I2cTake(uint32_t timeout_ms)
{
    TickType_t start = xTaskGetTickCount();

    for (;;)
    {
        taskENTER_CRITICAL();
        if (s_i2c_busy == 0U)
        {
            s_i2c_busy = 1U;
            taskEXIT_CRITICAL();
            return 1U;
        }
        taskEXIT_CRITICAL();
        if ((timeout_ms == 0U) ||
            ((xTaskGetTickCount() - start) >= pdMS_TO_TICKS(timeout_ms)))
        {
            return 0U;
        }
        vTaskDelay(1U);
    }
}

void P7_I2cGive(void)
{
    taskENTER_CRITICAL();
    s_i2c_busy = 0U;
    taskEXIT_CRITICAL();
}

void P7_RequestScan(void)
{
    taskENTER_CRITICAL();
    s_scan_request = 1U;
    taskEXIT_CRITICAL();
}

uint8_t P7_PopComm(ScanReport *report)
{
    return P7_QueuePop(&s_comm_q, report);
}

uint8_t P7_PopStore(ScanReport *report)
{
    return P7_QueuePop(&s_store_q, report);
}

uint8_t P7_CommCount(void)
{
    return s_comm_q.count;
}

uint8_t P7_StoreCount(void)
{
    return s_store_q.count;
}

void P7_Scan_Task(void *argument)
{
    TickType_t last_run = xTaskGetTickCount();

    (void)argument;
    for (;;)
    {
        uint32_t period = Config_Get()->scan_period_s;
        uint8_t requested;

        if (period < 60U) { period = 60U; }
        taskENTER_CRITICAL();
        requested = s_scan_request;
        s_scan_request = 0U;
        taskEXIT_CRITICAL();

        if ((requested != 0U) ||
            ((xTaskGetTickCount() - last_run) >= pdMS_TO_TICKS(period * 1000U)))
        {
            if (P7_I2cTake(3000U) != 0U)
            {
                ScanReport report;
                TickType_t started = xTaskGetTickCount();
                HAL_StatusTypeDef result;

                result = Scan_RunOnce(&report);
                s_scan_ms = (uint32_t)((xTaskGetTickCount() - started) *
                                       portTICK_PERIOD_MS);
                P7_I2cGive();
                last_run = xTaskGetTickCount();
                if (result == HAL_OK)
                {
                    s_scan_count++;
                    s_last_peaks = report.peak_count;
                    Cli_PrintScanReport(&report);
                    (void)P7_QueuePush(&s_store_q, &report);
                    (void)P7_QueuePush(&s_comm_q, &report);
                }
                else
                {
                    BspUart_Write("\r\nscan failed: check TEA5767/I2C");
                }
            }
            else
            {
                BspUart_Write("\r\nscan busy: I2C not available");
            }
        }
        P7_Heartbeat(APP_HB_SCAN);
        vTaskDelay(pdMS_TO_TICKS(50U));
    }
}

void P7_Storage_Task(void *argument)
{
    ScanReport report;
    uint8_t i;

    (void)argument;
    for (;;)
    {
        P7_Heartbeat(APP_HB_STORE);
        if (P7_PopStore(&report) != 0U)
        {
            (void)LogStore_Append(LOG_TYPE_SCAN, &report, sizeof(report));
            for (i = 0U; i < report.peak_count; i++)
            {
                (void)LogStore_Append(LOG_TYPE_EVENT, &report.peaks[i],
                                      sizeof(ScanPeak));
                P7_Heartbeat(APP_HB_STORE);
            }
        }
        else
        {
            vTaskDelay(pdMS_TO_TICKS(100U));
        }
    }
}

void P7_PrintStats(uint32_t min_stack)
{
    char line[160];

    (void)snprintf(line, sizeof(line),
                   "\r\nstats up=%lu s scan=%lu ms peaks=%u scans=%lu "
                   "storeq=%u commq=%u drops=%lu minstk=%lu reset=%s",
                   (unsigned long)(HAL_GetTick() / 1000U),
                   (unsigned long)s_scan_ms, (unsigned)s_last_peaks,
                   (unsigned long)s_scan_count, (unsigned)s_store_q.count,
                   (unsigned)s_comm_q.count, (unsigned long)s_drop_count,
                   (unsigned long)min_stack, s_reset_cause);
    BspUart_Write(line);
}

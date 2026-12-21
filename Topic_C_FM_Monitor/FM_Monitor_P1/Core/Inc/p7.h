#ifndef P7_H
#define P7_H

#include "main.h"
#include "sweep.h"
#include <stdint.h>

/* 任务心跳位；TaskSys 只有收齐全部位才喂独立看门狗。 */
typedef enum
{
    APP_HB_SYS = 0,
    APP_HB_CLI,
    APP_HB_MON,
    APP_HB_COMM,
    APP_HB_SCAN,
    APP_HB_STORE,
    APP_HB_COUNT
} AppHeartbeat;

void P7_Init(void);
void P7_StartWatchdog(void);
void P7_WatchdogFeed(void);
void P7_Heartbeat(uint32_t id);
uint8_t P7_AllAlive(void);
void P7_ClearHeartbeats(void);
const char *P7_ResetCause(void);

uint8_t P7_I2cTake(uint32_t timeout_ms);
void P7_I2cGive(void);

void P7_RequestScan(void);
void P7_Scan_Task(void *argument);
void P7_Storage_Task(void *argument);

uint8_t P7_PopComm(ScanReport *report);
uint8_t P7_PopStore(ScanReport *report);
uint8_t P7_CommCount(void);
uint8_t P7_StoreCount(void);

void P7_PrintStats(uint32_t min_stack);

#endif /* P7_H */

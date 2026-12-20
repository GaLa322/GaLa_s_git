#ifndef COMM_H
#define COMM_H

#include "main.h"
#include "sweep.h"
#include <stdint.h>

void Comm_Init(void);
void Comm_Task(void *argument);

HAL_StatusTypeDef Comm_Connect(void);
void Comm_Disconnect(void);
uint8_t Comm_IsConnected(void);
const char *Comm_LastError(void);

/* Queue the latest scan report for the next connected uplink. */
void Comm_NotifyScan(const ScanReport *report);

/* Send one raw line; used by the CLI `net send` debug command. */
HAL_StatusTypeDef Comm_SendText(const char *text);

#endif /* COMM_H */

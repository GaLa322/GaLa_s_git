#ifndef COMM_H
#define COMM_H

#include "main.h"
#include <stdint.h>

void Comm_Init(void);
void Comm_Task(void *argument);

/* 只置请求标志：真正的 ESP01 访问全部由 CommTask 串行执行。 */
void Comm_RequestConnect(void);
void Comm_RequestDisconnect(void);

uint8_t Comm_IsConnected(void);
const char *Comm_LastError(void);

#endif /* COMM_H */

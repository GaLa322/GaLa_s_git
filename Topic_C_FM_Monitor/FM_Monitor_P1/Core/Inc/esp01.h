#ifndef ESP01_H
#define ESP01_H

#include "main.h"
#include <stdint.h>

#define ESP01_LINE_MAX 192U

HAL_StatusTypeDef ESP01_Init(void);
void ESP01_OnRxComplete(void);
void ESP01_OnError(void);

HAL_StatusTypeDef ESP01_Test(uint32_t timeout_ms);
HAL_StatusTypeDef ESP01_Reset(uint32_t timeout_ms);
HAL_StatusTypeDef ESP01_ConnectWiFi(const char *ssid, const char *password,
                                    uint32_t timeout_ms);
HAL_StatusTypeDef ESP01_ConnectTcp(const char *host, uint16_t port,
                                   uint32_t timeout_ms);
HAL_StatusTypeDef ESP01_CloseTcp(uint32_t timeout_ms);
HAL_StatusTypeDef ESP01_SendLine(const char *line, uint32_t timeout_ms);

/* 1 = a complete line was returned, 0 = timeout/no line. */
int ESP01_ReadLine(char *out, uint16_t size, uint32_t timeout_ms);

#endif /* ESP01_H */

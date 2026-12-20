#ifndef BSP_UART_H
#define BSP_UART_H

#include <stdint.h>

/* USART2 is the debug console (PA2/PA3, 115200 8N1). */
void BspUart_Init(void);

/* Non-blocking read of one byte from the RX ring; returns -1 if empty. */
int BspUart_ReadChar(void);

/* Blocking writes. P1 only the CLI task and the startup banner transmit. */
void BspUart_WriteChar(char c);
void BspUart_Write(const char *text);
void BspUart_WriteBuf(const uint8_t *data, uint16_t len);

#endif /* BSP_UART_H */

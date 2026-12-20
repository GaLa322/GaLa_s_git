#include "bsp_uart.h"
#include "app_config.h"
#include "esp01.h"
#include "usart.h"
#include <string.h>

static uint8_t s_rx_buf[APP_UART_RX_SIZE];
static volatile uint16_t s_rx_head;
static volatile uint16_t s_rx_tail;
static uint8_t s_rx_byte;

void BspUart_Init(void)
{
    s_rx_head = 0U;
    s_rx_tail = 0U;

    /* USART2 is below configMAX_SYSCALL_INTERRUPT_PRIORITY (5). */
    HAL_NVIC_SetPriority(USART2_IRQn, 6U, 0U);
    HAL_NVIC_EnableIRQ(USART2_IRQn);
    (void)HAL_UART_Receive_IT(&huart2, &s_rx_byte, 1U);
}

int BspUart_ReadChar(void)
{
    int value = -1;

    if (s_rx_tail != s_rx_head)
    {
        value = (int)s_rx_buf[s_rx_tail];
        s_rx_tail = (uint16_t)((s_rx_tail + 1U) & APP_UART_RX_MASK);
    }
    return value;
}

void BspUart_WriteChar(char c)
{
    uint8_t byte = (uint8_t)c;
    (void)HAL_UART_Transmit(&huart2, &byte, 1U, 100U);
}

void BspUart_Write(const char *text)
{
    if (text == NULL)
    {
        return;
    }
    (void)HAL_UART_Transmit(&huart2, (uint8_t *)text,
                            (uint16_t)strlen(text), 100U);
}

void BspUart_WriteBuf(const uint8_t *data, uint16_t len)
{
    if ((data == NULL) || (len == 0U))
    {
        return;
    }
    (void)HAL_UART_Transmit(&huart2, (uint8_t *)data, len, 100U);
}

/* HAL callback: one byte received on USART2. Runs in interrupt context. */
void HAL_UART_RxCpltCallback(UART_HandleTypeDef *huart)
{
    if (huart->Instance == USART1)
    {
        ESP01_OnRxComplete();
        return;
    }
    if (huart->Instance == USART2)
    {
        uint16_t next = (uint16_t)((s_rx_head + 1U) & APP_UART_RX_MASK);

        if (next != s_rx_tail)
        {
            s_rx_buf[s_rx_head] = s_rx_byte;
            s_rx_head = next;
        }
        (void)HAL_UART_Receive_IT(&huart2, &s_rx_byte, 1U);
    }
}

/* Keep the console alive after overrun/framing/noise errors. */
void HAL_UART_ErrorCallback(UART_HandleTypeDef *huart)
{
    if (huart->Instance == USART1)
    {
        ESP01_OnError();
        return;
    }
    if (huart->Instance == USART2)
    {
        __HAL_UART_CLEAR_OREFLAG(huart);
        huart->ErrorCode = HAL_UART_ERROR_NONE;
        (void)HAL_UART_Receive_IT(&huart2, &s_rx_byte, 1U);
    }
}

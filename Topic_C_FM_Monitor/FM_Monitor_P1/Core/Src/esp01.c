#include "esp01.h"
#include "app_config.h"
#include "p7.h"
#include "usart.h"
#include "tiny_snprintf.h"
#include "FreeRTOS.h"
#include "task.h"

#include <stdio.h>
#include <string.h>

#define snprintf Tiny_Snprintf

static uint8_t s_rx_buf[APP_ESP_RX_SIZE];
static volatile uint16_t s_rx_head;
static volatile uint16_t s_rx_tail;
static uint8_t s_rx_byte;

static void ESP01_FlushRx(void)
{
    s_rx_tail = s_rx_head;
}

static int ESP01_GetChar(void)
{
    int value = -1;

    if (s_rx_tail != s_rx_head)
    {
        value = (int)s_rx_buf[s_rx_tail];
        s_rx_tail = (uint16_t)((s_rx_tail + 1U) & APP_ESP_RX_MASK);
    }
    return value;
}

HAL_StatusTypeDef ESP01_Init(void)
{
    s_rx_head = 0U;
    s_rx_tail = 0U;

    HAL_NVIC_SetPriority(USART1_IRQn, 6U, 0U);
    HAL_NVIC_EnableIRQ(USART1_IRQn);
    if (HAL_UART_Receive_IT(&huart1, &s_rx_byte, 1U) != HAL_OK)
    {
        return HAL_ERROR;
    }
    return HAL_OK;
}

void ESP01_OnRxComplete(void)
{
    uint16_t next = (uint16_t)((s_rx_head + 1U) & APP_ESP_RX_MASK);

    if (next != s_rx_tail)
    {
        s_rx_buf[s_rx_head] = s_rx_byte;
        s_rx_head = next;
    }
    (void)HAL_UART_Receive_IT(&huart1, &s_rx_byte, 1U);
}

void ESP01_OnError(void)
{
    __HAL_UART_CLEAR_OREFLAG(&huart1);
    huart1.ErrorCode = HAL_UART_ERROR_NONE;
    (void)HAL_UART_Receive_IT(&huart1, &s_rx_byte, 1U);
}

int ESP01_ReadLine(char *out, uint16_t size, uint32_t timeout_ms)
{
    uint32_t start = HAL_GetTick();
    uint16_t pos = 0U;

    if ((out == NULL) || (size == 0U))
    {
        return 0;
    }

    for (;;)
    {
        int c = ESP01_GetChar();

        P7_Heartbeat(APP_HB_COMM);
        if (c >= 0)
        {
            if (c == '\n')
            {
                out[pos] = '\0';
                if ((pos > 0U) && (out[pos - 1U] == '\r'))
                {
                    out[pos - 1U] = '\0';
                }
                return 1;
            }
            if (pos < (size - 1U))
            {
                out[pos++] = (char)c;
            }
        }
        else if ((HAL_GetTick() - start) >= timeout_ms)
        {
            return 0;
        }
        else
        {
            vTaskDelay(pdMS_TO_TICKS(10U));
        }
    }
}

static HAL_StatusTypeDef ESP01_SendRaw(const char *text)
{
    if (text == NULL)
    {
        return HAL_ERROR;
    }
    return HAL_UART_Transmit(&huart1, (uint8_t *)text,
                             (uint16_t)strlen(text), 1000U);
}

static HAL_StatusTypeDef ESP01_WaitFor(const char *token, uint32_t timeout_ms)
{
    uint32_t start = HAL_GetTick();
    char line[ESP01_LINE_MAX];

    while ((HAL_GetTick() - start) < timeout_ms)
    {
        if (ESP01_ReadLine(line, sizeof(line), 100U) != 0)
        {
            if (strstr(line, token) != NULL)
            {
                return HAL_OK;
            }
            if ((strstr(line, "ERROR") != NULL) ||
                (strstr(line, "FAIL") != NULL))
            {
                return HAL_ERROR;
            }
        }
    }
    return HAL_TIMEOUT;
}

static HAL_StatusTypeDef ESP01_WaitPrompt(uint32_t timeout_ms)
{
    uint32_t start = HAL_GetTick();

    while ((HAL_GetTick() - start) < timeout_ms)
    {
        int c = ESP01_GetChar();

        P7_Heartbeat(APP_HB_COMM);
        if (c == '>')
        {
            return HAL_OK;
        }
        if (c < 0)
        {
            vTaskDelay(pdMS_TO_TICKS(10U));
        }
    }
    return HAL_TIMEOUT;
}

static HAL_StatusTypeDef ESP01_Command(const char *command, const char *token,
                                       uint32_t timeout_ms)
{
    ESP01_FlushRx();
    if (ESP01_SendRaw(command) != HAL_OK)
    {
        return HAL_ERROR;
    }
    if (ESP01_SendRaw("\r\n") != HAL_OK)
    {
        return HAL_ERROR;
    }
    return ESP01_WaitFor(token, timeout_ms);
}

/* Some AT commands return intermediate lines (WIFI CONNECTED, CONNECT) before
 * the final OK; this helper only changes the send/receive boilerplate. */
static HAL_StatusTypeDef ESP01_WaitForAfterSend(const char *command,
                                                uint32_t timeout_ms)
{
    ESP01_FlushRx();
    if (ESP01_SendRaw(command) != HAL_OK)
    {
        return HAL_ERROR;
    }
    if (ESP01_SendRaw("\r\n") != HAL_OK)
    {
        return HAL_ERROR;
    }
    return ESP01_WaitFor("OK", timeout_ms);
}

HAL_StatusTypeDef ESP01_Test(uint32_t timeout_ms)
{
    (void)ESP01_Command("ATE0", "OK", 1000U);
    return ESP01_Command("AT", "OK", timeout_ms);
}

HAL_StatusTypeDef ESP01_Reset(uint32_t timeout_ms)
{
    ESP01_FlushRx();
    if (ESP01_SendRaw("AT+RST\r\n") != HAL_OK)
    {
        return HAL_ERROR;
    }
    vTaskDelay(pdMS_TO_TICKS(500U));
    return ESP01_WaitFor("ready", timeout_ms);
}

HAL_StatusTypeDef ESP01_ConnectWiFi(const char *ssid, const char *password,
                                    uint32_t timeout_ms)
{
    char command[160];

    if ((ssid == NULL) || (password == NULL) ||
        (strlen(ssid) >= 32U) || (strlen(password) >= 64U))
    {
        return HAL_ERROR;
    }

    if (ESP01_Command("AT+CWMODE=1", "OK", 2000U) != HAL_OK)
    {
        return HAL_ERROR;
    }

    (void)snprintf(command, sizeof(command),
                   "AT+CWJAP=\"%s\",\"%s\"", ssid, password);
    return ESP01_WaitForAfterSend(command, timeout_ms);
}

HAL_StatusTypeDef ESP01_ConnectTcp(const char *host, uint16_t port,
                                   uint32_t timeout_ms)
{
    char command[128];

    if ((host == NULL) || (strlen(host) >= 32U) || (port == 0U))
    {
        return HAL_ERROR;
    }

    (void)ESP01_Command("AT+CIPMUX=0", "OK", 2000U);
    (void)snprintf(command, sizeof(command),
                   "AT+CIPSTART=\"TCP\",\"%s\",%u", host, (unsigned)port);
    return ESP01_WaitForAfterSend(command, timeout_ms);
}

HAL_StatusTypeDef ESP01_CloseTcp(uint32_t timeout_ms)
{
    /* ERROR is acceptable when the link was already closed. */
    (void)ESP01_Command("AT+CIPCLOSE", "OK", timeout_ms);
    return HAL_OK;
}

HAL_StatusTypeDef ESP01_SendLine(const char *line, uint32_t timeout_ms)
{
    char command[32];
    uint16_t length;

    if (line == NULL)
    {
        return HAL_ERROR;
    }
    length = (uint16_t)strlen(line);
    if (length == 0U)
    {
        return HAL_ERROR;
    }

    (void)snprintf(command, sizeof(command), "AT+CIPSEND=%u",
                   (unsigned)(length + 1U));
    ESP01_FlushRx();
    if (ESP01_SendRaw(command) != HAL_OK)
    {
        return HAL_ERROR;
    }
    if (ESP01_SendRaw("\r\n") != HAL_OK)
    {
        return HAL_ERROR;
    }
    if (ESP01_WaitPrompt(2000U) != HAL_OK)
    {
        return HAL_TIMEOUT;
    }
    if (ESP01_SendRaw(line) != HAL_OK)
    {
        return HAL_ERROR;
    }
    if (ESP01_SendRaw("\n") != HAL_OK)
    {
        return HAL_ERROR;
    }
    return ESP01_WaitFor("SEND OK", timeout_ms);
}

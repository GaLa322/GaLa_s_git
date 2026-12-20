#include "comm.h"
#include "app_config.h"
#include "config_store.h"
#include "esp01.h"
#include "log_store.h"
#include "sweep.h"
#include "w25q80.h"
#include "tiny_snprintf.h"
#include "FreeRTOS.h"
#include "task.h"

#include <stdio.h>
#include <string.h>

#define snprintf Tiny_Snprintf

static volatile uint8_t s_lock_busy;
static volatile uint8_t s_connected;
static volatile uint8_t s_pending;
static ScanReport s_pending_report;
static char s_last_error[64];
static uint32_t s_last_auto_attempt;

/* 轻量互斥：P4-P6 只有一个通信任务和一个 CLI 调用者，用忙标志避免引入 queue/heap。 */
static uint8_t Comm_TakeLock(TickType_t timeout)
{
    TickType_t start = xTaskGetTickCount();

    for (;;)
    {
        taskENTER_CRITICAL();
        if (s_lock_busy == 0U)
        {
            s_lock_busy = 1U;
            taskEXIT_CRITICAL();
            return 1U;
        }
        taskEXIT_CRITICAL();

        if ((xTaskGetTickCount() - start) >= timeout)
        {
            return 0U;
        }
        vTaskDelay(1U);
    }
}

static void Comm_GiveLock(void)
{
    taskENTER_CRITICAL();
    s_lock_busy = 0U;
    taskEXIT_CRITICAL();
}

static HAL_StatusTypeDef Comm_SendLine(const char *line)
{
    HAL_StatusTypeDef result;

    if (s_connected == 0U)
    {
        return HAL_ERROR;
    }
    if (Comm_TakeLock(pdMS_TO_TICKS(2000U)) == 0U)
    {
        return HAL_TIMEOUT;
    }
    result = ESP01_SendLine(line, 5000U);
    Comm_GiveLock();
    if (result != HAL_OK)
    {
        s_connected = 0U;
        (void)snprintf(s_last_error, sizeof(s_last_error), "send failed");
    }
    return result;
}

static void Comm_SetError(const char *text)
{
    (void)snprintf(s_last_error, sizeof(s_last_error), "%s",
                   (text != NULL) ? text : "unknown");
}

void Comm_Init(void)
{
    s_lock_busy = 0U;
    s_connected = 0U;
    s_pending = 0U;
    s_last_auto_attempt = 0U;
    Comm_SetError("not connected");
}

HAL_StatusTypeDef Comm_Connect(void)
{
    AppConfig *config = Config_Get();
    HAL_StatusTypeDef result = HAL_ERROR;

    if (s_connected != 0U)
    {
        return HAL_OK;
    }
    if (Comm_TakeLock(pdMS_TO_TICKS(3000U)) == 0U)
    {
        Comm_SetError("busy");
        return HAL_TIMEOUT;
    }

    if (s_connected == 0U)
    {
        if (config->ssid[0] == '\0')
        {
            Comm_SetError("ssid empty");
        }
        else if (ESP01_Test(3000U) != HAL_OK)
        {
            Comm_SetError("AT no response");
        }
        else if (ESP01_ConnectWiFi(config->ssid, config->pass, 30000U) != HAL_OK)
        {
            Comm_SetError("WiFi join failed");
        }
        else if (ESP01_ConnectTcp(config->host, config->port, 15000U) != HAL_OK)
        {
            Comm_SetError("TCP connect failed");
        }
        else
        {
            s_connected = 1U;
            Comm_SetError("connected");
            result = HAL_OK;
        }
    }
    else
    {
        result = HAL_OK;
    }

    Comm_GiveLock();
    return result;
}

void Comm_Disconnect(void)
{
    if (Comm_TakeLock(pdMS_TO_TICKS(2000U)) != 0U)
    {
        (void)ESP01_CloseTcp(2000U);
        Comm_GiveLock();
    }
    s_connected = 0U;
    Comm_SetError("disconnected");
}

uint8_t Comm_IsConnected(void)
{
    return s_connected;
}

const char *Comm_LastError(void)
{
    return s_last_error;
}

void Comm_NotifyScan(const ScanReport *report)
{
    if (report == NULL)
    {
        return;
    }
    taskENTER_CRITICAL();
    s_pending_report = *report;
    s_pending = 1U;
    taskEXIT_CRITICAL();
}

HAL_StatusTypeDef Comm_SendText(const char *text)
{
    return Comm_SendLine(text);
}

static HAL_StatusTypeDef Comm_SendStatus(void)
{
    char json[256];
    AppConfig *config = Config_Get();

    (void)snprintf(json, sizeof(json),
                   "{\"type\":\"status\",\"uptime\":%lu,\"heap\":0,"
                   "\"scan_logs\":%u,\"event_logs\":%u,\"w25q80\":%u,"
                   "\"host\":\"%s\",\"port\":%u,\"net_auto\":%u}",
                   (unsigned long)(HAL_GetTick() / 1000U),
                   (unsigned)LogStore_Count(LOG_TYPE_SCAN),
                   (unsigned)LogStore_Count(LOG_TYPE_EVENT),
                   (unsigned)W25Q80_IsPresent(),
                   config->host, (unsigned)config->port,
                   (unsigned)config->net_auto);
    return Comm_SendLine(json);
}

static HAL_StatusTypeDef Comm_SendScan(const ScanReport *report)
{
    char json[768];
    int used;
    uint8_t i;

    used = snprintf(json, sizeof(json),
                    "{\"type\":\"scan\",\"ts\":%lu,\"points\":%u,"
                    "\"noise\":%u,\"peak_count\":%u,\"peaks\":[",
                    (unsigned long)report->timestamp,
                    (unsigned)report->points,
                    (unsigned)report->noise,
                    (unsigned)report->peak_count);
    if (used < 0)
    {
        return HAL_ERROR;
    }

    for (i = 0U; i < report->peak_count; i++)
    {
        int written = snprintf(json + used, sizeof(json) - (size_t)used,
                               "%s{\"freq_10khz\":%u,\"adc\":%u,"
                               "\"score\":%u,\"stereo\":%u}",
                               (i == 0U) ? "" : ",",
                               (unsigned)report->peaks[i].freq_10khz,
                               (unsigned)report->peaks[i].adc,
                               (unsigned)report->peaks[i].score,
                               (unsigned)report->peaks[i].stereo);
        if ((written < 0) ||
            ((size_t)(used + written) >= (sizeof(json) - 2U)))
        {
            break;
        }
        used += written;
    }

    (void)snprintf(json + used, sizeof(json) - (size_t)used, "]}");
    return Comm_SendLine(json);
}

static void Comm_SendError(const char *text)
{
    char json[160];

    (void)snprintf(json, sizeof(json),
                   "{\"type\":\"error\",\"message\":\"%s\"}",
                   (text != NULL) ? text : "error");
    (void)Comm_SendLine(json);
}

static int Comm_GetCommand(const char *json, char *out, size_t size)
{
    const char *p = strstr(json, "\"cmd\"");
    size_t i = 0U;

    if ((p == NULL) || (size == 0U))
    {
        return 0;
    }
    p = strchr(p, ':');
    if (p == NULL)
    {
        return 0;
    }
    p++;
    while ((*p == ' ') || (*p == ':'))
    {
        p++;
    }
    if (*p == '"')
    {
        p++;
    }
    while ((*p != '\0') && (*p != '"') && (i + 1U < size))
    {
        out[i++] = *p++;
    }
    out[i] = '\0';
    return (i > 0U) ? 1 : 0;
}

static void Comm_HandleLine(char *line)
{
    char *payload = line;
    char command[16];

    {
        char *ipd = strstr(line, "+IPD,");

        if (ipd != NULL)
        {
            char *colon = strchr(ipd, ':');

            if (colon != NULL)
            {
                payload = colon + 1;
            }
        }
    }

    if (Comm_GetCommand(payload, command, sizeof(command)) == 0)
    {
        return;
    }

    if (strcmp(command, "scan") == 0)
    {
        ScanReport report;

        (void)Comm_SendLine("{\"type\":\"ack\",\"cmd\":\"scan\"}");
        if (Scan_RunOnce(&report) == HAL_OK)
        {
            (void)LogStore_Append(LOG_TYPE_SCAN, &report, sizeof(report));
            (void)Comm_SendScan(&report);
        }
        else
        {
            Comm_SendError("scan hardware error");
        }
    }
    else if (strcmp(command, "status") == 0)
    {
        (void)Comm_SendStatus();
    }
    else if (strcmp(command, "reboot") == 0)
    {
        (void)Comm_SendLine("{\"type\":\"ack\",\"cmd\":\"reboot\"}");
        vTaskDelay(pdMS_TO_TICKS(100U));
        NVIC_SystemReset();
    }
    else
    {
        Comm_SendError("unknown cmd");
    }
}

void Comm_Task(void *argument)
{
    char line[ESP01_LINE_MAX];

    (void)argument;
    for (;;)
    {
        AppConfig *config = Config_Get();

        if ((s_connected == 0U) && (config->net_auto != 0U) &&
            ((HAL_GetTick() - s_last_auto_attempt) >= 15000U))
        {
            s_last_auto_attempt = HAL_GetTick();
            (void)Comm_Connect();
        }

        if ((s_pending != 0U) && (s_connected != 0U))
        {
            ScanReport report;

            taskENTER_CRITICAL();
            report = s_pending_report;
            s_pending = 0U;
            taskEXIT_CRITICAL();

            if (Comm_SendScan(&report) != HAL_OK)
            {
                taskENTER_CRITICAL();
                s_pending_report = report;
                s_pending = 1U;
                taskEXIT_CRITICAL();
            }
        }

        if (s_connected != 0U)
        {
            int got = 0;

            if (Comm_TakeLock(pdMS_TO_TICKS(200U)) != 0U)
            {
                got = ESP01_ReadLine(line, sizeof(line), 100U);
                Comm_GiveLock();
            }
            if (got != 0)
            {
                Comm_HandleLine(line);
            }
        }

        vTaskDelay(pdMS_TO_TICKS(APP_COMM_POLL_MS));
    }
}

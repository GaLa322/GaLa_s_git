#include "comm.h"
#include "app_config.h"
#include "config_store.h"
#include "esp01.h"
#include "log_store.h"
#include "p7.h"
#include "sweep.h"
#include "w25q80.h"
#include "tiny_snprintf.h"
#include "FreeRTOS.h"
#include "task.h"

#include <stdio.h>
#include <string.h>

#define snprintf Tiny_Snprintf

static volatile uint8_t s_connected;
static volatile uint8_t s_connect_request;
static volatile uint8_t s_disconnect_request;
static char s_last_error[64];
static uint32_t s_last_auto_attempt;

void Comm_RequestConnect(void)
{
    s_connect_request = 1U;
}

void Comm_RequestDisconnect(void)
{
    s_disconnect_request = 1U;
}

static HAL_StatusTypeDef Comm_SendLine(const char *line)
{
    HAL_StatusTypeDef result;

    if (s_connected == 0U)
    {
        return HAL_ERROR;
    }
    result = ESP01_SendLine(line, 5000U);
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
    s_connected = 0U;
    s_connect_request = 0U;
    s_disconnect_request = 0U;
    s_last_auto_attempt = 0U;
    Comm_SetError("not connected");
}

static HAL_StatusTypeDef Comm_Connect(void)
{
    AppConfig *config = Config_Get();
    HAL_StatusTypeDef result = HAL_ERROR;

    if (s_connected != 0U)
    {
        return HAL_OK;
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

    return result;
}

static void Comm_Disconnect(void)
{
    (void)ESP01_CloseTcp(2000U);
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
                               "\"score\":%u,\"stereo\":%u,\"reason\":%u}",
                               (i == 0U) ? "" : ",",
                               (unsigned)report->peaks[i].freq_10khz,
                               (unsigned)report->peaks[i].adc,
                               (unsigned)report->peaks[i].score,
                               (unsigned)report->peaks[i].stereo,
                               (unsigned)report->peaks[i].reason);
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
        (void)Comm_SendLine("{\"type\":\"ack\",\"cmd\":\"scan\"}");
        P7_RequestScan();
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

        P7_Heartbeat(APP_HB_COMM);

        if (s_disconnect_request != 0U)
        {
            s_disconnect_request = 0U;
            if (s_connected != 0U)
            {
                Comm_Disconnect();
            }
        }
        if (s_connect_request != 0U)
        {
            s_connect_request = 0U;
            (void)Comm_Connect();
        }

        if ((s_connected == 0U) && (config->net_auto != 0U) &&
            ((HAL_GetTick() - s_last_auto_attempt) >= 15000U))
        {
            s_last_auto_attempt = HAL_GetTick();
            (void)Comm_Connect();
        }

        if (s_connected != 0U)
        {
            ScanReport report;

            while (P7_PopComm(&report) != 0U)
            {
                if (Comm_SendScan(&report) != HAL_OK)
                {
                    break;
                }
            }
        }

        if (s_connected != 0U)
        {
            int got = ESP01_ReadLine(line, sizeof(line), 100U);
            if (got != 0)
            {
                Comm_HandleLine(line);
            }
        }

        vTaskDelay(pdMS_TO_TICKS(APP_COMM_POLL_MS));
    }
}

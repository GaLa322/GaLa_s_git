#include "cli.h"
#include "app_config.h"
#include "bsp_uart.h"
#include "comm.h"
#include "config_store.h"
#include "log_store.h"
#include "main.h"
#include "i2c.h"
#include "spi.h"
#include "sweep.h"
#include "tea5767.h"
#include "ds3231.h"
#include "w25q80.h"
#include "tiny_snprintf.h"
#include "FreeRTOS.h"
#include "task.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define snprintf Tiny_Snprintf

static char s_line[APP_CLI_LINE_SIZE];
static uint16_t s_len;
static uint8_t s_last_was_cr;

static void Cli_PrintPrompt(void)
{
    BspUart_Write("\r\nfm> ");
}

static void Cli_CommandHelp(void)
{
    BspUart_Write("\r\nhelp led uptime i2cscan flash\r\n"
                  "fm rtc scan log cfg net reset\r\n");
}

static void Cli_CommandLed(const char *arg)
{
    if ((arg == NULL) || (*arg == '\0') || (strcmp(arg, "toggle") == 0))
    {
        HAL_GPIO_TogglePin(LED_GPIO_Port, LED_Pin);
        BspUart_Write("\r\nLED toggled");
    }
    else if (strcmp(arg, "on") == 0)
    {
        HAL_GPIO_WritePin(LED_GPIO_Port, LED_Pin, GPIO_PIN_RESET);
        BspUart_Write("\r\nLED on (PC13 low)");
    }
    else if (strcmp(arg, "off") == 0)
    {
        HAL_GPIO_WritePin(LED_GPIO_Port, LED_Pin, GPIO_PIN_SET);
        BspUart_Write("\r\nLED off (PC13 high)");
    }
    else
    {
        BspUart_Write("\r\nusage: led [on|off|toggle]");
    }
}

static void Cli_CommandI2cScan(void)
{
    uint8_t address;
    uint8_t found = 0U;
    char line[48];

    BspUart_Write("\r\nI2C1 scan (PB6/PB7, 400 kHz):");
    for (address = 0x08U; address <= 0x77U; address++)
    {
        if (HAL_I2C_IsDeviceReady(&hi2c1, (uint16_t)(address << 1),
                                  2U, 5U) == HAL_OK)
        {
            (void)snprintf(line, sizeof(line), "\r\n  0x%02X", address);
            BspUart_Write(line);
            found++;
        }
    }
    if (found == 0U)
    {
        BspUart_Write("\r\n  no device (check 3.3 V, pull-ups, SDA/SCL)");
    }
    else
    {
        (void)snprintf(line, sizeof(line), "\r\n  %u device(s)", found);
        BspUart_Write(line);
    }
}

static uint8_t Cli_ParseUint(const char **text, uint32_t *value)
{
    uint32_t result = 0U;
    uint8_t digits = 0U;

    while ((**text >= '0') && (**text <= '9'))
    {
        result = result * 10U + (uint32_t)(**text - '0');
        (*text)++;
        digits++;
        if (digits > 6U)
        {
            return 0U;
        }
    }
    if (digits == 0U)
    {
        return 0U;
    }
    *value = result;
    return 1U;
}

static uint8_t Cli_ParseDateTime(const char *text, uint32_t *year,
                                 uint32_t *month, uint32_t *day,
                                 uint32_t *hour, uint32_t *minute,
                                 uint32_t *second)
{
    const char *p = text;

    if ((Cli_ParseUint(&p, year) == 0U) || (*p != '-')) { return 0U; }
    p++;
    if ((Cli_ParseUint(&p, month) == 0U) || (*p != '-')) { return 0U; }
    p++;
    if ((Cli_ParseUint(&p, day) == 0U) || (*p != ' ')) { return 0U; }
    p++;
    if ((Cli_ParseUint(&p, hour) == 0U) || (*p != ':')) { return 0U; }
    p++;
    if ((Cli_ParseUint(&p, minute) == 0U) || (*p != ':')) { return 0U; }
    p++;
    if (Cli_ParseUint(&p, second) == 0U) { return 0U; }
    return (uint8_t)(*p == '\0');
}

static uint8_t Cli_ParseFrequency(const char *text, float *frequency)
{
    uint32_t whole = 0U;
    uint32_t fraction = 0U;
    uint32_t scale = 1U;
    uint8_t digits = 0U;
    uint8_t fraction_digits = 0U;

    if ((text == NULL) || (frequency == NULL))
    {
        return 0U;
    }

    while (*text == ' ')
    {
        text++;
    }
    while ((*text >= '0') && (*text <= '9'))
    {
        if (digits >= 3U)
        {
            return 0U;
        }
        whole = (whole * 10U) + (uint32_t)(*text - '0');
        digits++;
        text++;
    }
    if (*text == '.')
    {
        text++;
        while ((*text >= '0') && (*text <= '9'))
        {
            if (fraction_digits >= 3U)
            {
                return 0U;
            }
            fraction = (fraction * 10U) + (uint32_t)(*text - '0');
            scale *= 10U;
            fraction_digits++;
            text++;
        }
        if (fraction_digits == 0U)
        {
            return 0U;
        }
    }
    while (*text == ' ')
    {
        text++;
    }
    if ((digits == 0U) || (*text != '\0'))
    {
        return 0U;
    }

    *frequency = (float)whole + ((float)fraction / (float)scale);
    return 1U;
}

static void Cli_PrintI2cError(const char *name, uint8_t address)
{
    char buffer[128];

    (void)snprintf(buffer, sizeof(buffer),
                   "\r\n%s not responding at 0x%02X (I2C err=0x%08lX)\r\n"
                   "  check 3.3 V, GND, SDA/SCL and pull-ups",
                   name, (unsigned)address,
                   (unsigned long)HAL_I2C_GetError(&hi2c1));
    BspUart_Write(buffer);
}

static void Cli_PrintTeaStatus(const TEA5767_Status *status)
{
    char buffer[192];
    long tenths;

    tenths = (long)(status->frequency_mhz * 10.0f + 0.5f);
    (void)snprintf(buffer, sizeof(buffer),
                   "\r\nTEA5767 @0x60: %ld.%ld MHz  PLL=0x%04X\r\n"
                   "  READY=%u STEREO=%u IF=%u ADC=%u\r\n"
                   "  raw=%02X %02X %02X %02X %02X",
                   tenths / 10L, tenths % 10L, (unsigned)status->pll,
                   (unsigned)status->ready, (unsigned)status->stereo,
                   (unsigned)status->if_counter, (unsigned)status->adc_level,
                   status->raw[0], status->raw[1], status->raw[2],
                   status->raw[3], status->raw[4]);
    BspUart_Write(buffer);
}

static void Cli_CommandFm(const char *arg)
{
    TEA5767_Status status;
    const char *value;
    float frequency;
    uint8_t mute;

    if ((arg == NULL) || (*arg == '\0'))
    {
        BspUart_Write("\r\nusage: fm <87.5..108.0> | fm status | fm mute on|off | fm mono on|off");
        return;
    }

    if (strcmp(arg, "status") == 0)
    {
        if (TEA5767_GetStatus(&status) != HAL_OK)
        {
            Cli_PrintI2cError("TEA5767", APP_I2C_TEA5767);
            return;
        }
        Cli_PrintTeaStatus(&status);
        return;
    }

    if ((strncmp(arg, "mute", 4U) == 0) &&
        ((arg[4] == '\0') || (arg[4] == ' ')))
    {
        value = arg + 4;
        while (*value == ' ')
        {
            value++;
        }
        if (strcmp(value, "on") == 0)
        {
            mute = 1U;
        }
        else if (strcmp(value, "off") == 0)
        {
            mute = 0U;
        }
        else
        {
            BspUart_Write("\r\nusage: fm mute on|off");
            return;
        }
        if (TEA5767_SetMute(mute) != HAL_OK)
        {
            Cli_PrintI2cError("TEA5767", APP_I2C_TEA5767);
            return;
        }
        BspUart_Write((mute != 0U) ? "\r\nTEA5767 muted" : "\r\nTEA5767 unmuted");
        return;
    }

    if ((strncmp(arg, "mono", 4U) == 0) &&
        ((arg[4] == '\0') || (arg[4] == ' ')))
    {
        value = arg + 4;
        while (*value == ' ')
        {
            value++;
        }
        if (strcmp(value, "on") == 0)
        {
            mute = 1U;
        }
        else if (strcmp(value, "off") == 0)
        {
            mute = 0U;
        }
        else
        {
            BspUart_Write("\r\nusage: fm mono on|off");
            return;
        }
        if (TEA5767_SetMono(mute) != HAL_OK)
        {
            Cli_PrintI2cError("TEA5767", APP_I2C_TEA5767);
            return;
        }
        BspUart_Write((mute != 0U) ? "\r\nTEA5767 mono" : "\r\nTEA5767 stereo");
        return;
    }

    if (Cli_ParseFrequency(arg, &frequency) == 0U)
    {
        BspUart_Write("\r\nusage: fm <87.5..108.0>");
        return;
    }
    if ((frequency < 87.5f) || (frequency > 108.0f))
    {
        BspUart_Write("\r\nfrequency out of range (87.5..108.0 MHz)");
        return;
    }

    if (TEA5767_SetFrequency(frequency) != HAL_OK)
    {
        Cli_PrintI2cError("TEA5767", APP_I2C_TEA5767);
        return;
    }

    /* TEA5767 写完频率后要等调谐完成再读回；60 ms 在本模块上偏短，给 200 ms。 */
    vTaskDelay(pdMS_TO_TICKS(200U));
    if (TEA5767_GetStatus(&status) != HAL_OK)
    {
        Cli_PrintI2cError("TEA5767", APP_I2C_TEA5767);
        return;
    }
    Cli_PrintTeaStatus(&status);
}

static void Cli_PrintRtc(const DS3231_DateTime *date_time, uint8_t status,
                         uint8_t status_valid)
{
    char buffer[128];
    const char *osf;

    if (status_valid == 0U)
    {
        osf = "?";
    }
    else
    {
        osf = ((status & 0x80U) != 0U) ? "SET" : "clear";
    }

    (void)snprintf(buffer, sizeof(buffer),
                   "\r\nDS3231: %04u-%02u-%02u %02u:%02u:%02u  W%u  OSF=%s",
                   (unsigned)date_time->year, (unsigned)date_time->month,
                   (unsigned)date_time->day, (unsigned)date_time->hour,
                   (unsigned)date_time->minute, (unsigned)date_time->second,
                   (unsigned)date_time->weekday, osf);
    BspUart_Write(buffer);
}

static void Cli_CommandRtc(const char *arg)
{
    DS3231_DateTime date_time;
    uint8_t status = 0U;
    uint8_t status_valid;
    unsigned year;
    unsigned month;
    unsigned day;
    unsigned hour;
    unsigned minute;
    unsigned second;
    float temperature;
    int32_t centi;
    char sign;
    char buffer[80];

    if ((arg == NULL) || (*arg == '\0'))
    {
        if (DS3231_ReadTime(&date_time) != HAL_OK)
        {
            Cli_PrintI2cError("DS3231", APP_I2C_DS3231);
            return;
        }
        status_valid = (DS3231_ReadStatus(&status) == HAL_OK) ? 1U : 0U;
        Cli_PrintRtc(&date_time, status, status_valid);
        return;
    }

    if (strcmp(arg, "osf") == 0)
    {
        if (DS3231_ReadStatus(&status) != HAL_OK)
        {
            Cli_PrintI2cError("DS3231", APP_I2C_DS3231);
            return;
        }
        (void)snprintf(buffer, sizeof(buffer),
                       "\r\nOSF=%u (1=oscillator stopped; set time or use 'rtc clearosf')",
                       (unsigned)((status & 0x80U) != 0U));
        BspUart_Write(buffer);
        return;
    }

    if (strcmp(arg, "clearosf") == 0)
    {
        if (DS3231_ClearOSF() != HAL_OK)
        {
            Cli_PrintI2cError("DS3231", APP_I2C_DS3231);
            return;
        }
        BspUart_Write("\r\nOSF cleared");
        return;
    }

    if (strcmp(arg, "temp") == 0)
    {
        if (DS3231_ReadTemperature(&temperature) != HAL_OK)
        {
            Cli_PrintI2cError("DS3231", APP_I2C_DS3231);
            return;
        }
        centi = (int32_t)(temperature * 100.0f);
        sign = '+';
        if (centi < 0)
        {
            sign = '-';
            centi = -centi;
        }
        (void)snprintf(buffer, sizeof(buffer), "\r\nDS3231 temperature: %c%ld.%02ld C",
                       sign, (long)(centi / 100), (long)(centi % 100));
        BspUart_Write(buffer);
        return;
    }

    if (strncmp(arg, "set ", 4U) == 0)
    {
        {
            uint32_t y, mo, d, h, mi, se;
            if (Cli_ParseDateTime(arg + 4, &y, &mo, &d, &h, &mi, &se) == 0U)
            {
                BspUart_Write("\r\nusage: rtc set YYYY-MM-DD HH:MM:SS");
                return;
            }
            year = (unsigned)y;
            month = (unsigned)mo;
            day = (unsigned)d;
            hour = (unsigned)h;
            minute = (unsigned)mi;
            second = (unsigned)se;
        }
        if ((year < 2000U) || (year > 2099U) ||
            (month < 1U) || (month > 12U) ||
            (day < 1U) || (day > 31U) ||
            (hour > 23U) || (minute > 59U) || (second > 59U))
        {
            BspUart_Write("\r\ninvalid date/time");
            return;
        }

        date_time.year = (uint16_t)year;
        date_time.month = (uint8_t)month;
        date_time.day = (uint8_t)day;
        date_time.hour = (uint8_t)hour;
        date_time.minute = (uint8_t)minute;
        date_time.second = (uint8_t)second;
        date_time.weekday = DS3231_CalcWeekday(date_time.year,
                                               date_time.month,
                                               date_time.day);

        if (DS3231_SetTime(&date_time) != HAL_OK)
        {
            Cli_PrintI2cError("DS3231", APP_I2C_DS3231);
            return;
        }
        (void)DS3231_ClearOSF();

        if (DS3231_ReadTime(&date_time) == HAL_OK)
        {
            status_valid = (DS3231_ReadStatus(&status) == HAL_OK) ? 1U : 0U;
            Cli_PrintRtc(&date_time, status, status_valid);
        }
        else
        {
            BspUart_Write("\r\nRTC write OK, readback failed");
        }
        return;
    }

    BspUart_Write("\r\nusage: rtc | rtc set YYYY-MM-DD HH:MM:SS | rtc osf | rtc clearosf | rtc temp");
}

static char *Cli_NextToken(char **cursor)
{
    char *p = *cursor;
    char *start;

    while ((*p == ' ') || (*p == '\t'))
    {
        p++;
    }
    if (*p == '\0')
    {
        *cursor = p;
        return NULL;
    }
    start = p;
    while ((*p != '\0') && (*p != ' ') && (*p != '\t'))
    {
        p++;
    }
    if (*p != '\0')
    {
        *p++ = '\0';
    }
    *cursor = p;
    return start;
}

static uint16_t Cli_ParseFreq10(const char *text)
{
    float frequency;

    if (Cli_ParseFrequency(text, &frequency) == 0U)
    {
        return 0U;
    }
    return (uint16_t)((frequency * 10.0f) + 0.5f);
}

static void Cli_PrintScan(const ScanReport *report)
{
    char line[160];
    uint8_t i;

    (void)snprintf(line, sizeof(line),
                   "\r\nscan ts=%lu s, points=%u, noise=%u, peaks=%u",
                   (unsigned long)report->timestamp,
                   (unsigned)report->points,
                   (unsigned)report->noise,
                   (unsigned)report->peak_count);
    BspUart_Write(line);
    BspUart_Write("\r\n  freq(MHz)  ADC  score  stereo");
    for (i = 0U; i < report->peak_count; i++)
    {
        (void)snprintf(line, sizeof(line), "\r\n  %3u.%u      %2u   %3u    %u",
                       (unsigned)(report->peaks[i].freq_10khz / 10U),
                       (unsigned)(report->peaks[i].freq_10khz % 10U),
                       (unsigned)report->peaks[i].adc,
                       (unsigned)report->peaks[i].score,
                       (unsigned)report->peaks[i].stereo);
        BspUart_Write(line);
    }
    if (report->peak_count == 0U)
    {
        BspUart_Write("\r\n  no suspicious peak");
    }
}

static void Cli_CommandScan(const char *arg)
{
    ScanReport report;
    HAL_StatusTypeDef result;

    if ((arg != NULL) && (strcmp(arg, "last") == 0))
    {
        Cli_PrintScan(Scan_GetLast());
        return;
    }

    BspUart_Write("\r\nscanning 206 points, about 27 s...");
    result = Scan_RunOnce(&report);
    if (result != HAL_OK)
    {
        Cli_PrintI2cError("TEA5767", APP_I2C_TEA5767);
        return;
    }

    Cli_PrintScan(&report);
    if (W25Q80_IsPresent() != 0U)
    {
        if (LogStore_Append(LOG_TYPE_SCAN, &report, sizeof(report)) == HAL_OK)
        {
            BspUart_Write("\r\nscan saved to W25Q80");
        }
        else
        {
            BspUart_Write("\r\nscan log write FAILED");
        }
    }
    else
    {
        BspUart_Write("\r\nW25Q80 absent; log skipped");
    }
    Comm_NotifyScan(&report);
}

static void Cli_CommandFlash(const char *arg)
{
    uint8_t id[3] = {0U, 0U, 0U};

    if ((arg == NULL) || (*arg == '\0') || (strcmp(arg, "id") == 0))
    {
        if (W25Q80_ReadJedec(id) != HAL_OK)
        {
            BspUart_Write("\r\nW25Q80 JEDEC read failed (bus/CS?)");
            return;
        }
        {
            char line[80];
            (void)snprintf(line, sizeof(line),
                           "\r\nW25Q80 JEDEC: %02X %02X %02X (expect EF 40 14)",
                           id[0], id[1], id[2]);
            BspUart_Write(line);
        }
        return;
    }

    if (strcmp(arg, "test") == 0)
    {
        uint8_t pattern[16];
        uint8_t readback[16];
        uint32_t address = (uint32_t)(APP_W25Q80_SECTOR_COUNT - 1U) *
                           APP_W25Q80_SECTOR_SIZE;
        uint8_t i;

        if (W25Q80_IsPresent() == 0U)
        {
            BspUart_Write("\r\nW25Q80 absent; flash test skipped");
            return;
        }
        for (i = 0U; i < sizeof(pattern); i++)
        {
            pattern[i] = (uint8_t)(0xA5U ^ (i * 7U));
        }
        BspUart_Write("\r\nflash test: erase sector 255 (destructive)...");
        if ((W25Q80_SectorErase(APP_W25Q80_SECTOR_COUNT - 1U) != HAL_OK) ||
            (W25Q80_Write(address, pattern, sizeof(pattern)) != HAL_OK) ||
            (W25Q80_Read(address, readback, sizeof(readback)) != HAL_OK) ||
            (memcmp(pattern, readback, sizeof(pattern)) != 0))
        {
            BspUart_Write("\r\nflash test FAILED");
            return;
        }
        BspUart_Write("\r\nflash test PASS (erase/write/read/compare)");
        return;
    }

    BspUart_Write("\r\nusage: flash id | flash test");
}

static void Cli_PrintScanPayload(const LogRecord *record)
{
    ScanReport report;
    char line[160];

    if (record->len < sizeof(report))
    {
        BspUart_Write("\r\n  short scan record");
        return;
    }
    (void)memcpy(&report, record->payload, sizeof(report));
    (void)snprintf(line, sizeof(line),
                   "\r\n  #%lu ts=%lu noise=%u peaks=%u",
                   (unsigned long)record->seq,
                   (unsigned long)report.timestamp,
                   (unsigned)report.noise,
                   (unsigned)report.peak_count);
    BspUart_Write(line);
}

static void Cli_CommandLog(const char *arg)
{
    char *cursor = (char *)arg;
    char *kind;
    char *count_text;
    LogType type = LOG_TYPE_SCAN;
    uint32_t requested = 5U;
    uint16_t total;
    uint16_t write_index;
    uint16_t capacity;
    uint32_t n;

    kind = Cli_NextToken(&cursor);
    count_text = Cli_NextToken(&cursor);

    if ((kind != NULL) && (strcmp(kind, "event") == 0))
    {
        type = LOG_TYPE_EVENT;
    }
    else if ((kind != NULL) && (strcmp(kind, "scan") != 0) &&
             (strcmp(kind, "count") != 0))
    {
        BspUart_Write("\r\nusage: log scan|event [n] | log count");
        return;
    }

    if ((kind != NULL) && (strcmp(kind, "count") == 0))
    {
        char line[96];
        (void)snprintf(line, sizeof(line),
                       "\r\nlog count: scan=%u event=%u",
                       (unsigned)LogStore_Count(LOG_TYPE_SCAN),
                       (unsigned)LogStore_Count(LOG_TYPE_EVENT));
        BspUart_Write(line);
        return;
    }

    if (count_text != NULL)
    {
        requested = (uint32_t)strtoul(count_text, NULL, 10);
        if ((requested == 0U) || (requested > 20U))
        {
            requested = 5U;
        }
    }

    total = LogStore_Count(type);
    capacity = (uint16_t)((type == LOG_TYPE_SCAN) ?
                          (APP_LOG_SCAN_SECTOR_COUNT * 32U) :
                          (APP_LOG_EVENT_SECTOR_COUNT * 32U));
    write_index = LogStore_WriteIndex(type);

    {
        char line[96];
        (void)snprintf(line, sizeof(line), "\r\nlog %s: total=%u",
                       (type == LOG_TYPE_SCAN) ? "scan" : "event",
                       (unsigned)total);
        BspUart_Write(line);
    }

    for (n = 0U; (n < requested) && (n < total); n++)
    {
        uint16_t index = (uint16_t)((write_index + capacity - 1U -
                                     (uint16_t)n) % capacity);
        LogRecord record;

        if (LogStore_ReadSlot(type, index, &record) != HAL_OK)
        {
            continue;
        }
        if (type == LOG_TYPE_SCAN)
        {
            Cli_PrintScanPayload(&record);
        }
        else
        {
            char line[96];
            (void)snprintf(line, sizeof(line),
                           "\r\n  #%lu type=event len=%u",
                           (unsigned long)record.seq, (unsigned)record.len);
            BspUart_Write(line);
        }
    }
}

static void Cli_CommandCfg(const char *arg)
{
    char *cursor = (char *)arg;
    char *sub = Cli_NextToken(&cursor);
    AppConfig *config = Config_Get();

    if ((sub == NULL) || (strcmp(sub, "show") == 0))
    {
        char line[160];
        uint8_t i;

        (void)snprintf(line, sizeof(line),
                       "\r\ncfg: ssid=\"%s\" pass=\"***\" server=%s:%u",
                       config->ssid, config->host, (unsigned)config->port);
        BspUart_Write(line);
        (void)snprintf(line, sizeof(line),
                       "\r\n     net_auto=%u scan=%lu s delta=%u whitelist=%u",
                       (unsigned)config->net_auto,
                       (unsigned long)config->scan_period_s,
                       (unsigned)config->anomaly_delta,
                       (unsigned)config->whitelist_count);
        BspUart_Write(line);
        for (i = 0U; i < config->whitelist_count; i++)
        {
            (void)snprintf(line, sizeof(line),
                           "\r\n     wl %u.%u base=%u tol=%u",
                           (unsigned)(config->whitelist[i].freq_10khz / 10U),
                           (unsigned)(config->whitelist[i].freq_10khz % 10U),
                           (unsigned)config->whitelist[i].baseline,
                           (unsigned)config->whitelist[i].tolerance);
            BspUart_Write(line);
        }
        return;
    }

    if (strcmp(sub, "save") == 0)
    {
        BspUart_Write("\r\nsaving config to internal flash...");
        BspUart_Write((Config_Save() == HAL_OK) ?
                      "\r\ncfg save OK" : "\r\ncfg save FAILED");
        return;
    }
    if (strcmp(sub, "load") == 0)
    {
        BspUart_Write((Config_Load() == HAL_OK) ?
                      "\r\ncfg load OK (valid CRC)" :
                      "\r\ncfg load: invalid/blank, defaults loaded");
        return;
    }
    if (strcmp(sub, "defaults") == 0)
    {
        Config_ResetDefaults();
        BspUart_Write("\r\nRAM defaults restored; use 'cfg save' to persist");
        return;
    }

    if (strcmp(sub, "ssid") == 0)
    {
        char *value = cursor;
        while (*value == ' ')
        {
            value++;
        }
        if (*value == '\0')
        {
            BspUart_Write("\r\nusage: cfg ssid <name>");
            return;
        }
        (void)snprintf(config->ssid, sizeof(config->ssid), "%s", value);
        BspUart_Write("\r\nssid set; use 'cfg save'");
        return;
    }
    if (strcmp(sub, "pass") == 0)
    {
        char *value = cursor;
        while (*value == ' ')
        {
            value++;
        }
        if (*value == '\0')
        {
            BspUart_Write("\r\nusage: cfg pass <password>");
            return;
        }
        (void)snprintf(config->pass, sizeof(config->pass), "%s", value);
        BspUart_Write("\r\npassword set; use 'cfg save'");
        return;
    }
    if (strcmp(sub, "server") == 0)
    {
        char *host = Cli_NextToken(&cursor);
        char *port_text = Cli_NextToken(&cursor);

        if ((host == NULL) || (port_text == NULL))
        {
            BspUart_Write("\r\nusage: cfg server <ip-or-name> <port>");
            return;
        }
        (void)snprintf(config->host, sizeof(config->host), "%s", host);
        config->port = (uint16_t)strtoul(port_text, NULL, 10);
        BspUart_Write("\r\nserver set; use 'cfg save'");
        return;
    }
    if (strcmp(sub, "netauto") == 0)
    {
        char *value = Cli_NextToken(&cursor);

        if ((value == NULL) ||
            ((strcmp(value, "on") != 0) && (strcmp(value, "off") != 0)))
        {
            BspUart_Write("\r\nusage: cfg netauto on|off");
            return;
        }
        config->net_auto = (uint8_t)((strcmp(value, "on") == 0) ? 1U : 0U);
        BspUart_Write("\r\nnet_auto set; use 'cfg save'");
        return;
    }
    if (strcmp(sub, "scan") == 0)
    {
        char *value = Cli_NextToken(&cursor);
        uint32_t seconds = (value != NULL) ?
                           (uint32_t)strtoul(value, NULL, 10) : 0U;

        if (seconds < 60U)
        {
            BspUart_Write("\r\nusage: cfg scan <seconds >= 60>");
            return;
        }
        config->scan_period_s = seconds;
        BspUart_Write("\r\nscan period set; use 'cfg save'");
        return;
    }
    if (strcmp(sub, "delta") == 0)
    {
        char *value = Cli_NextToken(&cursor);
        uint32_t delta = (value != NULL) ?
                         (uint32_t)strtoul(value, NULL, 10) : 0U;

        if ((delta < 1U) || (delta > 15U))
        {
            BspUart_Write("\r\nusage: cfg delta <1..15>");
            return;
        }
        config->anomaly_delta = (uint8_t)delta;
        BspUart_Write("\r\ndelta set; use 'cfg save'");
        return;
    }
    if ((strcmp(sub, "wl") == 0) || (strcmp(sub, "whitelist") == 0))
    {
        char *action = Cli_NextToken(&cursor);
        char *freq_text = Cli_NextToken(&cursor);

        if ((action == NULL) || (strcmp(action, "list") == 0))
        {
            char line[128];
            uint8_t i;

            for (i = 0U; i < config->whitelist_count; i++)
            {
                (void)snprintf(line, sizeof(line),
                               "\r\n  wl %u.%u base=%u tol=%u",
                               (unsigned)(config->whitelist[i].freq_10khz / 10U),
                               (unsigned)(config->whitelist[i].freq_10khz % 10U),
                               (unsigned)config->whitelist[i].baseline,
                               (unsigned)config->whitelist[i].tolerance);
                BspUart_Write(line);
            }
            if (config->whitelist_count == 0U)
            {
                BspUart_Write("\r\n  whitelist empty");
            }
            return;
        }
        if (freq_text == NULL)
        {
            BspUart_Write("\r\nusage: cfg wl add <MHz> [base] [tol] | del <MHz>");
            return;
        }
        if (strcmp(action, "del") == 0)
        {
            uint16_t freq = Cli_ParseFreq10(freq_text);

            BspUart_Write((Config_RemoveWhitelist(freq) == HAL_OK) ?
                          "\r\nwhitelist removed; use 'cfg save'" :
                          "\r\nfrequency not found");
            return;
        }
        if (strcmp(action, "add") == 0)
        {
            char *base_text = Cli_NextToken(&cursor);
            char *tol_text = Cli_NextToken(&cursor);
            uint16_t freq = Cli_ParseFreq10(freq_text);
            uint32_t base = (base_text != NULL) ?
                            (uint32_t)strtoul(base_text, NULL, 10) : 8U;
            uint32_t tol = (tol_text != NULL) ?
                           (uint32_t)strtoul(tol_text, NULL, 10) : 3U;

            if (Config_AddWhitelist(freq, (uint8_t)base, (uint8_t)tol) == HAL_OK)
            {
                BspUart_Write("\r\nwhitelist added; use 'cfg save'");
            }
            else
            {
                BspUart_Write("\r\nadd failed (range/full)");
            }
            return;
        }
    }

    BspUart_Write("\r\nusage: cfg show|save|load|defaults|ssid|pass|server|"
                  "netauto|scan|delta|wl");
}

static void Cli_CommandNet(const char *arg)
{
    char *cursor = (char *)arg;
    char *sub = Cli_NextToken(&cursor);

    if ((sub == NULL) || (strcmp(sub, "status") == 0))
    {
        char line[192];
        AppConfig *config = Config_Get();

        (void)snprintf(line, sizeof(line),
                       "\r\nnet: %s (%s)\r\n  server=%s:%u auto=%u\r\n"
                       "  wifi ssid=\"%s\"",
                       (Comm_IsConnected() != 0U) ? "connected" : "offline",
                       Comm_LastError(), config->host, (unsigned)config->port,
                       (unsigned)config->net_auto, config->ssid);
        BspUart_Write(line);
        return;
    }
    if (strcmp(sub, "connect") == 0)
    {
        BspUart_Write("\r\nconnecting (AT + WiFi + TCP, up to 45 s)...");
        BspUart_Write((Comm_Connect() == HAL_OK) ?
                      "\r\nnet connect OK" : "\r\nnet connect FAILED");
        return;
    }
    if (strcmp(sub, "disconnect") == 0)
    {
        Comm_Disconnect();
        BspUart_Write("\r\nnet disconnected");
        return;
    }
    if (strcmp(sub, "auto") == 0)
    {
        char *value = Cli_NextToken(&cursor);

        if ((value == NULL) ||
            ((strcmp(value, "on") != 0) && (strcmp(value, "off") != 0)))
        {
            BspUart_Write("\r\nusage: net auto on|off");
            return;
        }
        Config_Get()->net_auto = (uint8_t)((strcmp(value, "on") == 0) ? 1U : 0U);
        BspUart_Write("\r\nnet auto set; use 'cfg save'");
        return;
    }
    if (strcmp(sub, "send") == 0)
    {
        char *text = cursor;

        while (*text == ' ')
        {
            text++;
        }
        if (*text == '\0')
        {
            BspUart_Write("\r\nusage: net send <text>");
            return;
        }
        BspUart_Write((Comm_SendText(text) == HAL_OK) ?
                      "\r\nsend OK" : "\r\nsend FAILED (not connected?)");
        return;
    }

    BspUart_Write("\r\nusage: net status|connect|disconnect|auto on|off|send");
}

static void Cli_Execute(char *line)
{
    char *cmd = line;
    char *arg;
    char *end;

    while ((*cmd == ' ') || (*cmd == '\t'))
    {
        cmd++;
    }
    end = cmd + strlen(cmd);
    while ((end > cmd) && ((end[-1] == ' ') || (end[-1] == '\t')))
    {
        *--end = '\0';
    }
    if (*cmd == '\0')
    {
        return;
    }

    arg = cmd;
    while ((*arg != '\0') && (*arg != ' ') && (*arg != '\t'))
    {
        arg++;
    }
    if (*arg != '\0')
    {
        *arg++ = '\0';
        while ((*arg == ' ') || (*arg == '\t'))
        {
            arg++;
        }
        end = arg + strlen(arg);
        while ((end > arg) && ((end[-1] == ' ') || (end[-1] == '\t')))
        {
            *--end = '\0';
        }
    }

    if (strcmp(cmd, "help") == 0)
    {
        Cli_CommandHelp();
    }
    else if (strcmp(cmd, "led") == 0)
    {
        Cli_CommandLed(arg);
    }
    else if (strcmp(cmd, "uptime") == 0)
    {
        char buffer[48];
        (void)snprintf(buffer, sizeof(buffer), "\r\nuptime: %lu s",
                       (unsigned long)(xTaskGetTickCount() /
                                       configTICK_RATE_HZ));
        BspUart_Write(buffer);
    }
    else if (strcmp(cmd, "i2cscan") == 0)
    {
        Cli_CommandI2cScan();
    }
    else if (strcmp(cmd, "flashid") == 0)
    {
        Cli_CommandFlash("id");
    }
    else if (strcmp(cmd, "flash") == 0)
    {
        Cli_CommandFlash(arg);
    }
    else if (strcmp(cmd, "scan") == 0)
    {
        Cli_CommandScan(arg);
    }
    else if (strcmp(cmd, "log") == 0)
    {
        Cli_CommandLog(arg);
    }
    else if (strcmp(cmd, "cfg") == 0)
    {
        Cli_CommandCfg(arg);
    }
    else if (strcmp(cmd, "net") == 0)
    {
        Cli_CommandNet(arg);
    }
    else if (strcmp(cmd, "fm") == 0)
    {
        Cli_CommandFm(arg);
    }
    else if (strcmp(cmd, "rtc") == 0)
    {
        Cli_CommandRtc(arg);
    }
    else if (strcmp(cmd, "reset") == 0)
    {
        BspUart_Write("\r\nresetting...");
        NVIC_SystemReset();
    }
    else
    {
        BspUart_Write("\r\nunknown command; type 'help'");
    }
}

void Cli_Init(void)
{
    s_len = 0U;
    s_last_was_cr = 0U;
    s_line[0] = '\0';
}

void Cli_Task(void *argument)
{
    int c;

    (void)argument;
    BspUart_Write("\r\n\r\n");
    BspUart_Write(APP_NAME " " APP_VERSION "\r\n");
    BspUart_Write("FreeRTOS P4-P6: USART2 115200 8N1, type 'help'\r\n");
    {
        char line[128];

        (void)snprintf(line, sizeof(line),
                       "storage: W25Q80 %s, scan=%u event=%u\r\n",
                       (W25Q80_IsPresent() != 0U) ? "present" : "absent",
                       (unsigned)LogStore_Count(LOG_TYPE_SCAN),
                       (unsigned)LogStore_Count(LOG_TYPE_EVENT));
        BspUart_Write(line);
    }
    BspUart_Write("\r\nfm> ");

    for (;;)
    {
        c = BspUart_ReadChar();
        if (c < 0)
        {
            vTaskDelay(pdMS_TO_TICKS(APP_CLI_POLL_MS));
            continue;
        }

        if ((c == '\r') || (c == '\n'))
        {
            if ((c == '\n') && (s_last_was_cr != 0U))
            {
                s_last_was_cr = 0U;
                continue;
            }
            s_last_was_cr = (uint8_t)((c == '\r') ? 1U : 0U);
            BspUart_Write("\r\n");
            s_line[s_len] = '\0';
            Cli_Execute(s_line);
            s_len = 0U;
            Cli_PrintPrompt();
        }
        else if ((c == '\b') || (c == 0x7F))
        {
            s_last_was_cr = 0U;
            if (s_len > 0U)
            {
                s_len--;
                BspUart_Write("\b \b");
            }
        }
        else if (isprint(c) && (s_len < (APP_CLI_LINE_SIZE - 1U)))
        {
            s_last_was_cr = 0U;
            s_line[s_len++] = (char)c;
            BspUart_WriteChar((char)c);
        }
    }
}

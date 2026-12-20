#include "ds3231.h"
#include "app_config.h"
#include "i2c.h"

#include <stddef.h>

/* DS3231 的 7 位地址是 0x68，HAL 使用左移后的 8 位地址。 */
#define DS3231_ADDR        ((uint16_t)(APP_I2C_DS3231 << 1))

#define DS3231_REG_TIME    0x00U
#define DS3231_REG_STATUS  0x0FU
#define DS3231_REG_TEMP    0x11U

static uint8_t DS3231_BcdToBin(uint8_t value)
{
    return (uint8_t)(((value >> 4) * 10U) + (value & 0x0FU));
}

static uint8_t DS3231_BinToBcd(uint8_t value)
{
    return (uint8_t)(((value / 10U) << 4) | (value % 10U));
}

HAL_StatusTypeDef DS3231_Probe(void)
{
    return HAL_I2C_IsDeviceReady(&hi2c1, DS3231_ADDR, 3U,
                                 APP_I2C_TIMEOUT_MS);
}

HAL_StatusTypeDef DS3231_ReadTime(DS3231_DateTime *date_time)
{
    uint8_t raw[7];
    uint8_t hour;

    if (date_time == NULL)
    {
        return HAL_ERROR;
    }

    if (HAL_I2C_Mem_Read(&hi2c1, DS3231_ADDR, DS3231_REG_TIME,
                         I2C_MEMADD_SIZE_8BIT, raw, 7U,
                         APP_I2C_TIMEOUT_MS) != HAL_OK)
    {
        return HAL_ERROR;
    }

    date_time->second  = DS3231_BcdToBin((uint8_t)(raw[0] & 0x7FU));
    date_time->minute  = DS3231_BcdToBin(raw[1]);
    date_time->weekday = (uint8_t)(raw[3] & 0x07U);
    date_time->day     = DS3231_BcdToBin((uint8_t)(raw[4] & 0x3FU));
    date_time->month   = DS3231_BcdToBin((uint8_t)(raw[5] & 0x1FU));
    date_time->year    = (uint16_t)(2000U + DS3231_BcdToBin(raw[6]));

    /* 兼容模块被其他程序设成 12 小时制的情况；本工程写入始终用 24 小时制。 */
    if ((raw[2] & 0x40U) != 0U)
    {
        hour = DS3231_BcdToBin((uint8_t)(raw[2] & 0x1FU));
        if (hour == 12U)
        {
            hour = 0U;
        }
        if ((raw[2] & 0x20U) != 0U)
        {
            hour += 12U;
        }
    }
    else
    {
        hour = DS3231_BcdToBin((uint8_t)(raw[2] & 0x3FU));
    }
    date_time->hour = hour;

    if ((date_time->month < 1U) || (date_time->month > 12U) ||
        (date_time->day < 1U) || (date_time->day > 31U) ||
        (date_time->hour > 23U) || (date_time->minute > 59U) ||
        (date_time->second > 59U))
    {
        return HAL_ERROR;
    }

    return HAL_OK;
}

HAL_StatusTypeDef DS3231_SetTime(const DS3231_DateTime *date_time)
{
    uint8_t raw[7];
    uint8_t weekday;

    if (date_time == NULL)
    {
        return HAL_ERROR;
    }
    if ((date_time->year < 2000U) || (date_time->year > 2099U) ||
        (date_time->month < 1U) || (date_time->month > 12U) ||
        (date_time->day < 1U) || (date_time->day > 31U) ||
        (date_time->hour > 23U) || (date_time->minute > 59U) ||
        (date_time->second > 59U))
    {
        return HAL_ERROR;
    }

    weekday = date_time->weekday;
    if ((weekday < 1U) || (weekday > 7U))
    {
        weekday = DS3231_CalcWeekday(date_time->year, date_time->month,
                                     date_time->day);
    }

    raw[0] = DS3231_BinToBcd(date_time->second);
    raw[1] = DS3231_BinToBcd(date_time->minute);
    raw[2] = DS3231_BinToBcd(date_time->hour);   /* bit6=0：24 小时制 */
    raw[3] = weekday;
    raw[4] = DS3231_BinToBcd(date_time->day);
    raw[5] = DS3231_BinToBcd(date_time->month);  /* bit7=0：20xx 年 */
    raw[6] = DS3231_BinToBcd((uint8_t)(date_time->year % 100U));

    return HAL_I2C_Mem_Write(&hi2c1, DS3231_ADDR, DS3231_REG_TIME,
                             I2C_MEMADD_SIZE_8BIT, raw, 7U,
                             APP_I2C_TIMEOUT_MS);
}

HAL_StatusTypeDef DS3231_ReadStatus(uint8_t *status)
{
    if (status == NULL)
    {
        return HAL_ERROR;
    }

    return HAL_I2C_Mem_Read(&hi2c1, DS3231_ADDR, DS3231_REG_STATUS,
                            I2C_MEMADD_SIZE_8BIT, status, 1U,
                            APP_I2C_TIMEOUT_MS);
}

HAL_StatusTypeDef DS3231_ClearOSF(void)
{
    uint8_t status;

    if (DS3231_ReadStatus(&status) != HAL_OK)
    {
        return HAL_ERROR;
    }

    status = (uint8_t)(status & (uint8_t)~0x80U);
    return HAL_I2C_Mem_Write(&hi2c1, DS3231_ADDR, DS3231_REG_STATUS,
                             I2C_MEMADD_SIZE_8BIT, &status, 1U,
                             APP_I2C_TIMEOUT_MS);
}

HAL_StatusTypeDef DS3231_ReadTemperature(float *temperature_c)
{
    uint8_t raw[2];
    int16_t value;

    if (temperature_c == NULL)
    {
        return HAL_ERROR;
    }

    if (HAL_I2C_Mem_Read(&hi2c1, DS3231_ADDR, DS3231_REG_TEMP,
                         I2C_MEMADD_SIZE_8BIT, raw, 2U,
                         APP_I2C_TIMEOUT_MS) != HAL_OK)
    {
        return HAL_ERROR;
    }

    /* 温度是 10 位、左对齐，1 LSB = 0.25 C，因此 raw / 256.0 即摄氏度。 */
    value = (int16_t)(((uint16_t)raw[0] << 8) | raw[1]);
    *temperature_c = (float)value / 256.0f;
    return HAL_OK;
}

uint8_t DS3231_CalcWeekday(uint16_t year, uint8_t month, uint8_t day)
{
    /* Sakamoto 公式：0=周日，1=周一 ... 6=周六。 */
    static const uint8_t table[12] = {0U, 3U, 2U, 5U, 0U, 3U,
                                      5U, 1U, 4U, 6U, 2U, 4U};
    int y = (int)year;
    int m = (int)month;
    int w;

    if ((m < 1) || (m > 12) || (day < 1U) || (day > 31U))
    {
        return 1U;
    }
    if (m < 3)
    {
        y--;
    }
    w = (y + (y / 4) - (y / 100) + (y / 400) + table[m - 1] + (int)day) % 7;
    if (w < 0)
    {
        w += 7;
    }
    return (uint8_t)((w == 0) ? 7 : w);
}

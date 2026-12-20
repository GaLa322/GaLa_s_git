#ifndef DS3231_H
#define DS3231_H

#include "main.h"
#include <stdint.h>

/* 便于 CLI 和日志使用的分解时间；年份按 2000..2099 处理。 */
typedef struct
{
    uint16_t year;
    uint8_t  month;
    uint8_t  day;
    uint8_t  weekday;   /* 1..7，1=周一，7=周日 */
    uint8_t  hour;
    uint8_t  minute;
    uint8_t  second;
} DS3231_DateTime;

/* 探测 0x68 是否存在；返回 HAL_OK 表示 ACK 正常。 */
HAL_StatusTypeDef DS3231_Probe(void);

/* 读 7 个时间寄存器并做 BCD 解码、范围检查。 */
HAL_StatusTypeDef DS3231_ReadTime(DS3231_DateTime *date_time);

/* 写 7 个时间寄存器；weekday 为 0 时自动按日期计算。 */
HAL_StatusTypeDef DS3231_SetTime(const DS3231_DateTime *date_time);

/* 读状态寄存器 0x0F；bit7=OSF，bit3=EN32kHz，bit2=BSY，bit1=A2F，bit0=A1F。 */
HAL_StatusTypeDef DS3231_ReadStatus(uint8_t *status);

/* 清 OSF：先读 0x0F，再只清 bit7，保留其他标志位。 */
HAL_StatusTypeDef DS3231_ClearOSF(void);

/* 读片上温度，单位摄氏度；DS3231 分辨率为 0.25 C。 */
HAL_StatusTypeDef DS3231_ReadTemperature(float *temperature_c);

/* 由年月日算 1..7（1=周一），用于写入星期寄存器。 */
uint8_t DS3231_CalcWeekday(uint16_t year, uint8_t month, uint8_t day);

#endif /* DS3231_H */

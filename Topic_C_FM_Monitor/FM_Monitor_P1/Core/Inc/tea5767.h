#ifndef TEA5767_H
#define TEA5767_H

#include "main.h"
#include <stdint.h>

/* TEA5767 一次读回的状态。字段含义见数据手册第 5 字节状态字。 */
typedef struct
{
    uint8_t  ready;          /* READY：1 表示 PLL 已锁定 */
    uint8_t  stereo;         /* STEREO：1 表示收到立体声导频 */
    uint8_t  if_counter;     /* IF 计数器，0..127，可用于判断邻频/噪声 */
    uint8_t  adc_level;      /* ADC 电平，0..15，仅相对值，不是 dBm */
    uint16_t pll;            /* 14 位 PLL 字 */
    float    frequency_mhz;  /* 由 PLL 反算的中心频率 */
    uint8_t  raw[5];         /* 原始 5 字节，排查时直接打印 */
} TEA5767_Status;

/* 探测 0x60 是否存在；返回 HAL_OK 表示 ACK 正常。 */
HAL_StatusTypeDef TEA5767_Probe(void);

/* 设置频率，范围 87.5..108.0 MHz；成功返回 HAL_OK。 */
HAL_StatusTypeDef TEA5767_SetFrequency(float frequency_mhz);

/* 读回 5 字节状态并解析；status 不能为 NULL。 */
HAL_StatusTypeDef TEA5767_GetStatus(TEA5767_Status *status);

/* 静音/取消静音；会保留当前频率。 */
HAL_StatusTypeDef TEA5767_SetMute(uint8_t mute);

/* 强制单声道/立体声；会保留当前频率。 */
HAL_StatusTypeDef TEA5767_SetMono(uint8_t mono);

/* 频率与 PLL 字互算，供 CLI 显示和单元测试使用。 */
uint16_t TEA5767_FrequencyToPll(float frequency_mhz);
float    TEA5767_PllToFrequency(uint16_t pll);

#endif /* TEA5767_H */

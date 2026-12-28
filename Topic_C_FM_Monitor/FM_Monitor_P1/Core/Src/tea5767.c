#include "tea5767.h"
#include "app_config.h"
#include "i2c.h"

#include <stddef.h>

/* TEA5767 的 7 位地址是 0x60，HAL 使用左移后的 8 位地址。 */
#define TEA5767_ADDR        ((uint16_t)(APP_I2C_TEA5767 << 1))

/* 保留最近一次写入的频率和静音/单声道设置，便于 mute/mono 时不丢频率。 */
static uint16_t s_pll;
static uint8_t  s_mute;
static uint8_t  s_mono;

/*
 * 写 5 个控制字节。
 * byte1：MUTE + PLL13..8；byte2：PLL7..0；
 * byte3：HLSI=1（高边注入，和 +225 kHz 的 PLL 公式配套）+ MS + MR；
 * byte4：XTAL=1（0x10）选择 32.768 kHz 晶振参考！写 0 会按 13 MHz
 *        参考分频，PLL 会偏到别的频率，表现为只有噪声、收不到台。
 * byte5：保持 0。
 */
static HAL_StatusTypeDef TEA5767_WriteRegisters(uint16_t pll)
{
    uint8_t buffer[5];

    buffer[0] = (uint8_t)((s_mute != 0U ? 0x80U : 0x00U) |
                          (uint8_t)((pll >> 8) & 0x3FU));
    buffer[1] = (uint8_t)(pll & 0xFFU);
    /*
     * 单声道时：
     *   HLSI(0x10) 保持高边注入；
     *   MS(0x08)  强制单声道；
     *   MR(0x04)  静音右声道，只让左声道喇叭响。
     * 只写 MS 时 TEA5767 只是把左右声道混合，两路仍会同时出声。
     * s_mono=0 时 MS/MR 都清零，恢复左右双声道。
     */
    buffer[2] = (uint8_t)(0x10U |
                          (s_mono != 0U ? (0x08U | 0x04U) : 0x00U));
    buffer[3] = 0x10U;  /* XTAL=1: 32.768 kHz reference */
    buffer[4] = 0x00U;

    return HAL_I2C_Master_Transmit(&hi2c1, TEA5767_ADDR, buffer, 5U,
                                   APP_I2C_TIMEOUT_MS);
}

HAL_StatusTypeDef TEA5767_Probe(void)
{
    return HAL_I2C_IsDeviceReady(&hi2c1, TEA5767_ADDR, 3U,
                                 APP_I2C_TIMEOUT_MS);
}

uint16_t TEA5767_FrequencyToPll(float frequency_mhz)
{
    /* TEA5767 数据手册：PLL = 4 * (Frf + 225 kHz) / 32.768 kHz。 */
    float value = (4.0f * (frequency_mhz * 1000000.0f + 225000.0f)) / 32768.0f;

    if (value < 0.0f)
    {
        return 0U;
    }
    return (uint16_t)(value + 0.5f);
}

float TEA5767_PllToFrequency(uint16_t pll)
{
    return (((float)pll * 32768.0f) / 4.0f - 225000.0f) / 1000000.0f;
}

HAL_StatusTypeDef TEA5767_SetFrequency(float frequency_mhz)
{
    uint16_t pll;

    if ((frequency_mhz < 87.5f) || (frequency_mhz > 108.0f))
    {
        return HAL_ERROR;
    }

    pll = TEA5767_FrequencyToPll(frequency_mhz);
    if ((pll == 0U) || (pll > 0x3FFFU))
    {
        return HAL_ERROR;
    }

    s_mute = 0U;  /* 调台时恢复出声，避免之前试过 mute 后一直无声 */
    if (TEA5767_WriteRegisters(pll) != HAL_OK)
    {
        return HAL_ERROR;
    }

    s_pll = pll;
    return HAL_OK;
}

HAL_StatusTypeDef TEA5767_GetStatus(TEA5767_Status *status)
{
    uint8_t raw[5];
    uint8_t i;

    if (status == NULL)
    {
        return HAL_ERROR;
    }

    if (HAL_I2C_Master_Receive(&hi2c1, TEA5767_ADDR, raw, 5U,
                               APP_I2C_TIMEOUT_MS) != HAL_OK)
    {
        return HAL_ERROR;
    }

    status->ready      = (uint8_t)((raw[0] >> 7) & 0x01U);
    status->pll        = (uint16_t)(((uint16_t)(raw[0] & 0x3FU) << 8) | raw[1]);
    status->stereo     = (uint8_t)((raw[2] >> 7) & 0x01U);
    status->if_counter = (uint8_t)(raw[2] & 0x7FU);
    status->adc_level  = (uint8_t)((raw[3] >> 4) & 0x0FU);
    status->frequency_mhz = TEA5767_PllToFrequency(status->pll);

    for (i = 0U; i < 5U; i++)
    {
        status->raw[i] = raw[i];
    }

    return HAL_OK;
}

/* 取当前 PLL：优先用本驱动上次写入的值；没有就向芯片读回，避免 mute 时误调台。 */
static uint16_t TEA5767_CurrentPll(void)
{
    TEA5767_Status status;

    if (s_pll != 0U)
    {
        return s_pll;
    }
    if ((TEA5767_GetStatus(&status) == HAL_OK) && (status.pll != 0U))
    {
        s_pll = status.pll;
    }
    else
    {
        s_pll = TEA5767_FrequencyToPll(98.0f);
    }
    return s_pll;
}

HAL_StatusTypeDef TEA5767_SetMute(uint8_t mute)
{
    s_pll = TEA5767_CurrentPll();
    s_mute = (mute != 0U) ? 1U : 0U;
    return TEA5767_WriteRegisters(s_pll);
}

HAL_StatusTypeDef TEA5767_SetMono(uint8_t mono)
{
    s_pll = TEA5767_CurrentPll();
    s_mono = (mono != 0U) ? 1U : 0U;
    return TEA5767_WriteRegisters(s_pll);
}

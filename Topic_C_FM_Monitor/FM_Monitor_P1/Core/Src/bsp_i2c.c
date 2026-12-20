#include "bsp_i2c.h"
#include "i2c.h"

#include <stddef.h>

#define I2C_PORT       GPIOB
#define I2C_SCL_PIN    GPIO_PIN_6
#define I2C_SDA_PIN    GPIO_PIN_7

static uint32_t s_error = 0U;

static void I2C_Delay(void)
{
    volatile uint32_t i;

    for (i = 0U; i < 80U; i++)
    {
        __NOP();
    }
}

static void I2C_SclHigh(void) { HAL_GPIO_WritePin(I2C_PORT, I2C_SCL_PIN, GPIO_PIN_SET); }
static void I2C_SclLow(void)  { HAL_GPIO_WritePin(I2C_PORT, I2C_SCL_PIN, GPIO_PIN_RESET); }
static void I2C_SdaHigh(void) { HAL_GPIO_WritePin(I2C_PORT, I2C_SDA_PIN, GPIO_PIN_SET); }
static void I2C_SdaLow(void)  { HAL_GPIO_WritePin(I2C_PORT, I2C_SDA_PIN, GPIO_PIN_RESET); }

static void I2C_Start(void)
{
    I2C_SdaHigh();
    I2C_SclHigh();
    I2C_Delay();
    I2C_SdaLow();
    I2C_Delay();
    I2C_SclLow();
    I2C_Delay();
}

static void I2C_Stop(void)
{
    I2C_SdaLow();
    I2C_Delay();
    I2C_SclHigh();
    I2C_Delay();
    I2C_SdaHigh();
    I2C_Delay();
}

/* 返回 0 表示收到 ACK，1 表示 NACK。 */
static uint8_t I2C_WriteByte(uint8_t value)
{
    uint8_t bit;
    uint8_t nack;

    for (bit = 0U; bit < 8U; bit++)
    {
        if ((value & (uint8_t)(0x80U >> bit)) != 0U)
        {
            I2C_SdaHigh();
        }
        else
        {
            I2C_SdaLow();
        }
        I2C_Delay();
        I2C_SclHigh();
        I2C_Delay();
        I2C_SclLow();
        I2C_Delay();
    }

    I2C_SdaHigh();
    I2C_Delay();
    I2C_SclHigh();
    I2C_Delay();
    nack = (HAL_GPIO_ReadPin(I2C_PORT, I2C_SDA_PIN) == GPIO_PIN_SET) ? 1U : 0U;
    I2C_SclLow();
    I2C_Delay();
    return nack;
}

static uint8_t I2C_ReadByte(uint8_t send_ack)
{
    uint8_t bit;
    uint8_t value = 0U;

    I2C_SdaHigh();
    for (bit = 0U; bit < 8U; bit++)
    {
        I2C_SclHigh();
        I2C_Delay();
        value = (uint8_t)((value << 1) |
                          ((HAL_GPIO_ReadPin(I2C_PORT, I2C_SDA_PIN) == GPIO_PIN_SET) ? 1U : 0U));
        I2C_SclLow();
        I2C_Delay();
    }

    if (send_ack != 0U)
    {
        I2C_SdaLow();
    }
    else
    {
        I2C_SdaHigh();
    }
    I2C_Delay();
    I2C_SclHigh();
    I2C_Delay();
    I2C_SclLow();
    I2C_SdaHigh();
    I2C_Delay();
    return value;
}

void BspI2C_Init(void)
{
    GPIO_InitTypeDef gpio = {0};

    __HAL_RCC_GPIOB_CLK_ENABLE();
    gpio.Pin = I2C_SCL_PIN | I2C_SDA_PIN;
    gpio.Mode = GPIO_MODE_OUTPUT_OD;
    gpio.Pull = GPIO_PULLUP;
    gpio.Speed = GPIO_SPEED_FREQ_HIGH;
    HAL_GPIO_Init(I2C_PORT, &gpio);
    I2C_SdaHigh();
    I2C_SclHigh();
    I2C_Delay();
}

HAL_StatusTypeDef HAL_I2C_Init(I2C_HandleTypeDef *hi2c)
{
    (void)hi2c;
    BspI2C_Init();
    s_error = 0U;
    return HAL_OK;
}

uint32_t HAL_I2C_GetError(I2C_HandleTypeDef *hi2c)
{
    (void)hi2c;
    return s_error;
}

HAL_StatusTypeDef HAL_I2C_IsDeviceReady(I2C_HandleTypeDef *hi2c,
                                        uint16_t DevAddress, uint32_t Trials,
                                        uint32_t Timeout)
{
    uint32_t trial;

    (void)hi2c;
    (void)Timeout;
    for (trial = 0U; trial < Trials; trial++)
    {
        I2C_Start();
        if (I2C_WriteByte((uint8_t)(DevAddress & 0xFEU)) == 0U)
        {
            I2C_Stop();
            s_error = 0U;
            return HAL_OK;
        }
        I2C_Stop();
    }
    s_error = 4U; /* HAL_I2C_ERROR_AF */
    return HAL_ERROR;
}

HAL_StatusTypeDef HAL_I2C_Master_Transmit(I2C_HandleTypeDef *hi2c,
                                          uint16_t DevAddress, uint8_t *pData,
                                          uint16_t Size, uint32_t Timeout)
{
    uint16_t i;

    (void)hi2c;
    (void)Timeout;
    if ((pData == NULL) && (Size != 0U))
    {
        return HAL_ERROR;
    }
    I2C_Start();
    if (I2C_WriteByte((uint8_t)(DevAddress & 0xFEU)) != 0U)
    {
        I2C_Stop();
        s_error = 4U;
        return HAL_ERROR;
    }
    for (i = 0U; i < Size; i++)
    {
        if (I2C_WriteByte(pData[i]) != 0U)
        {
            I2C_Stop();
            s_error = 4U;
            return HAL_ERROR;
        }
    }
    I2C_Stop();
    s_error = 0U;
    return HAL_OK;
}

HAL_StatusTypeDef HAL_I2C_Master_Receive(I2C_HandleTypeDef *hi2c,
                                         uint16_t DevAddress, uint8_t *pData,
                                         uint16_t Size, uint32_t Timeout)
{
    uint16_t i;

    (void)hi2c;
    (void)Timeout;
    if ((pData == NULL) && (Size != 0U))
    {
        return HAL_ERROR;
    }
    I2C_Start();
    if (I2C_WriteByte((uint8_t)((DevAddress & 0xFEU) | 0x01U)) != 0U)
    {
        I2C_Stop();
        s_error = 4U;
        return HAL_ERROR;
    }
    for (i = 0U; i < Size; i++)
    {
        pData[i] = I2C_ReadByte((uint8_t)((i + 1U) < Size));
    }
    I2C_Stop();
    s_error = 0U;
    return HAL_OK;
}

HAL_StatusTypeDef HAL_I2C_Mem_Read(I2C_HandleTypeDef *hi2c,
                                   uint16_t DevAddress, uint16_t MemAddress,
                                   uint16_t MemAddSize, uint8_t *pData,
                                   uint16_t Size, uint32_t Timeout)
{
    uint16_t i;

    (void)hi2c;
    (void)MemAddSize;
    (void)Timeout;
    if ((pData == NULL) && (Size != 0U))
    {
        return HAL_ERROR;
    }
    I2C_Start();
    if (I2C_WriteByte((uint8_t)(DevAddress & 0xFEU)) != 0U)
    {
        I2C_Stop();
        s_error = 4U;
        return HAL_ERROR;
    }
    if (I2C_WriteByte((uint8_t)MemAddress) != 0U)
    {
        I2C_Stop();
        s_error = 4U;
        return HAL_ERROR;
    }
    I2C_Start();
    if (I2C_WriteByte((uint8_t)((DevAddress & 0xFEU) | 0x01U)) != 0U)
    {
        I2C_Stop();
        s_error = 4U;
        return HAL_ERROR;
    }
    for (i = 0U; i < Size; i++)
    {
        pData[i] = I2C_ReadByte((uint8_t)((i + 1U) < Size));
    }
    I2C_Stop();
    s_error = 0U;
    return HAL_OK;
}

HAL_StatusTypeDef HAL_I2C_Mem_Write(I2C_HandleTypeDef *hi2c,
                                    uint16_t DevAddress, uint16_t MemAddress,
                                    uint16_t MemAddSize, uint8_t *pData,
                                    uint16_t Size, uint32_t Timeout)
{
    uint16_t i;

    (void)hi2c;
    (void)MemAddSize;
    (void)Timeout;
    if ((pData == NULL) && (Size != 0U))
    {
        return HAL_ERROR;
    }
    I2C_Start();
    if (I2C_WriteByte((uint8_t)(DevAddress & 0xFEU)) != 0U)
    {
        I2C_Stop();
        s_error = 4U;
        return HAL_ERROR;
    }
    if (I2C_WriteByte((uint8_t)MemAddress) != 0U)
    {
        I2C_Stop();
        s_error = 4U;
        return HAL_ERROR;
    }
    for (i = 0U; i < Size; i++)
    {
        if (I2C_WriteByte(pData[i]) != 0U)
        {
            I2C_Stop();
            s_error = 4U;
            return HAL_ERROR;
        }
    }
    I2C_Stop();
    s_error = 0U;
    return HAL_OK;
}

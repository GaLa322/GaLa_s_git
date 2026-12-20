#include "w25q80.h"
#include "app_config.h"
#include "spi.h"

#include <stddef.h>

#define W25Q80_CMD_WRITE_ENABLE  0x06U
#define W25Q80_CMD_READ_STATUS1  0x05U
#define W25Q80_CMD_READ_DATA     0x03U
#define W25Q80_CMD_PAGE_PROGRAM  0x02U
#define W25Q80_CMD_SECTOR_ERASE  0x20U
#define W25Q80_CMD_JEDEC_ID      0x9FU

#define W25Q80_CS_LOW()   HAL_GPIO_WritePin(SPI1_CS_GPIO_Port, SPI1_CS_Pin, GPIO_PIN_RESET)
#define W25Q80_CS_HIGH()  HAL_GPIO_WritePin(SPI1_CS_GPIO_Port, SPI1_CS_Pin, GPIO_PIN_SET)

static uint8_t s_present;

static HAL_StatusTypeDef W25Q80_ReadStatus(uint8_t *status)
{
    uint8_t cmd = W25Q80_CMD_READ_STATUS1;
    HAL_StatusTypeDef result;

    W25Q80_CS_LOW();
    result = HAL_SPI_Transmit(&hspi1, &cmd, 1U, APP_SPI_TIMEOUT_MS);
    if (result == HAL_OK)
    {
        result = HAL_SPI_Receive(&hspi1, status, 1U, APP_SPI_TIMEOUT_MS);
    }
    W25Q80_CS_HIGH();

    return result;
}

static HAL_StatusTypeDef W25Q80_WaitReady(uint32_t timeout_ms)
{
    uint32_t start = HAL_GetTick();
    uint8_t status = 0U;

    for (;;)
    {
        if (W25Q80_ReadStatus(&status) != HAL_OK)
        {
            return HAL_ERROR;
        }
        if ((status & 0x01U) == 0U)
        {
            return HAL_OK;
        }
        if ((HAL_GetTick() - start) > timeout_ms)
        {
            return HAL_TIMEOUT;
        }
    }
}

static HAL_StatusTypeDef W25Q80_WriteEnable(void)
{
    uint8_t cmd = W25Q80_CMD_WRITE_ENABLE;
    HAL_StatusTypeDef result;

    W25Q80_CS_LOW();
    result = HAL_SPI_Transmit(&hspi1, &cmd, 1U, APP_SPI_TIMEOUT_MS);
    W25Q80_CS_HIGH();

    if (result != HAL_OK)
    {
        return result;
    }
    return W25Q80_WaitReady(100U);
}

HAL_StatusTypeDef W25Q80_ReadJedec(uint8_t id[3])
{
    uint8_t tx[4] = {W25Q80_CMD_JEDEC_ID, 0xFFU, 0xFFU, 0xFFU};
    uint8_t rx[4] = {0U, 0U, 0U, 0U};
    HAL_StatusTypeDef result;

    if (id == NULL)
    {
        return HAL_ERROR;
    }

    W25Q80_CS_LOW();
    result = HAL_SPI_TransmitReceive(&hspi1, tx, rx, 4U, APP_SPI_TIMEOUT_MS);
    W25Q80_CS_HIGH();

    if (result != HAL_OK)
    {
        return result;
    }

    id[0] = rx[1];
    id[1] = rx[2];
    id[2] = rx[3];
    return HAL_OK;
}

HAL_StatusTypeDef W25Q80_Init(void)
{
    uint8_t id[3] = {0U, 0U, 0U};

    s_present = 0U;

    if (W25Q80_ReadJedec(id) != HAL_OK)
    {
        return HAL_ERROR;
    }

    /* Winbond manufacturer ID is 0xEF; do not hard-code the capacity byte. */
    if (id[0] == 0xEFU)
    {
        s_present = 1U;
        return HAL_OK;
    }

    return HAL_ERROR;
}

uint8_t W25Q80_IsPresent(void)
{
    return s_present;
}

HAL_StatusTypeDef W25Q80_Read(uint32_t address, uint8_t *data, uint16_t length)
{
    uint8_t header[4];
    HAL_StatusTypeDef result;

    if ((data == NULL) || (length == 0U) ||
        ((address + length) > W25Q80_CAPACITY))
    {
        return HAL_ERROR;
    }

    header[0] = W25Q80_CMD_READ_DATA;
    header[1] = (uint8_t)((address >> 16) & 0xFFU);
    header[2] = (uint8_t)((address >> 8) & 0xFFU);
    header[3] = (uint8_t)(address & 0xFFU);

    W25Q80_CS_LOW();
    result = HAL_SPI_Transmit(&hspi1, header, 4U, APP_SPI_TIMEOUT_MS);
    if (result == HAL_OK)
    {
        result = HAL_SPI_Receive(&hspi1, data, length, APP_SPI_TIMEOUT_MS);
    }
    W25Q80_CS_HIGH();

    return result;
}

static HAL_StatusTypeDef W25Q80_PageProgram(uint32_t address,
                                            const uint8_t *data,
                                            uint16_t length)
{
    uint8_t header[4];
    HAL_StatusTypeDef result;

    if ((data == NULL) || (length == 0U) || (length > W25Q80_PAGE_SIZE) ||
        (((address & 0xFFU) + length) > W25Q80_PAGE_SIZE))
    {
        return HAL_ERROR;
    }

    header[0] = W25Q80_CMD_PAGE_PROGRAM;
    header[1] = (uint8_t)((address >> 16) & 0xFFU);
    header[2] = (uint8_t)((address >> 8) & 0xFFU);
    header[3] = (uint8_t)(address & 0xFFU);

    if (W25Q80_WriteEnable() != HAL_OK)
    {
        return HAL_ERROR;
    }

    W25Q80_CS_LOW();
    result = HAL_SPI_Transmit(&hspi1, header, 4U, APP_SPI_TIMEOUT_MS);
    if (result == HAL_OK)
    {
        result = HAL_SPI_Transmit(&hspi1, (uint8_t *)data, length,
                                  APP_SPI_TIMEOUT_MS);
    }
    W25Q80_CS_HIGH();

    if (result != HAL_OK)
    {
        return result;
    }
    return W25Q80_WaitReady(100U);
}

HAL_StatusTypeDef W25Q80_Write(uint32_t address, const uint8_t *data,
                              uint16_t length)
{
    uint16_t done = 0U;

    if ((data == NULL) || (length == 0U) ||
        ((address + length) > W25Q80_CAPACITY))
    {
        return HAL_ERROR;
    }

    while (done < length)
    {
        uint32_t current = address + done;
        uint16_t page_left = (uint16_t)(W25Q80_PAGE_SIZE -
                                        (current & (W25Q80_PAGE_SIZE - 1U)));
        uint16_t chunk = (uint16_t)(length - done);

        if (chunk > page_left)
        {
            chunk = page_left;
        }
        if (W25Q80_PageProgram(current, data + done, chunk) != HAL_OK)
        {
            return HAL_ERROR;
        }
        done = (uint16_t)(done + chunk);
    }

    return HAL_OK;
}

HAL_StatusTypeDef W25Q80_SectorErase(uint16_t sector)
{
    uint8_t header[4];
    uint32_t address;
    HAL_StatusTypeDef result;

    if (sector >= APP_W25Q80_SECTOR_COUNT)
    {
        return HAL_ERROR;
    }

    address = (uint32_t)sector * W25Q80_SECTOR_SIZE;
    header[0] = W25Q80_CMD_SECTOR_ERASE;
    header[1] = (uint8_t)((address >> 16) & 0xFFU);
    header[2] = (uint8_t)((address >> 8) & 0xFFU);
    header[3] = (uint8_t)(address & 0xFFU);

    if (W25Q80_WriteEnable() != HAL_OK)
    {
        return HAL_ERROR;
    }

    W25Q80_CS_LOW();
    result = HAL_SPI_Transmit(&hspi1, header, 4U, APP_SPI_TIMEOUT_MS);
    W25Q80_CS_HIGH();

    if (result != HAL_OK)
    {
        return result;
    }
    return W25Q80_WaitReady(2000U);
}

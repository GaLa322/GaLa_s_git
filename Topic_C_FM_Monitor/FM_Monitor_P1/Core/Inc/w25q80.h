#ifndef W25Q80_H
#define W25Q80_H

#include "main.h"
#include <stdint.h>

#define W25Q80_PAGE_SIZE     256U
#define W25Q80_SECTOR_SIZE   4096UL
#define W25Q80_CAPACITY      (1024UL * 1024UL)

/* Probe JEDEC ID at boot. Returns HAL_OK only when a W25Q80 answers. */
HAL_StatusTypeDef W25Q80_Init(void);
uint8_t W25Q80_IsPresent(void);

/* JEDEC ID: W25Q80 expects EF 40 14. */
HAL_StatusTypeDef W25Q80_ReadJedec(uint8_t id[3]);

/* Address is a 24-bit byte offset. Read/write may cross pages. */
HAL_StatusTypeDef W25Q80_Read(uint32_t address, uint8_t *data, uint16_t length);
HAL_StatusTypeDef W25Q80_Write(uint32_t address, const uint8_t *data,
                              uint16_t length);

/* Erase one 4 KiB sector (0..255 for W25Q80). */
HAL_StatusTypeDef W25Q80_SectorErase(uint16_t sector);

#endif /* W25Q80_H */

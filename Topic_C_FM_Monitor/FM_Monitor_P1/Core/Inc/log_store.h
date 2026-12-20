#ifndef LOG_STORE_H
#define LOG_STORE_H

#include "main.h"
#include <stdint.h>

#define LOG_SLOT_SIZE            128U
#define LOG_SLOT_HEADER_SIZE     12U
#define LOG_RECORD_MAX_PAYLOAD   (LOG_SLOT_SIZE - LOG_SLOT_HEADER_SIZE)

#define LOG_MAGIC0               0x47U
#define LOG_MAGIC1               0x4CU

typedef enum
{
    LOG_TYPE_SCAN = 1U,
    LOG_TYPE_EVENT = 2U
} LogType;

typedef struct
{
    uint32_t seq;
    uint8_t  type;
    uint8_t  len;
    uint8_t  payload[LOG_RECORD_MAX_PAYLOAD];
} LogRecord;

/* Scan both partitions, rebuild counters/sequence, and locate the next slot.
 * Does not erase flash. */
HAL_StatusTypeDef LogStore_Init(void);

/* Append one record. Erases the target sector when the ring enters slot 0. */
HAL_StatusTypeDef LogStore_Append(LogType type, const void *payload, uint8_t len);

uint16_t LogStore_Count(LogType type);

/* Next absolute slot index; use with ReadSlot() to walk backwards. */
uint16_t LogStore_WriteIndex(LogType type);

HAL_StatusTypeDef LogStore_ReadSlot(LogType type, uint16_t index, LogRecord *out);

/* Highest sequence number of the requested type, or HAL_ERROR if empty. */
HAL_StatusTypeDef LogStore_ReadNewest(LogType type, LogRecord *out);

#endif /* LOG_STORE_H */

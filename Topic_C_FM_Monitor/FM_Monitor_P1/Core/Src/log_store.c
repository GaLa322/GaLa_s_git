#include "log_store.h"
#include "app_config.h"
#include "crc32.h"
#include "w25q80.h"

#include <string.h>

typedef struct
{
    uint16_t start_sector;
    uint16_t sector_count;
} LogPartition;

static const LogPartition s_partitions[3] =
{
    {0U, 0U},
    {APP_LOG_SCAN_START_SECTOR, APP_LOG_SCAN_SECTOR_COUNT},
    {APP_LOG_EVENT_START_SECTOR, APP_LOG_EVENT_SECTOR_COUNT}
};

static uint16_t s_sector[3];
static uint16_t s_slot[3];
static uint16_t s_count[3];
static uint32_t s_next_seq;

static uint16_t Log_Capacity(LogType type)
{
    return (uint16_t)(s_partitions[type].sector_count *
                      (W25Q80_SECTOR_SIZE / LOG_SLOT_SIZE));
}

static uint32_t Log_Address(LogType type, uint16_t index)
{
    uint16_t sector = (uint16_t)(index / (W25Q80_SECTOR_SIZE / LOG_SLOT_SIZE));
    uint16_t slot = (uint16_t)(index % (W25Q80_SECTOR_SIZE / LOG_SLOT_SIZE));
    uint32_t sector_index = (uint32_t)s_partitions[type].start_sector + sector;

    return (sector_index * W25Q80_SECTOR_SIZE) + ((uint32_t)slot * LOG_SLOT_SIZE);
}

static uint32_t Log_RecordCrc(const uint8_t *raw, uint8_t len)
{
    /* type + len + seq + payload; excludes magic and crc. */
    return Crc32_Calc(raw + 2U, (uint32_t)len + 6U);
}

static HAL_StatusTypeDef Log_ReadRaw(LogType type, uint16_t index, uint8_t *raw)
{
    if (index >= Log_Capacity(type))
    {
        return HAL_ERROR;
    }
    return W25Q80_Read(Log_Address(type, index), raw, LOG_SLOT_SIZE);
}

static uint8_t Log_IsBlank(const uint8_t *raw)
{
    uint16_t i;

    for (i = 0U; i < LOG_SLOT_SIZE; i++)
    {
        if (raw[i] != 0xFFU)
        {
            return 0U;
        }
    }
    return 1U;
}

HAL_StatusTypeDef LogStore_Init(void)
{
    uint8_t type;
    uint16_t i;
    uint8_t raw[LOG_SLOT_SIZE];
    uint32_t max_seq = 0U;
    uint8_t found_any = 0U;

    s_next_seq = 1U;
    for (type = 1U; type <= 2U; type++)
    {
        uint16_t capacity = Log_Capacity((LogType)type);
        uint16_t first_blank = 0xFFFFU;
        uint8_t first_blank_seen = 0U;

        s_sector[type] = 0U;
        s_slot[type] = 0U;
        s_count[type] = 0U;

        for (i = 0U; i < capacity; i++)
        {
            if (Log_ReadRaw((LogType)type, i, raw) != HAL_OK)
            {
                return HAL_ERROR;
            }

            if (Log_IsBlank(raw) != 0U)
            {
                if (first_blank_seen == 0U)
                {
                    first_blank = i;
                    first_blank_seen = 1U;
                }
                continue;
            }

            if ((raw[0] == LOG_MAGIC0) && (raw[1] == LOG_MAGIC1))
            {
                uint8_t len = raw[3];
                uint32_t seq;
                uint32_t crc;

                if (len > LOG_RECORD_MAX_PAYLOAD)
                {
                    continue;
                }
                (void)memcpy(&seq, &raw[4], 4U);
                (void)memcpy(&crc, &raw[8], 4U);
                if (crc == Log_RecordCrc(raw, len) && (seq != 0U))
                {
                    s_count[type]++;
                    found_any = 1U;
                    if (seq > max_seq)
                    {
                        max_seq = seq;
                    }
                }
            }
        }

        if (first_blank_seen != 0U)
        {
            s_slot[type] = first_blank;
            s_sector[type] = (uint16_t)(first_blank /
                                (W25Q80_SECTOR_SIZE / LOG_SLOT_SIZE));
        }
        else
        {
            s_slot[type] = 0U;
            s_sector[type] = 0U;
        }
    }

    if (found_any != 0U)
    {
        s_next_seq = max_seq + 1U;
    }
    return HAL_OK;
}

HAL_StatusTypeDef LogStore_Append(LogType type, const void *payload, uint8_t len)
{
    uint8_t raw[LOG_SLOT_SIZE];
    uint16_t index;
    uint32_t address;
    uint32_t crc;

    if (((type != LOG_TYPE_SCAN) && (type != LOG_TYPE_EVENT)) ||
        (payload == NULL) || (len == 0U) ||
        (len > LOG_RECORD_MAX_PAYLOAD))
    {
        return HAL_ERROR;
    }

    index = (uint16_t)((s_sector[type] * (W25Q80_SECTOR_SIZE / LOG_SLOT_SIZE)) +
                       s_slot[type]);
    address = Log_Address(type, index);

    if (s_slot[type] == 0U)
    {
        if (W25Q80_SectorErase((uint16_t)(s_partitions[type].start_sector +
                                          s_sector[type])) != HAL_OK)
        {
            return HAL_ERROR;
        }
    }

    (void)memset(raw, 0xFF, sizeof(raw));
    raw[0] = LOG_MAGIC0;
    raw[1] = LOG_MAGIC1;
    raw[2] = (uint8_t)type;
    raw[3] = len;
    (void)memcpy(&raw[4], &s_next_seq, 4U);
    (void)memcpy(raw + LOG_SLOT_HEADER_SIZE, payload, len);

    crc = Log_RecordCrc(raw, len);
    (void)memcpy(&raw[8], &crc, 4U);

    if (W25Q80_Write(address, raw, LOG_SLOT_SIZE) != HAL_OK)
    {
        return HAL_ERROR;
    }

    s_count[type]++;
    s_next_seq++;
    s_slot[type]++;
    if (s_slot[type] >= (W25Q80_SECTOR_SIZE / LOG_SLOT_SIZE))
    {
        s_slot[type] = 0U;
        s_sector[type]++;
        if (s_sector[type] >= s_partitions[type].sector_count)
        {
            s_sector[type] = 0U;
        }
    }
    return HAL_OK;
}

uint16_t LogStore_Count(LogType type)
{
    if ((type != LOG_TYPE_SCAN) && (type != LOG_TYPE_EVENT))
    {
        return 0U;
    }
    return s_count[type];
}

uint16_t LogStore_WriteIndex(LogType type)
{
    if ((type != LOG_TYPE_SCAN) && (type != LOG_TYPE_EVENT))
    {
        return 0U;
    }
    return (uint16_t)((s_sector[type] * (W25Q80_SECTOR_SIZE / LOG_SLOT_SIZE)) +
                      s_slot[type]);
}

HAL_StatusTypeDef LogStore_ReadSlot(LogType type, uint16_t index, LogRecord *out)
{
    uint8_t raw[LOG_SLOT_SIZE];
    uint8_t len;
    uint32_t seq;
    uint32_t crc;

    if ((out == NULL) || ((type != LOG_TYPE_SCAN) && (type != LOG_TYPE_EVENT)))
    {
        return HAL_ERROR;
    }
    if (Log_ReadRaw(type, index, raw) != HAL_OK)
    {
        return HAL_ERROR;
    }
    if ((raw[0] != LOG_MAGIC0) || (raw[1] != LOG_MAGIC1))
    {
        return HAL_ERROR;
    }

    len = raw[3];
    if (len > LOG_RECORD_MAX_PAYLOAD)
    {
        return HAL_ERROR;
    }
    (void)memcpy(&seq, &raw[4], 4U);
    (void)memcpy(&crc, &raw[8], 4U);
    if ((seq == 0U) || (crc != Log_RecordCrc(raw, len)))
    {
        return HAL_ERROR;
    }

    out->seq = seq;
    out->type = type;
    out->len = len;
    (void)memset(out->payload, 0, sizeof(out->payload));
    (void)memcpy(out->payload, raw + LOG_SLOT_HEADER_SIZE, len);
    return HAL_OK;
}

HAL_StatusTypeDef LogStore_ReadNewest(LogType type, LogRecord *out)
{
    LogRecord record;
    uint16_t i;
    uint16_t capacity;
    uint8_t found = 0U;

    if (out == NULL)
    {
        return HAL_ERROR;
    }

    capacity = Log_Capacity(type);
    for (i = 0U; i < capacity; i++)
    {
        if (LogStore_ReadSlot(type, i, &record) == HAL_OK)
        {
            if ((found == 0U) || (record.seq > out->seq))
            {
                *out = record;
                found = 1U;
            }
        }
    }

    return (found != 0U) ? HAL_OK : HAL_ERROR;
}

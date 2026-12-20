#ifndef CONFIG_STORE_H
#define CONFIG_STORE_H

#include "main.h"
#include <stdint.h>

#define CONFIG_VERSION          1U
#define CONFIG_MAX_WHITELIST    16U

typedef struct
{
    uint16_t freq_10khz;   /* 887 = 88.7 MHz */
    uint8_t  baseline;     /* expected ADC level, 0..15 */
    uint8_t  tolerance;    /* allowed |adc-baseline|, in ADC counts */
} ConfigWhitelist;

typedef struct
{
    uint32_t magic;
    uint16_t version;
    uint16_t size;
    uint32_t crc;

    uint32_t scan_period_s;
    uint8_t  anomaly_delta;      /* peak threshold = noise + delta */
    uint8_t  whitelist_count;
    uint8_t  net_auto;           /* 0 = connect only on command */
    uint8_t  reserved0;

    char     ssid[32];
    char     pass[64];
    char     host[32];
    uint16_t port;
    uint16_t reserved1;

    ConfigWhitelist whitelist[CONFIG_MAX_WHITELIST];
} AppConfig;

/* Returns the RAM copy; never NULL after Config_Load(). */
AppConfig *Config_Get(void);

/* Read the last flash page. Invalid/blank content falls back to defaults and
 * returns HAL_ERROR, but the RAM copy is always usable. */
HAL_StatusTypeDef Config_Load(void);

/* Erase + program + verify the last flash page. */
HAL_StatusTypeDef Config_Save(void);

/* Restore RAM defaults only; call Config_Save() to persist. */
void Config_ResetDefaults(void);

/* Whitelist helpers return HAL_OK / HAL_ERROR; changes are RAM-only. */
HAL_StatusTypeDef Config_AddWhitelist(uint16_t freq_10khz, uint8_t baseline,
                                      uint8_t tolerance);
HAL_StatusTypeDef Config_RemoveWhitelist(uint16_t freq_10khz);
int Config_FindWhitelist(uint16_t freq_10khz, uint8_t tolerance);

#endif /* CONFIG_STORE_H */

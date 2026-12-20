#include "config_store.h"
#include "app_config.h"
#include "crc32.h"

#include <stddef.h>
#include <string.h>

static AppConfig s_config;

static void Config_CopyString(char *dst, size_t dst_size, const char *src)
{
    if ((dst == NULL) || (dst_size == 0U))
    {
        return;
    }
    if (src == NULL)
    {
        dst[0] = '\0';
        return;
    }
    (void)strncpy(dst, src, dst_size - 1U);
    dst[dst_size - 1U] = '\0';
}

static uint32_t Config_CalcCrc(const AppConfig *config)
{
    AppConfig copy = *config;

    copy.magic = APP_CONFIG_MAGIC;
    copy.version = CONFIG_VERSION;
    copy.size = (uint16_t)sizeof(AppConfig);
    copy.crc = 0U;
    return Crc32_Calc(&copy, (uint32_t)sizeof(copy));
}

static void Config_Sanitize(AppConfig *config)
{
    if (config->anomaly_delta < 1U)
    {
        config->anomaly_delta = 1U;
    }
    if (config->anomaly_delta > 15U)
    {
        config->anomaly_delta = 15U;
    }
    if (config->scan_period_s < 60U)
    {
        config->scan_period_s = 60U;
    }
    if (config->whitelist_count > CONFIG_MAX_WHITELIST)
    {
        config->whitelist_count = CONFIG_MAX_WHITELIST;
    }
    if (config->port == 0U)
    {
        config->port = APP_SERVER_PORT_DEFAULT;
    }
    config->ssid[sizeof(config->ssid) - 1U] = '\0';
    config->pass[sizeof(config->pass) - 1U] = '\0';
    config->host[sizeof(config->host) - 1U] = '\0';
}

void Config_ResetDefaults(void)
{
    uint8_t i;

    (void)memset(&s_config, 0, sizeof(s_config));
    s_config.magic = APP_CONFIG_MAGIC;
    s_config.version = CONFIG_VERSION;
    s_config.size = (uint16_t)sizeof(AppConfig);
    s_config.scan_period_s = 600U;
    s_config.anomaly_delta = 3U;
    s_config.net_auto = 0U;
    s_config.port = APP_SERVER_PORT_DEFAULT;
    Config_CopyString(s_config.ssid, sizeof(s_config.ssid), APP_WIFI_SSID_DEFAULT);
    Config_CopyString(s_config.pass, sizeof(s_config.pass), APP_WIFI_PASS_DEFAULT);
    Config_CopyString(s_config.host, sizeof(s_config.host), APP_SERVER_HOST_DEFAULT);

    /* Bench defaults only; replace with measured Chongqing stations after P5. */
    s_config.whitelist_count = 5U;
    s_config.whitelist[0].freq_10khz = 887U;
    s_config.whitelist[1].freq_10khz = 924U;
    s_config.whitelist[2].freq_10khz = 980U;
    s_config.whitelist[3].freq_10khz = 1015U;
    s_config.whitelist[4].freq_10khz = 1058U;
    for (i = 0U; i < s_config.whitelist_count; i++)
    {
        s_config.whitelist[i].baseline = 8U;
        s_config.whitelist[i].tolerance = 3U;
    }
    s_config.crc = Config_CalcCrc(&s_config);
}

AppConfig *Config_Get(void)
{
    return &s_config;
}

HAL_StatusTypeDef Config_Load(void)
{
    AppConfig loaded;

    (void)memcpy(&loaded, (const void *)APP_CONFIG_FLASH_ADDR, sizeof(loaded));

    if ((loaded.magic == APP_CONFIG_MAGIC) &&
        (loaded.version == CONFIG_VERSION) &&
        (loaded.size == (uint16_t)sizeof(AppConfig)) &&
        (loaded.crc == Config_CalcCrc(&loaded)))
    {
        s_config = loaded;
        Config_Sanitize(&s_config);
        return HAL_OK;
    }

    Config_ResetDefaults();
    return HAL_ERROR;
}

HAL_StatusTypeDef Config_Save(void)
{
    AppConfig copy;
    uint8_t raw[sizeof(AppConfig)];
    uint16_t halfwords[(sizeof(AppConfig) + 1U) / 2U];
    FLASH_EraseInitTypeDef erase;
    uint32_t page_error = 0U;
    uint32_t i;
    HAL_StatusTypeDef result = HAL_OK;

    Config_Sanitize(&s_config);
    copy = s_config;
    copy.magic = APP_CONFIG_MAGIC;
    copy.version = CONFIG_VERSION;
    copy.size = (uint16_t)sizeof(AppConfig);
    copy.crc = 0U;
    copy.crc = Crc32_Calc(&copy, (uint32_t)sizeof(copy));

    (void)memset(raw, 0, sizeof(raw));
    (void)memcpy(raw, &copy, sizeof(copy));
    (void)memset(halfwords, 0, sizeof(halfwords));
    (void)memcpy(halfwords, raw, sizeof(raw));

    if (HAL_FLASH_Unlock() != HAL_OK)
    {
        return HAL_ERROR;
    }

    erase.TypeErase = FLASH_TYPEERASE_PAGES;
    erase.PageAddress = APP_CONFIG_FLASH_ADDR;
    erase.NbPages = 1U;
    if (HAL_FLASHEx_Erase(&erase, &page_error) != HAL_OK)
    {
        result = HAL_ERROR;
    }

    if (result == HAL_OK)
    {
        for (i = 0U; i < (uint32_t)((sizeof(AppConfig) + 1U) / 2U); i++)
        {
            if (HAL_FLASH_Program(FLASH_TYPEPROGRAM_HALFWORD,
                                  APP_CONFIG_FLASH_ADDR + (i * 2U),
                                  (uint64_t)halfwords[i]) != HAL_OK)
            {
                result = HAL_ERROR;
                break;
            }
        }
    }

    (void)HAL_FLASH_Lock();

    if (result == HAL_OK)
    {
        uint8_t verify[sizeof(AppConfig)];

        (void)memcpy(verify, (const void *)APP_CONFIG_FLASH_ADDR, sizeof(verify));
        if (memcmp(verify, raw, sizeof(raw)) != 0)
        {
            result = HAL_ERROR;
        }
    }

    if (result == HAL_OK)
    {
        s_config = copy;
    }
    return result;
}

HAL_StatusTypeDef Config_AddWhitelist(uint16_t freq_10khz, uint8_t baseline,
                                      uint8_t tolerance)
{
    uint8_t i;

    if ((freq_10khz < APP_SCAN_START_10KHZ) ||
        (freq_10khz > APP_SCAN_END_10KHZ) ||
        (baseline > 15U) || (tolerance > 15U))
    {
        return HAL_ERROR;
    }

    for (i = 0U; i < s_config.whitelist_count; i++)
    {
        if (s_config.whitelist[i].freq_10khz == freq_10khz)
        {
            s_config.whitelist[i].baseline = baseline;
            s_config.whitelist[i].tolerance = tolerance;
            return HAL_OK;
        }
    }

    if (s_config.whitelist_count >= CONFIG_MAX_WHITELIST)
    {
        return HAL_ERROR;
    }

    s_config.whitelist[s_config.whitelist_count].freq_10khz = freq_10khz;
    s_config.whitelist[s_config.whitelist_count].baseline = baseline;
    s_config.whitelist[s_config.whitelist_count].tolerance = tolerance;
    s_config.whitelist_count++;
    return HAL_OK;
}

HAL_StatusTypeDef Config_RemoveWhitelist(uint16_t freq_10khz)
{
    uint8_t i;
    uint8_t j;

    for (i = 0U; i < s_config.whitelist_count; i++)
    {
        if (s_config.whitelist[i].freq_10khz == freq_10khz)
        {
            for (j = i; j + 1U < s_config.whitelist_count; j++)
            {
                s_config.whitelist[j] = s_config.whitelist[j + 1U];
            }
            s_config.whitelist_count--;
            (void)memset(&s_config.whitelist[s_config.whitelist_count], 0,
                         sizeof(ConfigWhitelist));
            return HAL_OK;
        }
    }

    return HAL_ERROR;
}

int Config_FindWhitelist(uint16_t freq_10khz, uint8_t tolerance)
{
    uint8_t i;
    int delta;

    for (i = 0U; i < s_config.whitelist_count; i++)
    {
        delta = (int)freq_10khz - (int)s_config.whitelist[i].freq_10khz;
        if (delta < 0)
        {
            delta = -delta;
        }
        if (delta <= (int)tolerance)
        {
            return (int)i;
        }
    }

    return -1;
}

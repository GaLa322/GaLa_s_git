#include "sweep.h"
#include "app_config.h"
#include "config_store.h"
#include "log_store.h"
#include "tea5767.h"
#include "FreeRTOS.h"
#include "task.h"

#include <string.h>

static ScanReport s_last;
static uint8_t s_adc[APP_SCAN_POINT_COUNT];
static uint8_t s_stereo[APP_SCAN_POINT_COUNT];

static uint8_t Scan_MedianAdc(const uint8_t *values, uint16_t count)
{
    uint16_t hist[16];
    uint16_t i;
    uint16_t total = 0U;

    (void)memset(hist, 0, sizeof(hist));
    for (i = 0U; i < count; i++)
    {
        uint8_t value = values[i];

        if (value > 15U)
        {
            value = 15U;
        }
        hist[value]++;
    }
    for (i = 0U; i < 16U; i++)
    {
        total = (uint16_t)(total + hist[i]);
        if (total >= ((count / 2U) + 1U))
        {
            return (uint8_t)i;
        }
    }
    return 0U;
}

static uint8_t Scan_Median3(uint8_t a, uint8_t b, uint8_t c)
{
    if (a > b)
    {
        uint8_t t = a;
        a = b;
        b = t;
    }
    if (b > c)
    {
        b = c;
    }
    return (a > b) ? a : b;
}

static void Scan_SortPeaks(ScanReport *report)
{
    uint8_t i;
    uint8_t j;

    for (i = 1U; i < report->peak_count; i++)
    {
        ScanPeak key = report->peaks[i];

        j = i;
        while ((j > 0U) && (report->peaks[j - 1U].score < key.score))
        {
            report->peaks[j] = report->peaks[j - 1U];
            j--;
        }
        report->peaks[j] = key;
    }
}

static void Scan_Analyze(const uint8_t *adc, const uint8_t *stereo,
                         ScanReport *report)
{
    AppConfig *config = Config_Get();
    uint16_t threshold;
    uint16_t i;
    uint8_t found = 0U;

    report->noise = Scan_MedianAdc(adc, APP_SCAN_POINT_COUNT);
    threshold = (uint16_t)report->noise + config->anomaly_delta;
    if (threshold > 15U)
    {
        threshold = 15U;
    }

    for (i = 1U; (i + 1U) < APP_SCAN_POINT_COUNT; i++)
    {
        uint16_t best_index;
        uint8_t best_value;
        uint16_t j;
        uint16_t freq;
        uint8_t start;

        if ((adc[i] < threshold) ||
            (adc[i] < adc[i - 1U]) ||
            (adc[i] <= adc[i + 1U]))
        {
            continue;
        }

        best_index = i;
        best_value = adc[i];
        start = (uint8_t)((i > APP_SCAN_CLUSTER_GAP) ?
                          (i - APP_SCAN_CLUSTER_GAP) : 0U);
        for (j = start; (j <= (i + APP_SCAN_CLUSTER_GAP)) &&
                        (j < APP_SCAN_POINT_COUNT); j++)
        {
            if (adc[j] > best_value)
            {
                best_value = adc[j];
                best_index = j;
            }
        }

        freq = (uint16_t)(APP_SCAN_START_10KHZ + best_index);
        {
            int wl = Config_FindWhitelist(freq, 3U);
            uint8_t suspicious = (wl < 0) ? 1U : 0U;

            if (wl >= 0)
            {
                int base = (int)config->whitelist[wl].baseline;
                int tol = (int)config->whitelist[wl].tolerance;

                if (((int)best_value > (base + tol)) ||
                    ((int)best_value < (base - tol)))
                {
                    suspicious = 1U;
                }
            }
            if ((suspicious != 0U) && (found < SCAN_MAX_PEAKS))
            {
                report->peaks[found].freq_10khz = freq;
                report->peaks[found].adc = best_value;
                report->peaks[found].noise = report->noise;
                report->peaks[found].stereo = stereo[best_index];
                report->peaks[found].score =
                    (uint8_t)((best_value * 10U) +
                              ((stereo[best_index] != 0U) ? 2U : 0U));
                found++;
            }
        }

        i = (uint16_t)(best_index + APP_SCAN_CLUSTER_GAP);
    }

    report->peak_count = found;
    Scan_SortPeaks(report);
}

HAL_StatusTypeDef Scan_RunOnce(ScanReport *report)
{
    uint16_t i;
    uint8_t sample;

    if (report == NULL)
    {
        return HAL_ERROR;
    }

    for (i = 0U; i < APP_SCAN_POINT_COUNT; i++)
    {
        uint8_t values[APP_SCAN_SAMPLES];
        uint8_t stereos[APP_SCAN_SAMPLES];
        float frequency = (float)(APP_SCAN_START_10KHZ + i) / 10.0f;

        if (TEA5767_SetFrequency(frequency) != HAL_OK)
        {
            return HAL_ERROR;
        }
        vTaskDelay(pdMS_TO_TICKS(APP_SCAN_SETTLE_MS));

        for (sample = 0U; sample < APP_SCAN_SAMPLES; sample++)
        {
            TEA5767_Status status;

            if (TEA5767_GetStatus(&status) != HAL_OK)
            {
                return HAL_ERROR;
            }
            values[sample] = status.adc_level;
            stereos[sample] = status.stereo;
            if ((sample + 1U) < APP_SCAN_SAMPLES)
            {
                vTaskDelay(pdMS_TO_TICKS(APP_SCAN_SAMPLE_GAP_MS));
            }
        }

        s_adc[i] = Scan_Median3(values[0], values[1], values[2]);
        s_stereo[i] = stereos[0] | stereos[1] | stereos[2];
    }

    (void)memset(report, 0, sizeof(*report));
    report->timestamp = HAL_GetTick() / 1000U;
    report->points = APP_SCAN_POINT_COUNT;
    Scan_Analyze(s_adc, s_stereo, report);
    for (i = 0U; i < report->peak_count; i++)
    {
        (void)LogStore_Append(LOG_TYPE_EVENT, &report->peaks[i],
                              sizeof(ScanPeak));
    }
    s_last = *report;
    return HAL_OK;
}

const ScanReport *Scan_GetLast(void)
{
    return &s_last;
}

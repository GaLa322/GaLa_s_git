#ifndef SWEEP_H
#define SWEEP_H

#include "main.h"
#include <stdint.h>

#define SCAN_MAX_PEAKS 8U

typedef struct
{
    uint16_t freq_10khz;
    uint8_t  adc;
    uint8_t  reason;      /* 0 = new/out-of-whitelist peak, 1 = known channel anomaly */
    uint8_t  score;
    uint8_t  stereo;
} ScanPeak;

typedef struct
{
    uint32_t timestamp;   /* uptime seconds; P7 replaces with RTC Unix time */
    uint16_t points;      /* 206 */
    uint8_t  noise;
    uint8_t  peak_count;
    ScanPeak peaks[SCAN_MAX_PEAKS];
} ScanReport;

/* Real sweep: 206 points, 40 ms settle, 3 samples/point. Blocks ~10-15 s.
 * Returns HAL_ERROR on the first TEA5767 I2C failure. */
HAL_StatusTypeDef Scan_RunOnce(ScanReport *report);

/* Last completed real report. */
const ScanReport *Scan_GetLast(void);

#endif /* SWEEP_H */

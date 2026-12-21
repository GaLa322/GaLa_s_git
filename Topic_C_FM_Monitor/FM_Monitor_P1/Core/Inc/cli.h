#ifndef CLI_H
#define CLI_H

#include "sweep.h"

/* Reset the line editor state. Call before the scheduler starts. */
void Cli_Init(void);

/* FreeRTOS task entry for the USART2 command console. */
void Cli_Task(void *argument);

/* ScanTask 完成一次扫描后调用，打印与 `scan last` 相同的报告。 */
void Cli_PrintScanReport(const ScanReport *report);

#endif /* CLI_H */

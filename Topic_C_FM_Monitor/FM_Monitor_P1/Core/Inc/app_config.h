#ifndef APP_CONFIG_H
#define APP_CONFIG_H

#include <stdint.h>

#define APP_NAME            "FM_Monitor"
#define APP_VERSION         "P7.0"
#define APP_UART_BAUDRATE   115200U
#define APP_I2C_TIMEOUT_MS  50U
#define APP_SPI_TIMEOUT_MS  100U

/* USART2 debug console ring buffer (must be a power of two). */
#define APP_UART_RX_SIZE    256U
#define APP_UART_RX_MASK    (APP_UART_RX_SIZE - 1U)

/* USART1 ESP-01S ring buffer (must be a power of two). */
#define APP_ESP_RX_SIZE     512U
#define APP_ESP_RX_MASK     (APP_ESP_RX_SIZE - 1U)

/* CLI line buffer: long enough for SSID/password/server commands. */
#define APP_CLI_LINE_SIZE   192U

/* Static task stacks, in StackType_t words (4 bytes on Cortex-M3). */
#define APP_TASK_SYS_STACK  256U   /* 1 KiB */
#define APP_TASK_CLI_STACK  640U   /* 2.5 KiB */
#define APP_TASK_MON_STACK  256U   /* 1 KiB */
#define APP_TASK_COMM_STACK 768U   /* 3 KiB */
#define APP_TASK_SCAN_STACK 640U   /* 2.5 KiB */
#define APP_TASK_STORE_STACK 512U  /* 2 KiB */

#define APP_TASK_SYS_PRIO   2U
#define APP_TASK_CLI_PRIO   3U
#define APP_TASK_MON_PRIO   1U
#define APP_TASK_COMM_PRIO  2U
#define APP_TASK_SCAN_PRIO  2U
#define APP_TASK_STORE_PRIO 1U

/* Periods in milliseconds. */
#define APP_LED_PERIOD_MS   1000U
#define APP_MON_PERIOD_MS   1000U  /* 每秒心跳；5 s 刷新、60 s 打印统计 */
#define APP_CLI_POLL_MS     10U
#define APP_COMM_POLL_MS    100U

/* I2C addresses on the shared bus (7-bit). */
#define APP_I2C_TEA5767     0x60U
#define APP_I2C_DS3231      0x68U
#define APP_I2C_AT24C32     0x57U
#define APP_I2C_OLED        0x3CU

/* ---------------- P5 scan plan ---------------- */
#define APP_SCAN_START_10KHZ    875U    /* 87.5 MHz */
#define APP_SCAN_END_10KHZ      1080U   /* 108.0 MHz */
#define APP_SCAN_STEP_10KHZ     1U      /* 0.1 MHz */
#define APP_SCAN_POINT_COUNT    206U
#define APP_SCAN_SETTLE_MS      120U
#define APP_SCAN_SAMPLES        3U
#define APP_SCAN_SAMPLE_GAP_MS  5U
#define APP_SCAN_CLUSTER_GAP    2U
#define APP_SCAN_MAX_PEAKS      8U

/* ---------------- P4 W25Q80 layout ---------------- */
#define APP_W25Q80_SECTOR_SIZE  4096UL
#define APP_W25Q80_SECTOR_COUNT 256U
#define APP_W25Q80_SCAN_START   8U
#define APP_W25Q80_SCAN_COUNT   152U   /* 8..159, 608 KiB */
#define APP_W25Q80_EVENT_START  160U
#define APP_W25Q80_EVENT_COUNT  64U    /* 160..223, 256 KiB */

/* P4 log partitions (sector indices, not byte addresses). */
#define APP_LOG_SCAN_START_SECTOR   APP_W25Q80_SCAN_START
#define APP_LOG_SCAN_SECTOR_COUNT   APP_W25Q80_SCAN_COUNT
#define APP_LOG_EVENT_START_SECTOR  APP_W25Q80_EVENT_START
#define APP_LOG_EVENT_SECTOR_COUNT  APP_W25Q80_EVENT_COUNT

/* Internal flash config page: the last 1 KiB page of the 64 KiB part. */
#define APP_CONFIG_FLASH_ADDR   0x0801FC00UL
#define APP_CONFIG_MAGIC        0x464D4331UL  /* "FMC1" */

/* Network defaults; override with `wifi ssid/pass/server`, then `cfg save`. */
#define APP_WIFI_SSID_DEFAULT   "your-ssid"
#define APP_WIFI_PASS_DEFAULT   "your-pass"
#define APP_SERVER_HOST_DEFAULT "192.168.1.100"
#define APP_SERVER_PORT_DEFAULT 5000U

#endif /* APP_CONFIG_H */

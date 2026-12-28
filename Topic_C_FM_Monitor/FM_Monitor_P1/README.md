# FM_Monitor — 题目 C 的 P1–P7 工程

本工程最初用于 P1 最小系统，现已集成到 **FM_Monitor P7.0**：

```text
STM32F103C8T6 (72 MHz, FreeRTOS)
  ├─ USART2  115200 调试 CLI（CLI 命令、扫描结果、60 s 统计）
  ├─ I2C1    软件 I2C：TEA5767 (0x60) + DS3231 (0x68) + AT24C32 (0x57)
  ├─ SPI1    W25Q80 1 MB（JEDEC EF 40 14）配置/扫描/事件日志
  ├─ USART1  ESP-01S WiFi + TCP/JSON（异步 CommTask）
  └─ P7      scan/store/comm 静态队列、IWDG 约 4 s 看门狗、栈监控
```

> **从头到尾的全部接线和逐步调试：** [`../02_开发计划/P7_从零到整机接线与调试指南.md`](../02_开发计划/P7_从零到整机接线与调试指南.md)  
> P2/P3 旧版背景见 `P2_P3_联合调试指南.md`；P4–P6 旧版背景见 `P4_P5_P6_联合调试指南.md`。命令行为、代码版本、扫描/联网时序以 **P7 指南**为准。

---

## 1. 当前状态（2026-12-28）

| 项目 | 状态 |
|---|---|
| 工程 | `FM_Monitor_P1.ioc` + `MDK-ARM/FM_Monitor_P1.uvprojx`，ARMCLANG V6.24（AC6） |
| 编译 | **0 Error / 0 Warning**（2026-12-28 日志修复版，`MDK-ARM/build_logfix.log`） |
| 编译选项 | -Oz、MicroLIB、`-fno-inline`、`-ffunction-sections -fdata-sections`、`-fno-unwind-tables`、`-fno-asynchronous-unwind-tables`、`-fno-builtin-snprintf`；链接 `--remove` |
| Program Size | Code=**30490** B，RO-data=2034 B，RW-data=24 B，ZI-data=16936 B |
| 镜像余量 | ROM 约 32524 / 32768 B（余约 244 B）；RAM 约 16960 / 20480 B。新增长字符串/函数很容易链接超限 |
| P1 平台 | 早期已实测：banner、CLI、LED、任务调度；P7.0 需重新烧录确认 |
| P2 TEA5767 | 早期实物 `i2cscan`=0x60、调台/静音/单声道有响应；**本次修复 XTAL 位 0x00→0x10，并把调台改为轮询 READY/PLL 最多 1.2 s**；耳机有声待重烧复测 |
| P3 DS3231 | 早期走时/测温正常、OSF 待 `rtc set` 清除；CR2032 掉电保持待复测 |
| P4 W25Q80 | 用户已实测 `flash id`/`flash test`/配置保存与日志条数持久化；2026-12-28 修复重启后日志写指针错位导致的 `log event` 无回显（旧日志不必擦除） |
| P5 扫描/白名单/事件 | 代码已并入；全段约 30 s；默认白名单已改为重庆主城 4 个公开频率 `88.1/93.8/95.5/96.8`；`base=8 tol=3` 仍待现场实测标定 |
| P6 ESP-01S/TCP | 代码已并入；`net connect` 改为异步；PC 工具已提供；联网待实物验收 |
| P7 多任务/看门狗 | 代码/构建完成；6 个应用任务+IDLE、IWDG、队列/统计；24 h 长稳未实测 |

> 这里把“代码已编译”和“硬件已通过”分开写。P7.0 的 XTAL、轮询、软件 I2C、异步队列、看门狗等改动属于**代码修复**，仍需按 P7 指南由实物验证。

---

## 2. 目录与模块

```text
FM_Monitor_P1/
├── Core/Inc/ 与 Core/Src/
│   ├── app_config.h            版本、任务栈、扫描/日志/WiFi 参数
│   ├── FreeRTOSConfig.h        精简后的 FreeRTOS 配置（静态任务，无堆/队列模块）
│   ├── bsp_i2c.h / bsp_i2c.c   软件 I2C（PB6=SCL, PB7=SDA），同时提供 HAL_I2C_* 兼容层
│   ├── bsp_uart.h / bsp_uart.c USART2 中断 + 256 B 环形缓冲
│   ├── tea5767.h / tea5767.c   P2 调谐/状态/静音/单声道（P7：XTAL=32.768 kHz）
│   ├── ds3231.h / ds3231.c     P3 RTC 读写/OSF/温度
│   ├── w25q80.h / w25q80.c     P4 SPI Flash
│   ├── config_store.h/.c       内部 Flash 配置页（含 CRC，0x0801FC00）
│   ├── log_store.h / log_store.c  W25Q80 环形日志（128 B 槽）
│   ├── sweep.h / sweep.c       P5 206 点扫描/白名单/异常峰（120 ms 稳定 + 3 次采样）
│   ├── esp01.h / esp01.c       P6 ESP-01S AT 指令（读循环中喂狗）
│   ├── comm.h / comm.c         P6 通信任务（P7：请求标志、无互斥锁、自动重连/心跳）
│   ├── p7.h / p7.c             P7 队列、scan/store 任务、I2C 忙锁、心跳/IWDG
│   ├── tiny_snprintf.h/.c      精简 snprintf（MicroLIB）
│   ├── cli.h / cli.c           所有命令、扫描异步/报告打印
│   ├── app_tasks.h / app_tasks.c 6 个应用任务的静态创建、tick/hooks
│   └── main.c / gpio.c / spi.c / usart.c / stm32f1xx_it.c 等 CubeMX 文件
├── Middlewares/Third_Party/FreeRTOS/Source/
│   └── tasks.c / list.c / include/ / portable/GCC/ARM_CM3/
├── tools/
│   ├── pc_monitor.py            PC 端最小 TCP/NDJSON 监测工具（Python 标准库）
│   └── pc_monitor_web.py        本地网页控制台（TCP 5000 + 浏览器 HTTP 8080）
└── MDK-ARM/
    ├── FM_Monitor_P1.uvprojx
    ├── build_p4.log
    └── FM_Monitor_P1/FM_Monitor_P1.{axf,hex}
```

说明：

- `queue.c`、`heap_4.c`、`semphr.h` 未参与构建；P7 队列/锁由 `p7.c` 用临界区实现，任务全部静态分配。
- `stm32f1xx_hal_i2c.c` 已从工程移除，`HAL_I2C_*` 由 `bsp_i2c.c` 软件实现；驱动层 API 不变。
- 不要直接用 CubeMX 重新生成工程，否则可能覆盖手写的 I2C、FreeRTOS、P7 和驱动文件。
- 勿随意加 `printf`/长字符串：当前 ROM 只剩约 308 B。

---

## 3. 引脚与供电

| 功能 | 引脚 | 说明 |
|---|---|---|
| 调试串口 USART2 | PA2(TX) / PA3(RX) | 接 USB-TTL RX/TX，115200 8N1 |
| ESP-01S USART1 | PA9(TX) / PA10(RX) | 交叉接 ESP RX/TX，3.3 V 逻辑 |
| I2C1（软件） | PB6=SCL / PB7=SDA | TEA5767 0x60 / DS3231 0x68 / AT24C32 0x57 |
| SPI1 | PA5=CLK / PA6=MISO(DO) / PA7=MOSI(DI) | W25Q80；PA6 已开上拉 |
| SPI1_CS | PA4 | W25Q80 CS#，软件片选，高速输出，空闲高 |
| LED | PC13 | 低电平亮，TaskSys 1 Hz 翻转 |
| SWD | PA13=SWDIO / PA14=SWCLK | ST-Link 优先；DAPLink 此前有 Code 43 问题 |
| HSE | PD0 / PD1 | 8 MHz 晶振 → 72 MHz 系统时钟 |

- W25Q80 的 `WP#/HOLD#` 若引出接 3.3 V；VCC 3.3 V。
- TEA5767 模块按丝印供电（标 5V 时接 5V）；上电测其 I2C 空闲电平，必须约 3.3 V 才能直连 PB6/PB7。
- ESP-01S 是 3.3 V 器件；**推荐独立 3.3 V/500 mA 并与 STM32 共地**。无外置电源时，板上 3.3 V 只能短时试探，WiFi 峰值可能引起复位，详见 P7 指南 0.3。
- DS3231 模块装 CR2032 才能掉电走时；TEA 音频输出可直接接耳机，PAM8403 为可选功放（VCC 5 V）。

---

## 4. 编译与烧录

在工程根目录的 `MDK-ARM` 下（Keil 路径按本机）：

```bat
cd /d FM_Monitor_P1\MDK-ARM
"D:\keil\UV4\UV4.exe" -r FM_Monitor_P1.uvprojx -j0 -o build_p4.log
```

检查日志末尾：`0 Error(s), 0 Warning(s)`。输出：

- `MDK-ARM/FM_Monitor_P1/FM_Monitor_P1.axf`
- `MDK-ARM/FM_Monitor_P1/FM_Monitor_P1.hex`（烧录用；目标名仍为 `FM_Monitor_P1`，内容版本为 P7.0）

---

## 5. 上电与 CLI

上电（P7.0）：

```text
FM_Monitor P7.0
FreeRTOS P7: USART2 115200 8N1, type 'help'
storage: W25Q80 present, scan=0 event=0, reset=POR

fm>
```

`reset=` 可能为 `POR`/`PIN`/`SW`/`IWDG`。**反复 `IWDG` 说明看门狗复位，不是正常现象**；见 P7 指南第 9 节。`storage:` 的 scan/event 是外部 Flash 已有持久计数。

`help` 两行命令索引：

```text
help led uptime i2cscan flash
fm rtc scan log cfg net reset
```

| 命令 | 作用 |
|---|---|
| `help` / `uptime` / `reset` | 帮助、运行秒数、系统复位 |
| `led [on|off|toggle]` | PC13（TaskSys 1 Hz 心跳会覆盖手动状态） |
| `i2cscan` | 扫描 0x08–0x77；正常见 `0x60`、`0x68`、`0x57`（OLED 0x3C） |
| `flash [id]` / `flash test` | W25Q80 JEDEC（`EF 40 14`）/ 扇区 255 擦写读自检 |
| `fm <87.5..108.0>` | 调台；P7 轮询 READY/PLL 最多 1.2 s 后打印状态 |
| `fm status` / `fm mute on|off` / `fm mono on|off` | TEA5767 状态与控制 |
| `rtc` / `rtc set YYYY-MM-DD HH:MM:SS` / `rtc osf|clearosf|temp` | DS3231 |
| `scan` | P7 异步请求扫描，立即返回；约 30 s 后自动打印报告 |
| `scan last` | 打印最近一次扫描报告（不重新扫描） |
| `log scan|event [n] \| log count` | 读取 W25Q80 环形日志 |
| `cfg show|save|load|defaults|ssid|pass|server|netauto|scan|delta|wl` | 配置；`cfg save` 才写入内部 Flash |
| `net status|connect|disconnect` | P7 异步连接请求/状态；`net connect` 立即返回，等 `net status` 变 connected |

> 旧命令 `info`、`tasks`、`scan sim`、`net auto`、`net send` 已在 32 KB 优化中删除；`scan sim` 的功能由真实 `scan` 替代。每 60 s 的 `stats` 行代替 `info/tasks`。

`stats` 示例：

```text
stats up=60 s scan=30000 ms peaks=3 scans=1 storeq=0 commq=0 drops=0 minstk=257 reset=POR
```

`minstk` 为 6 个应用任务最小剩余栈（words）；`drops` 是 P7 深度 2 队列的累计丢弃；`reset=IWDG` 需排查。

---

## 6. 关键实现说明

1. **启动顺序**：`HAL_Init` →（关中断）`AppTasks_Create` → 时钟/GPIO/I2C/SPI/USART 初始化 → `Config_Load`/`W25Q80_Init`/`LogStore_Init` → `BspUart_Init`/`Cli_Init`/`ESP01_Init`/`Comm_Init`/`P7_Init` → `AppTasks_Start`（启动任务并开 IWDG）。
2. **软件 I2C**：PB6/PB7 位操作，保留 `HAL_I2C_*` 同名兼容接口；不要再启用 HAL I2C 源文件。
3. **精简 printf**：`tiny_snprintf.c` + MicroLIB，三个模块用 `#define snprintf Tiny_Snprintf`。
4. **FreeRTOS**：静态任务 `sys/cli/mon/comm/scan/store` + IDLE；无动态分配、无 queue.c/heap_4；P7 队列用 static 数组 + 临界区。
5. **W25Q80 布局**：sector 8–159 扫描日志，160–223 事件日志，224–255 raw（其中 255 为 `flash test` 破坏性测试）；配置在内部 Flash `0x0801FC00`。
6. **TEA5767**：`TEA5767_SetFrequency` 的 byte4=`0x10`（XTAL=1，32.768 kHz）；调台自动取消 mute；CLI 以 `READY && PLL==目标` 轮询，最多 1.2 s。
7. **P5**：206 点（87.5–108.0，步进 0.1 MHz），每点 120 ms 稳定 + 3 次采样（5 ms 间隔），约 30 s；峰高于 `noise+delta` 入候选；每项带 `reason`：`new=0`（白名单外新峰）或 `known=1`（白名单内异常）；除高电平异常外，已知频道低到不再是局部峰时，在标称频率 ±0.3 MHz 内取最高 ADC，低于 `base-tol` 也会记为 `known`；最多 8 个可疑项；`score=ADC*10+stereo*2`；`ScanReport.timestamp` 仍是 uptime 秒数，**未使用 RTC 日期**。
8. **P6/P7 通信**：ESP-01S AT 指令走 USART1；PC 发送需换行；支持 `{"cmd":"status|scan|reboot"}`。`net connect/disconnect` 只设请求标志，由 CommTask 执行；`CommTask` 每约 15 s 自动重连（`net_auto=1`）并处理队列；本地 `scan` 完成后通过深度 2 队列自动上行，无历史补传/ACK。PC 端终端工具：`tools/pc_monitor.py --port 5000`；电脑本地网页工具：`python tools\pc_monitor_web.py --open`，浏览器打开 `http://127.0.0.1:8080`（ESP 仍连电脑 TCP 5000；这是电脑上的网页，不是 ESP 自带网页）。两者选一个运行，不要同时占用 5000。简明步骤见 [`P6_WiFi网页操作简明指南.md`](../02_开发计划/P6_WiFi网页操作简明指南.md)（本地工作区文档在 `01_项目/10_嵌入式设计_题目C_FM黑电台监测/02_开发计划/`）。
9. **P7 看门狗/心跳**：6 个应用任务心跳；TaskSys 全部到齐后喂狗并清心跳；IWDG 约 4 s；通信/扫描长循环中显式喂狗；`reset=IWDG` 表示软硬件任务或心跳异常。

---

## 7. 已知限制 / 下一步

- **P1–P6 已由用户分阶段实测，P7 的 24 h 长稳仍待实测**；P2/P3 的 XTAL 修复、耳机有声、连续切台仍需重新烧录 P7.0 后复测。
- 扫描记录 `ts` 是 uptime 秒数，不是 RTC 时间；RTC 目前是独立 P3 验证项。
- P5 默认白名单已是重庆主城 4 个公开频率，但默认 `base=8 tol=3` 仍是占位值，需现场用 `cfg wl add <MHz> <base> <tol>` 标定；旧配置会继续使用旧白名单，需 `cfg defaults`（同时重置配网）或手工 `cfg wl del/add` 后 `cfg save`。详见 [`P7_需求核对与白名单标定.md`](../02_开发计划/P7_需求核对与白名单标定.md)。
- `log event` 现在会解码 `ScanPeak`：输出 `#序号 频率 adc score known/new`；仍最多每类显示最近 20 条，`cfg save` 与 `cfg wl add` 后要等保存完成再复位。
- 日志写指针修复：写入位置只由单一绝对索引维护，重启后从最新有效记录的下一槽继续；回读从写指针向前扫描并跳过旧版本留下的空洞。升级后无需清空 W25Q80，原日志应可直接显示。
- 通信队列深度 2；断网期间多次扫描可能 `drops` 增加，不做历史逐条补传；数据在 RAM 队列，掉电丢失未发送报告。
- P7 的队列/看门狗/重连已并入并经历用户联网扫描实测；24 h 稳定性实测待按 P7 指南第 9 节执行。
- ROM 余约 244 B；新增命令/长字符串前先评估镜像大小。

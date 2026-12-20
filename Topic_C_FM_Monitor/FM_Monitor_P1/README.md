# FM_Monitor — 题目 C 的 P1–P6 工程

本工程最初用于 P1 最小系统，现已依次叠加到 **P4/P5/P6.0**：

```text
STM32F103C8T6 (72 MHz, FreeRTOS)
  ├─ USART2  115200 调试 CLI
  ├─ I2C1    TEA5767 (P2) + DS3231 (P3)
  ├─ SPI1    W25Q80 1 MB (P4 日志)
  └─ USART1  ESP-01S WiFi/TCP (P6)
```

> **详细接线与逐步调试步骤请看：**  
> `../02_开发计划/P4_P5_P6_联合调试指南.md`  
> P2/P3 的既有步骤见同目录 `P2_P3_联合调试指南.md`。

---

## 1. 当前状态

| 项目 | 状态 |
|---|---|
| 工程 | `FM_Monitor_P1.ioc` + `MDK-ARM/FM_Monitor_P1.uvprojx`，ARMCLANG V6.24 |
| 编译 | **0 Error / 0 Warning**（2026-12-20） |
| Program Size | Code=29082 B，RO-data=3622 B，RW-data=20 B，ZI-data=11980 B |
| 镜像余量 | 距 32 KB 限制约 44 B，新增代码/长字符串会链接失败 |
| P2/P3 | 2026-12-20 实测 `i2cscan` 识别 0x60/0x68；DS3231 走时/测温正常、OSF 待设时清除；TEA5767 调谐读回滞后已改 200 ms 等待，待重烧复测；无 PAM，音频未测 |
| P4 W25Q80 | 代码已合并；`flash id/test`、日志未实物验收 |
| P5 扫描/白名单/事件 | 代码已合并；未实物验收；默认白名单是占位值 |
| P6 ESP-01S/TCP | 代码已合并；未实物验收 |
| 适用指南 | `P4_P5_P6_联合调试指南.md` |

> 这里把“代码已编译”和“硬件已通过”分开写。P4–P6 的硬件验收必须按指南逐项填表。

---

## 2. 目录与模块

```text
FM_Monitor_P1/
├── Core/Inc/
│   ├── app_config.h            任务栈、扫描/日志/WiFi 参数
│   ├── FreeRTOSConfig.h        精简后的 FreeRTOS 配置
│   ├── bsp_i2c.h / bsp_i2c.c   软件 I2C（PB6=SCL, PB7=SDA）
│   ├── bsp_uart.h / bsp_uart.c USART2 中断 + 256 B 环形缓冲
│   ├── tea5767.h / tea5767.c   P2 FM 调谐/状态/静音/单声道
│   ├── ds3231.h / ds3231.c     P3 RTC 读写/OSF/温度
│   ├── w25q80.h / w25q80.c     P4 SPI Flash
│   ├── config_store.h/.c       内部 Flash 配置页（含 CRC）
│   ├── log_store.h / log_store.c  W25Q80 环形日志（128 B 槽）
│   ├── sweep.h / sweep.c       P5 206 点扫描/白名单/异常峰/事件
│   ├── esp01.h / esp01.c       P6 ESP-01S AT 指令
│   ├── comm.h / comm.c         P6 TCP/JSON 通信任务
│   ├── tiny_snprintf.h/.c      精简 printf（MicroLIB 下使用）
│   ├── cli.h / cli.c           命令行与所有阶段命令
│   └── app_tasks.h / app_tasks.c 静态任务、tick/hooks
├── Core/Src/
│   ├── main.c                  初始化顺序
│   ├── gpio.c / i2c.c / spi.c / usart.c / stm32f1xx_it.c
│   └── ...
├── Middlewares/Third_Party/FreeRTOS/Source/
│   └── tasks.c / list.c / include/ / portable/GCC/ARM_CM3/
└── MDK-ARM/
    ├── FM_Monitor_P1.uvprojx
    └── build_p4.log
```

说明：

- `queue.c`、`heap_4.c`、`semphr.h` 未参与 P4–P6 构建；任务用静态分配，通信互斥用忙标志。
- `stm32f1xx_hal_i2c.c` 已从工程移除，`HAL_I2C_*` 接口由 `bsp_i2c.c` 软件实现。
- 不要直接用 CubeMX 重新生成工程，否则可能覆盖/移除手写的 I2C、FreeRTOS 和驱动文件。

---

## 3. 引脚

| 功能 | 引脚 | 说明 |
|---|---|---|
| 调试串口 USART2_TX | PA2 | USB-TTL RX |
| 调试串口 USART2_RX | PA3 | USB-TTL TX |
| ESP-01S USART1_TX | PA9 | ESP RX |
| ESP-01S USART1_RX | PA10 | ESP TX |
| I2C1_SCL | PB6 | TEA5767 / DS3231 / AT24C32 / OLED 共用 |
| I2C1_SDA | PB7 | 同上 |
| SPI1_SCK | PA5 | W25Q80 CLK |
| SPI1_MISO | PA6 | W25Q80 DO（已开上拉） |
| SPI1_MOSI | PA7 | W25Q80 DI |
| SPI1_CS | PA4 | W25Q80 CS#（软件片选，速度 High） |
| LED | PC13 | 低电平亮 |
| SWDIO / SWCLK | PA13 / PA14 | DAPLink / ST-Link |
| HSE | PD0 / PD1 | 8 MHz 晶振 |

- W25Q80 的 `WP#/HOLD#` 若引出，接 3.3 V，不要悬空。
- ESP-01S 用独立 3.3 V（≥500 mA），所有模块共地。
- TEA5767 芯片本身是 2.5–5 V，但模块要按丝印供电：只标 `5V` 的模块先接 5 V，并测 SDA/SCL 空闲电平。约 3.3 V 才可直接接 PB6/PB7；若约 5 V，必须加 I2C 电平转换，不能和 DS3231 直接共用 5V 上拉。详见 P2_P3 指南第 2.1 节。

---

## 4. 编译

从项目根目录 `Topic_C_FM_Monitor` 进入 `MDK-ARM` 后执行（UV4 路径按自己电脑的 Keil 安装位置修改）：

```bat
cd /d FM_Monitor_P1\MDK-ARM
"D:\keil\UV4\UV4.exe" -r FM_Monitor_P1.uvprojx -j0 -o build_p4.log
```

检查 `build_p4.log` 末尾：

```text
0 Error(s), 0 Warning(s)
```

输出：

- `MDK-ARM/FM_Monitor_P1/FM_Monitor_P1.axf`
- `MDK-ARM/FM_Monitor_P1/FM_Monitor_P1.hex`

---

## 5. 上电与 CLI

上电（P4–P6 版本）：

```text
FM_Monitor P4/P5/P6.0
FreeRTOS P4-P6: USART2 115200 8N1, type 'help'

fm>
```

`help` 只列命令索引（不再打印参数）：

```text
help led uptime i2cscan flash
fm rtc scan log cfg net reset
```

| 命令 | 作用 |
|---|---|
| `help` / `uptime` / `reset` | 帮助、运行秒数、系统复位 |
| `led [on|off|toggle]` | PC13 |
| `i2cscan` | 扫描 0x08–0x77，正常应见 `0x60`、`0x68`（以及模块带的 `0x57`） |
| `flash id` / `flash test` | W25Q80 JEDEC（`EF 40 14`）/ 擦写读自检（sector 255） |
| `fm <87.5..108.0> \| fm status \| fm mute on|off \| fm mono on|off` | P2 TEA5767 |
| `rtc [set ...] \| rtc osf \| rtc clearosf \| rtc temp` | P3 DS3231 |
| `scan [last]` | P5 206 点扫描；`scan last` 打印最近一次峰值表 |
| `log scan|event [n] \| log count` | P4 日志查询 |
| `cfg show|save|load|defaults|ssid|pass|server|netauto|scan|delta|wl` | 配置 |
| `net status|connect|disconnect|auto on|off|send <text>` | P6 网络 |

> `info`、`tasks`、`scan sim`、`flashid` 在 P4–P6 镜像中已移除/改名；旧 P1 报告中的命令以本表为准。

---

## 6. 关键实现说明

1. **启动顺序**：`HAL_Init` → `AppTasks_Create`（关中断）→ 外设初始化 → `Config_Load`/`W25Q80_Init`/`LogStore_Init` → `BspUart_Init`/`Cli_Init`/`ESP01_Init`/`Comm_Init` → `AppTasks_Start`。
2. **软件 I2C**：PB6/PB7 位操作，保留 `HAL_I2C_*` 同名接口，避免 HAL I2C 代码占满 32 KB。
3. **精简 printf**：使用 `tiny_snprintf.c` + MicroLIB；当前 `snprintf` 被宏替换为 `Tiny_Snprintf`。
4. **FreeRTOS**：静态任务 sys/cli/mon/comm；通信锁为忙标志；未使用 queue/heap。
5. **W25Q80 布局**：sector 8–159 为扫描日志，160–223 为事件日志，255 为 `flash test` 破坏性测试；配置在内部 Flash `0x0801FC00`。
6. **P5 判定**：206 点，每点 120 ms 稳定 + 3 次采样（5 ms 间隔），全扫约 27 s；局部峰高于 `noise+delta` 才进入候选；白名单内还要比较 `base±tol`；最多 8 个峰；`score=ADC*10+stereo*2`。
7. **P6**：ESP-01S AT 指令走 USART1；PC 发 JSON 需换行；支持 `{"cmd":"status|scan|reboot"}`；CLI `scan` 完成后自动上报；`net_auto` 每 15 s 重试。

---

## 7. 已知限制 / 下一步

- P4–P6 硬件全部待实测；先按 `P4_P5_P6_联合调试指南.md` 从 `flash id` 开始。
- P5 默认白名单是占位值，必须用本地合法频道实测 ADC 后 `cfg wl add` 标定。
- P5 的低电平异常在低于噪声门限时不会形成局部峰，当前不保证报出。
- `log event` 只打印元数据（`len=6`），不解析峰值；看最近峰值用 `scan last`。
- P6 没有周期自动扫描、历史补传和 24 h 看门狗，这些都留到 P7。
- 32 KB 余量仅约 44 B；任何新命令/字符串都要先评估镜像大小。

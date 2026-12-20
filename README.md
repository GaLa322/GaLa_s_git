# GaLa_s_git — 课程设计仓库

这个仓库保存 GaLa322 的嵌入式课程设计。根目录下的 `main.c`、`*.uvprojx`、`*.zip` 等是前序课程实验文件；**当前小组项目在 [`Topic_C_FM_Monitor`](Topic_C_FM_Monitor/README.md)**。

## 当前项目：题目 C — 城市小功率 FM 黑电台智能监测系统

STM32F103C8T6 + TEA5767 FM 调谐 + DS3231 RTC + W25Q80 SPI Flash + ESP-01S WiFi/TCP，FreeRTOS 多任务，Keil MDK ARMCLANG V6.24。

### 当前状态（2026-12-20）

| 阶段 | 状态 |
|---|---|
| P0 需求/硬件基线 | 完成，实物口径已冻结（W25Q80 1 MB、DS3231、ESP-01S） |
| P1 最小系统 + FreeRTOS + CLI | 完成，串口实测通过 |
| P2 TEA5767 调台/状态 | 实物识别 0x60，调台/静音/单声道有响应；已修复读回时序，待重新烧录复测；PAM8403 未到，音频未验收 |
| P3 DS3231 RTC | 走时、测温实测正常；设时清 OSF、CR2032 掉电保持待复测 |
| P4–P6 W25Q80/扫描/ESP-01S | 代码已合并，Keil 构建 0 Error / 0 Warning；硬件待逐项调试 |
| P7–P8 | 未开始 |

固件镜像：`Code=29082 B, RO-data=3622 B, RW-data=20 B, ZI-data=11980 B`；距 32 KB 限制约 44 B，新增功能前先评估镜像大小。

### 目录

```text
Topic_C_FM_Monitor/
├── README.md                 项目总览、需求与方案、文档导航、当前状态
├── FM_Monitor_P1/            固件工程（CubeMX .ioc + Keil MDK-ARM）
│   ├── Core/                 应用代码（P1–P6）
│   ├── Drivers/ CMSIS + STM32F1 HAL
│   ├── Middlewares/          精简 FreeRTOS 源码
│   ├── MDK-ARM/              Keil 工程；预编译 hex 在 MDK-ARM/FM_Monitor_P1/
│   └── README.md             接线表、命令、模块说明、构建方法
├── 01_需求与方案/            任务书拆解、系统总体方案、硬件选型
├── 02_开发计划/              P0–P8 计划、P2–P3 与 P4–P6 调试指南、验收记录
├── 03_风险与参考/            风险清单、资料索引
└── 04_过程报告/              P0–P1 项目进程报告（.docx）及插图
```

### 从这里开始

1. **看项目**：打开 [`Topic_C_FM_Monitor/README.md`](Topic_C_FM_Monitor/README.md)。
2. **接线调试**：按 [`P4_P5_P6_联合调试指南.md`](Topic_C_FM_Monitor/02_开发计划/P4_P5_P6_联合调试指南.md) 从 P4 开始；P2/P3 复核看 [`P2_P3_联合调试指南.md`](Topic_C_FM_Monitor/02_开发计划/P2_P3_联合调试指南.md)。
3. **编译烧录**：用 Keil 打开 `Topic_C_FM_Monitor/FM_Monitor_P1/MDK-ARM/FM_Monitor_P1.uvprojx`；不编译也可直接烧 `MDK-ARM/FM_Monitor_P1/FM_Monitor_P1.hex`。
4. **一起改代码**：先读 [CONTRIBUTING.md](CONTRIBUTING.md)（GitHub Desktop 分支、提交、拉取、冲突处理）。

> 仓库是公开的，任何人可以查看和克隆；**要直接向仓库推送修改，需要仓库所有者把成员加入 Collaborators（Write 权限）**。邀请步骤见 [CONTRIBUTING.md](CONTRIBUTING.md)。

> 不要把 Wi-Fi 密码、API token、`.uvguix` 界面布局或 `Objects/`/`Listings/` 构建临时文件提交到仓库。WiFi 配置只写进板子 Flash，不写进代码。

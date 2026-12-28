# P6 WiFi 网页操作简明指南

> 适用固件：`FM_Monitor_P7.0`。本次新增的是电脑上的本地网页工具，没有改动 STM32 固件，也不需要重新烧录。  
> 状态：网页工具已用“模拟 ESP-01S + 模拟设备 JSON”完成测试；**真实 ESP-01S 联网仍需按下面步骤实测**。

## 0. 先弄清“网页”在哪里

ESP-01S 本身**不提供网页**，它的固件是 AT 指令固件，在本项目里只负责三件事：

```text
ESP-01S → 连接 2.4 GHz WiFi → 作为 TCP 客户端主动连接电脑的 5000 端口
```

所以不是用手机连 ESP 的 WiFi 再打开某个网址，而是：

```text
STM32 ──USART1(AT指令)──> ESP-01S ──WiFi/路由器──> 电脑 TCP 5000
                                                     ↑
电脑浏览器 ──HTTP──> 电脑本地网页程序 127.0.0.1:8080
```

电脑上运行 `FM_Monitor_P1/tools/pc_monitor_web.py` 后，它同时做两件事：

- 在 TCP `5000` 端口等 ESP-01S 连上来（和原来的 `pc_monitor.py` 一样）；
- 在本机 `8080` 端口提供网页，浏览器里可以看状态、看实时日志、点“查询/扫描/重启”。

**原来的 `pc_monitor.py` 只有黑色命令行窗口，没有网页；新加的 `pc_monitor_web.py` 才是浏览器页面。** 两个程序不要同时运行，否则 5000 端口会冲突。

---

## 1. 接线（只接 ESP-01S 时）

| STM32 / 电源 | 接到 ESP-01S | 说明 |
|---|---|---|
| PA9（USART1_TX） | RX | 交叉接 |
| PA10（USART1_RX） | TX | 交叉接 |
| GND | GND | 必须共地 |
| 3.3 V | VCC、CH_PD/EN | 只能用 3.3 V，不能接 5 V |

- ESP-01S 只支持 **2.4 GHz WiFi**，不支持 5 GHz。
- 若模块还有 RST、GPIO0、GPIO2：正常工作一般保持高电平/悬空即可，按模块丝印来，不要接 5 V。
- **供电注意**：WiFi 发射时电流约 300 mA 甚至更高。没有独立电源时，可以短时把 ESP 的 VCC、EN 接到开发板 3.3 V 做试验，并在 VCC–GND 并一个 470 µF 电解电容、杜邦线尽量短；如果串口反复出现 `reset=POR/PIN`、`AT no response` 或 `TCP connect failed`，说明开发板 3.3 V 带不动，换独立 3.3 V/≥500 mA 电源，并与开发板共地。不要用 USB-TTL 的 3.3 V 给 ESP 供电，不要把 ESP 或 TX/RX 接 5 V。

---

## 2. 前两步：让设备连上 WiFi 和电脑

这两步还在**串口助手**里做，因为此时 ESP 还没连上电脑，浏览器页面还没有任何设备消息可显示。

USB-TTL 接 STM32 的 USART2：**PA2→USB-TTL 的 RX，PA3→USB-TTL 的 TX，GND 共地**；串口助手设 `115200 8N1`，文本模式，回车换行。看到 `fm>` 提示符后输入：

```text
cfg ssid 你的WiFi名
cfg pass 你的WiFi密码
cfg server 电脑的IPv4地址 5000
cfg save
net status
```

说明：

- `cfg save` 不能省，否则断电/复位丢失。`cfg show` 看配置时密码显示为 `***`。
- 电脑 IPv4 在 Windows 命令提示符运行 `ipconfig`，找“无线局域网适配器 WLAN”的“IPv4 地址”，例如 `192.168.1.23`；不要填 `127.0.0.1`。手机热点要给电脑分到的那个地址。
- 手机热点/路由器必须开 2.4 GHz；电脑和 ESP 必须在同一个局域网。
- 如果提示 `SSID empty`：先 `cfg ssid 名字`、`cfg save` 再试。

先启动电脑网页程序（下一步），再在串口输入：

```text
net connect
```

它会立刻返回 `connect requested; check 'net status'`，**不代表已经连上**。隔几秒输入 `net status`，最多等约 45 秒，看到下面这样才算成功：

```text
net: connected (connected)
  server=192.168.1.23:5000 auto=0
  wifi ssid="你的WiFi名"
```

`cfg netauto on` + `cfg save` 可以让设备之后自动重连，但第一次仍建议手动 `net connect` 看一次结果。

---

## 3. 启动电脑上的网页

打开一个命令提示符（PowerShell 也可以），进入工程目录后运行：

```powershell
cd D:\dsh_list\FM_Monitor_P1
python tools\pc_monitor_web.py --open
```

如果电脑的 `python` 不可用，改用你电脑上已安装的 Python 完整路径。脚本只使用 Python 标准库，**不需要安装 Flask 等任何第三方库**。

正常情况下终端会显示：

```text
listening on 0.0.0.0:5000（等待 ESP-01S TCP 连接）
[web] open in browser: http://127.0.0.1:8080
```

- `--open` 会自动打开默认浏览器；也可手动在浏览器地址栏输入 **`http://127.0.0.1:8080`**。
- Windows 防火墙第一次弹窗时，勾选“专用网络”并允许访问。
- 运行期间不要关闭这个命令行窗口；要停止就按 `Ctrl+C`。
- 页面顶部显示“等待 ESP-01S 连接”是正常的；设备 `net connect` 成功后，这里会变成“ESP-01S 已连接”。
- 若网页程序提示 5000 或 8080 端口被占用：关掉旧的 `pc_monitor.py`/另一个网页程序，或换端口，但换 5000 时设备也要改 `cfg server ... 新端口`。

---

## 4. 在网页上操作

页面打开后，左边是通信状态与按钮，右边是实时日志，下方是扫描结果表。推荐顺序：

1. 点 **“查询状态 status”**：右侧日志会出现绿色的 `{"cmd":"status"}`，随后出现蓝色的设备回复 `{"type":"status","uptime":...,"scan_logs":...,"w25q80":...}`；上方卡片会填上运行时间、日志条数、Flash 是否在线、自动重连状态。
2. 点 **“开始扫描 scan”**：先看到设备回复 `{"type":"ack","cmd":"scan"}`；**等约 30 秒**，再出现 `JSON type=scan`，下方表格列出峰值的频率、ADC、score、是否立体声。等待期间不要反复点击。
3. 需要重启设备时点 **“重启设备 reboot”**，会先收到 ack，然后设备复位；如果 `auto=1`，十几秒后自动重连。
4. “高级”输入框可发送原始一行文本，例如 `{"cmd":"status"}`；本次只支持固件已有的 `status`、`scan`、`reboot` 三种 JSON 命令。
5. 日志里 `[tcp] connected from ...` 表示 ESP 连上了电脑；`[tcp] disconnected` 表示断开（检查 WiFi/ESP 供电，再 `net connect`）。

---

## 5. 常见现象与处理

| 串口或网页显示 | 说明与处理 |
|---|---|
| 网页一直“等待 ESP-01S 连接” | 先在串口执行 `net status`。若串口本身也没输出，检查 USB-TTL 接线和 115200；若有输出但 `offline`，看括号里的错误。只有设备真的 TCP 连上电脑，网页才会显示已连接。 |
| `offline (AT no response)` | ESP 没回应 AT。查 ESP VCC/CH_PD/共地、PA9→ESP RX、PA10→ESP TX 是否交叉、供电是否掉电、模块是否 AT 固件。 |
| `offline (WiFi join failed)` | 确认热点/路由器是 2.4 GHz、SSID/密码正确、信号够；改完重新 `cfg save`。 |
| `offline (TCP connect failed)` | 先在电脑运行网页程序并确认监听 5000；检查 `cfg server` 的 IP 是电脑局域网 IPv4、端口 5000、Windows 防火墙已允许、电脑和 ESP 在同一局域网。 |
| `offline (ssid empty)` | 没设置 SSID，执行 `cfg ssid ...` 和 `cfg save`。 |
| 网页按钮提示“ESP-01S 尚未连接” | 正常保护提示，不是程序报错。先让串口 `net status` 显示 `connected`。 |
| 收到 `{"type":"error","message":"unknown cmd"}` | 发送了固件不认识的命令；P7.0 只支持 `status`、`scan`、`reboot` 三个 JSON 命令。 |
| 扫描约 30 秒没结果 | `ack` 不是扫描结果；扫描完成才会出现 `type=scan`。也看是否 `reset=IWDG` 或掉电。 |

---

## 6. 这次改动涉及的文件

- 新增电脑网页工具：`FM_Monitor_P1/tools/pc_monitor_web.py`（保留原 `pc_monitor.py` 不动）。
- 新增本说明：文档所在目录的 `P6_WiFi网页操作简明指南.md`。
- 网页工具已在电脑上通过模拟 ESP 的 TCP 连接 + 模拟状态/扫描 JSON 的集成测试；测试不等于真实硬件已通过。真实 ESP-01S 的 WiFi/TCP 仍需按第 2–4 步实测。
- 网页工具只运行在电脑上，不会修改 STM32 程序，也不需要重新编译或重新烧录。

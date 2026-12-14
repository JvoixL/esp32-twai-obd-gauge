# ESP32 TWAI OBD Gauge

**车载仪表固件 · 480 × 222 · ESP32-S3**  
**Dashboard firmware for Volkswagen MQB vehicles**

[中文](#中文) · [English](#english) · [GPIO](#gpio) · [构建 / Build](#build)

默认通过 **TWAI 有线 CAN** 读取车辆数据，无需无线适配器。BLE 和 Wi-Fi ELM327 为可选兼容方式。

The gauge uses **wired CAN through ESP32-S3 TWAI** by default. Compatible BLE and Wi-Fi ELM327 adapters are optional.

| 水温与油温 · Coolant and oil | 挡位、车速与转速 · Gear, speed and RPM |
| --- | --- |
| ![大 Bar 温度表 · Temperature bars](docs/temperature.png) | ![8BIT 挡位页 · Pixel dashboard](docs/gear.png) |
| **自定义三联表 · Custom gauges** | **G 值与姿态 · G-force and attitude** |
| ![环形表 · Ring gauges](docs/custom.png) | ![水平仪 · Attitude indicator](docs/motion.png) |

以上截图由固件绘图代码使用模拟数据渲染。  
These previews use the firmware renderer with simulated data. The displayed rates are illustrative.

## 中文

这是为大众 MQB 平台开发的 ESP32-S3 仪表固件。当前公开版 `0.3.72-public` 面向 480×222 屏幕，通过触摸或旋钮操作。车型、控制器版本和网关配置会影响可读取的数据。

- **页面与布局**　在「设置 → 要显示的页面」中从 23 个页面里选择常用页面，设置页始终保留。支持大 Bar 和 8BIT 两种风格，自定义仪表可组合 2 至 4 项数据，在大 Bar 风格下还可切换环形表。
- **实时数据**　查看水温、油温、电压、电流、增压、胎压、踏板、挡位和 GPS 数据。曲线页用于查看变化趋势，运动页显示 G 值和姿态。
- **记录与导出**　FRAM 保存驾驶记录和事件。在「设置 → Wi-Fi 记录」开启仪表热点后，可用浏览器导出记录。导出期间会暂停诊断轮询、运动传感器、V1 和记录写入。
- **诊断与扩展**　支持故障码读取、灯光电流、拨片状态和 V1 Gen2 蓝牙显示。

### 连接方式

在「设置 → 系统 → 数据来源」切换连接，升级时保留已保存的选择。有线模式使用 500 kbit/s CAN，通过 ISO-TP 收发 UDS 诊断报文。

BLE 模式支持部分广播名称和 GATT 服务组合。Wi-Fi 模式连接适配器的开放热点，依次尝试网关、`192.168.0.10` 和 `192.168.0.1`，跳过重复地址。每个地址先试端口 `35000`，再试 `23`。这些是候选端点，实际连接仍需实车验证。仪表用于导出记录的热点和适配器热点分开使用。

> **使用限制**　固件会主动发送诊断请求。灯光执行器测试会发送控制命令，没有车速联锁，仅供隔离台架测试。仪表数据仅作辅助参考。

## English

Release `0.3.72-public` targets a 480 × 222 display with touch and rotary encoder input. Available readings depend on the MQB vehicle, ECU software and gateway configuration. The settings menu is in Chinese.

- **Pages and layouts** — Choose from 23 optional pages under *Settings → Visible pages* (设置 → 要显示的页面). Settings always remains accessible. Choose large bars or an 8BIT pixel layout. Custom pages combine two to four readings, with ring gauges available in the large-bar style.
- **Live data** — Monitor coolant and oil temperatures, voltage, current, boost, tire pressure, pedal inputs, gear and GPS data. Separate views show trends, G-force and attitude.
- **Recording and export** — FRAM stores driving records and events. Enable the gauge’s hotspot under *Settings → Wi-Fi records* (设置 → Wi-Fi 记录) to export them in a browser. Export pauses diagnostic polling, motion sensing, V1 and recording.
- **Diagnostics and accessories** — Read fault codes, lamp current and paddle inputs, or display data from a V1 Gen2 over BLE.

### Connections

Select *Settings → System → Data source* (设置 → 系统 → 数据来源). Upgrades retain the saved selection. Wired mode uses 500 kbit/s CAN and carries UDS diagnostics over ISO-TP.

BLE support depends on the adapter’s advertised name and GATT services. Wi-Fi mode joins a supported open adapter network and tries the gateway, `192.168.0.10` and `192.168.0.1`, skipping duplicates. It tries port `35000` then `23` on each host. These endpoints still need in-vehicle verification. The gauge’s export hotspot and the adapter’s network operate separately.

> **Use limits** — The firmware actively sends diagnostic requests. Lamp actuator tests send control commands and have no speed interlock. Use them only on an isolated bench. Treat gauge readings as supplementary information.

## GPIO

下表使用 ESP32-S3 GPIO 编号，按信号顺序列出。详见 [引脚定义 / Pin definitions](include/board_pins.hpp)。  
The GPIO numbers below follow the signal order in each row.

| 功能 / Function | 信号 / Signals | GPIO |
| --- | --- | --- |
| 有线 CAN / TWAI | TX, RX | 1, 2 |
| 屏幕数据 / Display data | D0, D1, D2, D3, D4, D5, D6, D7 | 8, 14, 18, 17, 16, 15, 11, 12 |
| 屏幕控制 / Display control | WR, CS, DC, RESET, TE | 48, 10, 9, 47, 7 |
| 背光 / Backlight | EN | 42 |
| 触摸 / Touch I²C (`0x5A`) | SDA, SCL, RESET, IRQ | 5, 6, 13, 21 |
| 旋钮 / Encoder | A, B, Button | 39, 40, 41 |
| 蜂鸣器 / Buzzer | Signal | 4 |

TWAI 需要外置 CAN 收发器。请勿把 GPIO 直接接到 CAN-H 或 CAN-L。  
Use an external CAN transceiver. Never connect GPIO pins directly to CAN-H or CAN-L.

## Build

安装 [PlatformIO Core](https://platformio.org/)，在仓库根目录运行以下命令。  
Install [PlatformIO Core](https://platformio.org/) and run this command from the repository root.

```bash
python -m platformio run -e twai-gauge
```

[构建配置 / Build configuration](platformio.ini) · ESP32-S3 · 16 MB Flash · 8 MB OPI PSRAM

首次构建会获取依赖。字库已生成，编译固件无需安装字体。固件和主机测试已在本地通过，主机测试不覆盖无线连接、实车通信或实屏帧率。  
The first build fetches dependencies. Generated fonts are included. The firmware build and host tests passed locally. Host tests do not verify wireless links, vehicle communication or physical display frame rates.

[验证说明 / Validation (中文)](docs/VALIDATION.md) · [贡献 / Contributing](CONTRIBUTING.md) · [安全 / Security](SECURITY.md)

## License

原创代码采用 [MIT License](LICENSE)。第三方驱动、协议实现与字体遵循各自的[许可声明](THIRD_PARTY_NOTICES.md)。  
Original code is available under the [MIT License](LICENSE). See [third-party notices](THIRD_PARTY_NOTICES.md) for drivers, protocol code and fonts. This project is independent of the vehicle and device manufacturers.

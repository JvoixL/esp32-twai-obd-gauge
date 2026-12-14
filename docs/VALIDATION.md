# 验证说明

## 本地检查

`0.3.72-public` 已在 Windows 上用 PlatformIO Core 6.1.19 构建。依赖版本固定在 [platformio.ini](../platformio.ini)。[GitHub Actions 工作流](../.github/workflows/build.yml) 配置为在推送和拉取请求时编译固件，远程结果以仓库实际运行记录为准。

先编译固件以准备 LovyanGFX，再用 Zig 0.13.0 运行主机测试。将 `zig` 加入 PATH，或把环境变量 `ZIG` 设为可执行文件的完整路径。

```bash
python -m platformio run -e twai-gauge
python tools/build_host_preview.py
```

主机测试调用固件的绘图和协议代码，用模拟时钟、存储、总线和传感器数据替代硬件。测试通过时最后一行是 `All host checks passed`。原尺寸预览输出到 `design/preview-tech-trial/`，编译日志在 `tmp/host-preview-build.log`。

本版通过了以下本地检查。

- 默认使用 TWAI。迁移旧版页面选择后，再次启动仍保留数据来源、IMU 校准和有效的可见页面。
- 24 页进度条、翻页缓存、触摸与旋钮、Bar 中途改变目标值、中文提示字形和自定义布局。
- UDS 轮询、BLE 与 Wi-Fi ELM327 帧解析、记录导出、V1 弹窗和灯光测试状态机。

主机预览无法测量 LCD 刷新率、触摸延迟或车辆总线负载。固件编译成功也不能证明每种 ECU 均支持相同数据。

## Wi-Fi ELM327 现场排查

先关闭仪表的记录导出热点，并让其他诊断应用断开适配器。若硬件允许在连接适配器时读取日志，可按下面的顺序定位失败阶段。

| 日志 | 能确认的状态 |
| --- | --- |
| `WIFI_ASSOC` | 已关联热点，记录分配的本地地址和网关。 |
| `WIFI_TCP_TRY` | 正在尝试一个候选地址和端口。 |
| `WIFI_TCP_OK` | 已建立 TCP 连接，这一行的目标才是本次连通的端点。 |
| `WIFI ELM READY` | 初始化流程已经结束。还需检查错误响应和 ECU 返回的数据。 |

`WIFI_TARGET` 是初始候选值。仅凭这一行不能判断适配器的真实端点。连接 Wi-Fi、适配器命令兼容性、车型数据、休眠唤醒和长时间运行仍需硬件验证。

工具 `tools/serial_check.py` 依赖 pyserial，默认只读取日志，串口由调用者指定。若 USB 与有线 CAN 互斥，分开测试两种连接。请勿把 USB 单独供电时的诊断超时当成车辆故障。

```bash
python tools/serial_check.py --port PORT --seconds 30 --output adapter.log
```

将 `PORT` 换成实际端口。日志仅供本地排查。公开反馈只提供脱敏后的必要片段，注明固件版本、车型、年款、控制器版本、连接方式和复现步骤。请移除 VIN、设备地址、个人热点名称、密码及位置信息。

# SimpleTouch Agent 0.39.0 (Qt 6.8.3) — release notes

> **历史版本**：本文记录 0.39.0；当前版本与协议见 [`README.md`](README.md)。
> 设计/验收资料为开发期本地归档（`_dev`），不随仓库分发。

首个 C++/Qt6 PC Agent 版本，线协议仍为 v1.12，Android 0.38.0 无需改动。

## 功能

- 蓝牙 RFCOMM / 局域网 TCP 双通道：配对码→设备令牌、UDP 发现、双源仲裁、BYE(5)。
- 触摸板、文本注入、热键、ViGEm Xbox 360 手柄（TAP/BTN/AXIS）。
- 剪贴板文本/图片同步、手机快捷粘贴、双向防回环。
- 文件互传（SHA-256、`.stpart`、取消/重名）、任务栏镜像、共享文件夹。
- 音频镜像、驱动模式（IPolicyConfig 接管/还原/强杀恢复）、传输互斥挂起。
- 手机麦克风：MF AAC 解码 + WASAPI 写入虚拟声卡、默认录音接管、双向回环拒绝。
- 六页 UI：连接/设置/文件/剪贴板/日志/后续功能；UIA AutomationId、托盘、单实例。

## 测试与验证

- 130 cases / 8739 assertions（含确定性 fuzz）。
- 真机 Android 0.38.0：蓝牙 50/50 次 App 重启重连成功；文件/剪贴板/音频/麦克风 E2E。
- UIA：100/125/150/200% 缩放六页 0 失败；Phase-0 gate UIA 0 失败。
- 短浸泡 120s：5715 音频帧、1200 鼠标事件、120 PING；内存 3.0→6.9 MiB，句柄 213→213。

## 已知限制（0.39.0）

- **未签名**：没有 Authenticode 证书，SmartScreen 会提示未知发布者；请校验 SHA-256。
- 重连压力测试观察 `QBluetoothSocket`/WinRT 每连接约 8 个原生句柄增长（50 次约 +0.4K），
  功能不受影响，但未达到 GA「句柄增长 <5%」门禁；未做 8h 浸泡和 24h fuzz。
- LAN 令牌仍以 Base64 明文保存在 `%LOCALAPPDATA%\SimpleTouch\Agent\settings.json`
  （与 .NET 0.37 oracle 兼容；DPAPI 封装尚未实现）。
- Qt 版未实现 Windows 防火墙规则 UI（M3 .NET 版有；需手动放行 TCP 47821/UDP 47820）。
- 历史记录（文件/剪贴板）仅进程内保存；日志不落盘；无诊断 ZIP，只有诊断摘要复制。
- 仅在 Windows 10 19044 x64 实测；Win11/干净机未在本轮验证。

## 安装

解压 `SimpleTouchAgent-0.39.0-win64.zip`，运行 `SimpleTouchAgent.exe`。配置在
`%LOCALAPPDATA%\SimpleTouch\Agent`，删除程序目录不会清配置。详见包内 `README.txt`。

SHA-256 见发布文件旁的 `.sha256`。
# SimpleTouch PC Agent — C++20 / Qt 6.8.3

> 版本 **0.50.0** ｜ 协议 **v3.0**（`HELLO.ver=3`，不兼容 v2）｜ UI **八页**
>
> 旧 .NET PC Agent 保留在 **`net` 分支**；`main` 的 `pc/` 自 2026-11-27 起为 Qt/C++ 实现。
> 协议规范以 [`../docs/protocol.md`](../docs/protocol.md) 为唯一权威。

## 状态

- Phase-0 门禁（CMake/Qt/蓝牙/剪贴板/任务栏/音频 A0–A2/UIA/打包）全过。
- M1–M6 完成：单写者内核、RFCOMM/LAN、热键、剪贴板、任务栏、文件夹、音频镜像/驱动、
  麦克风、八页 UI。
- M7 硬化完成、GA 未闭合：fuzz、120s 浸泡、50/50 重连、安全审计、便携 ZIP 已完成；
  仍被 QtBluetooth 重连句柄增长、8h/24h 长跑、无签名证书、Win11 干净机未验阻断。
- **0.41–0.50 能力**：双向文件夹自动同步；消息中心（文本+任意文件、SQLite、通知）；
  画布磁贴板（自由画布/favicon）；屏幕时间（PC-only）；负一屏插件与自定义组件包
  （声明式 JS / 原生 DLL，QuickJS-ng）；剪贴板 v3 双表（PC 表/安卓表独立、持久化、置顶）。

测试（2026-12-19）：**340 cases / 10627 assertions，0 失败**（`build.bat release --test`）。

## 依赖

- Windows 10 19044+ / Windows 11 x64
- Visual Studio 2022（`vcvars64.bat`）、CMake ≥3.25、Ninja
- Qt 6.8.3 MSVC x64，默认 `D:/Qt/6.8.3/msvc2022_64`
- 音频/麦克风需 Windows Media Foundation；驱动/麦克风交付需 VB-CABLE（或兼容虚拟声卡）
- 手柄需 ViGEmBus 驱动（`ViGEmClient.dll` 随仓库/发布包提供）

## 构建 / 测试 / 打包

```bat
cd pc
build.bat release
build.bat release --test
build.bat debug
package.bat
```

- 产物：`out/build/release/bin/st_agent.exe`、`st_agent_ui.exe`、`st_tests.exe`。
- `package.bat` 生成 `out/SimpleTouchAgent-0.50.0-win64.zip` + `.sha256`，并做 clean-PATH
  `--version`/`--smoke` 冒烟；不执行签名（无证书）。
- 长跑测试（默认跳过）：

```bat
set ST_SOAK_SECONDS=120
out\build\release\bin\st_tests.exe -tc="*soak*"
```

- 分层依赖门禁（Python 3，当前零基线，`--strict` 应直接通过）：

```bat
python tools\check_layers.py --strict
```

- UIA（自动化探针，需桌面会话）：

```bat
powershell -File st_ui\tools\uia_gate_probe.ps1
powershell -File st_ui\tools\uia_agent_probe.ps1
powershell -File st_ui\tools\uia_tray_probe.ps1
powershell -File st_ui\tools\uia_m6_probe.ps1
powershell -File st_ui\tools\uia_screen_time_probe.ps1
powershell -File st_ui\tools\uia_tile_probe.ps1
```

`uia_agent_settings.ps1`、`uia_dump_gate.ps1`、`uia_sync_e2e.ps1` 为手工诊断脚本，未纳入
常规回归；负一屏组件包的 `uia_negone_*` 探针按需运行。

## 运行

```bat
set PATH=D:\Qt\6.8.3\msvc2022_64\bin;%PATH%
out\build\release\bin\st_agent_ui.exe --autostart --smoke 60 --config-dir out\e2e
out\build\release\bin\st_agent_ui.exe --background --autostart --config-dir out\e2e
out\build\release\bin\st_agent_ui.exe --page 1 --theme dark --grab out\ui.png
out\build\release\bin\st_agent.exe --version
out\build\release\bin\st_agent.exe --selftest
out\build\release\bin\st_agent.exe --ping "Xiaomi Pad 5 Pro" --count 10
```

Release 构建为 Windows GUI 子系统，不会创建控制台窗口。以 `--version`/`--grab`/`--smoke`
从终端启动时会附加父控制台以显示输出，重定向到文件/管道仍然有效；普通托盘/后台启动完全
无窗口。Debug 构建保留控制台子系统用于日志与调试。批处理脚本若需同步等待退出码，
请使用 `start "" /wait` 或 PowerShell `Start-Process -Wait`。

UI 八页：连接 / 设置 / 消息 / 共享 / 剪贴板 / 磁贴 / 时间 / 日志。配置、热键、LAN 令牌、
消息库、剪贴板表、磁贴与屏幕时间数据在 `%LOCALAPPDATA%\SimpleTouch\Agent`
（可用 `--config-dir` 覆盖）。

托盘/后台模式：标题栏 X / Alt+F4 默认销毁全部页面并驻留托盘（服务与活动会话不中断），
托盘可重建窗口、启停连接或退出；设置页可关闭该行为。`--background` 启动时不创建窗口，
配合 `--autostart` 可实现开机静默连接。

常用诊断命令：

```bat
st_agent.exe --session --seconds 60 [--reconnect N] [--config-dir dir]
st_agent.exe --probe clipboard --seconds 15 [--set-text X | --set-png file]
st_agent.exe --probe taskbar [--out dir]
st_agent.exe --probe audio --seconds 10 [--out dir]
st_agent.exe --probe mirror --seconds 10 [--driver] [--virtual "CABLE Input"]
st_agent.exe --probe mic-level --seconds 5 [--capture "CABLE Output"]
st_agent.exe --probe route [--set "CABLE Input"] [--restore] [--keep]
st_agent.exe --probe input [--tap-gap-ms 55] [--skip-text]
st_agent.exe --probe screen-time [--seconds 10]
st_agent.exe --probe input-stats [--seconds 10] [--include-injected]
st_agent.exe --probe hotkey [--config-dir dir]
st_agent.exe --probe gamepad
st_agent.exe --probe volume
```

`--selftest` 会从当前目录/可执行文件目录向上查找 `../docs/protocol/test-vectors.json`。

## 目录

```
st_protocol/    Qt-free 协议：constants/messages/codec/frame_reader/text_splitter
st_transport/   RFCOMM、TCP、FrameWriter（Control/Realtime/Interactive/Bulk）
st_domain/      CoreExecutor、Session、InjectWorker、HotkeyMap、领域服务与端口
st_platform/    Windows SendInput/剪贴板/任务栏/音频/文件夹/favicon 探针
st_host/        AppController 装配根 + Connection/Clipboard/Settings/Files/Tile/ScreenTime/Chat
st_ui/          Qt Widgets 壳层 + UIA 脚本 + 图标
st_addon_api/   负一屏插件 API
st_addon_host/  插件宿主/包管理
st_addon_negone/内置负一屏组件包（声明式 JS / 原生）
st_favicon/     网站 favicon 服务（可选 IFaviconService）
st_widget_api/  自定义组件原生 API
st_cli/          CLI 与硬件探针
st_tests/       doctest 单测、fuzz、可选浸泡
samples/        自定义组件包示例（声明式 / 原生）
third_party/    doctest、ViGEmClient、miniz、QuickJS-ng
docs/           发布说明与组件包文档
tools/          分层依赖门禁脚本
LICENSES/       LGPL-3.0、ViGEmClient MIT、miniz、QuickJS-ng
```

## 关键设计

- **单写者核心**：`CoreExecutor` 线程拥有 Session/服务状态；RX/注入/剪贴板/任务栏/音频/
  麦克风只投递消息。
- **有界 QoS**：四条发送车道，Control 优先，Realtime 软队列，Interactive/Bulk 有界 +
  完成回调节流；不依赖 `bytesToWrite()`。
- **Host 门面**：AppController 只负责服务装配与长期对象；连接/LAN 状态机在
  ConnectionController，剪贴板/设置/共享文件/磁贴/屏幕时间/聊天各自独立门面。
- **协议**：v3.0；消息与向量见 `docs/protocol.md`；未知类型丢弃，caps 动态协商。
- **安全**：LAN PBKDF2 + HMAC + AES-256-GCM；配对失败限流；文件夹路径沙箱；可执行文件
  默认拒绝；日志不打印令牌/剪贴板内容。
- **UI**：标准 Qt 控件 + 稳定 AutomationId；100/125/150/200% 缩放 UIA 检验通过。

## 文档

- [`../docs/protocol.md`](../docs/protocol.md) —— 协议规范（v3.0）
- [`docs/README.md`](docs/README.md) —— 发布说明索引（0.50 当前 + 0.39–0.44 历史）
- [`docs/release-notes-0.50.0.md`](docs/release-notes-0.50.0.md) —— 0.50 当前版本说明
- [`docs/widget-packages.md`](docs/widget-packages.md) —— 负一屏自定义组件包

## 已知限制

- 未做 Authenticode 签名；SmartScreen 风险已在包内 README 说明。
- QtBluetooth/WinRT 重复重连约 +8 原生句柄/次；复用 socket 会崩溃，已回退。GA 需原生
  RFCOMM 后端或 Qt 修复。
- 8h 浸泡/24h fuzz 未跑；仅在 Win10 19044 实测，Win11 干净机未验。
- LAN 令牌 Base64 明文；无防火墙规则 UI；需手动放行 TCP 47821/UDP 47820。
- 日志仅 UI 内存；无诊断 ZIP（仅复制摘要）。文件夹 IO 在 core 线程同步；视频仅缩略图；
  「共享」页只管理共享根，浏览在手机端。
- 屏幕时间/输入统计仅随 Agent 运行；限额与连续提醒只通知，不阻断应用。
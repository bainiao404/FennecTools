# SimpleTouch PC Agent — C++20 / Qt 6.8.3

PC 端 Qt/C++ 实现（`st_*` 静态库 + `st_agent` CLI + `st_agent_ui` **九页** UI）。
线协议为 **v2.2 additive**（0.42.0 画布磁贴板；0.41 文件夹同步/0.40 消息中心能力保留）；
**0.44.0 屏幕时间为 PC-only，不新增协议消息/caps**。当前分支基于 0.42.0，合并前需先完成
0.43.0 动态磁贴（v2.3）。旧 .NET PC Agent 保留在 **`net` 分支**，
`main` 的 `pc/` 自 2026-11-27 起为当前实现。

## 状态

- Phase-0 门禁（CMake/Qt/蓝牙/剪贴板/任务栏/音频 A0–A2/UIA/打包）全过。
- **M1–M6 完成**：单写者内核、RFCOMM/LAN、热键、剪贴板、任务栏、文件夹、
  音频镜像/驱动、麦克风、九页 UI。
- **M7 硬化完成，GA 未闭合**：确定性 fuzz、120s 浸泡、50/50 重连、安全审计、便携 ZIP
  已完成；仍被 QtBluetooth 重连句柄增长、8h/24h 长跑、无签名证书、Win11 干净机未验阻断。
  详见 [docs/m7-report.md](docs/m7-report.md)。
- **UI 重构（2026-11-27）**：基础六页按 [../design/pc-ui-mockup](../design/pc-ui-mockup/)
  MIUI 风格落地（224/76px 侧栏、SVG 图标、卡片/开关/滑杆、双列布局、浅/深色主题、
  文件拖放发送）；0.40 新增消息页并保留「共享」页；UIA 与单测全绿。
  详见 [docs/ui-restyle-report.md](docs/ui-restyle-report.md)。

- **双向文件夹同步（0.41.0）**：`st_domain/folders`（manifest 快照/扫描/写入沙箱/pull/push 原语）
  + `st_platform/folder_watcher`（每可写根一线程 `ReadDirectoryChangesW`）+ 共享页逐根
  「允许手机写入」；PC 只提供原语，计划/冲突裁决在手机端 `core:sync`。

- **画布磁贴板（0.42.0）**：`st_domain/tiles`（tiles.json 多板/自由画布 row-col 持久化/
  网格吸附校验、TILE_SYNC doc v2 分片）+ `st_platform/tile_icons|tile_actions|tile_apps`
  （Shell 图标缓存、应用/文件/URL 动作、开始菜单应用目录）+ UI「磁贴」页
  （板列表/拖放吸附画布/属性面板/保存并下发；无分组）。

- **消息中心（0.40.0 P1–P3）**：`st_domain/messages`（MessageService/ChatSessionBridge）+
  `st_domain/attachments`（统一队列 8 + 单传输 + purpose）+
  `st_host/chat`（SQLite `messages.db` 独立 DB 线程、schema v1、缩略图）；
  UI「消息」页（会话列表/聊天气泡/文件 tab/拖放/通知）、原文件页收敛为「共享」页。

- **屏幕时间（0.44.0，PC-only）**：导航「时间」页；`st_domain/screen_time`
  （1 Hz tracker/分桶/跨天、80%/100% 限额与目标 evaluator、静音时段）、
  `st_platform/desktop_monitor`（前台 app/UWP/空闲/WTS 锁屏/显示电源通知）、
  `st_platform/input_stats_monitor`（键鼠聚合计数、逐键/128×72 网格热点、默认排除注入）、
  `st_host/screen_time`（`ScreenTimeService` + `screen_time.db` SQLite schema v4，60 s
  绝对快照）+ 自绘目标环/7 天/24 小时图/应用排行/输入统计/键盘与鼠标热图/限额/
  连续使用提醒（默认关闭，按应用阈值）/详情弹层。V1 提醒不阻断；Android/协议零改动。设计
  [../docs/screen-time-plan.md](../docs/screen-time-plan.md)、
  验收 [../docs/screen-time-acceptance.md](../docs/screen-time-acceptance.md)。

测试：**233 cases / 9722 assertions**（`build.bat release --test`）。

## 依赖

- Windows 10 19044+ / Windows 11 x64
- Visual Studio 2022（`vcvars64.bat`）、CMake ≥3.25、Ninja
- Qt 6.8.3 MSVC x64，默认 `D:/Qt/6.8.3/msvc2022_64`
- 音频/麦克风需 Windows Media Foundation；驱动/麦克风交付需 VB-CABLE（或兼容虚拟声卡）
- 手柄需 ViGEmBus 驱动（`ViGEmClient.dll` 已随仓库/发布包提供）

## 构建 / 测试 / 打包

```bat
cd pc
build.bat release
build.bat release --test
build.bat debug
package.bat
```

- 产物：`out/build/release/bin/st_agent.exe`、`st_agent_ui.exe`、`st_tests.exe`。
- `package.bat` 生成 `out/SimpleTouchAgent-0.44.0-win64.zip` + `.sha256`，并做 clean-PATH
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
- UIA：
  ```bat
  powershell -File st_ui\tools\uia_agent_probe.ps1
  powershell -File st_ui\tools\uia_gate_probe.ps1
  powershell -File st_ui\tools\uia_m6_probe.ps1
  ```

## 运行

```bat
set PATH=D:\Qt\6.8.3\msvc2022_64\bin;%PATH%
out\build\release\bin\st_agent_ui.exe --autostart --smoke 60 --config-dir out\e2e
out\build\release\bin\st_agent_ui.exe --page 1 --theme dark --grab out\ui.png
out\build\release\bin\st_agent.exe --version
out\build\release\bin\st_agent.exe --selftest
out\build\release\bin\st_agent.exe --ping "Xiaomi Pad 5 Pro" --count 10
```

UI 九页：连接 / 设置 / 消息 / 共享 / 剪贴板 / 磁贴 / 时间 / 日志 / 后续功能。配置、热键、LAN 令牌与音频路由
状态在 `%LOCALAPPDATA%\SimpleTouch\Agent`（可用 `--config-dir` 覆盖）。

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
st_domain/      CoreExecutor、Session、InjectWorker、HotkeyMap、AgentSettings、领域服务
st_platform/    Windows SendInput/剪贴板/任务栏/音频捕获解码/文件夹/COM 路由探针
st_host/        AppController 装配根 + Connection/Clipboard/Settings/Files/Tile/ScreenTime/Chat 门面
st_ui/          Qt Widgets 壳层 + UIA 脚本
st_cli/         CLI 与硬件探针
st_tests/       doctest 单测、fuzz、可选浸泡
third_party/    doctest (MIT)、ViGEmClient.dll (MIT)
tools/          Phase-0 Qt POC（rfcomm/ui）与文本探针
docs/           Phase-0/M1–M7 验收报告、发布说明
LICENSES/       LGPL-3.0、ViGEmClient MIT
```

## 关键设计

- **单写者核心**：`CoreExecutor` 线程拥有 Session/服务状态；RX/注入/剪贴板/任务栏/音频/
  麦克风只投递消息。
- **有界 QoS**：四条发送车道，Control 优先，Realtime 软队列，Interactive/Bulk 有界 +
  完成回调节流；从不依赖 `bytesToWrite()`。
- **Host 门面**：AppController 只负责服务装配与长期对象；连接/LAN 状态机在
  ConnectionController，剪贴板/设置/共享文件/磁贴/屏幕时间/聊天各自独立门面，
  UI 页面依赖窄接口而非装配根。
- **协议**：70 消息/85 向量；未知类型丢弃；caps 动态（Gamepad/Audio/Mic 依能力出现）。
- **消息中心（0.40.0 P1）**：SQLite `messages.db`（独立 DB 线程，schema v1）、
  MessageService（文本分片/UTF-8/送达）、AttachmentTransferService（队列 8+单传输+purpose）、
  ChatSessionBridge、缩略图缓存。
- **安全**：LAN PBKDF2 120k + HMAC + AES-256-GCM；配对失败限流；文件夹路径沙箱；
  可执行文件默认拒绝；日志不打印令牌/剪贴板内容。
- **UI**：标准 Qt 控件 + 稳定 AutomationId；100/125/150/200% 缩放 UIA 检验通过。

## 文档

- [../docs/README.md](../docs/README.md) —— 文档总索引（当前/历史归档）
- [../design/pc-ui-mockup/](../design/pc-ui-mockup/) —— PC 端 MIUI 风格 Vue 3 视觉参考稿
- [../docs/qt-rewrite-plan-v2.md](../docs/qt-rewrite-plan-v2.md) —— 架构、并发、QoS、验收计划
- [docs/phase0-report.md](docs/phase0-report.md) —— Phase-0 门禁证据
- [docs/m1-report.md](docs/m1-report.md) … [docs/m6-report.md](docs/m6-report.md) —— 里程碑报告
- [docs/m7-report.md](docs/m7-report.md) —— 硬化/安全/打包与 GA 阻断项
- [docs/ui-restyle-report.md](docs/ui-restyle-report.md) —— Qt 六页 MIUI 风格 UI 重构与 UIA 结果
- [docs/release-notes-0.40.0.md](docs/release-notes-0.40.0.md) —— 0.40.0 消息中心发布说明
- [docs/release-notes-0.41.0.md](docs/release-notes-0.41.0.md) —— 0.41.0 双向文件夹同步发布说明
- [docs/release-notes-0.42.0.md](docs/release-notes-0.42.0.md) —— 0.42.0 画布磁贴板发布说明
- [docs/release-notes-0.44.0.md](docs/release-notes-0.44.0.md) —— 0.44.0 PC 屏幕时间发布说明

- [../docs/protocol.md](../docs/protocol.md) —— 协议规范

## 已知限制

- 未做 Authenticode 签名；SmartScreen 风险已在包内 README 说明。
- QtBluetooth/WinRT 重复重连约 +8 原生句柄/次；复用 socket 会崩溃，已回退。GA 需原生
  RFCOMM 后端或 Qt 修复。
- 8h 浸泡/24h fuzz 未跑；仅在 Win10 19044 实测，Win11 干净机未验。
- LAN 令牌 Base64 明文（与 .NET oracle 兼容，DPAPI 未实现）；无防火墙 UI。
- 消息历史落 `messages.db`；剪贴板历史仅内存；日志仅 UI；无诊断 ZIP（仅复制摘要）。
- 文件夹 IO 在 core 线程同步；视频仅缩略图；PC「共享」页只管理共享根，浏览在手机端。
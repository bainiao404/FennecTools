# FennecTools PC —— C++20 / Qt 6.8.3

> 版本 **0.51.0** ｜ 协议 **v4.0**（`HELLO.ver=4`，不兼容 v3 及更早）｜ UI 八页
>
> 旧 .NET Agent 冻结在 `net` 分支；`main` 的 `pc/` 为 Qt/C++ 实现。协议规范以
> [`../docs/protocol.md`](../docs/protocol.md) 为唯一权威。

## 构建 / 测试 / 打包

依赖：Windows 10 19044+ / Windows 11 x64、VS 2022、CMake ≥3.25、Ninja、
Qt 6.8.3 MSVC x64（默认 `D:/Qt/6.8.3/msvc2022_64`）；音频/麦克风需 Media Foundation；
手柄需 ViGEmBus。

```bat
cd pc
build.bat release
build.bat release --test
build.bat debug
package.bat
```

- 产物：`out/build/release/bin/FennecTools.exe`、`FennecToolsCli.exe`、`FennecToolsTests.exe`。
- `package.bat` 生成 `out/FennecTools-0.51.0-win64.zip` + `.sha256`，并做 clean-PATH
  `--version`/`--addons-check`/`--smoke` 冒烟；不执行签名。
- 分层/架构门禁：`python tools/check_layers.py --strict`（已接入 ctest）；
  版本门禁：`python ../tools/check_version.py`。
- 长跑（默认跳过）：`set FENNEC_SOAK_SECONDS=120` 后运行
  `out\build\release\bin\FennecToolsTests.exe -tc="*soak*"`。

## 运行

```bat
set PATH=D:\Qt\6.8.3\msvc2022_64\bin;%PATH%
out\build\release\bin\FennecTools.exe --autostart --smoke 60 --config-dir out\e2e
out\build\release\bin\FennecTools.exe --background --autostart --config-dir out\e2e
out\build\release\bin\FennecTools.exe --page 1 --theme dark --grab out\ui.png
out\build\release\bin\FennecTools.exe --version
out\build\release\bin\FennecToolsCli.exe --selftest
out\build\release\bin\FennecToolsCli.exe --ping "Xiaomi Pad 5 Pro" --count 10
```

Release 为 Windows GUI 子系统；`--version`/`--grab`/`--smoke` 从终端启动会附加父控制台，
重定向到文件/管道仍有效；托盘/后台启动无窗口。

配置、热键、LAN 令牌、消息库、剪贴板表、磁贴与屏幕时间数据在
`%LOCALAPPDATA%\FennecTools\Agent`（`--config-dir` 可覆盖）。首次启动会把
`%LOCALAPPDATA%\SimpleTouch\Agent` 的数据复制过来；旧 LAN 令牌因协议 v4 失效。

UI 八页：连接 / 设置 / 消息 / 共享 / 剪贴板 / 磁贴 / 时间 / 日志。托盘常驻、单实例；
标题栏 X / Alt+F4 默认驻留托盘；`--background` 可静默启动。

常用诊断：

```bat
FennecToolsCli.exe --session --seconds 60 [--reconnect N] [--config-dir dir]
FennecToolsCli.exe --probe clipboard --seconds 15 [--set-text X | --set-png file]
FennecToolsCli.exe --probe taskbar [--out dir]
FennecToolsCli.exe --probe audio --seconds 10 [--out dir]
FennecToolsCli.exe --probe mirror --seconds 10 [--driver] [--virtual "CABLE Input"]
FennecToolsCli.exe --probe mic-level --seconds 5 [--capture "CABLE Output"]
FennecToolsCli.exe --probe route [--set "CABLE Input"] [--restore] [--keep]
FennecToolsCli.exe --probe input [--tap-gap-ms 55] [--skip-text]
FennecToolsCli.exe --probe screen-time [--seconds 10]
FennecToolsCli.exe --probe input-stats [--seconds 10] [--include-injected]
FennecToolsCli.exe --probe hotkey [--config-dir dir]
FennecToolsCli.exe --probe gamepad
FennecToolsCli.exe --probe volume
```

## 目录

```
fennec_protocol/    Qt-free 协议：constants/messages/codec/frame_reader/text_splitter
fennec_transport/   RFCOMM、TCP、FrameWriter（Control/Realtime/Interactive/Bulk）
fennec_domain/      CoreExecutor、Session、InjectWorker、HotkeyMap、领域服务与端口
fennec_platform/    Windows SendInput/剪贴板/任务栏/音频/文件夹/favicon 探针
fennec_host/        AppController 装配根 + app/connection/clipboard/files/tiles/
                    screen_time/chat/audio/settings 控制器
fennec_ui/          shell/ + pages/{connection,settings,chat,shared,clipboard,
                    tile_editor,screen_time,logs}/ + components/ + UIA 脚本 + 图标
fennec_addon_api/   负一屏插件 API（ABI v2）
fennec_addon_host/  插件宿主/包管理
fennec_addon_negone/内置负一屏组件包（声明式 JS / 原生）
fennec_favicon/     网站 favicon 服务
fennec_widget_api/  自定义组件原生 API（ABI v2）
fennec_cli/         CLI 与硬件探针
fennec_tests/       doctest 单测、fuzz、可选浸泡
samples/            自定义组件包示例（声明式 / 原生）
third_party/        doctest、ViGEmClient、miniz、QuickJS-ng
tools/              分层依赖门禁
LICENSES/           LGPL-3.0、ViGEmClient MIT、miniz、QuickJS-ng
```

## 关键设计

- **单写者核心**：`CoreExecutor` 线程拥有 Session/服务状态；RX/注入/剪贴板/任务栏/音频/
  麦克风只投递消息。
- **有界 QoS**：四车道，Control 优先，Realtime 软队列，Interactive/Bulk 有界 + 完成回调；
  不依赖 `bytesToWrite()`。
- **Host 门面**：AppController 只负责装配；连接/LAN 状态机、剪贴板、设置、共享文件、
  磁贴、屏幕时间、聊天各自独立控制器。
- **协议**：v4.0；消息/向量见 `docs/protocol.md`；未知类型丢弃，caps 动态协商。
- **安全**：LAN PBKDF2 + HMAC + AES-256-GCM；配对失败限流；文件夹路径沙箱；可执行文件
  默认拒绝；日志不打印令牌/剪贴板内容。

## 文档

- [协议](../docs/protocol.md)｜[架构](../docs/architecture.md)｜[组件包](../docs/widget-packages.md)
- [文档索引](../docs/README.md)｜[变更历史](../CHANGELOG.md)

## 已知限制

- 未做 Authenticode 签名；SmartScreen 风险已在包内 README 说明。
- QtBluetooth/WinRT 重复重连约 +8 原生句柄/次；复用 socket 会崩溃，已回退。
- 8h 浸泡/24h fuzz 未跑；仅在 Win10 19044 实测，Win11 干净机未验。
- LAN 令牌 Base64 明文；无防火墙规则 UI；需手动放行 TCP 47821/UDP 47820。
- 日志仅 UI 内存；无诊断 ZIP；文件夹 IO 在 core 线程同步；视频仅缩略图。
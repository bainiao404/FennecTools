# SimpleTouch —— 手机 → PC 外设（蓝牙 / 局域网）

把 Android 手机/平板变成 PC 的外设：**触摸板、快捷键面板、文字输入、剪贴板同步与快捷粘贴、
PC 声卡/麦克风、文件互传、任务栏镜像、共享文件夹、磁贴板**。

当前仓库同时维护两端：

| 端 | 技术栈 | 状态 |
|----|--------|------|
| Android | Kotlin / Compose / Gradle 多模块 | **0.42.0**：画布磁贴板（PC 编辑自由画布磁贴，手机只展示/点按），协议 v2.2 |
| PC | C++20 / Qt 6.8.3 / CMake / MSVC | **0.42.0**：磁贴编辑器 + 协议 v2.2；M1–M7 完成；GA 仍被 8h/24h 长跑、签名、Win11 与 QtBluetooth 重连句柄问题阻断（详见 [pc/docs/m7-report.md](pc/docs/m7-report.md)） |

> 旧 .NET PC Agent 已冻结在 `net` 分支（最后一个 .NET 提交 `c98d00e`）。`main` 的 `pc/`
> 是 Qt/C++ 新实现；两端线协议一致（v2.0），Android 无需改动。

## 功能

- **触摸板**：单指移动/点按=左键、长按拖拽、双指点按=右键、双指滑动=滚轮、三指点按=中键。
- **快捷键**：预置热键 + 自定义组合键；PC 端 `hotkeys.json` 可编辑。
- **文字输入**：自研 Android IME；直注 TEXT 支持任意 Unicode，中文无需切换 PC 输入法。
- **剪贴板**：PC ↔ 手机文本/图片；手机点历史条目 = PC 光标处快捷粘贴（PC 写剪贴板 + Ctrl+V）；
  剪贴板图片走分帧 + ACK；双向防回环。
- **消息中心**：PC ↔ 手机文本 + 任意文件（自动接收、SHA-256 校验、取消、重名处理）；
  会话列表未读排序、SQLite/Room 持久化、图片缩略图、后台通知（正文不含消息内容）；
  原文件页并入会话「文件」tab，PC 保留「共享」页。
- **任务栏镜像**：手机画布 dock 显示 PC 任务栏图标，支持激活/最小化/关闭/启动（含确认）。
- **磁贴板**：PC「磁贴」页编辑 Win10 式自由画布（多板/2–6 列/1×1–2×2/拖放网格吸附，允许空格），
  磁贴动作=启动应用/
  打开文件或文件夹/打开网址；手机画布组件绑定板并精确渲染，点按只回发 id，动作与校验在 PC。
- **屏幕时间（PC-only）**：本机使用统计/应用排行/7 天与 24 小时趋势/每应用限额提醒/停用时间/
  键盘鼠标输入聚合统计与键盘/鼠标热点图（逐键聚合次数 + 128×72 网格，无按键内容/序列/
  原始坐标/轨迹）、按应用配置的连续使用提醒（默认关闭）；本地 SQLite，不记录窗口标题，
  不产生协议流量。
- **共享文件夹**：PC「共享」页配置根目录；手机浏览/下载/在 PC 打开；图片/文本预览；路径沙箱。
- **音频**：PC→手机镜像/驱动双模式（IPolicyConfig 接管/还原/强杀恢复）；手机→PC 麦克风
  （MF AAC 解码 → WASAPI 写 CABLE Input）；文件/剪贴板互斥时自动暂停。
- **连接**：蓝牙 RFCOMM 与局域网 TCP 双通道。局域网优先（PC=Server / 手机=Client，
  配对码 → 256-bit 设备令牌、AES-GCM、UDP 47820 发现），断线自动重连/蓝牙兜底。

## 架构

```
Android (Kotlin, Gradle)                          PC (C++20 / Qt6)
├─ core/protocol     帧编解码/分帧（纯 Kotlin）    ├─ st_protocol   常量/消息/编解码/FrameReader/UTF-8 分帧
├─ core/transport    链路抽象                      ├─ st_transport  RFCOMM + TCP + FrameWriter（四级 QoS）
├─ core/bluetooth    RFCOMM 服务端                 ├─ st_domain     CoreExecutor/Session/MessageService/附件/ChatSessionBridge
├─ core/net          局域网 TCP/UDP 发现           ├─ st_host       AppController/LinkRunner/SQLite Repository/ChatController
├─ core/message      消息模型/文本分片/送达         ├─ st_platform   Windows 注入/剪贴板/任务栏/音频/文件夹
├─ core/storage      Room 消息库                   ├─ st_ui         Qt Widgets 八页 UI（含磁贴页）+ UIA
├─ core/attachments  附件队列（聊天+文件夹下载共用） └─ st_cli        CLI / probes / 测试
├─ feature/*         触摸板/快捷键/IME/画布/消息
└─ app               会话控制器/前台服务/聊天装配
                     └──── RFCOMM / TCP（协议 v2.2）────┘
```

PC 线程模型：**CoreExecutor 单写者**负责会话/服务状态机；RX、注入、剪贴板、任务栏、音频、
麦克风各自独立线程/队列，跨线程只投递消息；`FrameWriter` 分 Control/Realtime/Interactive/
Bulk 四条车道。协议规范见 [docs/protocol.md](docs/protocol.md)。

## 快速开始

### Android

1. 安装 `app-release.apk`（Android 9+）。
2. 打开 App，点击「启动监听」；在系统蓝牙设置中**由手机发起**与 PC 的配对。
3. 前台服务保活；MIUI 需开启自启动/后台弹出界面，必要时申请电池优化白名单。

配对细节与 SDP 缓存约束见 [docs/pairing-guide.md](docs/pairing-guide.md)。

### PC（Qt 0.42.0）

- 便携包：`pc/out/SimpleTouchAgent-0.42.0-win64.zip`（由 `pc/package.bat` 生成），解压运行
  `SimpleTouchAgent.exe`；配置位于 `%LOCALAPPDATA%\SimpleTouch\Agent`。
- 或从源码构建（VS 2022 + CMake ≥3.25 + Ninja + Qt 6.8.3）：

```bat
cd pc
build.bat release --test
package.bat
```

- UI 八页：连接 / 设置 / 消息 / 共享 / 剪贴板 / 磁贴 / 日志 / 后续功能；托盘常驻，单实例。
- CLI/诊断：`st_agent.exe --ping|--session|--selftest|--probe ...`，完整命令见
  [pc/README.md](pc/README.md)。

## 构建与测试

| 端 | 命令 |
|----|------|
| Android Debug | `cd android && ./gradlew assembleDebug`（JDK 17） |
| Android JVM 测试 | `./gradlew test` |
| Android 仪器测试 | `./gradlew connectedDebugAndroidTest`（需设备/模拟器） |
| PC Release | `cd pc && build.bat release` |
| PC 全量测试 | `build.bat release --test`（**130 cases / 8739 assertions**） |
| PC 长跑（可选） | `set ST_SOAK_SECONDS=120` 后运行 `st_tests.exe -tc="*soak*"` |
| PC 便携包 | `package.bat`（ZIP + SHA-256 + clean-PATH 冒烟） |
| PC UIA 回归 | `powershell -File st_ui/tools/uia_gate_probe.ps1`；六功能页检查 `uia_m6_probe.ps1` |

## 文档

- [任务继承.md](任务继承.md) —— 新会话交接、当前状态、经验与任务清单（先读）
- [docs/protocol.md](docs/protocol.md) —— 协议 v2.0 唯一权威来源（帧/消息/caps/分帧）
- [docs/pairing-guide.md](docs/pairing-guide.md) —— 配对与首连指南
- **PC / Qt**
  - [pc/README.md](pc/README.md) —— PC 构建、运行、测试、打包与目录
  - [docs/qt-rewrite-plan-v2.md](docs/qt-rewrite-plan-v2.md) —— PC 重构架构/并发/QoS/验收计划
  - [pc/docs/m7-report.md](pc/docs/m7-report.md) —— 硬化、fuzz/浸泡/重连/安全/打包与 GA 阻断项
  - [pc/docs/release-notes-0.40.0.md](pc/docs/release-notes-0.40.0.md) —— 发布说明与已知限制
  - [design/pc-ui-mockup](design/pc-ui-mockup/) —— PC 端 MIUI 风格 Vue 3 视觉参考稿（六页基础稿 + 设计规范；0.40 消息页、0.42 磁贴页以 Qt 实现为准）
  - `pc/docs/m1-report.md … m6-report.md`、`phase0-report.md` —— 各里程碑验收证据
- **方案（已确认）**
  - [docs/message-channel-plan.md](docs/message-channel-plan.md) —— 双端「消息」页 + 文件传输并入设计 v0.3（协议 v2.0，决策已确认）
- **Android**
  - `docs/*-acceptance.md` —— 各版本验收（含 E2E/已知限制）
  - `docs/*-plan.md` —— 画布/音频/局域网/麦克风等设计稿
- [docs/README.md](docs/README.md) —— 文档索引、历史文档归档说明

## 仓库结构

```
android/        Android 客户端（Kotlin/Compose）
pc/             PC 客户端（Qt/C++；旧 .NET 见 net 分支）
docs/           协议、配对、验收与方案
design/         画布/UI 参考稿
tools/          调试产物（部分未跟踪）
任务继承.md      跨会话交接
```

## 当前已知限制

**PC（Qt）**
- 未签名：无 Authenticode 证书，SmartScreen 会提示；发布包附 SHA-256。
- QtBluetooth/WinRT 每次重连约增 8 个原生句柄（50 次 +0.4K），功能正常但 GA 门禁未过。
- 8h 浸泡、24h fuzz、Win11 干净机冒烟未跑；LAN 令牌仍 Base64 明文（与 .NET oracle 兼容）。
- 无防火墙规则 UI；LAN 需手动放行 TCP 47821/UDP 47820。
- 文件/剪贴板历史仅进程内保存，日志不落盘，无诊断 ZIP。

**Android / 连接**
- 自定义 SPP 服务要求“手机 App 监听时配对”；配对时机不对需重新配对。
- 局域网依赖同一私网；公共网络需切换网络类型/放行防火墙。
- 多设备同控、iOS、多 PC 自动发现（E13）非目标或未实测。

**协议兼容**
- 帧格式 `[len:u16][type:u8][seq:u8][payload≤4K]`，未知类型丢弃，additive 演进；
  Android 与 PC 的 caps 动态协商决定功能可用性。
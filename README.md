# SimpleTouch —— 手机 → PC 外设（蓝牙 / 局域网）

把 Android 手机/平板变成 PC 的外设：**触摸板、快捷键面板、文字输入、剪贴板同步、消息与文件、
任务栏镜像、共享文件夹、磁贴板、音频镜像/麦克风**。

当前仓库同时维护两端：

| 端 | 技术栈 | 当前版本 |
|----|--------|----------|
| Android | Kotlin / Compose / Gradle 多模块 | **0.48.0**（versionCode 53） |
| PC | C++20 / Qt 6.8.3 / CMake / MSVC | **0.50.0** |
| 线协议 | `docs/protocol.md` | **v3.0**（`HELLO.ver=3`；不兼容 v2） |

> 旧 .NET PC Agent 已冻结在 `net` 分支（最后一个 .NET 提交 `c98d00e`）。`main` 的 `pc/`
> 是 Qt/C++ 实现。协议 v3.0 不兼容 v2：`HELLO.ver != 3` 时 PC 回 `BYE(3)` 并断开。

## 功能

- **触摸板 / 工作台**：单指移动、点按=左键、长按拖拽、双指点按=右键、双指滑动=滚轮、
  三指点按=中键；画布方案支持多页、组件拖动/缩放/属性面板，组件含文本输入、旋钮、滚轮、
  摇杆、任务栏、剪贴板、文件夹、磁贴板；支持自定义图标/音效/震动；触摸板可移除并恢复。
- **快捷键**：预置热键 + 自定义组合键 + 手柄按键；摇杆支持按住式按键/虚拟手柄轴。
- **文字输入**：自研 Android IME；直注 TEXT 支持任意 Unicode，无需切换 PC 输入法。
- **剪贴板 v3**：PC 表 / 安卓表独立，源设备权威；文本/图片双向，两端持久化与置顶；
  手机点历史条目 = PC 光标处快捷粘贴。
- **消息中心**：PC ↔ 手机文本 + 任意文件；会话 SQLite/Room 持久化、未读排序、图片缩略图、
  后台通知（正文不含消息内容）、送达/取消/重名处理。
- **任务栏镜像**：手机画布 dock 显示 PC 任务栏图标，支持激活/最小化/关闭/启动（含确认）。
- **共享文件夹 / 文件互传**：PC 共享根浏览/下载/打开/预览；双向文件夹自动同步
  （首次合并、冲突最新修改优先、删除保护）。
- **磁贴板**：PC「磁贴」页编辑 Win10 式自由画布（多板/2–6 列/1×1–2×2/拖放吸附）；
  手机画布组件绑定板并精确渲染，点按只回发 `boardId+tileId`；应用/文件/URL 图标与 favicon；
  PC 负一屏支持自定义组件包（声明式 JS / 原生 DLL，QuickJS-ng）。
- **音频**：PC→手机镜像 / 驱动双模式（IPolicyConfig 接管/还原/强杀恢复）；手机→PC 麦克风
  （MF AAC 解码 → WASAPI 写 CABLE Input）；文件/剪贴板互斥时自动暂停。
- **屏幕时间（PC-only）**：使用统计、应用排行、7 天/24 小时趋势、限额与连续使用提醒、
  键鼠聚合与热点图；本地 SQLite，不产生协议流量。
- **连接**：蓝牙 RFCOMM 与局域网 TCP 双通道。局域网优先（PC=Server / 手机=Client，
  配对码 → 256-bit 设备令牌、AES-GCM、UDP 47820 发现），断线自动重连/蓝牙兜底。

## 架构

```
Android (Kotlin, Gradle)                          PC (C++20 / Qt6)
├─ core/protocol     帧编解码/分帧（纯 Kotlin）    ├─ st_protocol   常量/消息/编解码/FrameReader
├─ core/transport    链路抽象                      ├─ st_transport  RFCOMM + TCP + FrameWriter（四级 QoS）
├─ core/bluetooth    RFCOMM 服务端                 ├─ st_domain     CoreExecutor/Session/消息/附件/同步
├─ core/net          局域网 TCP/UDP 发现           ├─ st_host       AppController/连接/剪贴板/设置/磁贴/时间
├─ core/message      消息模型/文本分片             ├─ st_platform   Windows 注入/剪贴板/任务栏/音频/文件夹
├─ core/storage      Room 消息库                   ├─ st_ui         Qt Widgets 八页 UI + UIA + 组件包管理
├─ core/attachments  附件队列                       ├─ st_addon_*    负一屏插件宿主/API/内置组件包
├─ core/sync         文件夹同步计划                 ├─ st_favicon    网站 favicon 服务
├─ core/designsystem MIUI 设计令牌/壳层             ├─ st_widget_api 自定义组件 API
├─ feature/*         触摸板/键盘/文件/消息/画布/   └─ st_cli        CLI / probes
│                    同步/音频/剪贴板
└─ app               会话/前台服务/导航装配
                     └──────── RFCOMM / TCP（协议 v3.0）────────┘
```

PC 线程模型：`CoreExecutor` 单写者管理会话/服务状态；RX、注入、剪贴板、任务栏、音频、
麦克风各自独立线程/队列；`FrameWriter` 分 Control/Realtime/Interactive/Bulk 四车道。
协议规范见 [`docs/protocol.md`](docs/protocol.md)（唯一权威来源）。

## 快速开始

### Android

1. 安装 `app-release.apk`（Android 9+）。
2. 打开 App，点击「启动监听」；在系统蓝牙设置中**由手机发起**与 PC 的配对。
3. 前台服务保活；MIUI 需开启自启动/后台弹出界面，必要时申请电池优化白名单。

配对细节与 SDP 缓存约束见 [`docs/pairing-guide.md`](docs/pairing-guide.md)。

### PC（Qt 0.50.0）

- 便携包：`pc/out/SimpleTouchAgent-0.50.0-win64.zip`（`pc/package.bat` 生成），解压运行
  `SimpleTouchAgent.exe`；配置位于 `%LOCALAPPDATA%\SimpleTouch\Agent`。
- 源码构建（VS 2022 + CMake ≥3.25 + Ninja + Qt 6.8.3）：

```bat
cd pc
build.bat release --test
package.bat
```

- UI 八页：连接 / 设置 / 消息 / 共享 / 剪贴板 / 磁贴 / 时间 / 日志；托盘常驻、单实例。
- CLI/诊断：`st_agent.exe --ping|--session|--selftest|--probe ...`，完整命令见
  [`pc/README.md`](pc/README.md)。

## 构建与测试

| 端 | 命令 |
|----|------|
| Android Debug | `cd android && ./gradlew assembleDebug`（JDK 17） |
| Android JVM 测试 | `cd android && ./gradlew test` |
| Android 仪器测试 | `./gradlew connectedDebugAndroidTest`（需设备/模拟器） |
| PC Release + 单测 | `cd pc && build.bat release --test` |
| PC 便携包 | `package.bat`（ZIP + SHA-256 + clean-PATH 冒烟） |
| PC 分层门禁 | `python tools/check_layers.py --strict` |
| PC UIA 回归 | `powershell -File st_ui/tools/uia_gate_probe.ps1` 等 |

最后验证：**2026-12-19**。Android JVM **494 用例**（debug+release 共 860 次执行，0 失败）；
workspace 仪器测试 **160/160**；PC **340 cases / 10627 assertions，0 失败**。

## 文档

- [`docs/README.md`](docs/README.md) —— 文档地图、当前版本与维护规则
- [`docs/protocol.md`](docs/protocol.md) —— 线协议 v3.0 唯一权威来源；测试向量见 `docs/protocol/`
- [`docs/pairing-guide.md`](docs/pairing-guide.md) —— 配对与首连指南
- [`android/README.md`](android/README.md) —— Android 模块、构建、测试与源集
- [`pc/README.md`](pc/README.md) —— PC 构建、运行、测试、打包、CLI 与目录
- [`pc/docs/README.md`](pc/docs/README.md) —— PC 发布说明索引（0.50 当前 + 0.39–0.44 历史）

## 仓库结构

```
android/        Android 客户端（Kotlin/Compose，18 个 Gradle 模块）
pc/             PC 客户端（Qt/C++；旧 .NET 见 net 分支）
docs/           协议规范、配对指南与协议测试向量
_dev/           开发期本地归档（计划/验收/截图/样板，已忽略、不入库）
```

## 当前已知限制

**PC（Qt）**
- 未签名：无 Authenticode 证书，SmartScreen 会提示；发布包附 SHA-256。
- QtBluetooth/WinRT 每次重连约增 8 个原生句柄，功能正常但 GA 门禁未过。
- 8h 浸泡、24h fuzz、Win11 干净机冒烟未跑；LAN 令牌仍 Base64 明文，无防火墙规则 UI
  （需手动放行 TCP 47821/UDP 47820）。
- 日志仅 UI 内存，无诊断 ZIP；文件夹 IO 在 core 线程同步，视频仅缩略图。

**Android / 连接**
- 自定义 SPP 服务要求「手机 App 监听时配对」；配对时机不对需重新配对。
- 局域网依赖同一私网；公共网络需切换网络类型/放行防火墙。
- 多设备同控、iOS、多 PC 自动发现（E13）非目标或未实测。

**协议兼容**
- 帧格式 `[len:u16][type:u8][seq:u8][payload≤4K]`，未知类型丢弃；caps 动态协商决定功能可用性。
- v3.0 与 v2 不兼容；旧版客户端需同步升级。
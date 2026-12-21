# FennecTools —— 手机 → PC 工具套件（蓝牙 / 局域网）

把 Android 手机/平板变成 PC 的外设与随身工具面板：**触摸板、画布快捷键、文字输入、
剪贴板同步、消息与文件、任务栏镜像、共享文件夹、磁贴板、音频镜像/麦克风**。

| 端 | 技术栈 | 当前版本 |
|----|--------|----------|
| Android | Kotlin / Compose / Gradle 多模块（21 个） | **0.51.0**（`com.fennectools.app`） |
| PC | C++20 / Qt 6.8.3 / CMake / MSVC | **0.51.0**（`FennecTools.exe`） |
| 线协议 | [`docs/protocol.md`](docs/protocol.md) | **v4.0**（`HELLO.ver=4`，不兼容 v3 及更早） |

> 0.51.0 是品牌与架构断代版本：Android applicationId 改为 `com.fennectools.app`，
> PC 模块/命名空间改为 `fennec_*`，协议 v4 与插件 ABI v2 同步升级。升级步骤见
> [`CHANGELOG.md`](CHANGELOG.md)。旧 .NET PC Agent 冻结在 `net` 分支。

## 功能

- **触摸板 / 画布**：单指移动、点按、长按拖拽、双指右键/滚轮、三指中键；自定义画布支持
  多页、组件拖动/缩放/属性面板，组件含文本输入、旋钮、滚轮、摇杆、任务栏、剪贴板、
  文件夹、磁贴板；自定义图标/音效/震动。
- **快捷键**：预置热键、自定义组合键、手柄按键；摇杆支持按住式按键与虚拟手柄轴。
- **文字输入**：自研 Android IME；直注 TEXT 支持任意 Unicode，无需切换 PC 输入法。
- **剪贴板 v3**：PC 表 / 安卓表独立，源设备权威；文本/图片双向、两端持久化与置顶；
  手机点历史条目 = PC 光标处快捷粘贴。
- **消息中心**：PC ↔ 手机文本 + 任意文件；会话持久化、未读排序、缩略图与后台通知。
- **任务栏镜像 / 磁贴板**：手机画布启动/激活/最小化/关闭 PC 应用；Win10 式磁贴板双端编辑。
- **共享文件夹 / 双向同步**：PC 共享根浏览、下载、预览；自动同步含冲突裁决与删除保护。
- **音频**：PC→手机镜像 / 驱动双模式；手机→PC 麦克风；文件互传时自动暂停。
- **屏幕时间（PC-only）**：使用统计、应用排行、趋势、限额与提醒；键鼠热力图。
- **连接**：蓝牙 RFCOMM 与局域网 TCP 双通道；局域网优先、配对码 → 设备令牌、
  AES-GCM、UDP 47820 发现、断线自动重连。

## 架构

```
Android                                   PC (C++20 / Qt 6.8.3)
├─ :app          组合根/会话/导航         ├─ fennec_protocol   纯协议
├─ :core:*       协议/传输/网络/存储/      ├─ fennec_transport  RFCOMM/TCP/QoS
│                设计系统/工作台/剪贴板/    ├─ fennec_domain    单写者内核/Session/帧路由
│                聊天/音频/同步            ├─ fennec_platform  Windows 适配层
├─ :feature:*    只放 Compose UI          ├─ fennec_host      控制器/连接/服务
└─ :core:protocol 不依赖 Android          ├─ fennec_ui         Qt Widgets 壳层与八页
                                          └─ fennec_addon_*   负一屏插件/组件包
                     └────────── RFCOMM / TCP（协议 v4.0）──────────┘
```

依赖规则、命名规范与兼容身份见 [`docs/architecture.md`](docs/architecture.md)。

## 快速开始

### Android

1. 安装 `FennecTools-0.51.0.apk`（Android 9+）。0.51.0 是新的 applicationId，
   需先卸载旧 SimpleTouch 并重新配对。
2. 打开 App，点击「启动监听」；在系统蓝牙设置中**由手机发起**与 PC 的配对。
3. 前台服务保活；MIUI 需开启自启动/后台弹出界面，必要时申请电池优化白名单。
4. 自研输入法需在系统设置中启用「FennecTools 键盘」。

配对细节见 [`docs/pairing-guide.md`](docs/pairing-guide.md)。

### PC

- 便携包：`pc/out/FennecTools-0.51.0-win64.zip`（`pc/package.bat` 生成），解压运行
  `FennecTools.exe`；配置位于 `%LOCALAPPDATA%\FennecTools\Agent`。
- 首次启动会把 `%LOCALAPPDATA%\SimpleTouch\Agent` 的数据一次性复制到新目录；
  旧 LAN 令牌/配对在协议 v4 下失效，需要重新配对。
- 源码构建（VS 2022 + CMake ≥3.25 + Ninja + Qt 6.8.3）：

```bat
cd pc
build.bat release --test
package.bat
```

- UI 八页：连接 / 设置 / 消息 / 共享 / 剪贴板 / 磁贴 / 时间 / 日志；托盘常驻、单实例。
- CLI/诊断：`FennecToolsCli.exe --ping|--session|--selftest|--probe ...`，详见
  [`pc/README.md`](pc/README.md)。

## 构建与测试

| 端 | 命令 |
|----|------|
| Android Debug | `cd android && ./gradlew assembleDebug`（JDK 17） |
| Android JVM 测试 | `cd android && ./gradlew test` |
| Android 仪器测试 | `./gradlew connectedDebugAndroidTest`（需设备/模拟器） |
| Android 门禁 | `./gradlew test lint detekt assembleDebug` |
| PC Release + 单测 | `cd pc && build.bat release --test` |
| PC 便携包 | `package.bat`（ZIP + SHA-256 + clean-PATH 冒烟） |
| PC 分层门禁 | `python tools/check_layers.py --strict` |
| 版本/架构检查 | `python tools/check_version.py`、`python android/tools/check_architecture.py` |

文档链接检查：`python -I docs/tools/check_links.py`。

## 文档

- [`docs/README.md`](docs/README.md) —— 文档索引与维护规则
- [`docs/protocol.md`](docs/protocol.md) —— 线协议 v4.0 唯一权威来源；向量在 `docs/protocol/`
- [`docs/architecture.md`](docs/architecture.md) —— 双端模块图、依赖/命名规范与兼容身份
- [`docs/pairing-guide.md`](docs/pairing-guide.md) —— 配对与首连
- [`docs/widget-packages.md`](docs/widget-packages.md) —— 负一屏自定义组件包
- [`CHANGELOG.md`](CHANGELOG.md) —— 版本历史（0.39–0.51）
- [`android/README.md`](android/README.md)、[`pc/README.md`](pc/README.md) —— 各端构建细节

## 仓库结构

```
android/        Android 客户端（Kotlin/Compose，21 个 Gradle 模块）
pc/             PC 客户端（Qt/C++，fennec_* 模块；旧 .NET 见 net 分支）
docs/           协议规范、配对指南、组件包文档与链路检查工具
CHANGELOG.md    版本历史
_dev/           开发期本地归档（已忽略、不入库）
```

## 当前已知限制

**PC（Qt）**
- 未签名：无 Authenticode 证书，SmartScreen 会提示；发布包附 SHA-256。
- QtBluetooth/WinRT 每次重连约增 8 个原生句柄，功能正常但 GA 门禁未过。
- 8h 浸泡、24h fuzz、Win11 干净机冒烟未跑；LAN 令牌仍 Base64 明文，无防火墙规则 UI。
- 日志仅 UI 内存，无诊断 ZIP；文件夹 IO 在 core 线程同步，视频仅缩略图。

**Android / 连接**
- 自定义 SPP 服务要求「手机 App 监听时配对」；配对时机不对需重新配对。
- 局域网依赖同一私网；公共网络需切换网络类型/放行防火墙。
- 多设备同控、iOS、多 PC 自动发现非目标或未实测。

**协议兼容**
- 帧格式 `[len:u16][type:u8][seq:u8][payload≤4K]`，未知类型丢弃；caps 动态协商。
- 0.51.0 起协议 v4：旧 v3 客户端收到 `BYE(3)`；插件 ABI v2 旧 DLL 不再加载。
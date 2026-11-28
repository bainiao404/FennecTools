# PC 客户端 C++/Qt6 重构方案（草案 v1.0）

> **归档文档（不再维护）**：本文是 Qt 重构的可行性草案与 POC 证据，执行基线已由
> [qt-rewrite-plan-v2.md](../qt-rewrite-plan-v2.md) 取代；当前实现状态见
> [pc/README.md](../../pc/README.md) 与 [docs/README.md](../README.md)。
>
> 状态更新（2026-11-26）：本文件保留为**可行性草案与 POC 证据**；
> 执行基线已升级为 `docs/qt-rewrite-plan-v2.md`（含架构、并发、QoS、差分测试、门禁与估算修订）。

> 状态：**POC 双验证已通过**（蓝牙 RFCOMM + UI 骨架，见 §2），方案待用户决策 D1（是否立项）后生效
> 前置文档：`方案前瞻探索.md`（.NET 选型原委）｜本方案动因分析见对话记录（2026-11-26 可行性分析）
> POC 产物：`pc/tools/qt_rfcomm_poc/`（蓝牙）+ `pc/tools/qt_ui_poc/`（UI 骨架）

## 0. 一句话结论

**技术可行、无未知风险点，但属等价重建**：约 21k 行 .NET 代码全量重写为 C++/Qt6，
估算熟手 6–9 周 / 含 Qt 学习曲线 3–5 个月（业余节奏），期间 0.38+ 功能演进停滞。
立项与否取决于动因（见 §1）——本文档假设动因成立、给出完整落地方案。

## 1. 背景与动因分档

| 动因 | 是否支持立项 Qt6 重构 | 备注 |
|------|--------------------|------|
| COM 互操作痛点（#54/#56/#57 类 bug） | ✅ 最强论据 | C++ 下 SDK 头文件原生可用，15 个手写 ComImport vtable 消失 |
| 摆脱 CLR / 原生二进制 / CET 问题 | ✅ | CETCompat=false 特殊配置消失；启动/内存小幅受益 |
| 跨平台（macOS/Linux 预留） | ⚠️ 部分 | Qt 只救 UI+网络层；平台层（CGEvent/uinput/BlueZ）仍需自写。**若纯为跨平台，Avalonia 路线更省**（保 ~17k 行 Core/Host） |
| 性能/吞吐 | ❌ 不成立 | bench 实测瓶颈在链路（WiFi 共存干扰），不在栈 |
| 学习/兴趣 | ✅ 合法动因 | 走 §6 渐进阶段，每阶段可回退 |

## 2. 已验证事实（POC 数据，2026-11-26 实测）

### 2.1 蓝牙 RFCOMM（`qt_rfcomm_poc`，619 行）

| 项 | 结果 |
|----|------|
| 连接链路 | 设备发现（Classic）→ **直连 `connectToService(address, serviceUuid)`** → HELLO/READY/PING/PONG 全通（exit 0） |
| `QBluetoothServiceDiscoveryAgent` | **Windows 后端不可用**（SDP 查询秒空、无错误）→ 产品代码必须走直连路径；与 .NET 侧经验 #1（GetRfcommServicesAsync 恒 0）同构 |
| 设备发现 | 只返回已配对设备——与产品「手机端发起配对」流程完全吻合 |
| RTT（PING/PONG，n=30×2 轮） | min=7ms（两轮一致，链路真实下限）；avg 37.9/68.0ms；p50 30/46ms；p95 94/191ms（波动符合 0.26.1 已知结论：WiFi 2.4GHz 共存干扰主导） |
| 吞吐 PC→手机 | **72.3 KiB/s**（4094B 帧泵送 8s）vs .NET 应用级基线 95 KB/s——同量级，瓶颈在链路不在栈；对音频镜像需求（≈16–24 KiB/s）余量 ~4× |
| ⚠ 流控 | `QBluetoothSocket::bytesToWrite()` 恒 0（Win32 后端同步直写）→ 产品流控须自建有界队列 + bytesWritten 信号，**不能依赖 socket 缓冲水位** |

### 2.2 UI 骨架（`qt_ui_poc`，346 行）

| 项 | 结果 |
|----|------|
| 自绘 40px 标题栏 | **WM_NCCALCSIZE + WM_NCHITTEST 配方可行**（WPF WindowChrome 等价物）：保 WS_OVERLAPPEDWINDOW → Aero Snap/拖拽分屏/边框缩放/双击最大化保留；标题区 HTCAPTION、按钮区 HTCLIENT 已隔离 |
| 0.29.0 主题还原 | QSS 语义令牌（#F3F3F3 窗底/#FBFBFB 导航/#0067C0 Accent/#FFFFFF 卡片 8px 圆角/#C42B1C 关闭悬停）一次成型，截图观感与 WPF 版高度一致 |
| 壳层能力 | 导航栏 200↔64 折叠、六页 QStackedWidget、QSystemTrayIcon（托盘+右键菜单）全部就位 |
| 工作量外推 | 346 行 ≈ 壳层骨架；WPF 全部 UI 资产（1,594 XAML + 1,996 CS）外推 Qt 版 ≈ 2,500–3,500 行（控件皮肤向 QSS 迁移比预想容易） |

### 2.3 工具链

- Qt **6.8.3 LTS**（`D:\Qt\6.8.3\msvc2022_64`，aqt + 清华镜像 `--modules qtconnectivity`；**Qt 6.12.x 仓库目录缺失**，暂不可得）
- VS 2022 Community（cl 14.37）+ Windows SDK 22621 + CMake/Ninja（pip 发行版即可）
- ⚠ moc 坑：`slots:` 区段内声明 `enum class` → "Parse error"（报错行号误导）——成员区必须显式写 `private:` 标签
- ZCode/Git Bash 派生 GUI 进程在隔离桌面（经验 #15）：UI 验证用 `QWidget::grab()` 自截图（本 POC 已内置）

## 3. 目标与非目标

**目标**
- G1 功能等价：0.37.0 全部能力（BT/LAN 双通道、注入、剪贴板、文件互传、文件夹映射、音频镜像/驱动模式、麦克风、任务栏、CLI）
- G2 协议零变更：v1.12 帧格式/caps/认证前导逐字节不动，双端兼容矩阵不变
- G3 部署形态：windeployqt 目录分发（LGPL 动态链接）；体积目标 ≤60MB
- G4 质量对齐：单测覆盖 ≥ 现有 209 例等价语义；E2E 全套重跑通过

**非目标**
- 不做 macOS/Linux（架构预留，不在本次范围）
- 不改安卓端任何代码
- 不做静态 Qt 单文件（LGPL 义务不划算，D8 决策如需商业授权另议）

## 4. 技术选型

| 项 | 选型 | 理由 |
|----|------|------|
| Qt 版本 | **6.8.x LTS**（固定 minor，随 patch 升级） | 当前可得最新 LTS；6.12 仓库缺失；LTS 补丁对开源延迟 ~1 年→安全修复自行跟源码 |
| UI | **Qt Widgets + QSS**（不选 QML） | 表单型 UI；UIA 自动化可达性；与 0.29.0 令牌皮肤同构；团队迁移成本最低 |
| C++ 标准 | C++17（D2 可升 20） | Qt 6.8 要求 ≥17；20 仅在需要协程时引入（本方案并发模型不需要） |
| 构建 | CMake ≥3.21 + Ninja + MSVC x64 | Qt 6 官方路线；POC 已验证 |
| 测试 | D3：Qt Test（默认）vs doctest | 需与 test-vectors.json 加载方式兼容 |
| JSON | D4：QJsonDocument 手写映射（默认）vs nlohmann/json | settings/hotkeys/route-state 仅 5 处 schema，手写量可控；遵循零外部依赖惯例 |
| 密码学 | Windows CNG（BCrypt*） | PBKDF2/AES-GCM/HMAC 全覆盖，系统自带零依赖 |
| 音频 | WASAPI + Media Foundation 原生 | C++ 一等公民；15 个手写 ComImport vtable 消失；#56 类 vtable bug 不可能再现 |
| 手柄 | ViGEmClient 原生库 | 现 NuGet 包即其托管包装，少一层 |
| 进程单例/托盘/防火墙 | Qt（QLocalServer 互斥/QSystemTrayIcon/netsh 调用沿用） | 现逻辑平移 |

## 5. 目标架构与项目映射

```
pc/                              # 新目录并行共存，不动 pc/（.NET 版冻结或演进见 D6）
├─ st_core/          ← SimpleTouch.Agent.Core（5,993 行）：FrameCodec/Messages/ProtocolSession/
│                      LanAuth/LanServer/TcpTransport/FileTransfer/ClipboardSync/FolderPolicy/
│                      AgentSettings/SessionArbiter —— 纯 Qt Core（QtCore only），可单测
├─ st_platform_win/  ← Platform.Windows（7,118 行）：SendInput/Clipboard/Taskbar/Folders/
│                      WASAPI/MF AAC/ViGEm/WinRfcomm(POC 代码转正)/Firewall —— Qt 无关亦可
├─ st_host/          ← AgentHost（1,604 行）：重连循环/事件分发/会话仲裁/驱动模式接线
├─ st_agent_ui/      ← Ui（Qt Widgets，POC 骨架起步）：六页/托盘/QSS 主题/自绘标题栏
├─ st_agent_cli/     ← 控制台宿主 + 全部 CLI（--diag/--repair/--send/--audio-route/--firewall-*…）
└─ st_tests/         ← xUnit 209 例等价移植 + test-vectors.json 同源加载
```

接口约定（`ITransport`/`IInputInjector`/`IClipboard` 三端口）转为 C++ 抽象类，注入方式
= 构造函数手工装配（沿用现状，无 DI 容器）。事件回调：C# `Action<T>` → Qt signals 或
`std::function` + 线程编组策略（§7）。

## 6. 迁移阶段与工作量

> 估算口径：人日 = 熟手（写过 Qt/C++ 桌面产品）；括号内 = 含 Qt 学习曲线系数 ×1.8

| 阶段 | 内容 | DoD | 人日 |
|------|------|-----|------|
| P0 工具链与骨架 | CMake 工程/CI 脚本/QSS 令牌骨架（POC 代码转正） | 空壳可运行+自截图 | 3 (5) |
| P1 协议层 | FrameCodec 1,355 行 + 93 record → struct+codec；test-vectors.json 同源加载；**209 例中协议 42 例先行** | 向量全绿+边界用例齐 | 6 (11) |
| P2 LAN 通道 | QTcpServer/QUdpSocket 平移 + LanAuth(CNG) + 设备簿 + 发现应答器 + 认证前导 | LAN 单测绿+跨端 E2E 配对 | 5 (9) |
| P3 BT 通道 | POC 直连路径转正 + 自动重连/退避 + SDP 缓存策略 | 杀 App 重连 E2E | 3 (5) |
| P4 平台层·注入族 | SendInput/HidToVk/TapKey 串行化/扫描码路由/UNICODE 直注 | GetAsyncKeyState 断言类测试 | 4 (7) |
| P5 平台层·剪贴板 | message-only 窗口+WM_CLIPBOARDUPDATE+DIB/PNG 双格式+防回环+快捷粘贴 | 现有 6+11 例等价 | 4 (7) |
| P6 平台层·任务栏/文件夹 | EnumWindows/AUMID/固定项/图标 GDI+→Qt Imaging 混合/路径沙箱 | SYNC 21 项 E2E | 6 (11) |
| P7 平台层·音频 | WASAPI loopback/render/capture + MF AAC 编解码 + IPolicyConfig + 驱动模式路由 + MicStream | 真编码 1s 46 帧测试+E2E 互斥 | 8 (14) |
| P8 Host 内核 | AgentHost 状态机/仲裁/心跳/互传互斥/崩溃自恢复 | 全部事件路径单测 | 6 (11) |
| P9 UI 迁移 | 六页+设置页+托盘气泡+主题双形态+UIA 脚本重建（8 个 ps1） | UIA 全链路+人工走查 | 8 (14) |
| P10 部署验收 | windeployqt/版本号/验收文档/双端全量回归 | PC 单测≥209+全 E2E 绿 | 5 (9) |
| **合计** | | | **58 (103) 人日** |

日历估算：熟手 ≈ 6–9 周；含学习曲线 ≈ 3–5 个月（业余节奏 ×0.6 有效工时）。

**关键顺序约束**：P1（协议）必须最先——它是 209 例测试的锚，向量测试绿了才有回归护栏；
P7（音频）风险最高、放平台层末位；P9（UI）最后，避免 UIA 脚本反复重录。

## 7. 并发模型（唯一需要「重设计」而非「平移」的领域）

C# async/await（51 个 async 方法）在 C++/Qt 下的映射策略——**选「线程+队列」而非协程**：

| C# 结构 | C++/Qt 映射 |
|---------|------------|
| 重连循环（退避 2s×n 封顶 15s） | QTimer 驱动的显式状态机（QObject 生命周期托管） |
| 读线程阻塞读帧 | 每链路一条 RX 线程 + 有界队列投递主事件循环（Qt::QueuedConnection / QMetaObject::invokeMethod） |
| RfcommChannel 合并/限频（16ms 轴值） | 发送侧专用线程 + 自建有界队列（⚠ bytesToWrite 恒 0，§2.1——背压必须自建） |
| SemaphoreSlim（LAN 并发 ≤2） | 信号量或简单计数守卫 |
| BlockingCollection（文件夹缩略图/预览） | QQueue+QMutex+QWaitCondition 或 QtConcurrent 有界 |
| Dispatcher.Invoke（UI 编组） | signal→主线程槽（Qt 天然跨线程连接） |
| 单实例 Mutex | QLocalServer 名字互斥 |

红线：所有 E2E 磨出的时序语义（BT 45ms 间隙兜底、16ms 合并、心跳 5s/15s/30s、
音频液位闸门参数）作为**常量表整体搬运**，禁止「顺手优化」。

## 8. 风险登记表

| # | 风险 | 等级 | 缓解 |
|---|------|------|------|
| R1 | 音频链路（P7）在 C++ 下的 WASAPI/MF 行为差异（事件模式 vs 轮询模式、COM 初始化线程归属） | 高 | 先行 mf_probe/wasapi 原生探针（照 0.28.0 Phase-0 门禁先例）；IPolicyConfig 裸 vtable 教训（经验 #60）直接适用 |
| R2 | 吞吐/延迟波动被误判为「Qt 慢」 | 中 | bench 已证链路主导（WiFi 共存）；验收用同链路同时段 A/B 对照 |
| R3 | UIA 自动化资产（8 个 ps1）重建成本、Qt UIA 树差异 | 中 | P9 预算含重建；Widgets 的 UIA 支持比 QML 可靠 |
| R4 | settings.json 双端 schema 手写映射出错 | 中 | 与安卓 SettingsStore 对拍测试；旧文件逐字段往返用例 |
| R5 | moc/Qt 构建暗坑（已遇 1 例：slots 区段 enum） | 低 | POC 已沉淀规避规则；成员区显式 access label |
| R6 | Qt 开源 LTS 补丁延迟 ~1 年（安全修复） | 低 | 关注 qtconnectivity 安全公告；必要时自源码构建 patch |
| R7 | LGPL 合规（动态链接+许可声明+源码链接） | 低 | 发布检查清单加合规项（CETCompat 检查项同位） |
| R8 | 双栈并行期间协议变更同步两套 PC 代码 | 中 | D6 决策冻结 .NET 版；协议演进只在 Qt 版进行，.NET 版标记维护模式 |
| R9 | 单人长周期项目的烂尾风险 | 高 | §6 每阶段独立可回退：任一阶段后 Qt 版可弃置、.NET 版仍是完整产品 |

## 9. 验收标准（DoD 总表）

1. **单测**：st_tests ≥ 209 例等价语义（协议 42/文件 17/文件夹 15/剪贴板 26/设置 13/LAN 20/音频 ASC·驱动 25/任务栏/防火墙字符串…），test-vectors.json 三同步不破坏
2. **真机 E2E**：现有全套场景重跑——握手 caps 实证、触摸板 move/s 基线、快捷粘贴、剪贴板图片双路径、文件互传 SHA、音频 46 帧/s+互斥+崩溃自恢复、麦克风回环守卫、任务栏 ACTIVATE/CLOSE、LAN 配对/发现/仲裁/BYE5、杀 App 复位计时
3. **部署冒烟**：windeployqt 目录在干净 Win10 19044 机器冷启动+双通道可用
4. **合规**：关于页 Qt/LGPL 声明+源码链接；windeployqt 产物清单核对
5. **人工项**：Aero Snap/最大化内缩手感、真实听感/延迟、WiFi 共存场景回归

## 10. 决策点（需用户拍板）

| # | 决策 | 建议 |
|---|------|------|
| **D1** | **是否立项**（核心决策——动因 vs 机会成本） | 若无强动因：不立项，POC 结论归档备用 |
| D2 | C++17 vs C++20 | C++17（并发模型不需要协程） |
| D3 | 测试框架：Qt Test vs doctest | doctest（轻量、断言风格贴近 xUnit） |
| D4 | JSON：QJsonDocument 手写 vs nlohmann | QJsonDocument 手写（仅 5 处 schema，守零依赖惯例） |
| D5 | Widgets vs QML | Widgets（已验证+UIA 可达） |
| D6 | .NET 版策略：冻结 vs 继续演进 | 冻结为维护模式；新功能仅 Qt 版——避免双栈同步 |
| D7 | Qt minor 固定 6.8.x | 是（LTS；升级走 patch） |
| D8 | 分发：动态目录（LGPL） vs 静态（商业授权） | 动态目录（546 欧/年只在注册实体+闭源静态需求出现时再议） |

## 附录 A：POC 复现

```text
# 工具链（一次性）
python -m pip install aqtinstall cmake ninja
python -m aqt install-qt windows desktop 6.8.3 win64_msvc2022_64 --modules qtconnectivity ^
       -b https://mirrors.tuna.tsinghua.edu.cn/qt/ -O D:/Qt

# 蓝牙 POC（手机 App 监听中；先停 .NET Agent）
taskkill /F /IM SimpleTouch.Agent.Ui.exe
pc\tools\qt_rfcomm_poc\build.bat
set PATH=D:\Qt\6.8.3\msvc2022_64\bin;%PATH%
pc\tools\qt_rfcomm_poc\build\qt_rfcomm_poc.exe          # 握手验证
pc\tools\qt_rfcomm_poc\build\qt_rfcomm_poc.exe bench    # 延迟+吞吐

# UI 骨架 POC（人工复检 Aero Snap 直接运行不带参数）
pc\tools\qt_ui_poc\build.bat
pc\tools\qt_ui_poc\build\qt_ui_poc.exe --grab shot.png
```

## 附录 B：POC 产物清单

| 路径 | 内容 |
|------|------|
| `pc/tools/qt_rfcomm_poc/` | main.cpp(619)/CMakeLists/build.bat/README（7 条发现+bench 数据） |
| `pc/tools/qt_ui_poc/` | main.cpp(346)/CMakeLists/build.bat/shot1.png（骨架截图） |
